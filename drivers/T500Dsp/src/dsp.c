/*
 * T500Dsp - el ADSP del SM-T500, el procesador que lleva el sonido y los sensores.
 *
 *   fw.h     arrancarlo (TrustZone)            smem.h   memoria compartida y avisos
 *   glink.h  canales de mensajes               apr.h    ordenes de sonido
 *   flujo.h  mandar sonido                     amp.h    amplificadores
 *
 * DE PRUEBA: no hace nada hasta que Parameters\Probar vale 1, y lo pone a 0 antes de empezar, asi que al reiniciar no se repite solo.
 *   1. memoria compartida  2. alimentacion  3. arrancar  4. avisos  5. canales  6. servicios de sonido
 *   7. pines  8. memoria del sonido y ruta  9. mandar sonido  10. mirar los amplificadores  11. sus ajustes  12. un pitido en cada altavoz  13. todos juntos
 * Los altavoces solo se encienden si el sonido va a su ritmo, con los ajustes y protecciones de Samsung, y a -36 y -30 dB del maximo.
 * Parameters\Paso: el paso en el que va; si al empezar no es 0, la vez anterior se corto ahi y no se repite hasta reinstalar.
 * Registro: C:\Windows\T500Dsp.log
 */
#include <ntddk.h>
#include <wdf.h>
#include <ntstrsafe.h>
#define T500_LOG L"\\SystemRoot\\T500Dsp.log"
#define T500_LOG_OPC FILE_WRITE_THROUGH
#include "../../common/t500log.h"
#define T500RPM_CON_RECURSOS
#define T500RPM_SIN_LDO
#include "../../common/t500rpm.h"
#include "../../common/t500scm.h"

DRIVER_INITIALIZE DriverEntry;
#define R32(b, o)     READ_REGISTER_ULONG((volatile ULONG *)((b) + (o)))
#define W32(b, o, v)  WRITE_REGISTER_ULONG((volatile ULONG *)((b) + (o)), (v))
#define Dsb()         __dsb(_ARM64_BARRIER_SY)
static PUCHAR g_Apcs;                   /* avisos a los otros procesadores: 0x0F111000 + 8 */

#include "smem.h"
#include "glink.h"
#include "apr.h"
#include "fw.h"
static PUCHAR Mapa(ULONG64 Fis, ULONG Tam, ULONG Cache)
{
    PHYSICAL_ADDRESS pa; pa.QuadPart = Fis;
    return (PUCHAR)MmMapIoSpaceEx(pa, Tam, PAGE_READWRITE | Cache);
}
#include "flujo.h"
#include "amp.h"

static PKTHREAD g_Hilo; static KEVENT g_Fin;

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
    WDFKEY k; BOOLEAN ok = FALSE; UNICODE_STRING n;
    RtlInitUnicodeString(&n, Nombre);
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        ok = NT_SUCCESS(WdfRegistryAssignULong(k, &n, V)) && NT_SUCCESS(ZwFlushKey(WdfRegistryWdmGetHandle(k)));
        WdfRegistryClose(k);
    }
    return ok;
}
static BOOLEAN Paso(ULONG N, PCSTR Que)
{
    if (KeReadStateEvent(&g_Fin)) return FALSE;
    Log("---- %u. %s", N, Que);
    return ParamPon(L"Paso", N);
}

static BOOLEAN EsperaBit(ULONG Bit, ULONG Ms)
{
    LARGE_INTEGER f, t0 = KeQueryPerformanceCounter(&f); ULONG ms, e;
    do {
        e = Smp2pEstado();
        ms = (ULONG)((KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart);
        if (e & Bit) { Log("SMP2P: estado %X a los %u ms", e, ms); return TRUE; }
        if (e & B_FATAL) { Log("SMP2P: el ADSP se ha caido (%X) a los %u ms", e, ms); return FALSE; }
        Espera(1);
    } while (ms < Ms);
    Log("SMP2P: sin noticias en %u ms (estado %X)", Ms, e);
    return FALSE;
}

static BOOLEAN Pruebas(VOID)
{
    NTSTATUS a, b; BOOLEAN ok; ULONG n = 0, suena = 0;
    if (!Paso(1, "memoria compartida")) return FALSE;
    g_Apcs = Mapa(0x0F111000ull, 0x1000, PAGE_NOCACHE);
    g_Smem = Mapa(SMEM_FIS, SMEM_TAM, PAGE_WRITECOMBINE);
    g_Mutex = Mapa(MUTEX_FIS, 0x1000, PAGE_NOCACHE);
    if (!g_Apcs || !g_Smem || !g_Mutex || !SmemAbrir() || !Smp2pPreparar()) return FALSE;
    if (!Paso(2, "alimentacion")) return FALSE;
    a = RpmRecurso(LPI_CX, 0, VLVL, 384); b = RpmRecurso(LPI_MX, 0, VLVL, 384);
    Log("RPM: LPI_CX %08X, LPI_MX %08X", a, b);
    if (!NT_SUCCESS(a) || !NT_SUCCESS(b)) return FALSE;
    if (!Paso(3, "arrancar el ADSP") || !FwEstreno() || !FwArrancar()) return FALSE;
    if (!Paso(4, "avisos") || !EsperaBit(B_LISTO, 10000)) return FALSE;
    if (!Paso(5, "canales") || !GlinkPreparar() || !TxOrden(G_VER, 1, g_Fun)) return FALSE;
    if (!Hasta(&g_Can.Abierto, 15000)) { Log("GLINK: no se abre el canal de sonido (version %u, ofrecido %u)", g_Can.Version, g_Can.Suyo); return FALSE; }
    if (!Paso(6, "servicios de sonido") || !AprPresentarse()) return FALSE;
    if (!Paso(7, "pines")) return FALSE;
    if (Voto()) { if (!PinesAbrir()) return FALSE; }                    /* sin el voto no se tocan: leerlos apagados cuelga la tableta */
    else Log("sin el voto no hay pines: se prueba lo demas, sin altavoces");
    if (!Paso(8, "memoria del sonido y ruta") || !SmmuAbrir() || !FlujoAbrir()) return FALSE;
    if (!Paso(9, "mandar sonido con los amplificadores apagados")) return FALSE;
    if (!AfeReloj(1536000) || !AfePuerto(TRUE) || !FlujoEmpezar()) return FALSE;
    g_Fuerza = 2067;
    ok = FlujoComprobar(1000);
    PinesMirar();
    g_Fuerza = 0;
    if (!Paso(10, "mirar los amplificadores") || !AmpAbrir()) return FALSE;
    AmpMirar("apagado");
    if (!g_LpiSi) return FALSE;
    if (!ok) { Log("el sonido no va a su ritmo: los altavoces no se encienden"); return FALSE; }
    if (!Paso(11, "ajustes de los amplificadores") || !FsmAbrir()) return FALSE;
    for (ULONG i = 0; i < 4; i++) if (AmpPreparar(&g_Amp[i])) n++;
    if (!n) return FALSE;
    if (!Paso(12, "un pitido flojo en cada altavoz")) return FALSE;
    for (ULONG i = 0; i < 4; i++) {
        AMP *m = &g_Amp[i];
        if (!m->Listo) continue;
        if (!AmpSonar(m, 0xDF)) { Log("AMP %02X: no se enciende", m->Dir); m->Mal = TRUE; continue; }           /* -12 dB */
        Log("AMP %02X: PITIDO %u", m->Dir, i + 1);
        g_Fuerza = 2067; FlujoEspera(700);                                                                    /* y -24 dB: -36 en total */
        AmpMirar1(m->Dir, "sonando");
        g_Fuerza = 0; if (!FlujoEspera(500)) return FALSE;
        AmpParar(m); suena++;
        if (!FlujoEspera(500)) return FALSE;
    }
    if (!suena) return FALSE;
    if (!Paso(13, "los que han ido bien, juntos y un poco mas fuerte")) return FALSE;
    for (ULONG i = 0; i < 4; i++) if (g_Amp[i].Listo && !g_Amp[i].Mal) AmpSonar(&g_Amp[i], 0xDF);
    g_Fuerza = 4125; FlujoEspera(1200);                                                                       /* -30 dB en total */
    for (ULONG i = 0; i < 4; i++) if (g_Amp[i].On) AmpMirar1(g_Amp[i].Dir, "juntos");
    g_Fuerza = 0; FlujoEspera(400);
    AmpPararTodos();
    Log("altavoces encendidos: %u de 4; cortes de sonido: %u", suena, g_Huecos);
    return suena == 4;
}

static VOID Recoger(VOID)               /* al reves, y siempre: aunque algo haya ido mal */
{
    g_Fuerza = 0;
    AmpPararTodos();
    AmpCerrar();
    if (g_Can.Abierto && !(Smp2pEstado() & B_FATAL)) {
        FlujoCerrar();
        if (g_Puerto) AfePuerto(FALSE);
        if (g_Reloj) AfeReloj(0);
        PinesCerrar();
        VotoFuera();
    }
}

static VOID Hilo(PVOID C)
{
    GROUP_AFFINITY una = { 0 }; LARGE_INTEGER d; ULONG antes = 0; BOOLEAN ok, caido;
    UNREFERENCED_PARAMETER(C);
    una.Mask = 1;
    KeSetSystemGroupAffinityThread(&una, NULL);
    ok = Pruebas();
    Recoger();
    caido = (Smp2pEstado() & B_FATAL) != 0;
    if (caido) PorQueCayo();
    Log("==== %s", ok ? "TODO BIEN" : "hasta aqui");
    ParamPon(L"Paso", 0);
    ParamPon(L"Hecho", ok ? 1 : 2);
    /* seguir atendiendolo mientras este en marcha */
    d.QuadPart = -10 * 10000;
    while (KeWaitForSingleObject(&g_Fin, Executive, KernelMode, FALSE, &d) == STATUS_TIMEOUT) {
        ULONG e;
        if (!g_EnMarcha) { KeWaitForSingleObject(&g_Fin, Executive, KernelMode, FALSE, NULL); break; }
        e = Smp2pEstado();
        if (e != antes) { Log("SMP2P: estado %X", e); if ((e & B_FATAL) && !caido) { caido = TRUE; PorQueCayo(); } antes = e; }
        if (g_Can.Version && !caido) RxTodo();
    }
    /* el ADSP se queda en marcha.  Su memoria del sonido solo se suelta si ya no la usa */
    if (!g_FlujoSi && !g_SonMapa && !caido) { SmmuCerrar(); FlujoMemoriaFuera(); }
    if (g_Smem) MmUnmapIoSpace(g_Smem, SMEM_TAM);
    if (g_Mutex) MmUnmapIoSpace(g_Mutex, 0x1000);
    if (g_Apcs) MmUnmapIoSpace(g_Apcs, 0x1000);
    if (g_Fsm) ExFreePoolWithTag(g_Fsm, ETIQ);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static NTSTATUS EvtD0Entry(WDFDEVICE D, WDF_POWER_DEVICE_STATE S)
{
    HANDLE h; OBJECT_ATTRIBUTES oa; ULONG p;
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(S);
    if (!ParamLee(L"Probar", 0)) return STATUS_SUCCESS;
    p = ParamLee(L"Paso", 0);
    if (p) { Log("la vez anterior se corto en el paso %u: no se repite (reinstalar el driver para volver a probar)", p); return STATUS_SUCCESS; }
    if (!ParamPon(L"Probar", 0)) return STATUS_SUCCESS;
    Log("======== T500Dsp, prueba del ADSP");
    KeClearEvent(&g_Fin);
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    if (NT_SUCCESS(PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, Hilo, NULL))) {
        if (!NT_SUCCESS(ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)&g_Hilo, NULL))) g_Hilo = NULL;
        ZwClose(h);
    }
    return STATUS_SUCCESS;
}

static NTSTATUS EvtD0Exit(WDFDEVICE D, WDF_POWER_DEVICE_STATE S)
{
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(S);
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
    pp.EvtDeviceD0Entry = EvtD0Entry;
    pp.EvtDeviceD0Exit = EvtD0Exit;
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
