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
 * T500Wifi (el driver de red de verdad) es este mismo codigo con T500_RED: alli no hay prueba, sino ordenes de Windows (wdi.h).
 * Particiones de ajustes (IMEI, calibracion): SOLO SE LEEN, a una copia en RAM.  Registro: C:\Windows\T500Modem.log
 */
#include <ntddk.h>
#include <wdf.h>
#include <ntstrsafe.h>
#ifdef T500_RED
#define T500_LOG L"\\SystemRoot\\T500Wifi.log"
#define FW_SESION     L"T500Wifi"
#else
#define T500_LOG L"\\SystemRoot\\T500Modem.log"
#define FW_SESION     L"T500Modem"
#endif
#define T500_LOG_OPC FILE_WRITE_THROUGH
#include "../../common/t500log.h"
#define T500RPM_CON_RECURSOS
#include "../../common/t500rpm.h"
#include "../../common/t500scm.h"

DRIVER_INITIALIZE DriverEntry;
#define R32(b, o)     READ_REGISTER_ULONG((volatile ULONG *)((b) + (o)))
#define W32(b, o, v)  WRITE_REGISTER_ULONG((volatile ULONG *)((b) + (o)), (v))
#define Dsb()         __dsb(_ARM64_BARRIER_SY)
#define CacheLinea(a) __sys(0x1BF1 /* dc civac */, (__int64)(a))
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
#ifdef T500_RED
#include "../../T500Wifi/src/interfaz.h"
#include "../../T500Wifi/src/wdi.h"
#endif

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
static PUCHAR g_RmPedida;
static VOID MemoriaPedir(VOID)                  /* cuanto antes: con la tablet encendida un rato, a Windows le cuesta encontrar 2 MB seguidos */
{
    PHYSICAL_ADDRESS cero, alto;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    if (!g_RmPedida && !g_Rm) g_RmPedida = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(RM_TAM + 0x2000, cero, alto, cero, MmWriteCombined);
}
static BOOLEAN MemoriaCompartida(VOID)
{
    typedef struct { ULONG64 Dir, Tam; } ZONA; typedef struct { ULONG Vm, Perm; ULONG64 Ctx; ULONG CtxTam, Res; } QUIEN_ENTRA;
    PHYSICAL_ADDRESS cero, alto; PUCHAR m, a; ULONG64 res = 0, af; LONG e = -1;
    if (g_Rm) return TRUE;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    for (ULONG v = 0; MemoriaPedir(), !g_RmPedida && v < 20 && !KeReadStateEvent(&g_Fin); v++) { if (!v) Log("todavia no hay 2 MB seguidos: se reintenta"); Espera(250); }
    m = g_RmPedida; g_RmPedida = NULL;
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
    NTSTATUS st = STATUS_DEVICE_NOT_READY;
    for (ULONG i = 0; i < 150 && !KeReadStateEvent(&g_Fin); i++) { st = RpmRecurso(0x78637772 /* rwcx */, 0, VLVL, 384); if (st != STATUS_DEVICE_NOT_READY) break; Espera(200); }       /* al encender, T500Rpm puede tardar */
    Log("RPM: VDD_CX: %08X", st);
    if (!NT_SUCCESS(st)) return FALSE;
    for (ULONG i = 0; i < ARRAYSIZE(l); i++) {
        st = RpmLdo(l[i].Id | T500RPM_FIJO, TRUE, l[i].Uv, 0);
        Log("RPM: L%u a %u mV: %08X", l[i].Id, l[i].Uv / 1000, st);
        if (!NT_SUCCESS(st)) return FALSE;
    }
    return TRUE;
}

#ifdef T500_RED
static BOOLEAN YaArrancado(VOID)               /* lo ha arrancado antes el driver de pruebas T500Modem? */
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Services\\T500Modem\\Sesion"); OBJECT_ATTRIBUTES oa; HANDLE h;
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwOpenKey(&h, KEY_READ, &oa))) return FALSE;
    ZwClose(h); Log("el modem ya lo ha arrancado T500Modem: reinicia la tablet");
    return TRUE;
}
#else
#define YaArrancado() FALSE
#endif
static BOOLEAN Preparar(VOID)
{
    if (YaArrancado()) return FALSE;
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

#ifndef T500_RED
/* En la prueba no hay nadie que use los datos */
static VOID DatosLlegan(const UCHAR *D, ULONG N, ULONG Suma) { UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(N); UNREFERENCED_PARAMETER(Suma); }
static VOID DatosSalieron(VOID) { }

/* Con el Wi-Fi ya en marcha dentro del modem: despertar la radio y buscar redes.  Devuelve hasta donde ha llegado (1, 4 o 5) */
static ULONG ProbarRadio(VOID)
{
    ULONG redes = 0;
    if (!Paso(7, "despertar la radio") || !RadioDespertar()) return 1;
    g_W = Mapa(WLAN_FIS, WLAN_TAM, PAGE_NOCACHE); g_Smmu = Mapa(SMMU_FIS, SMMU_TAM, PAGE_NOCACHE);
    if (!g_W || !g_Smmu || !Paso(8, "colas y mensajes de la radio") || !RadioArrancar()) return 4;
    if (!Paso(9, "buscar redes") || !RadioPreparar()) return 4;
    for (ULONG v = 0; v < 2; v++) { if (!BuscarEmpezar(FALSE)) return 4; if (!RadioEspera(&g_BuscaFin, 25000)) { Log("la busqueda no acaba"); break; } }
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
            if (version) { RxTodo(); QrtrAtender(); if (radio > 1) RadioMirar(TRUE); }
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

#else   /* ---------------- T500Wifi ---------------- */
KEVENT g_Trabajo;
volatile ULONG64 g_Cuenta[6];
volatile BOOLEAN g_Denso, g_PantallaFuera;
volatile ULONG g_Prisa;
static PVOID g_AvisoPantalla;
static NTSTATUS PantallaCambia(LPCGUID G, PVOID V, ULONG N, PVOID C)
{
    UNREFERENCED_PARAMETER(G); UNREFERENCED_PARAMETER(C);
    if (N >= 4) { const BOOLEAN fuera = *(ULONG *)V == 0; if (fuera != g_PantallaFuera) { g_PantallaFuera = fuera; Log("pantalla %s", fuera ? "apagada" : "encendida"); } }
    return STATUS_SUCCESS;
}
/* Cada minuto, cuantas veces nos despertamos: es lo que gasta con la tablet quieta */
static VOID ReposoContar(BOOLEAN Fino)
{
    static ULONG t0, v, f, dichos; const ULONG a = Ms();
    v++; if (Fino) f++;
    if (!t0) t0 = a;
    if (a - t0 < 60000) return;
    if (dichos++ < 90) Log("REPOSO: %u vueltas por segundo (%u con prisa), ahorro %u, la radio %s, pantalla %s", v * 1000 / (a - t0), f * 1000 / (a - t0), g_Ahorro, !g_Conectado ? "sin red" : g_SiestaVa ? "duerme" : "despierta", g_PantallaFuera ? "apagada" : "encendida");
    t0 = a; v = f = 0;
}
static KEVENT g_Sabida;                         /* ya se sabe la direccion de la tarjeta (o que no va a haber) */
static UCHAR g_MacVieja[6];
static ULONG g_FallosVa;

static BOOLEAN MacBuena(const UCHAR *M) { return !(M[0] & 1) && (M[0] | M[1] | M[2] | M[3] | M[4] | M[5]); }

static BOOLEAN Encender(VOID)
{
    if (!Paso(7, "despertar la radio") || !RadioDespertar()) return FALSE;
    g_W = Mapa(WLAN_FIS, WLAN_TAM, PAGE_NOCACHE); g_Smmu = Mapa(SMMU_FIS, SMMU_TAM, PAGE_NOCACHE);
    if (!g_W || !g_Smmu || !Paso(8, "colas y mensajes de la radio") || !RadioArrancar()) return FALSE;
    Log("direccion: %02X:%02X:%02X:..:%02X", g_Mac[0], g_Mac[1], g_Mac[2], g_Mac[5]);
    if (MacBuena(g_MacVieja)) RtlCopyMemory(g_Mac, g_MacVieja, 6);          /* la que ya le dijimos a Windows */
    else if (!MacBuena(g_Mac)) { const ULONG64 t = (ULONG64)KeQueryPerformanceCounter(NULL).QuadPart * 0x9E3779B97F4A7C15ull; g_Mac[0] = 0x02; RtlCopyMemory(g_Mac + 1, &t, 5); Log("la radio no tiene direccion: se inventa una"); }
    return Paso(9, "canales") && RadioPreparar();
}
static VOID Hilo(PVOID C)
{
    GROUP_AFFINITY una = { 0 }, antes; LARGE_INTEGER d; ULONG estado = 0, t0, intento = 0, vueltas = 0, leido = 0; BOOLEAN caido = FALSE, fino = FALSE, version = FALSE, bien = FALSE; PVOID que[3] = { &g_Fin, &g_Trabajo, NULL };
    /* reloj fino solo para este hilo: salta a su hora sin poner a toda la tablet a 1000 avisos por segundo, ni esperar al siguiente (hasta 15 ms) */
    PEX_TIMER reloj = ExAllocateTimer(NULL, NULL, EX_TIMER_HIGH_RESOLUTION);
    UNREFERENCED_PARAMETER(C);
    que[2] = reloj;
    MemoriaPedir();
    /* al encender la tablet, sin prisa: que arranquen antes el sonido y lo demas, que tambien usan TrustZone */
    while (KeQueryInterruptTime() < 250000000ull && !KeReadStateEvent(&g_Fin)) { RedSinRadio(); Espera(100); }
    /* al encender, durante un rato Windows no deja guardar en el registro: sin poder apuntar el intento no se arranca, asi que se espera */
    for (ULONG v = 0; !(bien = ParamPon(L"Fallos", g_FallosVa)) && v < 60 && !KeReadStateEvent(&g_Fin); v++) for (ULONG k = 0; k < 10; k++) { RedSinRadio(); Espera(100); }
    una.Mask = 1;
    KeSetSystemGroupAffinityThread(&una, &antes);
    bien = bien && Preparar();
    KeRevertToUserGroupAffinityThread(&antes);
    if (bien) { ExSetTimerResolution(10000, TRUE); fino = TRUE; KeSetPriorityThread(KeGetCurrentThread(), 20); }
    else { if (g_RmPedida) { MmFreeContiguousMemory(g_RmPedida); g_RmPedida = NULL; } Log("==== no se ha llegado a arrancar"); ParamPon(L"Paso", 0); ParamPon(L"Hecho", 2); KeSetEvent(&g_Sabida, 0, FALSE); }
    { static const GUID pantalla = { 0x6fe69556, 0x704a, 0x47a0, { 0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47 } }; if (!NT_SUCCESS(PoRegisterPowerSettingCallback(NULL, &pantalla, PantallaCambia, NULL, &g_AvisoPantalla))) g_AvisoPantalla = NULL; }
    g_Ahorro = ParamLee(L"Ahorro", 1);
    for (t0 = Ms(); ; vueltas++) {
        const BOOLEAN todo = !g_Denso || !(vueltas & 7);        /* con mucho trafico, lo que casi nunca cambia se mira una de cada ocho */
        const ULONG64 antes7 = g_Cuenta[0] + g_Cuenta[1]; const LONGLONG q0 = KeQueryPerformanceCounter(NULL).QuadPart;
        const ULONG va = Ms() - t0, e = !bien ? 0 : todo ? Smp2pEstado() : estado; BOOLEAN movida = TRUE;
        if (e != estado) { Log("SMP2P: estado %X a los %u ms", e, va); estado = e; if ((e & B_FATAL) && !caido) { caido = TRUE; PorQueCayo(); } }
        if (bien && !caido && !g_Can.Roto) {
            if (!version && ((e & B_LISTO) || va > 10000)) { version = TRUE; if (!GlinkPreparar() || !TxOrden(G_VER, 1, g_Fun)) { Log("GLINK: no se puede preparar"); g_Can.Roto = TRUE; } }
            if (version) { if (todo) { RxTodo(); QrtrAtender(); } if (g_Lista) RadioMirar(todo); }
        }
        if (bien && !intento && (g_Wlfw || caido || g_Can.Roto || va > 60000)) {
            intento = 1;
            if (g_Wlfw && !caido && !g_Can.Roto && Encender()) {
                ParamPon(L"Mac1", g_Mac[0] | (g_Mac[1] << 8) | (g_Mac[2] << 16)); ParamPon(L"Mac2", g_Mac[3] | (g_Mac[4] << 8) | (g_Mac[5] << 16));
                g_Lista = TRUE; g_Meneo = Ms(); BusquedaNuestra(); ParamPon(L"Hecho", 4); Log("==== RADIO LISTA a los %u ms", Ms() - t0);
            } else { ParamPon(L"Hecho", 2); Log("==== la radio no arranca"); }
            ParamPon(L"Paso", 0);
            KeSetEvent(&g_Sabida, 0, FALSE);
        }
        if (intento == 1 && Ms() - t0 > 90000) { intento = 2; ParamPon(L"Fallos", 0); }         /* minuto y medio sin cuelgues: la proxima vez se arranca igual */
        if (g_Lista || !bien || intento) movida = RedVuelta(); else RedSinRadio();
        { const BOOLEAN quiere = movida && (!reloj || !g_Ahorro); if (quiere != fino) { ExSetTimerResolution(quiere ? 10000 : 0, quiere); fino = quiere; } }
        /* con mucho trafico se deja juntar: caben 1023 paquetes y en 2 ms no llegan ni cien.  Asi Windows los recibe en tandas y los une */
        g_Denso = g_Cuenta[0] + g_Cuenta[1] - antes7 >= 8;
        g_Ocupado += KeQueryPerformanceCounter(NULL).QuadPart - q0; g_Vueltas++;
        if (!g_Denso && Ms() - leido > 5000) { leido = Ms(); g_Ahorro = ParamLee(L"Ahorro", 1); }
        ReposoContar(movida);
        d.QuadPart = -10000ll * RedRitmo(movida);
        if (movida && !fino) {
            ExSetTimer(reloj, d.QuadPart, 0, NULL);
            LARGE_INTEGER tope; NTSTATUS st; static ULONG falla; tope.QuadPart = -500000;       /* por si no saltara */
            st = KeWaitForMultipleObjects(3, que, WaitAny, Executive, KernelMode, FALSE, &tope, NULL);
            if (st == STATUS_WAIT_0) break;
            if (st == STATUS_TIMEOUT && ++falla == 20) { Log("el reloj fino no salta: se usa el de siempre"); ExDeleteTimer(reloj, TRUE, TRUE, NULL); reloj = NULL; }
        } else if (KeWaitForMultipleObjects(2, que, WaitAny, Executive, KernelMode, FALSE, &d, NULL) == STATUS_WAIT_0) break;
    }
    if (reloj) ExDeleteTimer(reloj, TRUE, TRUE, NULL);
    if (g_AvisoPantalla) { PoUnregisterPowerSettingCallback(g_AvisoPantalla); g_AvisoPantalla = NULL; }
    if (g_Lista) { BusquedaFin(0); g_Lista = FALSE; }
    if (fino) ExSetTimerResolution(0, FALSE);
    ParamPon(L"Paso", 0); ParamPon(L"Fallos", 0);       /* se para por las buenas */
    Log("==== se deja de atender a la radio (salen %u, llegan %u)", (ULONG)g_Cuenta[0], (ULONG)g_Cuenta[1]);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

NTSTATUS NucleoEmpezar(UCHAR Mac[6])
{
    HANDLE h; OBJECT_ATTRIBUTES oa; ULONG a, b, f; NTSTATUS st; LARGE_INTEGER d;
    static BOOLEAN ya;
    if (g_Hilo) return STATUS_SUCCESS;
    if (!ya) { ya = TRUE; KeInitializeEvent(&g_Fin, NotificationEvent, FALSE); KeInitializeEvent(&g_Trabajo, SynchronizationEvent, FALSE); KeInitializeEvent(&g_Sabida, NotificationEvent, FALSE); }
    Log("======== T500Wifi");
    f = ParamLee(L"Fallos", 0);
    if (f >= 2) { Log("se ha colgado %u veces seguidas al arrancar (paso %u): no se vuelve a intentar hasta instalarlo otra vez", f, ParamLee(L"Paso", 0)); return STATUS_UNSUCCESSFUL; }
    g_FallosVa = f + 1;                         /* lo apunta el hilo, justo antes de arrancar */
    ParamPon(L"Hecho", 0);
    a = ParamLee(L"Mac1", 0); b = ParamLee(L"Mac2", 0);
    g_MacVieja[0] = (UCHAR)a; g_MacVieja[1] = (UCHAR)(a >> 8); g_MacVieja[2] = (UCHAR)(a >> 16); g_MacVieja[3] = (UCHAR)b; g_MacVieja[4] = (UCHAR)(b >> 8); g_MacVieja[5] = (UCHAR)(b >> 16);
    KeClearEvent(&g_Fin); KeClearEvent(&g_Sabida);
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    st = PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, Hilo, NULL);
    if (!NT_SUCCESS(st)) return st;
    ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)&g_Hilo, NULL);
    ZwClose(h);
    if (MacBuena(g_MacVieja)) { RtlCopyMemory(Mac, g_MacVieja, 6); return STATUS_SUCCESS; }     /* no se hace esperar a Windows */
    d.QuadPart = -120ll * 10000000;
    KeWaitForSingleObject(&g_Sabida, Executive, KernelMode, FALSE, &d);
    if (!g_Lista) { Log("la primera vez no ha salido: no se da de alta la tarjeta"); NucleoParar(); return STATUS_UNSUCCESSFUL; }
    RtlCopyMemory(Mac, g_Mac, 6);
    return STATUS_SUCCESS;
}
VOID NucleoParar(VOID)
{
    if (!g_Hilo) return;
    KeSetEvent(&g_Fin, 0, FALSE);
    KeWaitForSingleObject(g_Hilo, Executive, KernelMode, FALSE, NULL);
    ObDereferenceObject(g_Hilo); g_Hilo = NULL;
}
VOID NucleoApagar(VOID) { ParamPon(L"Fallos", 0); }     /* la tablet se apaga: no es un cuelgue */
VOID NucleoLog(PCSTR Que, ULONG A, ULONG B) { Log(Que, A, B); }
#endif
