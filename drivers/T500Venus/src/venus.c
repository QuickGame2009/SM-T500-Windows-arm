/*
 * T500Venus - descodificador de video por hardware (Venus, nucleo AR50_LITE) del SM-T500.
 *
 * Los programas lo usan con las ordenes de common/t500venus.h; Windows, a traves de T500VenusMft.dll.
 *   hw.h      encender y apagar Venus (TrustZone, relojes, SMMU, colas de mensajes)
 *   sesion.h  descodificar
 *   pantalla.h  ensenar el video en su capa de la pantalla (lo hace T500Display)
 * No hace nada al arrancar: Venus se enciende cuando un programa abre un video y se apaga 5 s despues del ultimo.
 * Hace falta el firmware de la propia tablet (es de Samsung y Qualcomm, no se distribuye): C:\Windows\T500Venus\venus.*
 * El bus con la RAM y su reloj se piden a T500Rpm.
 *
 * Parameters\Paso: seguro.  Vale 1 (en disco) mientras se estrena Venus en cada arranque de Windows; si al arrancar sigue en 1,
 *   la vez anterior se corto ahi y el driver no enciende nada hasta reinstalarlo.  Parameters\Detalle = 1: registro con todo.
 * Parameters\\Notas = 1: los programas apuntan ahi, cada segundo, quien descodifica y a que ritmo (lo usa medir-video.exe).
 * Registro: C:\Windows\T500Venus.log
 */
#include <ntddk.h>
#include <wdf.h>
#include <ntstrsafe.h>
#define T500_LOG L"\\SystemRoot\\T500Venus.log"
#include "../../common/t500log.h"
#define T500RPM_CON_RECURSOS
#define T500RPM_SIN_LDO
#include "../../common/t500rpm.h"

#include "../../common/t500venus.h"
#include "../../common/t500gpu.h"
#define T500VIDEO_NUCLEO
#include "../../common/t500video.h"
#include "../../common/t500prueba.h"

DRIVER_INITIALIZE DriverEntry;
extern VOID T500Limpiar(PVOID P, SIZE_T N);

static ULONG g_Detalle;
#define LogD(...) do { if (g_Detalle) Log(__VA_ARGS__); } while (0)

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

static BOOLEAN PasoPon(ULONG N)
{
    DECLARE_CONST_UNICODE_STRING(nPaso, L"Paso");
    WDFKEY k; BOOLEAN ok = FALSE;
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        ok = NT_SUCCESS(WdfRegistryAssignULong(k, &nPaso, N)) && NT_SUCCESS(ZwFlushKey(WdfRegistryWdmGetHandle(k)));
        WdfRegistryClose(k);
    }
    return ok;
}

#include "hw.h"
#include "sesion.h"

static WDFWAITLOCK g_Cerrojo;           /* todo lo de Venus, de uno en uno */
static WDFTIMER g_Reloj;                /* apagarlo cuando nadie lo usa */
/* pone en g_A la sesion de F */
static BOOLEAN Suya(WDFFILEOBJECT F)
{
    if (F) for (ULONG i = 0; i < VENUS_SESIONES; i++) if (g_Ses[i].Duenyo == F) { g_A = &g_Ses[i]; return TRUE; }
    return FALSE;
}
static BOOLEAN Libre(VOID)              /* una sin usar; mejor la que tenga ya la memoria */
{
    SESION *s = NULL;
    for (ULONG i = 0; i < VENUS_SESIONES; i++) if (!g_Ses[i].Duenyo && (!s || (g_Ses[i].NB && !s->NB))) s = &g_Ses[i];
    if (s) g_A = s;
    return s != NULL;
}
static BOOLEAN Alguna(VOID) { for (ULONG i = 0; i < VENUS_SESIONES; i++) if (g_Ses[i].Duenyo) return TRUE; return FALSE; }
static BOOLEAN g_Seguro, g_Estrenado, g_Dormido, g_Fino;

static VOID Fino(BOOLEAN Si)            /* esperas de 1 ms de verdad (de normal Windows las hace de 15) */
{
    if (Si == g_Fino) return;
    ExSetTimerResolution(10000, Si);
    g_Fino = Si;
}

/* Con TrustZone se habla siempre desde el mismo nucleo. */
static NTSTATUS Abrir(const VENUS_ABRIR *A)
{
    GROUP_AFFINITY una = { 0 }, antes; NTSTATUS st;
    if (g_Seguro) return STATUS_DEVICE_NOT_READY;
    if (!g_Estrenado && !PasoPon(1)) return STATUS_DEVICE_NOT_READY;
    una.Mask = 1;
    KeSetSystemGroupAffinityThread(&una, &antes);
    Fino(TRUE);
    st = AbrirSesion(A);
    if (!NT_SUCCESS(st)) { if (!Alguna()) Fino(FALSE); if (!g_Estrenado) PasoPon(0); }
    KeRevertToUserGroupAffinityThread(&antes);
    return st;
}

static VOID Cerrar(BOOLEAN Apagar)      /* la de g_A; Apagar: todas, y Venus */
{
    GROUP_AFFINITY una = { 0 }, antes;
    una.Mask = 1;
    KeSetSystemGroupAffinityThread(&una, &antes);
    if (Apagar) for (ULONG i = 0; i < VENUS_SESIONES; i++) { g_A = &g_Ses[i]; CerrarSesion(); g_A->Duenyo = NULL; }
    else { CerrarSesion(); g_A->Duenyo = NULL; }
    if (Apagar && g_On.Si) VenusApagar();
    KeRevertToUserGroupAffinityThread(&antes);
    if (!Alguna()) Fino(FALSE);
    if (!g_Estrenado) { g_Estrenado = TRUE; PasoPon(0); }
    if (g_On.Si && !Alguna()) WdfTimerStart(g_Reloj, WDF_REL_TIMEOUT_IN_SEC(5));
}

static VOID EvtReloj(WDFTIMER T)
{
    UNREFERENCED_PARAMETER(T);
    WdfWaitLockAcquire(g_Cerrojo, NULL);
    if (!Alguna() && g_On.Si) Cerrar(TRUE);
    WdfWaitLockRelease(g_Cerrojo);
}

/* Lo que cuentan los programas que descodifican, para medir (Parameters\\Notas = 1). */
static NTSTATUS Nota(const CHAR *T, size_t N)
{
    DECLARE_CONST_UNICODE_STRING(nNotas, L"Notas");
    CHAR b[201]; size_t i;
    if (!ParamLee(&nNotas, 0)) return STATUS_ACCESS_DENIED;
    for (i = 0; i < N && i < sizeof(b) - 1 && T[i]; i++) b[i] = T[i] >= 32 && T[i] < 127 ? T[i] : '?';
    b[i] = 0;
    Log("%s", b);
    return STATUS_SUCCESS;
}

#include "pantalla.h"

static VOID EvtIoctl(WDFQUEUE Q, WDFREQUEST R, size_t OutLen, size_t InLen, ULONG Code)
{
    WDFFILEOBJECT fo = WdfRequestGetFileObject(R);
    NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST; PVOID e = NULL, s = NULL; size_t te = 0, ts = 0; ULONG_PTR hecho = 0;
    UNREFERENCED_PARAMETER(Q);
    if (InLen && !NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, 1, &e, &te))) { WdfRequestComplete(R, st); return; }
    if (OutLen && !NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, 1, &s, &ts))) { WdfRequestComplete(R, st); return; }
    if (Code == IOCTL_VENUS_NOTA) { WdfRequestComplete(R, te ? Nota(e, te) : STATUS_INVALID_PARAMETER); return; }
    if (Code == IOCTL_VIDEO_MOSTRAR || Code == IOCTL_VIDEO_SITIO || Code == IOCTL_VIDEO_QUITAR || Code == IOCTL_VIDEO_ESTADO || Code == IOCTL_VIDEO_ROTADOR) { PantOrden(R, fo, Code, e, te, s, ts); return; }
    WdfWaitLockAcquire(g_Cerrojo, NULL);
    if (Code == IOCTL_VENUS_ABRIR) {
        const VENUS_ABRIR *a = e;
        if (te < sizeof(*a) || a->Version != T500VENUS_VERSION) st = STATUS_INVALID_PARAMETER;
        else if (g_Dormido) st = STATUS_DEVICE_NOT_READY;
        else if (!Suya(fo) && !Libre()) st = STATUS_DEVICE_BUSY;
        else {
            if (g_A->Duenyo) Cerrar(FALSE);
            st = Abrir(a);
            if (NT_SUCCESS(st)) g_A->Duenyo = fo;
            else if (g_On.Si && !Alguna()) WdfTimerStart(g_Reloj, WDF_REL_TIMEOUT_IN_SEC(5));
        }
    } else if (!Suya(fo)) st = STATUS_INVALID_DEVICE_STATE;
    else if (Code == IOCTL_VENUS_DATOS) {
        const VENUS_DATOS *d = e;
        st = te < sizeof(*d) || d->Tam != te - sizeof(*d) ? STATUS_INVALID_PARAMETER : Datos(d);
    } else if (Code == IOCTL_VENUS_ESPERAR) {
        if (te < sizeof(ULONG) || ts < sizeof(VENUS_AVISO)) st = STATUS_INVALID_PARAMETER;
        else {
            ULONG ms = min(*(ULONG *)e, 200u), h0; VENUS_AVISO a; LARGE_INTEGER f, t0 = KeQueryPerformanceCounter(&f);
            st = Aviso(&a); h0 = a.Huecos;
            /* tambien vuelve si queda un hueco para mas datos y antes no lo habia */
            while (NT_SUCCESS(st) && a.Que == VENUS_NADA && !(a.Huecos && !h0) && (KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart < ms) {
                WdfWaitLockRelease(g_Cerrojo);
                Espera(1);
                WdfWaitLockAcquire(g_Cerrojo, NULL);
                st = Suya(fo) ? Aviso(&a) : STATUS_INVALID_DEVICE_STATE;
            }
            if (NT_SUCCESS(st)) { RtlCopyMemory(s, &a, sizeof(a)); hecho = sizeof(a); }
            if (!g_Estrenado && g_S.Salidos >= 10) { g_Estrenado = TRUE; PasoPon(0); }
        }
    } else if (Code == IOCTL_VENUS_IMAGEN) {
        st = te < sizeof(VENUS_IMAGEN) ? STATUS_INVALID_PARAMETER : Imagen(e, s, ts);
        if (NT_SUCCESS(st)) hecho = ts;
    } else if (Code == IOCTL_VENUS_MEMORIA) {
        st = te < sizeof(VENUS_MEMORIA) || ts < sizeof(VENUS_MEMORIA) ? STATUS_INVALID_PARAMETER : Memoria(e);
        if (NT_SUCCESS(st)) hecho = sizeof(VENUS_MEMORIA);
    } else if (Code == IOCTL_VENUS_COGE) st = te < sizeof(ULONG) ? STATUS_INVALID_PARAMETER : Coge(*(ULONG *)e);
    else if (Code == IOCTL_VENUS_DEVUELVE) st = te < sizeof(ULONG) ? STATUS_INVALID_PARAMETER : Devuelve(*(ULONG *)e);
    else if (Code == IOCTL_VENUS_CERRAR) { Cerrar(FALSE); st = STATUS_SUCCESS; }
    else st = STATUS_INVALID_DEVICE_REQUEST;
    WdfWaitLockRelease(g_Cerrojo);
    WdfRequestCompleteWithInformation(R, st, hecho);
}

static VOID EvtFicheroCerrado(WDFFILEOBJECT F)
{
    PantSoltar(F);
    WdfWaitLockAcquire(g_Cerrojo, NULL);
    if (Suya(F)) Cerrar(FALSE);
    WdfWaitLockRelease(g_Cerrojo);
}

/* La tablet se suspende, se apaga o se quita el driver */
static NTSTATUS EvtD0Exit(WDFDEVICE D, WDF_POWER_DEVICE_STATE S)
{
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(S);
    PantSoltar(NULL);
    WdfWaitLockAcquire(g_Cerrojo, NULL);
    g_Dormido = TRUE;
    if (Alguna() || g_On.Si) Cerrar(TRUE);
    WdfWaitLockRelease(g_Cerrojo);
    WdfTimerStop(g_Reloj, TRUE);
    WdfTimerStop(g_RelojPant, TRUE);
    return STATUS_SUCCESS;
}

static NTSTATUS EvtD0Entry(WDFDEVICE D, WDF_POWER_DEVICE_STATE S)
{
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(S);
    g_Dormido = FALSE;
    return STATUS_SUCCESS;
}

static NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    DECLARE_CONST_UNICODE_STRING(nombre, L"\\Device\\T500Venus");
    DECLARE_CONST_UNICODE_STRING(enlace, L"\\DosDevices\\T500Venus");
    DECLARE_CONST_UNICODE_STRING(nPaso, L"Paso");
    DECLARE_CONST_UNICODE_STRING(nDet, L"Detalle");
    WDF_PNPPOWER_EVENT_CALLBACKS pp; WDF_OBJECT_ATTRIBUTES at; WDF_IO_QUEUE_CONFIG qc; WDF_FILEOBJECT_CONFIG fc; WDF_TIMER_CONFIG tc;
    WDFDEVICE dev; NTSTATUS st;
    UNREFERENCED_PARAMETER(Driver);
    g_Detalle = ParamLee(&nDet, 0);
    g_Seguro = ParamLee(&nPaso, 0) != 0;
    if (g_Seguro) Log("la vez anterior Windows se corto usando Venus: no se enciende (reinstalar el driver para volver a probar)");
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pp);
    pp.EvtDeviceD0Entry = EvtD0Entry;
    pp.EvtDeviceD0Exit = EvtD0Exit;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pp);
    WDF_FILEOBJECT_CONFIG_INIT(&fc, WDF_NO_EVENT_CALLBACK, WDF_NO_EVENT_CALLBACK, EvtFicheroCerrado);
    WdfDeviceInitSetFileObjectConfig(Init, &fc, WDF_NO_OBJECT_ATTRIBUTES);
    WdfDeviceInitSetIoType(Init, WdfDeviceIoBuffered);
    st = WdfDeviceInitAssignName(Init, &nombre);        /* quien puede abrirlo lo dice el .inf (Security) */
    if (!NT_SUCCESS(st)) return st;
    WDF_OBJECT_ATTRIBUTES_INIT(&at);
    at.ExecutionLevel = WdfExecutionLevelPassive;
    at.SynchronizationScope = WdfSynchronizationScopeNone;
    at.EvtCleanupCallback = EvtAdios;
    st = WdfDeviceCreate(&Init, &at, &dev);
    if (!NT_SUCCESS(st)) return st;
    WDF_OBJECT_ATTRIBUTES_INIT(&at);
    at.ParentObject = dev;
    st = WdfWaitLockCreate(&at, &g_Cerrojo);
    if (!NT_SUCCESS(st)) return st;
    WDF_TIMER_CONFIG_INIT(&tc, EvtReloj);
    tc.AutomaticSerialization = FALSE;
    WDF_OBJECT_ATTRIBUTES_INIT(&at);
    at.ParentObject = dev;
    at.ExecutionLevel = WdfExecutionLevelPassive;
    st = WdfTimerCreate(&tc, &at, &g_Reloj);
    if (!NT_SUCCESS(st)) return st;
    st = PantPreparar(dev);
    if (!NT_SUCCESS(st)) return st;
    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&qc, WdfIoQueueDispatchParallel);
    qc.EvtIoDeviceControl = EvtIoctl;
    st = WdfIoQueueCreate(dev, &qc, WDF_NO_OBJECT_ATTRIBUTES, WDF_NO_HANDLE);
    if (!NT_SUCCESS(st)) return st;
    return WdfDeviceCreateSymbolicLink(dev, &enlace);
}

static VOID EvtDescargar(WDFDRIVER D)
{
    UNREFERENCED_PARAMETER(D);
    if (g_Pant) { ObDereferenceObject(g_Pant); g_Pant = NULL; }
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG cfg;
    if (T500DePrueba(RegistryPath)) Log("---- T500Venus DE PRUEBA (video-dpu); al reiniciar vuelve el instalado ----");
    WDF_DRIVER_CONFIG_INIT(&cfg, EvtDeviceAdd);
    cfg.EvtDriverUnload = EvtDescargar;
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
}
