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
#define SVC_MP    0x0C

static ULONG g_Conv = SCM_STD_SIP64;

/* Llamada con un solo argumento por valor.  *Res = primer resultado.  Devuelve x0 (0 = bien, negativo = error). */
static LONG Scm1(ULONG Conv, ULONG Fn, ULONG64 Arg, ULONG64 *Res)
{
    ULONG64 r[8] = { 0 };
    ULONG vueltas = 0;
    r[0] = Conv | Fn;
    r[1] = 1;                           /* arginfo: 1 argumento, por valor */
    r[2] = Arg;
    for (;;) {
        T500Smc(r);
        if ((LONG)r[0] != 1) break;     /* 1 = interrumpida: hay que repetirla con x0 = 1 y el x6 devuelto */
        if (++vueltas > 100000) { Log("TZ: demasiadas interrupciones"); return -99; }
        r[0] = 1; r[1] = 1; r[2] = Arg; r[3] = r[4] = r[5] = r[7] = 0;
    }
    if (Res) *Res = r[1];
    return (LONG)r[0];
}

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
    if (Paso(1)) {
        MirarTz();
        if (Paso(2)) { MirarGcc(); if (Paso(3)) { MirarSmmu(); Paso(0); } }
    }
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
