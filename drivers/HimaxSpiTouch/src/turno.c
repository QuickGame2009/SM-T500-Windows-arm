/* turno.c - los movimientos del dedo, de uno en uno mientras se arrastra una ventana (common/t500tactil.h) */
#include "vhfdev.h"
#include "util.h"
#include "../../common/t500tactil.h"

typedef struct { PDEVICE_CONTEXT C; } TURNO;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(TURNO, DeTurno)

/* En el hilo del tactil: si este informe sale o se deja (el siguiente traera la posicion nueva) */
BOOLEAN TurnoPasa(PDEVICE_CONTEXT c, const HID_TOUCH_REPORT *r)
{
    const ULONGLONG ahora = KeQueryInterruptTime();
    ULONG dedos = 0; BOOLEAN suelta = FALSE;
    for (ULONG i = 0; i < r->ContactCount && i < TOUCH_MAX_CONTACTS; i++) if (r->Contacts[i].Status & 1) dedos |= 1u << r->Contacts[i].ContactId; else suelta = TRUE;
    if (c->Freno && dedos && !suelta && dedos == c->Dedos && ahora - c->UltEnvio < 250ULL * 10000) {
        ULONG lejos = 0;                /* un dedo quieto no gasta el permiso: 10 = un punto */
        for (ULONG i = 0; i < r->ContactCount && i < TOUCH_MAX_CONTACTS; i++) lejos = max(lejos, (ULONG)(abs((LONG)r->Contacts[i].X - c->EnvX[i]) + abs((LONG)r->Contacts[i].Y - c->EnvY[i])));
        if (lejos < 10 || !InterlockedExchange(&c->Permiso, 0)) return FALSE;
    }
    for (ULONG i = 0; i < r->ContactCount && i < TOUCH_MAX_CONTACTS; i++) { c->EnvX[i] = r->Contacts[i].X; c->EnvY[i] = r->Contacts[i].Y; }
    c->Dedos = dedos; c->UltEnvio = ahora;
    KeSetEvent(&c->Enviado, IO_NO_INCREMENT, FALSE);
    return TRUE;
}

static VOID EvtPide(WDFQUEUE Q, WDFREQUEST R, size_t Ns, size_t Ne, ULONG Cod)
{
    PDEVICE_CONTEXT c = DeTurno(WdfIoQueueGetDevice(Q))->C;
    ULONG *e; NTSTATUS st; LARGE_INTEGER t;
    UNREFERENCED_PARAMETER(Ns); UNREFERENCED_PARAMETER(Ne);
    st = WdfRequestRetrieveInputBuffer(R, sizeof(ULONG), (PVOID *)&e, NULL);
    if (NT_SUCCESS(st)) switch (Cod) {
    case IOCTL_T500TACTIL_FRENO:
        if (*e) c->FrenoDe = WdfRequestGetFileObject(R);
        InterlockedExchange(&c->Permiso, 0);
        InterlockedExchange(&c->Freno, *e != 0);
        break;
    case IOCTL_T500TACTIL_SIGUE:
        t.QuadPart = -(LONGLONG)min(*e, 500u) * 10000;
        KeClearEvent(&c->Enviado);
        InterlockedExchange(&c->Permiso, 1);
        st = KeWaitForSingleObject(&c->Enviado, Executive, KernelMode, FALSE, &t) == STATUS_SUCCESS ? STATUS_SUCCESS : STATUS_IO_TIMEOUT;
        break;
    default: st = STATUS_INVALID_DEVICE_REQUEST;
    }
    WdfRequestComplete(R, st);
}
static VOID EvtCierra(WDFFILEOBJECT F)
{
    PDEVICE_CONTEXT c = DeTurno(WdfFileObjectGetDevice(F))->C;
    if (c->FrenoDe == F) { InterlockedExchange(&c->Freno, 0); c->FrenoDe = NULL; }
}

VOID TurnoCrea(PDEVICE_CONTEXT c)       /* si falla, el tactil va como siempre */
{
    DECLARE_CONST_UNICODE_STRING(quien, L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;BU)");
    DECLARE_CONST_UNICODE_STRING(nombre, L"\\Device\\T500Tactil");
    DECLARE_CONST_UNICODE_STRING(enlace, L"\\DosDevices\\T500Tactil");
    PWDFDEVICE_INIT in = WdfControlDeviceInitAllocate(WdfGetDriver(), &quien);
    WDF_OBJECT_ATTRIBUTES at; WDF_FILEOBJECT_CONFIG fc; WDF_IO_QUEUE_CONFIG qc; WDFDEVICE d = NULL; NTSTATUS st;
    KeInitializeEvent(&c->Enviado, SynchronizationEvent, FALSE);
    if (!in) return;
    WDF_FILEOBJECT_CONFIG_INIT(&fc, WDF_NO_EVENT_CALLBACK, WDF_NO_EVENT_CALLBACK, EvtCierra);
    WdfDeviceInitSetFileObjectConfig(in, &fc, WDF_NO_OBJECT_ATTRIBUTES);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&at, TURNO);
    at.ExecutionLevel = WdfExecutionLevelPassive;
    st = WdfDeviceInitAssignName(in, &nombre);
    if (NT_SUCCESS(st)) st = WdfDeviceCreate(&in, &at, &d);
    if (!NT_SUCCESS(st)) { if (in) WdfDeviceInitFree(in); HxLog("turno: %08X", st); return; }
    DeTurno(d)->C = c;
    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&qc, WdfIoQueueDispatchParallel);
    qc.EvtIoDeviceControl = EvtPide;
    st = WdfDeviceCreateSymbolicLink(d, &enlace);
    if (NT_SUCCESS(st)) st = WdfIoQueueCreate(d, &qc, WDF_NO_OBJECT_ATTRIBUTES, WDF_NO_HANDLE);
    if (!NT_SUCCESS(st)) { WdfObjectDelete(d); HxLog("turno: %08X", st); return; }
    WdfControlFinishInitializing(d);
    c->Turno = d;
}
VOID TurnoQuita(PDEVICE_CONTEXT c) { if (c->Turno) { WDFDEVICE d = c->Turno; c->Turno = NULL; c->Freno = 0; WdfObjectDelete(d); } }
