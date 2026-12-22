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

/* Llamada con hasta 3 argumentos; Info = cuantos son y de que tipo.  *Res = primer resultado.  Devuelve x0 (0 = bien,
 * negativo = error). */
static LONG Scm(ULONG Conv, ULONG Fn, ULONG Info, ULONG64 A, ULONG64 B, ULONG64 C, ULONG64 *Res)
{
    ULONG64 r[8] = { 0 };
    ULONG vueltas = 0;
    r[0] = Conv | Fn;
    r[1] = Info; r[2] = A; r[3] = B; r[4] = C;
    for (;;) {
        T500Smc(r);
        if ((LONG)r[0] != 1) break;     /* 1 = interrumpida: hay que repetirla con x0 = 1 y el x6 devuelto */
        if (++vueltas > 100000) { Log("TZ: demasiadas interrupciones"); return -99; }
        r[0] = 1; r[1] = Info; r[2] = A; r[3] = B; r[4] = C; r[5] = r[7] = 0;
    }
    if (Res) *Res = r[1];
    return (LONG)r[0];
}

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

static VOID ArrancarFw(VOID)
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
    if (e == 0 && res == 0 && Paso(26)) { Espera(50); MirarVenus("arrancado"); }
fin:
    if (pas && Paso(27)) {
        e = Scm1(g_Conv, SCM_FN(SVC_PIL, 6), PAS_VENUS, &res);
        Log("TZ: parar -> %d, %d", e, (LONG)res);
    }
    if (encendido && Gcc) Apagar(Gcc);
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
    if (fase == 2 && Paso(10)) { ArrancarFw(); Paso(0); }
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
