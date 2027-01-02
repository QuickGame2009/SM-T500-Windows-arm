/*
 * gps.c - T500Gps: el GPS del SM-T500 para Windows (servicio de ubicacion, lfsvc).
 * Los satelites los lleva el modem, y con el solo habla T500Wifi: se entienden por \Callback\T500Gps (common/t500gps.h).
 * Aqui se contesta lo que pide Windows a un receptor GNSS (gnssdriver.h).  El permiso de cada programa lo mira Windows; aqui solo entran el sistema y los administradores.
 * La posicion no se escribe nunca en el registro.
 */
#include <ntddk.h>
#include <windef.h>
#include <wdf.h>
#include <ntstrsafe.h>
#include <initguid.h>
#include <gnssdriver.h>
#define T500_LOG L"\\SystemRoot\\T500Gps.log"
#include "../../common/t500log.h"
#include "../../common/t500gps.h"
#include "sesiones.h"

static WDFDEVICE g_Dev; static WDFQUEUE g_Cola[S_CLASES], g_Oyen, g_Ayuda; static WDFWAITLOCK g_L; static WDFTIMER g_Reloj;
static PCALLBACK_OBJECT g_Obj; static PVOID g_Reg; static BOOLEAN g_Activado = TRUE, g_Listo; static ULONG g_Dichas, g_Fijas, g_Corto;

static ULONG Ms(VOID) { return (ULONG)(KeQueryInterruptTime() / 10000); }
#ifdef GPS_FALSO                                 /* solo para probar en GitHub: sin modem, con una posicion inventada */
static VOID Falso(ULONG Que, PVOID Dato);
#define AvisaCon Falso
#else
static VOID AvisaCon(ULONG Que, PVOID Dato) { if (g_Obj) ExNotifyCallback(g_Obj, (PVOID)(ULONG_PTR)Que, Dato); }
#endif
static VOID Avisa(ULONG Que) { AvisaCon(Que, NULL); }
static VOID Coge(VOID) { WdfWaitLockAcquire(g_L, NULL); }
static VOID Deja(VOID) { WdfWaitLockRelease(g_L); }

/* Con el turno cogido: contestar lo que se pueda */
static VOID Repartir(VOID)
{
    WDFREQUEST r; GNSS_EVENT *e; size_t n; NTSTATUS st;
    for (LONG i = 0; i < S_CLASES; i++) {
        if (!g_Ses[i].Va || !g_Ses[i].Nueva || !NT_SUCCESS(WdfIoQueueRetrieveNextRequest(g_Cola[i], &r))) continue;
        st = WdfRequestRetrieveOutputBuffer(r, sizeof(GNSS_EVENT), (PVOID *)&e, &n);
        if (!NT_SUCCESS(st)) { if (!g_Corto++) Log("Windows da poco sitio para la posicion: %08X", st); WdfRequestComplete(r, st); continue; }
        SesDa(i, e, Ms());
        if (e->FixData.FixStatus != STATUS_SUCCESS) Log("sesion %u: todavia no hay posicion", g_Ses[i].Id);
        else if (!g_Fijas++ || (e->FixData.IsFinalFix && g_Dichas < 40)) { g_Dichas++; Log("sesion %u: posicion %s, error de %u m, %u satelites", g_Ses[i].Id, e->FixData.IsFinalFix ? "buena" : "provisional", e->FixData.AccuracyData.HorizontalAccuracy, e->FixData.SatelliteData.SatelliteCount); }
        WdfRequestCompleteWithInformation(r, STATUS_SUCCESS, sizeof(GNSS_EVENT));
    }
}
static VOID Cerrar(LONG I)
{
    WDFREQUEST r;
    Log("sesion %u cerrada a los %u s", g_Ses[I].Id, (Ms() - g_Ses[I].Desde) / 1000);
    RtlZeroMemory(&g_Ses[I], sizeof(g_Ses[I]));
    while (NT_SUCCESS(WdfIoQueueRetrieveNextRequest(g_Cola[I], &r))) WdfRequestComplete(r, STATUS_CANCELLED);
}
static VOID Receptor(BOOLEAN Antes) { const BOOLEAN ahora = SesEncendido(); if (ahora != Antes) Avisa(ahora ? T500GPS_EMPEZAR : T500GPS_PARAR); }

#include "ayuda.h"

/* De T500Wifi, en su hilo.  Los avisos nuestros tambien pasan por aqui: se dejan pasar sin coger el turno */
static VOID Oye(PVOID C, PVOID Que, PVOID Dato)
{
    const ULONG q = (ULONG)(ULONG_PTR)Que; BOOLEAN pide = FALSE;
    UNREFERENCED_PARAMETER(C);
    if (q < T500GPS_LISTO) return;
    if (q == T500GPS_POSICION) { const T500GPS_DATO *d = (const T500GPS_DATO *)Dato; if (!d || d->Tam != sizeof(*d)) return; Coge(); if (g_Activado) { SesLlega(d, Ms()); Repartir(); } Deja(); return; }
    Coge();
    if (q == T500GPS_PIDE) { AyudaSeguir(); Deja(); return; }
    if (q == T500GPS_LISTO && !g_Listo) for (ULONG i = 0; i < TA_CLASES; i++) AyudaDar(i);
    if (q == T500GPS_LISTO) pide = SesEncendido();             /* T500Wifi acaba de (volver a) arrancar: no sabe que lo queremos */
    if ((q == T500GPS_LISTO) != g_Listo) { g_Listo = q == T500GPS_LISTO; Log("receptor %s", g_Listo ? "disponible" : "no disponible"); } else if (q == T500GPS_NO_ESTA) { Deja(); return; }
    Deja();
    WdfDeviceSetDeviceInterfaceState(g_Dev, &GUID_DEVINTERFACE_GNSS, NULL, g_Listo);
    if (pide) Avisa(T500GPS_EMPEZAR);
}
#ifdef GPS_FALSO
static WDFTIMER g_Inventa; static BOOLEAN g_InvVa; static ULONG g_InvN;
static VOID EvtInventa(WDFTIMER T)
{
    static T500GPS_DATO d; LARGE_INTEGER h;
    Oye(NULL, (PVOID)T500GPS_LISTO, NULL);
    if (!g_InvVa) return;
    KeQuerySystemTime(&h);
    d.Tam = sizeof(d); d.Vale = TG_DUDA | TG_ALTURA | TG_DOP | TG_HORA; d.Final = TRUE; d.Utc = (ULONG64)h.QuadPart / 10000 - 11644473600000ull;
    d.Lat = 0x4043C00000000000ull; d.Lon = 0xBFE0000000000000ull; d.Altura = 0x42750000; d.Duda = g_InvN++ < 3 ? 0x42480000 : 0x40E00000; d.Confianza = 63; d.Pdop = 0x3FC00000; d.Hdop = d.Vdop = 0x3F800000;   /* 39,5 -0,5 61,25 50/7 m */
    d.N = 1; d.Sat[0].Num = 7; d.Sat[0].Usado = 1; d.Sat[0].Fuerza = 0x42280000;
    Oye(NULL, (PVOID)T500GPS_POSICION, &d);
    WdfTimerStart(T, WDF_REL_TIMEOUT_IN_SEC(1));
}
static VOID Falso(ULONG Que, PVOID Dato) { if (Que == T500GPS_AYUDA) { const T500GPS_AYUDAS *a = (const T500GPS_AYUDAS *)Dato; Log("falso: ayuda %u, %u bytes", a->Clase, a->N); return; } if (Que != T500GPS_EMPEZAR || !g_InvVa) Log("falso: %u", Que); if (Que == T500GPS_PARAR) { g_InvVa = FALSE; return; } if (Que == T500GPS_EMPEZAR) { g_InvVa = TRUE; g_InvN = 0; } WdfTimerStart(g_Inventa, WDF_REL_TIMEOUT_IN_SEC(1)); }
#endif
static BOOLEAN g_RelojVa;
static VOID EvtReloj(WDFTIMER T) { Coge(); if (SesReloj(Ms())) Repartir(); if (g_RelojVa && !g_Ses[S_SEGUIDO].Va) g_RelojVa = FALSE; if (g_RelojVa) WdfTimerStart(T, WDF_REL_TIMEOUT_IN_SEC(1)); Deja(); }

static VOID EvtPide(WDFQUEUE Q, WDFREQUEST R, size_t Sale, size_t Entra, ULONG Cod)
{
    NTSTATUS st = STATUS_SUCCESS; PVOID p; size_t n, info = 0; BOOLEAN antes; LONG i;
    UNREFERENCED_PARAMETER(Q); UNREFERENCED_PARAMETER(Sale); UNREFERENCED_PARAMETER(Entra);
    switch (Cod) {
    case IOCTL_GNSS_SEND_PLATFORM_CAPABILITY:
        st = WdfRequestRetrieveInputBuffer(R, 8, &p, &n);
        if (NT_SUCCESS(st)) Log("Windows: version %u de la interfaz", ((ULONG *)p)[1]);
        break;
    case IOCTL_GNSS_GET_DEVICE_CAPABILITY:
        st = WdfRequestRetrieveOutputBuffer(R, sizeof(GNSS_DEVICE_CAPABILITY), &p, &n);
        if (NT_SUCCESS(st)) {
            GNSS_DEVICE_CAPABILITY *c = (GNSS_DEVICE_CAPABILITY *)p;
            RtlZeroMemory(c, sizeof(*c)); c->Size = sizeof(*c); c->Version = GNSS_DRIVER_VERSION_5; c->SupportContinuousTracking = TRUE; c->RequireAGnssInjection = TRUE; c->AgnssFormatSupported = GNSS_AGNSSFORMAT_XTRA3; c->AgnssFormatPreferred = GNSS_AGNSSFORMAT_XTRA3;
            info = sizeof(*c);
        }
        break;
    case IOCTL_GNSS_GET_CHIPSETINFO:
        st = WdfRequestRetrieveOutputBuffer(R, sizeof(GNSS_CHIPSETINFO), &p, &n);
        if (NT_SUCCESS(st)) {
            GNSS_CHIPSETINFO *c = (GNSS_CHIPSETINFO *)p;
            RtlZeroMemory(c, sizeof(*c)); c->Size = sizeof(*c); c->Version = GNSS_DRIVER_VERSION_5;
            RtlStringCbCopyW(c->ManufacturerID, sizeof(c->ManufacturerID), L"Qualcomm"); RtlStringCbCopyW(c->HardwareID, sizeof(c->HardwareID), L"SM6115"); RtlStringCbCopyW(c->FirmwareVersion, sizeof(c->FirmwareVersion), L"T500Gps");
            info = sizeof(*c);
        }
        break;
    case IOCTL_GNSS_SEND_DRIVERCOMMAND: {
        const ULONG cab = FIELD_OFFSET(GNSS_DRIVERCOMMAND_PARAM, CommandData); GNSS_DRIVERCOMMAND_PARAM *c; ULONG v = 0;
        st = WdfRequestRetrieveInputBuffer(R, cab, (PVOID *)&c, &n);
        if (!NT_SUCCESS(st)) break;
        if (c->CommandDataSize >= 4 && n >= cab + 4) RtlCopyMemory(&v, c->CommandData, 4);
        if (c->CommandType == GNSS_SetLocationServiceEnabled) {
            Log("Windows: ubicacion %s", v ? "activada" : "desactivada");
            Coge(); antes = SesEncendido(); g_Activado = v != 0;
            if (!v) { for (i = 0; i < S_CLASES; i++) if (g_Ses[i].Va) Cerrar(i); RtlZeroMemory(&g_Dato, sizeof(g_Dato)); g_HayDato = FALSE; g_Ay[TA_SITIO].Llego = 0; RtlZeroMemory(&g_AyDato[TA_SITIO], sizeof(g_AyDato[0])); }
            Deja(); Receptor(antes);
        } else if (c->CommandType == GNSS_ResetEngine || c->CommandType == GNSS_ClearAgnssData || c->CommandType == GNSS_ForceOperationMode || c->CommandType == GNSS_ForceSatelliteSystem) { /* de pruebas: se aceptan y no hacen nada */ }
        else { Log("Windows: orden %X, sin hacer", c->CommandType); st = STATUS_NOT_SUPPORTED; }
        break; }
    case IOCTL_GNSS_START_FIXSESSION: case IOCTL_GNSS_MODIFY_FIXSESSION: {
        GNSS_FIXSESSION_PARAM *s;
        st = WdfRequestRetrieveInputBuffer(R, sizeof(*s), (PVOID *)&s, &n);
        if (!NT_SUCCESS(st)) break;
        Coge(); antes = SesEncendido();
        st = !g_Activado ? STATUS_DEVICE_NOT_READY : Cod == IOCTL_GNSS_START_FIXSESSION ? SesEmpezar(s, WdfRequestGetFileObject(R), Ms()) : SesCambiar(s);
        if (g_Dichas < 40 || !NT_SUCCESS(st)) Log("sesion %u, clase %u: %s (%08X), pide %u m, cada %u s", s->FixSessionID, s->SessionType, Cod == IOCTL_GNSS_START_FIXSESSION ? "empieza" : "cambia", st, s->HorizontalAccuracy, s->SessionType == GNSS_FixSession_ContinuousTracking ? s->ContinuousParam.PreferredInterval : 0);
        if (NT_SUCCESS(st)) AyudaSeguir();
        if (g_Ses[S_SEGUIDO].Va && !g_RelojVa) { g_RelojVa = TRUE; WdfTimerStart(g_Reloj, WDF_REL_TIMEOUT_IN_SEC(1)); }
        Deja(); Receptor(antes);
        break; }
    case IOCTL_GNSS_STOP_FIXSESSION: {
        GNSS_STOPFIXSESSION_PARAM *s;
        st = WdfRequestRetrieveInputBuffer(R, FIELD_OFFSET(GNSS_STOPFIXSESSION_PARAM, Unused), (PVOID *)&s, &n);
        if (!NT_SUCCESS(st)) break;
        Coge(); antes = SesEncendido(); i = SesDe(s->FixSessionID);
        if (i < 0) st = STATUS_INVALID_DEVICE_STATE; else Cerrar(i);
        Deja(); Receptor(antes);
        break; }
    case IOCTL_GNSS_GET_FIXDATA:
        st = WdfRequestRetrieveInputBuffer(R, sizeof(ULONG), &p, &n);
        if (!NT_SUCCESS(st)) break;
        Coge(); i = SesDe(*(ULONG *)p);
        if (i < 0) st = STATUS_INVALID_DEVICE_STATE; else { st = WdfRequestForwardToIoQueue(R, g_Cola[i]); if (NT_SUCCESS(st)) { Repartir(); Deja(); return; } }
        Deja();
        break;
    case IOCTL_GNSS_LISTEN_AGNSS:
        st = WdfRequestForwardToIoQueue(R, g_Ayuda);
        if (NT_SUCCESS(st)) { Coge(); AyudaSeguir(); Deja(); return; }
        break;
    case IOCTL_GNSS_LISTEN_ERROR: case IOCTL_GNSS_LISTEN_NI: case IOCTL_GNSS_LISTEN_NMEA: case IOCTL_GNSS_LISTEN_GEOFENCE_ALERT:
    case IOCTL_GNSS_LISTEN_GEOFENCES_TRACKINGSTATUS: case IOCTL_GNSS_LISTEN_DRIVER_REQUEST: case IOCTL_GNSS_LISTEN_BREADCRUMBING_ALERT:
        st = WdfRequestForwardToIoQueue(R, g_Oyen);         /* no tenemos nada que contarle: se queda esperando */
        if (NT_SUCCESS(st)) return;
        break;
    case IOCTL_GNSS_INJECT_AGNSS:
        st = WdfRequestRetrieveInputBuffer(R, FIELD_OFFSET(GNSS_AGNSS_INJECT, Time), &p, &n);
        if (NT_SUCCESS(st)) AyudaLlega((const GNSS_AGNSS_INJECT *)p, n);
        break;
    default: st = STATUS_NOT_SUPPORTED;
    }
    WdfRequestCompleteWithInformation(R, st, NT_SUCCESS(st) ? info : 0);
}
/* Se ha cerrado quien la pidio, quiza sin despedirse */
static VOID EvtCierra(WDFFILEOBJECT F)
{
    BOOLEAN antes;
    Coge(); antes = SesEncendido();
    for (LONG i = 0; i < S_CLASES; i++) if (g_Ses[i].Va && g_Ses[i].Dueno == F) Cerrar(i);
    Deja(); Receptor(antes);
}
static NTSTATUS EvtEmpieza(WDFDEVICE D)
{
    UNICODE_STRING n = RTL_CONSTANT_STRING(T500GPS_OBJETO); OBJECT_ATTRIBUTES oa; NTSTATUS st;
    UNREFERENCED_PARAMETER(D);
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_PERMANENT | OBJ_KERNEL_HANDLE, NULL, NULL);
    st = ExCreateCallback(&g_Obj, &oa, TRUE, TRUE);
    if (NT_SUCCESS(st)) { g_Reg = ExRegisterCallback(g_Obj, Oye, NULL); if (!g_Reg) { ObDereferenceObject(g_Obj); g_Obj = NULL; st = STATUS_INSUFFICIENT_RESOURCES; } } else g_Obj = NULL;
    Log("======== T500Gps: canal con T500Wifi %08X", st);
    Avisa(T500GPS_ESTAS);
    return st;
}
static VOID EvtAcaba(WDFDEVICE D)
{
    UNREFERENCED_PARAMETER(D);
    Coge(); g_RelojVa = g_RelojAyVa = FALSE; Deja(); WdfTimerStop(g_Reloj, TRUE); WdfTimerStop(g_RelojAy, TRUE);
    if (SesEncendido()) Avisa(T500GPS_PARAR);
    if (g_Reg) { ExUnregisterCallback(g_Reg); g_Reg = NULL; }
    if (g_Obj) { ObDereferenceObject(g_Obj); g_Obj = NULL; }
    AyudaFin(); RtlZeroMemory(g_Ses, sizeof(g_Ses)); RtlZeroMemory(&g_Dato, sizeof(g_Dato)); g_HayDato = g_Listo = FALSE; g_Dev = NULL;
}
static NTSTATUS Crear(PWDFDEVICE_INIT I)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pp; WDF_FILEOBJECT_CONFIG fc; WDF_OBJECT_ATTRIBUTES a; WDF_IO_QUEUE_CONFIG qc; WDF_TIMER_CONFIG tc; WDFDEVICE d; NTSTATUS st;
    if (g_Dev) return STATUS_DEVICE_ALREADY_ATTACHED;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pp); pp.EvtDeviceSelfManagedIoInit = EvtEmpieza; pp.EvtDeviceSelfManagedIoCleanup = EvtAcaba;
    WdfDeviceInitSetPnpPowerEventCallbacks(I, &pp);
    WDF_FILEOBJECT_CONFIG_INIT(&fc, WDF_NO_EVENT_CALLBACK, WDF_NO_EVENT_CALLBACK, EvtCierra);
    WDF_OBJECT_ATTRIBUTES_INIT(&a); a.ExecutionLevel = WdfExecutionLevelPassive;
    WdfDeviceInitSetFileObjectConfig(I, &fc, &a);
    WdfDeviceInitSetDeviceType(I, FILE_DEVICE_UNKNOWN); WdfDeviceInitSetCharacteristics(I, FILE_DEVICE_SECURE_OPEN, TRUE);       /* quien puede abrirlo: en el .inf */
    WDF_OBJECT_ATTRIBUTES_INIT(&a); a.ExecutionLevel = WdfExecutionLevelPassive;
    st = WdfDeviceCreate(&I, &a, &d); if (!NT_SUCCESS(st)) return st;
    WDF_OBJECT_ATTRIBUTES_INIT(&a); a.ParentObject = d;
    st = WdfWaitLockCreate(&a, &g_L); if (!NT_SUCCESS(st)) return st;
    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&qc, WdfIoQueueDispatchParallel); qc.EvtIoDeviceControl = EvtPide; qc.PowerManaged = WdfFalse;
    st = WdfIoQueueCreate(d, &qc, WDF_NO_OBJECT_ATTRIBUTES, NULL); if (!NT_SUCCESS(st)) return st;
    for (LONG i = 0; i <= S_CLASES + 1; i++) {
        WDF_IO_QUEUE_CONFIG_INIT(&qc, WdfIoQueueDispatchManual); qc.PowerManaged = WdfFalse;
        st = WdfIoQueueCreate(d, &qc, WDF_NO_OBJECT_ATTRIBUTES, i < S_CLASES ? &g_Cola[i] : i == S_CLASES ? &g_Oyen : &g_Ayuda); if (!NT_SUCCESS(st)) return st;
    }
    WDF_TIMER_CONFIG_INIT(&tc, EvtReloj); tc.AutomaticSerialization = FALSE; tc.TolerableDelay = 500;       /* a PASSIVE no puede ser periodico: se vuelve a poner el solo */
    WDF_OBJECT_ATTRIBUTES_INIT(&a); a.ParentObject = d; a.ExecutionLevel = WdfExecutionLevelPassive;
    st = WdfTimerCreate(&tc, &a, &g_Reloj); if (!NT_SUCCESS(st)) return st;
    WDF_TIMER_CONFIG_INIT(&tc, EvtRelojAy); tc.AutomaticSerialization = FALSE; tc.TolerableDelay = 5000; st = WdfTimerCreate(&tc, &a, &g_RelojAy); if (!NT_SUCCESS(st)) return st;
#ifdef GPS_FALSO
    WDF_TIMER_CONFIG_INIT(&tc, EvtInventa); tc.AutomaticSerialization = FALSE; st = WdfTimerCreate(&tc, &a, &g_Inventa); if (!NT_SUCCESS(st)) return st;
#endif
    st = WdfDeviceCreateDeviceInterface(d, &GUID_DEVINTERFACE_GNSS, NULL); if (!NT_SUCCESS(st)) return st;
    WdfDeviceSetDeviceInterfaceState(d, &GUID_DEVINTERFACE_GNSS, NULL, FALSE);       /* no se ensena hasta que el modem ofrezca la posicion */
    g_Dev = d;
    return STATUS_SUCCESS;
}
static NTSTATUS EvtNuevo(WDFDRIVER Dr, PWDFDEVICE_INIT I)
{
    const NTSTATUS st = Crear(I);
    UNREFERENCED_PARAMETER(Dr);
    if (!NT_SUCCESS(st)) Log("no se puede crear el dispositivo: %08X", st);
    return st;
}
static VOID LogRecorta(VOID)                    /* pasados 100 KB, de cero */
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(T500_LOG); OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; FILE_STANDARD_INFORMATION t; FILE_END_OF_FILE_INFORMATION fin;
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, FILE_WRITE_DATA | FILE_READ_ATTRIBUTES | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) return;
    fin.EndOfFile.QuadPart = 0;
    if (NT_SUCCESS(ZwQueryInformationFile(h, &io, &t, sizeof(t), FileStandardInformation)) && t.EndOfFile.QuadPart > 100 * 1024) (VOID)ZwSetInformationFile(h, &io, &fin, sizeof(fin), FileEndOfFileInformation);
    ZwClose(h);
}
NTSTATUS DriverEntry(PDRIVER_OBJECT D, PUNICODE_STRING R)
{
    WDF_DRIVER_CONFIG c;
    LogRecorta();
    WDF_DRIVER_CONFIG_INIT(&c, EvtNuevo);
    return WdfDriverCreate(D, R, WDF_NO_OBJECT_ATTRIBUTES, &c, WDF_NO_HANDLE);
}
