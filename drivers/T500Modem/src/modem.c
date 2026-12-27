/*
 * T500Modem - el modem (MPSS) del SM-T500.  La tablet no tiene telefono, pero el Wi-Fi corre dentro de el.
 *
 *   ../../T500Dsp/src/fw.h, smem.h   arrancarlo (TrustZone) y memoria compartida: lo mismo que con el ADSP
 *   qrtr.h                           canal de mensajes
 *   ficheros.h                       lo que el modem nos pide: sus ajustes, ficheros y donde esta cada servicio
 *
 *   wlfw.h                           despertar la radio
 *   radio.h                          sus colas y sus mensajes
 *   redes.h                          buscar redes y conectarse
 *
 * DE PRUEBA: solo arranca si Parameters\Probar es 1, y se pone a 0 el solo al empezar: al encender la tablet no hace nada.
 * Exito: el modem sigue vivo pasados 40 s (sin los ficheros, su vigilante lo para), aparece el servicio 69 (el Wi-Fi en marcha), la radio despierta y
 * encuentra redes.  Parameters\Hecho: 0 en marcha, 1 el Wi-Fi arranca, 2 fallo, 3 el modem va pero sin Wi-Fi, 4 la radio despierta, 5 HAY REDES.  Paso: como en T500Dsp.
 * Particiones de ajustes (IMEI, calibracion): SOLO SE LEEN, a una copia en RAM.  Registro: C:\Windows\T500Modem.log
 */
#include <ntddk.h>
#include <wdf.h>
#include <ntstrsafe.h>
#define T500_LOG L"\\SystemRoot\\T500Modem.log"
#define T500_LOG_OPC FILE_WRITE_THROUGH
#include "../../common/t500log.h"
#define T500RPM_CON_RECURSOS
#include "../../common/t500rpm.h"
#include "../../common/t500scm.h"

DRIVER_INITIALIZE DriverEntry;
#define R32(b, o)     READ_REGISTER_ULONG((volatile ULONG *)((b) + (o)))
#define W32(b, o, v)  WRITE_REGISTER_ULONG((volatile ULONG *)((b) + (o)), (v))
#define Dsb()         __dsb(_ARM64_BARRIER_SY)
static PUCHAR g_Apcs;                   /* avisos a los otros procesadores: 0x0F111000 + 8 */

#define QUIEN         "modem"           /* para smem.h y fw.h */
#define ADSP_HOST     1
#define DE_ADSP       435
#define A_ADSP        428
#define SMEM_FALLO    421
#define AVISO_SMP2P   (1u << 14)
#define AVISO_GLINK   (1u << 12)
#define FW_NOMBRE     L"modem"
#define FW_CARPETA    L"\\SystemRoot\\T500Wifi\\"
#define FW_SESION     L"T500Modem"
#define PAS_ADSP      4
#define FW_FIS        0x4AB00000ull     /* modem_region del DT; la UEFI la deja reservada */
#define FW_TAM        0x6900000u

#include "../../T500Dsp/src/smem.h"
#include "../../T500Dsp/src/fw.h"
#define CON_RADIO
static KEVENT g_Fin;
#include "qrtr.h"
#include "ficheros.h"
#include "disco.h"
#include "wlfw.h"
#include "radio.h"
#include "redes.h"

static PUCHAR Mapa(ULONG64 Fis, ULONG Tam, ULONG Cache)
{
    PHYSICAL_ADDRESS pa; pa.QuadPart = Fis;
    return (PUCHAR)MmMapIoSpaceEx(pa, Tam, PAGE_READWRITE | Cache);
}

static PKTHREAD g_Hilo;

static ULONG ParamLee(PCWSTR Nombre, ULONG Defecto)
{
    WDFKEY k; ULONG v = Defecto; UNICODE_STRING n;
    RtlInitUnicodeString(&n, Nombre);
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        if (!NT_SUCCESS(WdfRegistryQueryULong(k, &n, &v))) v = Defecto;
        WdfRegistryClose(k);
    }
    return v;
}
static BOOLEAN ParamPon(PCWSTR Nombre, ULONG V)
{
    WDFKEY k; UNICODE_STRING n; NTSTATUS st;
    RtlInitUnicodeString(&n, Nombre);
    st = WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k);
    if (!NT_SUCCESS(st)) { Log("registro: %ws no se abre (%08X)", Nombre, st); return FALSE; }
    st = WdfRegistryAssignULong(k, &n, V);
    if (NT_SUCCESS(st)) st = ZwFlushKey(WdfRegistryWdmGetHandle(k));
    WdfRegistryClose(k);
    if (!NT_SUCCESS(st)) Log("registro: %ws no se guarda (%08X)", Nombre, st);
    return NT_SUCCESS(st);
}
static BOOLEAN Paso(ULONG N, PCSTR Que)
{
    if (KeReadStateEvent(&g_Fin)) return FALSE;
    Log("---- %u. %s", N, Que);
    return ParamPon(L"Paso", N);
}

/* La memoria que se comparte con el modem para sus ajustes: 2 MB, mas 4 KB libres a cada lado.  Se le pide a TrustZone que deje entrar al modem.
 * No se devuelve nunca a Windows: el modem puede seguir usandola hasta que se apague la tablet. */
static BOOLEAN MemoriaCompartida(VOID)
{
    typedef struct { ULONG64 Dir, Tam; } ZONA; typedef struct { ULONG Vm, Perm; ULONG64 Ctx; ULONG CtxTam, Res; } QUIEN_ENTRA;
    PHYSICAL_ADDRESS cero, alto; PUCHAR m, a; ULONG64 res = 0, af; LONG e = -1;
    if (g_Rm) return TRUE;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    m = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(RM_TAM + 0x2000, cero, alto, cero, MmWriteCombined);
    a = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(0x1000, cero, alto, cero, MmWriteCombined);
    if (!m || !a) { Log("sin memoria para compartir con el modem"); if (m) MmFreeContiguousMemory(m); if (a) MmFreeContiguousMemory(a); return FALSE; }
    RtlZeroMemory(m, RM_TAM + 0x2000);
    af = (ULONG64)MmGetPhysicalAddress(a).QuadPart;
    for (ULONG v = 0; v < 2; v++) {             /* 3 = nosotros, 15 = modem, 43 = posicion (Android tambien la deja entrar; si no se puede, sin ella) */
        const ULONG n = v ? 2 : 3; ZONA *z = (ZONA *)a; ULONG *de = (ULONG *)(a + 0x100); QUIEN_ENTRA *q = (QUIEN_ENTRA *)(a + 0x200); ULONG64 *mas = (ULONG64 *)(a + 0x400);
        RtlZeroMemory(a, 0x1000);
        z->Dir = (ULONG64)MmGetPhysicalAddress(m).QuadPart + 0x1000; z->Tam = RM_TAM; de[0] = 3;
        q[0].Vm = 3; q[1].Vm = 15; q[2].Vm = 43; q[0].Perm = q[1].Perm = q[2].Perm = 6;    /* leer y escribir */
        mas[0] = 4; mas[1] = af + 0x200; mas[2] = n * sizeof(QUIEN_ENTRA); mas[3] = 0;     /* del cuarto argumento en adelante */
        Dsb();
        e = Scm4(SCM_FN(SVC_MP, 0x16), 0x1117, af, sizeof(ZONA), af + 0x100, af + 0x400, &res);
        Log("TZ: compartir memoria con el modem (%u): %d, %d", n, e, (LONG)res);
        if (e == 0 && res == 0) break;
    }
    MmFreeContiguousMemory(a);
    if (e != 0 || res != 0) return FALSE;       /* y m se queda como esta: no se sabe de quien es */
    g_Rm = m + 0x1000; g_RmFis = (ULONG64)MmGetPhysicalAddress(m).QuadPart + 0x1000;
    Log("memoria compartida con el modem: %llX", g_RmFis);
    return TRUE;
}

static BOOLEAN Alimentar(VOID)
{
    static const struct { ULONG Id, Uv; } l[] = { { 8, 640000 }, { 16, 1800000 }, { 17, 1304000 }, { 23, 3304000 } };       /* las del DT de la tablet para el Wi-Fi */
    NTSTATUS st = RpmRecurso(0x78637772 /* rwcx */, 0, VLVL, 384);
    Log("RPM: VDD_CX: %08X", st);
    if (!NT_SUCCESS(st)) return FALSE;
    for (ULONG i = 0; i < ARRAYSIZE(l); i++) {
        st = RpmLdo(l[i].Id | T500RPM_FIJO, TRUE, l[i].Uv, 0);
        Log("RPM: L%u a %u mV: %08X", l[i].Id, l[i].Uv / 1000, st);
        if (!NT_SUCCESS(st)) return FALSE;
    }
    return TRUE;
}

static BOOLEAN Preparar(VOID)
{
    if (!Paso(1, "copiar a la RAM los ajustes del modem (solo leer)") || !DiscoAjustes()) return FALSE;
    if (!Paso(2, "memoria compartida")) return FALSE;
    g_Apcs = Mapa(0x0F111000ull, 0x1000, PAGE_NOCACHE);
    g_Smem = Mapa(SMEM_FIS, SMEM_TAM, PAGE_WRITECOMBINE);
    g_Mutex = Mapa(MUTEX_FIS, 0x1000, PAGE_NOCACHE);
    if (!g_Apcs || !g_Smem || !g_Mutex || !SmemAbrir()) return FALSE;
    if (!Paso(3, "dejar entrar al modem en su memoria") || !FwEstreno() || !MemoriaCompartida()) return FALSE;
    if (!Paso(4, "alimentacion") || !Alimentar()) return FALSE;
    if (!Smp2pPreparar()) return FALSE;
    if (!Paso(5, "arrancar el modem") || !FwArrancar()) return FALSE;
    return Paso(6, "hablar con el modem");
}

/* En la prueba no hay nadie que use los datos */
static VOID DatosLlegan(const UCHAR *D, ULONG N) { UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(N); }
static VOID DatosSalieron(VOID) { }

/* Con el Wi-Fi ya en marcha dentro del modem: despertar la radio y buscar redes.  Devuelve hasta donde ha llegado (1, 4 o 5) */
static ULONG ProbarRadio(VOID)
{
    ULONG redes = 0;
    if (!Paso(7, "despertar la radio") || !RadioDespertar()) return 1;
    g_W = Mapa(WLAN_FIS, WLAN_TAM, PAGE_NOCACHE); g_Smmu = Mapa(SMMU_FIS, SMMU_TAM, PAGE_NOCACHE);
    if (!g_W || !g_Smmu || !Paso(8, "colas y mensajes de la radio") || !RadioArrancar()) return 4;
    if (!Paso(9, "buscar redes") || !RadioPreparar()) return 4;
    for (ULONG v = 0; v < 2; v++) { if (!BuscarEmpezar(NULL, 0, FALSE)) return 4; if (!RadioEspera(&g_BuscaFin, 25000)) { Log("la busqueda no acaba"); break; } }
    Log("%u balizas oidas", g_Balizas);
    for (ULONG i = 0; i < ARRAYSIZE(g_Red); i++) if (g_Red[i].Hay) {
        CHAR s[33]; ULONG k, r; const RED *q = &g_Red[i]; const UCHAR *n = Ie(q->T + 36, q->N - 36, 0, &k);
        k = n ? min(k, 32) : 0; for (ULONG j = 0; j < k; j++) s[j] = n[j] >= 32 && n[j] < 127 ? (CHAR)n[j] : '?'; s[k] = 0;
        Log("  RED \"%s\", canal %u, %d dBm%s", s, q->Canal, q->Dbm, Ie(q->T + 36, q->N - 36, 48, &r) ? ", con clave" : ""); redes++;
    }
    Log("REDES: %u", redes);
    return redes ? 5 : 4;
}

static VOID Hilo(PVOID C)
{
    GROUP_AFFINITY una = { 0 }, antes; LARGE_INTEGER d; ULONG estado = 0, t0, hecho = 0, radio = 0; BOOLEAN listo, caido = FALSE, fino, version = FALSE;
    UNREFERENCED_PARAMETER(C);
    una.Mask = 1;                       /* TrustZone, siempre desde el nucleo 0 */
    KeSetSystemGroupAffinityThread(&una, &antes);
    ParamPon(L"Hecho", 0);
    listo = ParamPon(L"Probar", 0) && Preparar();
    KeRevertToUserGroupAffinityThread(&antes);
    if (!listo) { ParamPon(L"Paso", 0); ParamPon(L"Hecho", 2); Log("==== no se ha llegado a arrancar el modem"); KeWaitForSingleObject(&g_Fin, Executive, KernelMode, FALSE, NULL); goto fuera; }
    ExSetTimerResolution(10000, TRUE); fino = TRUE;
    KeSetPriorityThread(KeGetCurrentThread(), 20);
    for (t0 = Ms(); ; ) {
        const ULONG va = Ms() - t0, e = Smp2pEstado();
        if (e != estado) {
            Log("SMP2P: estado %X a los %u ms", e, va); estado = e;
            if ((e & B_FATAL) && !caido) { caido = TRUE; PorQueCayo(); }
        }
        if (!caido && !g_Can.Roto) {
            if (!version && ((e & B_LISTO) || va > 10000)) {          /* como Linux: los canales, cuando el modem dice que esta listo */
                version = TRUE;
                if (!GlinkPreparar() || !TxOrden(G_VER, 1, g_Fun)) { Log("GLINK: no se puede preparar"); g_Can.Roto = TRUE; }
            }
            if (version) { RxTodo(); QrtrAtender(); if (radio > 1) RadioMirar(); }
        }
        if (g_Wlfw && !radio && !caido && !g_Can.Roto) radio = ProbarRadio();
        if (!hecho && (caido || g_Can.Roto || va > 100000 || (radio && va > 60000))) {
            hecho = caido || g_Can.Roto || !g_Can.Abierto ? 2 : radio ? radio : 3;
            for (ULONG i = 0; i < ARRAYSIZE(g_Parti); i++) Log("%s: leidos %u KB, escritos en RAM %u KB", g_Parti[i].Ruta, g_Parti[i].Lee >> 10, g_Parti[i].Escribe >> 10);
            Log("servicios del modem: %u; huecos %u; paquetes sin atender %u", g_ServN, g_HuN, g_Paqs);
            Log("==== a los %u s: %s", va / 1000, hecho == 5 ? "EL WI-FI VE REDES" : hecho == 4 ? "la radio despierta, pero no ha encontrado redes" : hecho == 1 ? "el Wi-Fi arranca dentro del modem, pero la radio no despierta" : hecho == 3 ? "el modem va, pero el Wi-Fi no ha aparecido" : "EL MODEM SE HA PARADO");
            ParamPon(L"Paso", 0); ParamPon(L"Hecho", hecho);
            if (fino) { ExSetTimerResolution(0, FALSE); fino = FALSE; }
        }
        d.QuadPart = -10000ll * (hecho ? 20 : 1);
        if (KeWaitForSingleObject(&g_Fin, Executive, KernelMode, FALSE, &d) == STATUS_SUCCESS) break;
    }
    if (fino) ExSetTimerResolution(0, FALSE);
    if (!hecho) { ParamPon(L"Paso", 0); ParamPon(L"Hecho", 2); }
    Log("==== se deja de atender al modem");         /* sigue en marcha, y su memoria con el */
fuera:
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static NTSTATUS EvtPrepare(WDFDEVICE D, WDFCMRESLIST A, WDFCMRESLIST B)
{
    HANDLE h; OBJECT_ATTRIBUTES oa; ULONG p;
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(A); UNREFERENCED_PARAMETER(B);
    if (g_Hilo || ParamLee(L"Probar", 0) != 1) return STATUS_SUCCESS;
    Log("======== T500Modem, fases 1 a 4");
    p = ParamLee(L"Paso", 0);
    if (p) { Log("la vez anterior se corto en el paso %u: no se arranca (poner Parameters\\Paso a 0 para volver a probar)", p); return STATUS_SUCCESS; }
    KeClearEvent(&g_Fin);
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    if (NT_SUCCESS(PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, Hilo, NULL))) {
        if (!NT_SUCCESS(ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)&g_Hilo, NULL))) g_Hilo = NULL;
        ZwClose(h);
    }
    return STATUS_SUCCESS;
}
static NTSTATUS EvtRelease(WDFDEVICE D, WDFCMRESLIST A)
{
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(A);
    if (g_Hilo) {
        KeSetEvent(&g_Fin, 0, FALSE);
        KeWaitForSingleObject(g_Hilo, Executive, KernelMode, FALSE, NULL);
        ObDereferenceObject(g_Hilo);
        g_Hilo = NULL;
    }
    return STATUS_SUCCESS;
}

static NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pp; WDFDEVICE dev;
    UNREFERENCED_PARAMETER(Driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pp);
    pp.EvtDevicePrepareHardware = EvtPrepare;
    pp.EvtDeviceReleaseHardware = EvtRelease;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pp);
    return WdfDeviceCreate(&Init, WDF_NO_OBJECT_ATTRIBUTES, &dev);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG cfg;
    KeInitializeEvent(&g_Fin, NotificationEvent, FALSE);
    WDF_DRIVER_CONFIG_INIT(&cfg, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
}
