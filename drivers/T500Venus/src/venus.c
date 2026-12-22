/*
 * T500Venus - descodificador/codificador de video Venus (nucleo AR50_LITE) del SM-T500.  EN DESARROLLO.
 *
 * No depende del ADSP: Venus tiene su propio procesador, su firmware (venus.mdt + venus.b00...) lo comprueba y lo
 * arranca TrustZone (PAS id 9) y se maneja con colas de mensajes en RAM (HFI).
 * Formatos en este chip (msm_vidc_platform.c, bengal): descodifica H.264, HEVC y VP9; codifica H.264 y HEVC; 1080p.
 *
 * Parameters\Fase:
 *   1  SOLO MIRA: pregunta a TrustZone que admite, lee los relojes de Venus en el GCC y como esta el SMMU de las
 *      aplicaciones (Venus sale a la RAM por el: flujos 0x860 y 0x880).  No escribe en ningun registro del chip.
 *   2  ARRANCA EL FIRMWARE Y LO PARA: lee C:\Windows\T500Venus\venus.mdt y venus.bNN, enciende la alimentacion interna
 *      (GDSC) y los relojes de Venus a 19,2 MHz, da el firmware a TrustZone para que compruebe la firma y lo arranque,
 *      mira sus registros, lo para y lo deja todo apagado.  No toca el SMMU ni ninguna tension.
 *   3  ADEMAS HABLA CON EL: le da paso en el SMMU (dos entradas libres hacia un contexto libre con la traduccion apagada:
 *      direccion = fisica), prepara las colas HFI en RAM, inicia el firmware, pide su version y lo apaga.  Al acabar
 *      deja el SMMU como estaba.  Las 5 entradas que ya habia no se tocan.
 *   4  ADEMAS DESCODIFICA un video H.264 de prueba y compara cada fotograma con el de ffmpeg (deco.h).  Enciende tambien el
 *      nucleo de video (GDSC vcodec0 y sus dos relojes).
 * Parameters\Mhz (fase 4): 0 = 19,2 MHz; 133, 240 o 300 = con el PLL propio de Venus (GPLL11, 600 MHz).  Nivel de VDD_CX
 *   que pide cada uno (gcc-bengal.c): 133 el mas bajo en marcha (LOW_SVS), 240 SVS, 300 SVS_L1.  Este driver NO pide tension:
 *   133 vale siempre, porque el nivel mas bajo ya lo necesita el eMMC; para los otros hay que pedirla antes a T500Rpm.
 * Parameters\Paso: guarda.  Se escribe (en disco) antes de cada paso y se pone a 0 al acabar; si al cargar no es 0,
 *   el arranque anterior se corto ahi y no se hace nada.
 *
 * Referencias (Linux): drivers/firmware/qcom/qcom_scm*.c, drivers/media/platform/qcom/venus, gcc-sm6115.c,
 * drivers/iommu/arm/arm-smmu.  Registro: C:\Windows\T500Venus.log
 */
#include <ntddk.h>
#include <wdf.h>
#include <ntstrsafe.h>
#define T500_LOG L"\\SystemRoot\\T500Venus.log"
#include "../../common/t500log.h"
#define T500RPM_CON_RECURSOS
#define T500RPM_SIN_LDO
#include "../../common/t500rpm.h"

DRIVER_INITIALIZE DriverEntry;
extern VOID T500Smc(ULONG64 *R);

/* ---------------- registro de Windows ---------------- */
static ULONG ParamLee(PCUNICODE_STRING Nombre, ULONG Defecto)
{
    WDFKEY k; ULONG v = Defecto;
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        if (!NT_SUCCESS(WdfRegistryQueryULong(k, Nombre, &v))) v = Defecto;
        WdfRegistryClose(k);
    }
    return v;
}

/* Devuelve FALSE si no se ha podido dejar escrito en disco: entonces no se hace el paso. */
static BOOLEAN Paso(ULONG N)
{
    DECLARE_CONST_UNICODE_STRING(nPaso, L"Paso");
    WDFKEY k; BOOLEAN ok = FALSE;
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        ok = NT_SUCCESS(WdfRegistryAssignULong(k, &nPaso, N)) && NT_SUCCESS(ZwFlushKey(WdfRegistryWdmGetHandle(k)));
        WdfRegistryClose(k);
    }
    if (!ok) Log("no puedo guardar el paso %u; se para", N);
    return ok;
}

/* ---------------- TrustZone (SCM de Qualcomm) ---------------- */
#define SCM_STD_SIP64  0x42000000u      /* llamada estandar, 64 bits, propietario SIP */
#define SCM_STD_SIP32  0x02000000u
#define SCM_FN(s, c)   ((((ULONG)(s) & 0xFF) << 8) | ((c) & 0xFF))
#define SVC_PIL   0x02
#define SVC_INFO  0x06
#define SVC_MP    0x0C      /* id de TrustZone para cada firmware (PAS): Venus 9, ADSP 1, CDSP 18, modem 4, GPU 13 */

static ULONG g_Conv = SCM_STD_SIP64;

/* Llamada con hasta 4 argumentos; Info = cuantos son y de que tipo.  *Res = primer resultado.  Devuelve x0 (0 = bien,
 * negativo = error). */
static LONG Scm4(ULONG Conv, ULONG Fn, ULONG Info, ULONG64 A, ULONG64 B, ULONG64 C, ULONG64 D, ULONG64 *Res)
{
    ULONG64 r[8] = { 0 };
    ULONG vueltas = 0;
    r[0] = Conv | Fn;
    r[1] = Info; r[2] = A; r[3] = B; r[4] = C; r[5] = D;
    for (;;) {
        T500Smc(r);
        if ((LONG)r[0] != 1) break;     /* 1 = interrumpida: hay que repetirla con x0 = 1 y el x6 devuelto */
        if (++vueltas > 100000) { Log("TZ: demasiadas interrupciones"); return -99; }
        r[0] = 1; r[1] = Info; r[2] = A; r[3] = B; r[4] = C; r[5] = D; r[7] = 0;
    }
    if (Res) *Res = r[1];
    return (LONG)r[0];
}

static LONG Scm(ULONG Conv, ULONG Fn, ULONG Info, ULONG64 A, ULONG64 B, ULONG64 C, ULONG64 *Res) { return Scm4(Conv, Fn, Info, A, B, C, 0, Res); }
static LONG Scm1(ULONG Conv, ULONG Fn, ULONG64 Arg, ULONG64 *Res) { return Scm(Conv, Fn, 1, Arg, 0, 0, Res); }

static BOOLEAN HayLlamada(ULONG Svc, ULONG Cmd)
{
    ULONG64 v = 0;
    LONG e = Scm1(g_Conv, SCM_FN(SVC_INFO, 1), SCM_FN(Svc, Cmd) | SCM_STD_SIP32, &v);
    return e == 0 && v != 0;
}

static VOID MirarTz(VOID)
{
    static const struct { ULONG Svc, Cmd; PCSTR Que; } ll[] = {
        { SVC_PIL, 0x01, "PIL: cabecera del firmware" }, { SVC_PIL, 0x02, "PIL: preparar memoria" },
        { SVC_PIL, 0x05, "PIL: comprobar y arrancar" }, { SVC_PIL, 0x06, "PIL: parar" },
        { SVC_PIL, 0x07, "PIL: preguntar si se admite" }, { SVC_MP, 0x08, "MP: memoria protegida de video" },
        { SVC_MP, 0x16, "MP: asignar memoria a otro procesador" },
    };
    static const struct { ULONG Id; PCSTR Que; } pas[] = { { 9, "Venus" }, { 1, "ADSP" }, { 18, "CDSP" }, { 4, "modem" }, { 13, "GPU (zap)" } };
    ULONG64 v = 0;
    LONG e = Scm1(SCM_STD_SIP64, SCM_FN(SVC_INFO, 1), SCM_FN(SVC_INFO, 1) | SCM_STD_SIP32, &v);
    Log("TZ: prueba de 64 bits -> %d, %u", e, (ULONG)v);
    if (e != 0 || v != 1) {
        e = Scm1(SCM_STD_SIP32, SCM_FN(SVC_INFO, 1), SCM_FN(SVC_INFO, 1) | SCM_STD_SIP32, &v);
        Log("TZ: prueba de 32 bits -> %d, %u", e, (ULONG)v);
        if (e != 0 || v != 1) { Log("TZ: no contesta a las llamadas de Qualcomm"); return; }
        g_Conv = SCM_STD_SIP32;
    }
    for (ULONG i = 0; i < ARRAYSIZE(ll); i++) Log("TZ: %s (%02X.%02X): %s", ll[i].Que, ll[i].Svc, ll[i].Cmd, HayLlamada(ll[i].Svc, ll[i].Cmd) ? "si" : "NO");
    if (!HayLlamada(SVC_PIL, 7)) return;
    for (ULONG i = 0; i < ARRAYSIZE(pas); i++) {
        v = 0;
        e = Scm1(g_Conv, SCM_FN(SVC_PIL, 7), pas[i].Id, &v);
        Log("TZ: %s (id %u): %s (%d, %u)", pas[i].Que, pas[i].Id, e == 0 && v ? "ADMITIDO" : "no", e, (ULONG)v);
    }
}

/* ---------------- relojes ---------------- */
static VOID MirarGcc(VOID)
{
    static const struct { ULONG Off; PCSTR Que; } r[] = {
        { 0x5807C, "GDSC venus" }, { 0x58098, "GDSC vcodec0" }, { 0x58060, "RCG cmd" }, { 0x58064, "RCG cfg" },
        { 0x5808C, "venus_ctl" }, { 0x580A4, "vcodec0_sys" }, { 0x17004, "video_ahb" }, { 0x6E004, "venus_ctl_axi" },
        { 0x6E008, "vcodec0_axi" }, { 0x17068, "throttle_core" }, { 0x79004, "votos" }, { 0x58078, "BCR venus" }, { 0x58094, "BCR vcodec0" },
    };
    PHYSICAL_ADDRESS pa; PUCHAR g;
    pa.QuadPart = 0x01400000;
    g = (PUCHAR)MmMapIoSpaceEx(pa, 0x80000, PAGE_READONLY | PAGE_NOCACHE);
    if (!g) { Log("GCC: no se puede mapear"); return; }
    for (ULONG i = 0; i < ARRAYSIZE(r); i++) Log("GCC: %s (%05X) = %08X", r[i].Que, r[i].Off, READ_REGISTER_ULONG((volatile ULONG *)(g + r[i].Off)));
    MmUnmapIoSpace(g, 0x80000);
}

/* ---------------- SMMU de las aplicaciones (0x0C600000) ---------------- */
static VOID MirarSmmu(VOID)
{
    PHYSICAL_ADDRESS pa; PUCHAR s; ULONG id0, id1, cr0, n, usados = 0;
    pa.QuadPart = 0x0C600000;
    s = (PUCHAR)MmMapIoSpaceEx(pa, 0x1000, PAGE_READONLY | PAGE_NOCACHE);      /* solo el espacio global 0 */
    if (!s) { Log("SMMU: no se puede mapear"); return; }
    cr0 = READ_REGISTER_ULONG((volatile ULONG *)(s + 0x00));
    id0 = READ_REGISTER_ULONG((volatile ULONG *)(s + 0x20));
    id1 = READ_REGISTER_ULONG((volatile ULONG *)(s + 0x24));
    Log("SMMU: CR0=%08X ID0=%08X ID1=%08X ID2=%08X", cr0, id0, id1, READ_REGISTER_ULONG((volatile ULONG *)(s + 0x28)));
    Log("SMMU: traduccion %s; flujo sin entrada: %s", (cr0 & 1) ? "apagada (todo pasa directo)" : "encendida", (cr0 & (1u << 10)) ? "FALLO" : "pasa directo");
    n = id0 & 0xFF;
    if (n > 128) n = 128;
    for (ULONG i = 0; i < n; i++) {
        ULONG smr = READ_REGISTER_ULONG((volatile ULONG *)(s + 0x800 + 4 * i));
        ULONG s2 = READ_REGISTER_ULONG((volatile ULONG *)(s + 0xC00 + 4 * i));
        if (!(smr & 0x80000000)) continue;
        usados++;
        Log("SMMU: [%u] flujo %04X mascara %04X -> S2CR=%08X (%s %u)", i, smr & 0x7FFF, (smr >> 16) & 0x7FFF, s2,
            ((s2 >> 16) & 3) == 0 ? "contexto" : ((s2 >> 16) & 3) == 1 ? "directo" : "fallo", s2 & 0xFF);
        for (ULONG f = 0x860; f <= 0x880; f += 0x20)
            if (((f ^ smr) & 0x7FFF & ~(smr >> 16)) == 0) Log("SMMU:      ^ incluye el flujo %03X de Venus", f);
    }
    Log("SMMU: %u entradas en uso de %u", usados, n);
    MmUnmapIoSpace(s, 0x1000);
}

/* ---------------- fase 2: arrancar el firmware ---------------- */
#define PAS_VENUS     9
#define FW_FIS        0x51400000ull     /* pil_video_region del DT; reservada en el mapa de memoria de la UEFI */
#define FW_TAM        0x500000u
#define VENUS_FIS     0x05A00000ull
#define ETIQ          'suV5'

static PUCHAR Leer(PCWSTR Nombre, ULONG *Tam)
{
    WCHAR ruta[80]; UNICODE_STRING us; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h;
    FILE_STANDARD_INFORMATION fi; PUCHAR b = NULL;
    *Tam = 0;
    if (!NT_SUCCESS(RtlStringCbPrintfW(ruta, sizeof(ruta), L"\\SystemRoot\\T500Venus\\%ws", Nombre))) return NULL;
    RtlInitUnicodeString(&us, ruta);
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN,
                                 FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) { Log("FW: no encuentro %ws", Nombre); return NULL; }
    if (NT_SUCCESS(ZwQueryInformationFile(h, &io, &fi, sizeof(fi), FileStandardInformation)) && fi.EndOfFile.QuadPart > 0 && fi.EndOfFile.QuadPart <= FW_TAM) {
        ULONG n = (ULONG)fi.EndOfFile.QuadPart;
        b = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, n, ETIQ);
        if (b && (!NT_SUCCESS(ZwReadFile(h, NULL, NULL, NULL, &io, b, n, NULL, NULL)) || io.Information != n)) { ExFreePoolWithTag(b, ETIQ); b = NULL; }
        if (b) *Tam = n;
    }
    ZwClose(h);
    if (!b) Log("FW: no puedo leer %ws", Nombre);
    return b;
}

typedef struct { ULONG Tipo, Off, Vir, Fis, TamF, TamM, Flags, Alin; } PHDR;

/* Copia los segmentos a la zona reservada.  Comprueba que cada uno cabe. */
static BOOLEAN CargarSegmentos(const PHDR *ph, ULONG n, ULONG base)
{
    PHYSICAL_ADDRESS pa; PUCHAR m; BOOLEAN ok = TRUE; ULONG total = 0;
    pa.QuadPart = FW_FIS;
    m = (PUCHAR)MmMapIoSpaceEx(pa, FW_TAM, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (!m) { Log("FW: no se puede mapear la zona de Venus"); return FALSE; }
    RtlZeroMemory(m, FW_TAM);
    for (ULONG i = 0; i < n && ok; i++) {
        WCHAR nom[16]; PUCHAR d; ULONG t, off;
        if (ph[i].Tipo != 1 || ((ph[i].Flags >> 24) & 7) == 2 || !ph[i].TamM) continue;
        off = ph[i].Fis - base;
        if (off >= FW_TAM || ph[i].TamM > FW_TAM - off || ph[i].TamF > ph[i].TamM) { Log("FW: el segmento %u no cabe", i); ok = FALSE; break; }
        if (!ph[i].TamF) continue;
        RtlStringCbPrintfW(nom, sizeof(nom), L"venus.b%02u", i);
        d = Leer(nom, &t);
        if (!d) { ok = FALSE; break; }
        if (t != ph[i].TamF) { Log("FW: venus.b%02u mide %u y deberia medir %u", i, t, ph[i].TamF); ok = FALSE; }
        else { RtlCopyMemory(m + off, d, t); total += t; }
        ExFreePoolWithTag(d, ETIQ);
    }
    KeMemoryBarrier();
    MmUnmapIoSpace(m, FW_TAM);
    if (ok) Log("FW: %u bytes copiados a %08X", total, (ULONG)FW_FIS);
    return ok;
}

#define G(o) ((volatile ULONG *)(Gcc + (o)))
static BOOLEAN EsperaBit31(PUCHAR Gcc, ULONG Off, BOOLEAN Puesto)
{
    for (ULONG i = 0; i < 2000; i++) {
        if (((READ_REGISTER_ULONG(G(Off)) >> 31) != 0) == (Puesto != FALSE)) return TRUE;
        KeStallExecutionProcessor(5);
    }
    return FALSE;
}

static const struct { ULONG Hab, Bit, Est; PCSTR Que; } g_Rel[] = {
    { 0x5808C, 0, 0x5808C, "venus_ctl" }, { 0x6E004, 0, 0x6E004, "venus_ctl_axi" },
    { 0x17004, 0, 0x17004, "video_ahb" }, { 0x79004, 28, 0x17068, "throttle_core" },
};

static VOID Apagar(PUCHAR Gcc)
{
    for (int i = ARRAYSIZE(g_Rel) - 1; i >= 0; i--) WRITE_REGISTER_ULONG(G(g_Rel[i].Hab), READ_REGISTER_ULONG(G(g_Rel[i].Hab)) & ~(1u << g_Rel[i].Bit));
    WRITE_REGISTER_ULONG(G(0x5807C), READ_REGISTER_ULONG(G(0x5807C)) | 1);
    Log("GCC: Venus apagado %s", EsperaBit31(Gcc, 0x5807C, FALSE) ? "bien" : "(el GDSC no lo confirma)");
}

static BOOLEAN Encender(PUCHAR Gcc)
{
    WRITE_REGISTER_ULONG(G(0x5807C), READ_REGISTER_ULONG(G(0x5807C)) & ~1u);
    if (!EsperaBit31(Gcc, 0x5807C, TRUE)) { Log("GCC: el GDSC de Venus no enciende (%08X)", READ_REGISTER_ULONG(G(0x5807C))); return FALSE; }
    for (ULONG i = 0; i < ARRAYSIZE(g_Rel); i++) {
        WRITE_REGISTER_ULONG(G(g_Rel[i].Hab), READ_REGISTER_ULONG(G(g_Rel[i].Hab)) | (1u << g_Rel[i].Bit));
        /* bit 1 = modo automatico: el reloj solo late cuando se usa y el bit 31 no dice nada (clk-branch.c, clk_branch_wait) */
        if (READ_REGISTER_ULONG(G(g_Rel[i].Est)) & 2) { KeStallExecutionProcessor(10); continue; }
        if (!EsperaBit31(Gcc, g_Rel[i].Est, FALSE)) { Log("GCC: el reloj %s no arranca (%08X)", g_Rel[i].Que, READ_REGISTER_ULONG(G(g_Rel[i].Est))); return FALSE; }
    }
    Log("GCC: Venus encendido a 19,2 MHz: ctl %08X, axi %08X, ahb %08X, throttle %08X, xo %08X", READ_REGISTER_ULONG(G(0x5808C)),
        READ_REGISTER_ULONG(G(0x6E004)), READ_REGISTER_ULONG(G(0x17004)), READ_REGISTER_ULONG(G(0x17068)), READ_REGISTER_ULONG(G(0x17024)));
    return TRUE;
}

static VOID MirarVenus(PCSTR Cuando)
{
    /* AR50_LITE: CPU en 0xA0000, envoltorio en 0xB0000 (core.c, hfi_venus_io.h) */
    PHYSICAL_ADDRESS pa; PUCHAR v;
    pa.QuadPart = VENUS_FIS + 0xA0000;
    v = (PUCHAR)MmMapIoSpaceEx(pa, 0x20000, PAGE_READONLY | PAGE_NOCACHE);
    if (!v) return;
    Log("VENUS %s: version %08X, estado %08X, init %08X, int %08X", Cuando, READ_REGISTER_ULONG((volatile ULONG *)(v + 0x10000)),
        READ_REGISTER_ULONG((volatile ULONG *)(v + 0x4C)), READ_REGISTER_ULONG((volatile ULONG *)(v + 0x48)), READ_REGISTER_ULONG((volatile ULONG *)(v + 0x1000C)));
    MmUnmapIoSpace(v, 0x20000);
}

/* ---------------- fase 3: SMMU ---------------- */
#define SMMU_FIS   0x0C600000ull
#define SMMU_TAM   0x80000u
#define SMR(n)     (0x800 + 4 * (n))
#define S2CR(n)    (0xC00 + 4 * (n))
#define CBAR(n)    (0x1000 + 4 * (n))
#define CB(n)      (0x40000 + 0x1000 * (n))      /* ID1: 64 paginas de 4 KB globales antes de los contextos */
#define R32(b, o)     READ_REGISTER_ULONG((volatile ULONG *)((b) + (o)))
#define W32(b, o, v)  WRITE_REGISTER_ULONG((volatile ULONG *)((b) + (o)), (v))

static PUCHAR g_Smmu;
static ULONG g_Cb, g_Ent[2], g_NEnt, g_S2Antes[2], g_SctlrAntes, g_CbarAntes;
static BOOLEAN g_CbNuestro;

static VOID CerrarSmmu(VOID)
{
    if (!g_Smmu) return;
    for (ULONG i = 0; i < g_NEnt; i++) { W32(g_Smmu, SMR(g_Ent[i]), 0); W32(g_Smmu, S2CR(g_Ent[i]), g_S2Antes[i]); }
    if (g_NEnt) Log("SMMU: entradas de Venus quitadas");
    g_NEnt = 0;
    if (g_CbNuestro) { W32(g_Smmu, CBAR(g_Cb), g_CbarAntes); W32(g_Smmu, CB(g_Cb), g_SctlrAntes); g_CbNuestro = FALSE; }
    MmUnmapIoSpace(g_Smmu, SMMU_TAM);
    g_Smmu = NULL;
}

static BOOLEAN AbrirSmmu(VOID)
{
    static const ULONG flujo[2] = { 0x860, 0x880 };
    PHYSICAL_ADDRESS pa; ULONG id0, id1, n, ncb, libre[2], nl = 0; ULONG64 usados = 0, encendidos = 0;
    pa.QuadPart = SMMU_FIS;
    g_Smmu = (PUCHAR)MmMapIoSpaceEx(pa, SMMU_TAM, PAGE_READWRITE | PAGE_NOCACHE);
    if (!g_Smmu) { Log("SMMU: no se puede mapear"); return FALSE; }
    id0 = R32(g_Smmu, 0x20); id1 = R32(g_Smmu, 0x24);
    n = id0 & 0xFF; ncb = id1 & 0xFF;
    /* el tamano medido: 2^(5+1) paginas de 4 KB; si no es ese, los contextos estarian en otro sitio */
    if (n > 128 || ncb < 8 || ncb > 64 || (id1 >> 31) || ((id1 >> 28) & 7) != 5) { Log("SMMU: distinto del esperado (%08X %08X)", id0, id1); goto mal; }
    for (ULONG i = 0; i < n; i++) {
        ULONG smr = R32(g_Smmu, SMR(i)), s2 = R32(g_Smmu, S2CR(i));
        if (!(smr & 0x80000000)) continue;
        if (((s2 >> 16) & 3) == 0 && (s2 & 0xFF) < 64) usados |= 1ull << (s2 & 0xFF);
        for (ULONG f = 0; f < 2; f++) if (((flujo[f] ^ smr) & 0x7FFF & ~(smr >> 16)) == 0) { Log("SMMU: el flujo %03X ya tiene entrada (%u)", flujo[f], i); goto mal; }
    }
    for (ULONG i = n; i-- > 0 && nl < 2; ) if (!(R32(g_Smmu, SMR(i)) & 0x80000000)) libre[nl++] = i;
    if (nl < 2) { Log("SMMU: sin entradas libres"); goto mal; }
    /* Libre = ninguna entrada apunta a el y tiene la traduccion apagada (SCTLR bit 0).  Los demas bits de SCTLR no
     * valen para saberlo: tras un reset no son cero (medido en el contexto 47).  Se empieza por el ultimo, como Linux. */
    g_Cb = ncb;
    for (ULONG i = ncb; i-- > 0; ) {
        ULONG c = R32(g_Smmu, CB(i));
        if (c & 1) encendidos |= 1ull << i;
        else if (g_Cb == ncb && !((usados >> i) & 1)) g_Cb = i;
    }
    Log("SMMU: contextos con entrada %08X%08X, con traduccion %08X%08X, ultimo: SCTLR=%08X CBAR=%08X", (ULONG)(usados >> 32), (ULONG)usados,
        (ULONG)(encendidos >> 32), (ULONG)encendidos, R32(g_Smmu, CB(ncb - 1)), R32(g_Smmu, CBAR(ncb - 1)));
    if (g_Cb == ncb) { Log("SMMU: ningun contexto libre"); goto mal; }
    g_SctlrAntes = R32(g_Smmu, CB(g_Cb)); g_CbarAntes = R32(g_Smmu, CBAR(g_Cb)); g_CbNuestro = TRUE;
    W32(g_Smmu, CB(g_Cb), 0);           /* SCTLR = 0: sin traduccion */
    W32(g_Smmu, CBAR(g_Cb), 1u << 16);  /* etapa 1, etapa 2 directa */
    Log("SMMU: contexto %u: SCTLR %08X -> %08X, CBAR %08X -> %08X", g_Cb, g_SctlrAntes, R32(g_Smmu, CB(g_Cb)), g_CbarAntes, R32(g_Smmu, CBAR(g_Cb)));
    if (R32(g_Smmu, CB(g_Cb)) & 1) { Log("SMMU: no deja apagar la traduccion"); goto mal; }
    for (ULONG i = 0; i < 2; i++) {
        ULONG e = libre[i];
        g_S2Antes[i] = R32(g_Smmu, S2CR(e)); g_Ent[i] = e; g_NEnt = i + 1;
        W32(g_Smmu, S2CR(e), g_Cb);
        W32(g_Smmu, SMR(e), 0x80000000 | flujo[i]);
        Log("SMMU: [%u] SMR=%08X S2CR=%08X", e, R32(g_Smmu, SMR(e)), R32(g_Smmu, S2CR(e)));
        if (R32(g_Smmu, SMR(e)) != (0x80000000 | flujo[i]) || (R32(g_Smmu, S2CR(e)) & 0x300FF) != g_Cb) { Log("SMMU: no deja escribir la entrada"); goto mal; }
    }
    Log("SMMU: Venus pasa por el contexto %u (CBAR=%08X)", g_Cb, R32(g_Smmu, CBAR(g_Cb)));
    return TRUE;
mal:
    CerrarSmmu();
    return FALSE;
}

static VOID FallosSmmu(VOID)
{
    if (!g_Smmu) return;
    Log("SMMU: fallos globales %08X (flujo %08X), contexto %08X en %08X", R32(g_Smmu, 0x48), R32(g_Smmu, 0x54),
        R32(g_Smmu, CB(g_Cb) + 0x58), R32(g_Smmu, CB(g_Cb) + 0x60));
}

/* ---------------- fase 3: colas HFI (hfi_venus.c) ---------------- */
#define COLA_TAM      (1024u * 50 * 16)
#define TABLA_TAM     (24u + 56 * 3)
#define ZONA_TAM      0x300000u         /* SHARED_QSIZE: colas + SFR + QDSS, a 1 MB */
#define ZONA_RESERVA  0x400000u         /* de mas, para poder alinear a 1 MB */
#define ORD 0
#define MSJ 1
#define DEP 2
typedef struct { volatile ULONG Estado, Dir, Tipo, Tam, TamPkt, Perdidos, RxWm, TxWm, RxReq, TxReq, RxIrq, TxIrq, Lee, Escribe; } QHDR;
C_ASSERT(sizeof(QHDR) == 56);

static VOID LiberarBufs(VOID);
static PUCHAR g_Reserva, g_Zona, g_V, g_Gcc;   /* g_V: registros de Venus desde +0xA0000 */
static ULONG g_ZonaFis;
static ULONG g_Pkt[3072];
static BOOLEAN g_Detalle;
#define SFR_OFF   (ZONA_TAM - 0x2000)
#define V_CS(o)   (o)                   /* CPU */
#define V_WR(o)   (0x10000 + (o))       /* envoltorio */
#define V_TZ(o)   (0x20000 + (o))
#define Dsb()     __dsb(_ARM64_BARRIER_SY)

static QHDR *Qh(ULONG q) { return (QHDR *)(g_Zona + 24 + 56 * q); }
static volatile ULONG *Qd(ULONG q) { return (volatile ULONG *)(g_Zona + TABLA_TAM + COLA_TAM * q); }

static VOID LiberarColas(VOID)
{
    LiberarBufs();
    if (g_V) { MmUnmapIoSpace(g_V, 0x21000); g_V = NULL; }
    if (g_Reserva) { MmFreeContiguousMemorySpecifyCache(g_Reserva, ZONA_RESERVA, MmWriteCombined); g_Reserva = NULL; }
}

static BOOLEAN PrepararColas(VOID)
{
    PHYSICAL_ADDRESS bajo, alto, cero; ULONG f; volatile ULONG *t;
    cero.QuadPart = 0; bajo.QuadPart = 0x70800000; alto.QuadPart = 0xDFFFFFFF;      /* zona no protegida del firmware */
    g_Reserva = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(ZONA_RESERVA, bajo, alto, cero, MmWriteCombined);
    if (!g_Reserva) { Log("HFI: no hay 4 MB seguidos de RAM; prueba tras reiniciar"); return FALSE; }
    f = (ULONG)MmGetPhysicalAddress(g_Reserva).QuadPart;
    g_ZonaFis = (f + 0xFFFFF) & ~0xFFFFFu;
    g_Zona = g_Reserva + (g_ZonaFis - f);
    RtlZeroMemory(g_Zona, ZONA_TAM);
    t = (volatile ULONG *)g_Zona;
    t[0] = 0; t[1] = TABLA_TAM; t[2] = 24; t[3] = 56; t[4] = 3; t[5] = 3;
    for (ULONG q = 0; q < 3; q++) {
        QHDR *h = Qh(q);
        h->Estado = 1; h->Dir = g_ZonaFis + TABLA_TAM + COLA_TAM * q; h->Tipo = 0x01010000 | q; h->Tam = COLA_TAM / 4;
        h->RxWm = 1; h->TxWm = 1; h->RxReq = q == DEP ? 0 : 1;
    }
    *(volatile ULONG *)(g_Zona + SFR_OFF) = 0x1000;
    Dsb();
    Log("HFI: colas en %08X", g_ZonaFis);
    return TRUE;
}

static BOOLEAN Mandar(const ULONG *P)
{
    QHDR *h = Qh(ORD); volatile ULONG *d = Qd(ORD);
    ULONG n = P[0] / 4, tam = COLA_TAM / 4, w = h->Escribe, l = h->Lee, hueco;
    if (w >= tam || l >= tam) { Log("HFI: indices rotos"); return FALSE; }
    hueco = w >= l ? tam - (w - l) : l - w;
    if (hueco <= n) { Log("HFI: cola de ordenes llena"); return FALSE; }
    h->TxReq = 0;
    for (ULONG i = 0; i < n; i++) d[(w + i) % tam] = P[i];
    Dsb();
    h->Escribe = (w + n) % tam;
    Qh(MSJ)->RxReq = 1;
    Dsb();
    if (h->RxReq) W32(g_V, V_CS(0x150), 1);     /* aviso al procesador de Venus */
    return TRUE;
}

/* Saca un paquete de la cola q a g_Pkt.  Devuelve cuantas palabras tiene; 0 = no hay. */
static ULONG Sacar(ULONG q)
{
    QHDR *h = Qh(q); volatile ULONG *d = Qd(q);
    ULONG tam = COLA_TAM / 4, w, l = h->Lee, n;
    w = h->Escribe;
    Dsb();
    if (w >= tam || l >= tam || w == l) { if (q == MSJ) { h->RxReq = 1; Dsb(); } return 0; }
    n = d[l] / 4;
    if (n < 2 || n > ARRAYSIZE(g_Pkt)) { Log("HFI: paquete raro (%08X) en la cola %u", d[l], q); h->Lee = w; Dsb(); return 0; }
    for (ULONG i = 0; i < n; i++) g_Pkt[i] = d[(l + i) % tam];
    Dsb();
    h->Lee = (l + n) % tam;
    Dsb();
    if (h->TxReq) W32(g_V, V_CS(0x150), 1);
    return n;
}

/* Copia texto del firmware sin caracteres raros. */
static VOID LogTexto(PCSTR Que, const UCHAR *T, ULONG N)
{
    CHAR b[161]; ULONG k = 0;
    for (ULONG i = 0; i < N && k < sizeof(b) - 1; i++) {
        if (T[i] >= 32 && T[i] < 127) b[k++] = (CHAR)T[i];
        else if (k && b[k - 1] != ' ') b[k++] = ' ';
    }
    b[k] = 0;
    Log("%s: %s", Que, b);
}

/* Lee mensajes hasta que llega el tipo Espero o pasan Ms milisegundos. */
static BOOLEAN Esperar(ULONG Espero, ULONG Ms)
{
    BOOLEAN visto = FALSE; ULONG n, dep = 0;
    for (ULONG t = 0; t <= Ms && !visto; t += 5) {
        while (!visto && (n = Sacar(MSJ)) != 0) {
            ULONG tipo = g_Pkt[1];
            if (tipo == 0x20001) {
                Log("HFI: SYS_INIT contestado, error %u, %u propiedades, %u bytes", n > 2 ? g_Pkt[2] : 99, n > 3 ? g_Pkt[3] : 0, n * 4);
                for (ULONG i = 4; g_Detalle && i + 1 < n && i < 36; i += 8)
                    Log("HFI:   %08X %08X %08X %08X %08X %08X %08X %08X", g_Pkt[i], i + 1 < n ? g_Pkt[i + 1] : 0, i + 2 < n ? g_Pkt[i + 2] : 0, i + 3 < n ? g_Pkt[i + 3] : 0,
                        i + 4 < n ? g_Pkt[i + 4] : 0, i + 5 < n ? g_Pkt[i + 5] : 0, i + 6 < n ? g_Pkt[i + 6] : 0, i + 7 < n ? g_Pkt[i + 7] : 0);
            } else if (tipo == 0x2000A && n > 4 && g_Pkt[3] == 6) LogTexto("HFI: VERSION DEL FIRMWARE", (const UCHAR *)&g_Pkt[4], (n - 4) * 4);
            else if (tipo == 0x21001) { Log("HFI: aviso del firmware %08X %08X %08X", n > 3 ? g_Pkt[3] : 0, n > 4 ? g_Pkt[4] : 0, n > 5 ? g_Pkt[5] : 0); }
            else Log("HFI: mensaje %08X, %u bytes, %08X", tipo, n * 4, n > 2 ? g_Pkt[2] : 0);
            if (tipo == Espero) visto = TRUE;
        }
        while ((n = Sacar(DEP)) != 0) if (g_Pkt[1] == 0x20004 && n > 6 && dep++ < 25) LogTexto("FW dice", (const UCHAR *)&g_Pkt[6], (n - 6) * 4);
        W32(g_V, V_CS(0x1C), 1);        /* quitar el aviso de Venus (no usamos la interrupcion: se mira cada 5 ms) */
        if (!visto) Espera(5);
    }
    return visto;
}

#include "deco.h"

/* Nucleo de video: lo enciende el driver y se queda encendido (no se le da al firmware el control de su alimentacion). */
static ULONG g_GdscAntes; static BOOLEAN g_Nucleo;
static const ULONG g_RelN[2] = { 0x580A4, 0x6E008 };
static VOID ApagarNucleo(PUCHAR Gcc)
{
    if (!g_Nucleo) return;
    for (ULONG i = 0; i < 2; i++) WRITE_REGISTER_ULONG(G(g_RelN[i]), READ_REGISTER_ULONG(G(g_RelN[i])) & ~1u);
    WRITE_REGISTER_ULONG(G(0x58098), READ_REGISTER_ULONG(G(0x58098)) | 1);
    Log("GCC: nucleo de video apagado %s", EsperaBit31(Gcc, 0x58098, FALSE) ? "bien" : "(no lo confirma)");
    WRITE_REGISTER_ULONG(G(0x58098), g_GdscAntes | 1);
    g_Nucleo = FALSE;
}

static BOOLEAN EncenderNucleo(PUCHAR Gcc)
{
    g_GdscAntes = READ_REGISTER_ULONG(G(0x58098)) & 0x7FFFFFFF;
    g_Nucleo = TRUE;
    WRITE_REGISTER_ULONG(G(0x58098), g_GdscAntes & ~3u);        /* bit 0: apagar; bit 1: que mande el hardware */
    if (!EsperaBit31(Gcc, 0x58098, TRUE)) { Log("GCC: el nucleo de video no enciende (%08X)", READ_REGISTER_ULONG(G(0x58098))); return FALSE; }
    for (ULONG i = 0; i < 2; i++) {
        WRITE_REGISTER_ULONG(G(g_RelN[i]), READ_REGISTER_ULONG(G(g_RelN[i])) | 1);
        if (READ_REGISTER_ULONG(G(g_RelN[i])) & 2) { KeStallExecutionProcessor(10); continue; }
        if (!EsperaBit31(Gcc, g_RelN[i], FALSE)) { Log("GCC: el reloj %05X no arranca (%08X)", g_RelN[i], READ_REGISTER_ULONG(G(g_RelN[i]))); return FALSE; }
    }
    Log("GCC: nucleo de video encendido: gdsc %08X -> %08X, sys %08X, axi %08X, control %08X %08X", g_GdscAntes, READ_REGISTER_ULONG(G(0x58098)),
        READ_REGISTER_ULONG(G(0x580A4)), READ_REGISTER_ULONG(G(0x6E008)), R32(g_V, V_WR(0x90)), R32(g_V, V_WR(0x94)));
    return TRUE;
}

/* ---------------- velocidad: GPLL11 (solo lo usa Venus) y su RCG ---------------- */
#define PLL(o) G(0xB000 + (o))
static BOOLEAN g_Rapido;

static BOOLEAN RcgPon(PUCHAR Gcc, ULONG Cfg)
{
    WRITE_REGISTER_ULONG(G(0x58064), Cfg);
    WRITE_REGISTER_ULONG(G(0x58060), READ_REGISTER_ULONG(G(0x58060)) | 1);
    for (ULONG i = 0; i < 500; i++) { if (!(READ_REGISTER_ULONG(G(0x58060)) & 1)) return TRUE; KeStallExecutionProcessor(1); }
    return FALSE;
}

static VOID PllQuitar(PUCHAR Gcc)
{
    ULONG m = READ_REGISTER_ULONG(PLL(0));
    if (m & (1u << 20)) WRITE_REGISTER_ULONG(G(0x79000), READ_REGISTER_ULONG(G(0x79000)) & ~(1u << 11));
    else {
        WRITE_REGISTER_ULONG(PLL(0), m & ~1u); KeStallExecutionProcessor(5);
        WRITE_REGISTER_ULONG(PLL(0), m & ~7u);
    }
}

static VOID Despacio(PUCHAR Gcc)
{
    if (!g_Rapido) return;
    g_Rapido = FALSE;
    if (RcgPon(Gcc, 0)) { PllQuitar(Gcc); Log("GCC: Venus otra vez a 19,2 MHz"); }
    else Log("GCC: el reloj de Venus no vuelve a 19,2 MHz (%08X)", READ_REGISTER_ULONG(G(0x58060)));
}

static BOOLEAN Deprisa(PUCHAR Gcc, ULONG Mhz)
{
    /* divisor en medios: valor = 2 * divisor - 1.  600/4,5 = 133; 600/2,5 = 240; 600/2 = 300 */
    ULONG div = Mhz == 133 ? 8 : Mhz == 240 ? 4 : Mhz == 300 ? 3 : 0, m, i;
    if (!Mhz) return TRUE;
    if (!div) { Log("GCC: %u MHz no esta en la tabla", Mhz); return FALSE; }
    m = READ_REGISTER_ULONG(PLL(0));
    Log("GCC: GPLL11 antes: modo %08X, L %X, alfa %X:%X, user %08X, config %08X; rcg %08X %08X", m, READ_REGISTER_ULONG(PLL(4)), READ_REGISTER_ULONG(PLL(0xC)),
        READ_REGISTER_ULONG(PLL(8)), READ_REGISTER_ULONG(PLL(0x18)), READ_REGISTER_ULONG(PLL(0x20)), READ_REGISTER_ULONG(G(0x58060)), READ_REGISTER_ULONG(G(0x58064)));
    if ((READ_REGISTER_ULONG(G(0x58064)) >> 8) & 7) { Log("GCC: Venus ya usa ese PLL; no se toca"); return FALSE; }
    PllQuitar(Gcc);
    KeStallExecutionProcessor(20);
    if (READ_REGISTER_ULONG(PLL(0)) & 0x40000000) { Log("GCC: GPLL11 sigue en marcha: lo usa otro"); return FALSE; }
    WRITE_REGISTER_ULONG(PLL(4), 0x1F);                 /* 19,2 * 31,25 = 600 MHz (gpll11_config) */
    WRITE_REGISTER_ULONG(PLL(8), 0);
    WRITE_REGISTER_ULONG(PLL(0x20), 0x4001055B);
    WRITE_REGISTER_ULONG(PLL(0xC), 0x40);
    WRITE_REGISTER_ULONG(PLL(0x18), (READ_REGISTER_ULONG(PLL(0x18)) & ~((3u << 20) | (0xFu << 8))) | (2u << 20) | (1u << 24) | 1);
    WRITE_REGISTER_ULONG(PLL(0x14), READ_REGISTER_ULONG(PLL(0x14)) & ~1u);
    m = READ_REGISTER_ULONG(PLL(0));
    if (m & (1u << 20)) {                               /* lo enciende el hardware por votos */
        WRITE_REGISTER_ULONG(G(0x79000), READ_REGISTER_ULONG(G(0x79000)) | (1u << 11));
        for (i = 0; i < 1500 && !(READ_REGISTER_ULONG(PLL(0)) & 0x40000000); i++) KeStallExecutionProcessor(1);
    } else {
        WRITE_REGISTER_ULONG(PLL(0), m | 2); KeStallExecutionProcessor(10);
        WRITE_REGISTER_ULONG(PLL(0), m | 6);
        for (i = 0; i < 1500 && !(READ_REGISTER_ULONG(PLL(0)) & 0x80000000); i++) KeStallExecutionProcessor(1);
        if (i < 1500) WRITE_REGISTER_ULONG(PLL(0), m | 7);
    }
    if (i >= 1500) { Log("GCC: GPLL11 no engancha (%08X)", READ_REGISTER_ULONG(PLL(0))); PllQuitar(Gcc); return FALSE; }
    KeStallExecutionProcessor(50);
    g_Rapido = TRUE;
    if (!RcgPon(Gcc, (1u << 8) | div)) { Log("GCC: el reloj de Venus no cambia (%08X)", READ_REGISTER_ULONG(G(0x58060))); return FALSE; }
    Log("GCC: Venus a %u MHz (modo %08X, rcg %08X)", Mhz, READ_REGISTER_ULONG(PLL(0)), READ_REGISTER_ULONG(G(0x58064)));
    return TRUE;
}

static ULONG g_Mhz, g_Prueba;

/* Bus multimedia (mmnrt) por el que Venus llega a la RAM: 16 bytes por ciclo.  Lo lleva el RPM: se pide a T500Rpm. */
static BOOLEAN Bus(ULONG Khz)
{
    NTSTATUS st = RpmRecurso(0x69786D6D /* mmxi */, 0, 0x007A484B /* KHz */, Khz);
    Log("RPM: bus de Venus a %u kHz -> %s (%08X)", Khz, NT_SUCCESS(st) ? "aceptado" : st == STATUS_DEVICE_NOT_READY ? "T500Rpm no esta" : "NO", st);
    return NT_SUCCESS(st);
}

/* Parameters\\Prueba: 0 = velocidad y comparar; 1 = velocidad con el bus como esta, a 100 y a 200 MHz. */
static VOID Pruebas(VOID)
{
    static const ULONG khz[] = { 0, 100000, 200000 };
    if (g_Prueba == 0) {
        if (Descodificar(FALSE) && g_S.Fin) { LiberarBufs(); Descodificar(TRUE); }
        return;
    }
    for (ULONG i = 0; i < ARRAYSIZE(khz); i++) {
        if (khz[i] && (!Paso(50 + i) || !Bus(khz[i]))) break;
        if (!Descodificar(FALSE) || !g_S.Fin) break;
        LiberarBufs();
    }
    Bus(19200);
}

static VOID Hablar(ULONG Fase)
{
    static const ULONG init[] = { 12, 0x10001, 1 }, version[] = { 16, 0x10006, 1, 6 }, depura[] = { 24, 0x10005, 1, 1, 0x1C, 1 }, dormir[] = { 8, 0x10002 };
    PHYSICAL_ADDRESS pa; ULONG64 res = 0; ULONG st = 0, ms; LONG e;
    pa.QuadPart = VENUS_FIS + 0xA0000;
    g_V = (PUCHAR)MmMapIoSpaceEx(pa, 0x21000, PAGE_READWRITE | PAGE_NOCACHE);
    if (!g_V || !PrepararColas()) return;
    if (!Paso(30)) return;
    e = Scm4(g_Conv, SCM_FN(SVC_MP, 8), 4, 0, 0x70800000, 0x1000000, 0x24800000, &res);
    Log("TZ: zonas de memoria de video -> %d, %d", e, (LONG)res);
    if (e != 0 || res != 0) return;
    if (!Paso(31) || !AbrirSmmu()) return;
    if (!Paso(32)) return;
    W32(g_V, V_CS(0x20), 1);            /* VCICMD_ARP_OFF, solo AR50_LITE */
    W32(g_V, V_CS(0x64), g_ZonaFis);
    W32(g_V, V_CS(0x68), ZONA_TAM);
    W32(g_V, V_CS(0x54), g_ZonaFis);
    W32(g_V, V_CS(0x50), 1);
    W32(g_V, V_CS(0x5C), g_ZonaFis + SFR_OFF);
    W32(g_V, V_WR(0x10), 8);
    W32(g_V, V_CS(0x48), 1);            /* VIDC_CTRL_INIT */
    for (ms = 0; ms < 2000 && !st; ms += 2) { st = R32(g_V, V_CS(0x4C)); if (!st) Espera(2); }
    Log("HFI: estado %08X a los %u ms, CPU %08X  %s", st, ms, R32(g_V, V_TZ(0x10)), !st ? "NO CONTESTA" : (st & 0xFE) ? "ERROR" : "VENUS LISTO");
    if (st && !(st & 0xFE)) {
        W32(g_V, V_CS(0x148), 1);       /* H2XSOFTINTEN */
        if (Paso(33) && Mandar(init) && Mandar(depura) && Mandar(version)) {
            BOOLEAN ok = Esperar(0x2000A, 3000);
            Log("HFI: %s", ok ? "VENUS HABLA CON WINDOWS" : "no ha llegado la version");
            if (ok && Fase >= 4 && Paso(35) && EncenderNucleo(g_Gcc) && Paso(36) && Deprisa(g_Gcc, g_Mhz)) {
                Pruebas();
            }
        }
        if (Paso(34) && Mandar(dormir)) {
            Esperar(0x20002, 500);
            Log("HFI: tras pedirle que duerma: estado %08X, CPU %08X", R32(g_V, V_CS(0x4C)), R32(g_V, V_TZ(0x10)));
        }
    }
    if (*(volatile UCHAR *)(g_Zona + SFR_OFF + 4)) {
        for (ULONG i = 0; i < 64; i++) g_Pkt[i] = ((volatile ULONG *)(g_Zona + SFR_OFF + 4))[i];
        LogTexto("HFI: ultimas palabras del firmware", (const UCHAR *)g_Pkt, 256);
    }
    FallosSmmu();
}

static VOID ArrancarFw(ULONG Fase)
{
    ULONG t, n, base = 0xFFFFFFFF, lcab, lhash = 0; PUCHAR mdt, Gcc = NULL, meta = NULL; const PHDR *ph;
    PHYSICAL_ADDRESS pa, alto, cero; ULONG64 res = 0; LONG e; BOOLEAN encendido = FALSE, pas = FALSE;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    mdt = Leer(L"venus.mdt", &t);
    if (!mdt) return;
    n = t >= 52 ? *(USHORT *)(mdt + 44) : 0;
    ph = (const PHDR *)(mdt + 52);
    if (t < 52 || *(ULONG *)mdt != 0x464C457F || mdt[4] != 1 || *(ULONG *)(mdt + 28) != 52 || n < 3 || 52 + n * sizeof(PHDR) > t) { Log("FW: venus.mdt no vale"); goto fin; }
    lcab = ph[0].TamF;
    for (ULONG i = 1; i < n; i++) {
        if (((ph[i].Flags >> 24) & 7) == 2) { lhash = ph[i].TamF; continue; }
        if (ph[i].Tipo == 1 && ph[i].TamM && ph[i].Fis < base) base = ph[i].Fis;
    }
    if (!lhash || lcab > t || lhash > t || lcab + lhash != t) { Log("FW: cabeceras de venus.mdt no esperadas (%u + %u, %u)", lcab, lhash, t); goto fin; }
    Log("FW: venus.mdt: %u segmentos, base %08X, firma %u bytes", n, base, lhash);
    meta = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(ROUND_TO_PAGES(t), cero, alto, cero, MmWriteCombined);
    pa.QuadPart = 0x01400000;
    Gcc = (PUCHAR)MmMapIoSpaceEx(pa, 0x80000, PAGE_READWRITE | PAGE_NOCACHE);
    if (!meta || !Gcc) { Log("FW: sin memoria"); goto fin; }
    RtlCopyMemory(meta, mdt, t);
    KeMemoryBarrier();

    if (!Paso(20)) goto fin;
    encendido = TRUE;
    if (!Encender(Gcc)) goto fin;
    if (!Paso(21)) goto fin;
    MirarVenus("antes");
    if (!Paso(22)) goto fin;
    e = Scm(g_Conv, SCM_FN(SVC_PIL, 1), 0x82, PAS_VENUS, (ULONG64)MmGetPhysicalAddress(meta).QuadPart, 0, &res);   /* 2 arg.: valor, memoria */
    Log("TZ: cabecera y firma -> %d, %d  %s", e, (LONG)res, e == 0 && res == 0 ? "ACEPTADA" : "RECHAZADA");
    if (e != 0 || res != 0) goto fin;
    pas = TRUE;
    if (!Paso(23)) goto fin;
    e = Scm(g_Conv, SCM_FN(SVC_PIL, 2), 3, PAS_VENUS, FW_FIS, FW_TAM, &res);
    Log("TZ: preparar memoria -> %d, %d", e, (LONG)res);
    if (e != 0 || res != 0) goto fin;
    if (!Paso(24)) goto fin;
    if (!CargarSegmentos(ph, n, base)) goto fin;
    if (!Paso(25)) goto fin;
    e = Scm1(g_Conv, SCM_FN(SVC_PIL, 5), PAS_VENUS, &res);
    Log("TZ: comprobar y arrancar -> %d, %d  %s", e, (LONG)res, e == 0 && res == 0 ? "ARRANCADO" : "no arranca");
    if (e == 0 && res == 0 && Paso(26)) { Espera(50); MirarVenus("arrancado"); g_Gcc = Gcc; g_Detalle = Fase == 3; if (Fase >= 3) Hablar(Fase); }
fin:
    if (pas && Paso(27)) {
        e = Scm1(g_Conv, SCM_FN(SVC_PIL, 6), PAS_VENUS, &res);
        Log("TZ: parar -> %d, %d", e, (LONG)res);
        /* si no se ha parado puede seguir usando su memoria: se deja reservada y con paso hasta reiniciar */
        if (e == 0 && res == 0) { CerrarSmmu(); LiberarColas(); }
    }
    if (encendido && Gcc) { Despacio(Gcc); ApagarNucleo(Gcc); Apagar(Gcc); }
    if (Gcc) MmUnmapIoSpace(Gcc, 0x80000);
    if (meta) MmFreeContiguousMemorySpecifyCache(meta, ROUND_TO_PAGES(t), MmWriteCombined);
    ExFreePoolWithTag(mdt, ETIQ);
}

static NTSTATUS EvtPrepare(WDFDEVICE D, WDFCMRESLIST Raw, WDFCMRESLIST Tr)
{
    DECLARE_CONST_UNICODE_STRING(nFase, L"Fase");
    DECLARE_CONST_UNICODE_STRING(nPaso, L"Paso");
    ULONG fase = ParamLee(&nFase, 0), paso = ParamLee(&nPaso, 0);
    GROUP_AFFINITY una = { 0 }, antes;
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(Raw); UNREFERENCED_PARAMETER(Tr);
    Log("---- T500Venus: fase %u ----", fase);
    if (paso) { Log("la vez anterior se corto en el paso %u; no se hace nada (para repetir: Parameters\\Paso = 0)", paso); return STATUS_SUCCESS; }
    if (fase < 1) return STATUS_SUCCESS;
    una.Mask = 1;                       /* siempre el mismo nucleo mientras se habla con TrustZone */
    KeSetSystemGroupAffinityThread(&una, &antes);
    if (fase == 1 && Paso(1)) {
        MirarTz();
        if (Paso(2)) { MirarGcc(); if (Paso(3)) { MirarSmmu(); Paso(0); } }
    }
    { DECLARE_CONST_UNICODE_STRING(nMhz, L"Mhz"); DECLARE_CONST_UNICODE_STRING(nPr, L"Prueba"); g_Mhz = ParamLee(&nMhz, 0); g_Prueba = ParamLee(&nPr, 0); }
    if (fase >= 2 && Paso(10)) { ArrancarFw(fase); Paso(0); }
    KeRevertToUserGroupAffinityThread(&antes);
    Log("fin");
    return STATUS_SUCCESS;
}

static NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pnp; WDFDEVICE dev;
    UNREFERENCED_PARAMETER(Driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pnp);
    pnp.EvtDevicePrepareHardware = EvtPrepare;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pnp);
    return WdfDeviceCreate(&Init, WDF_NO_OBJECT_ATTRIBUTES, &dev);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG cfg;
    WDF_DRIVER_CONFIG_INIT(&cfg, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
}
