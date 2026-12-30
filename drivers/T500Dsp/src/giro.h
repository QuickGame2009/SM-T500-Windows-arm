/*
 * giro.h - T500Dsp: ensenar el acelerometro a Windows como un sensor HID (con VHF).  Lo incluye dsp.c.
 * De ahi para arriba es todo de Windows: su driver de sensores, su servicio y el giro automatico.
 * Descriptor segun "HID Sensors Usages" de Microsoft; milesimas de g.  Windows usa el signo contrario que Android: quieta boca arriba, Z = -1 g.
 */
#pragma once
#define GI_INFORME 1
#define ENUM3(a, b, c) 0x0A, a, 0x08, 0x0A, b, 0x08, 0x0A, c, 0x08
static const UCHAR g_GiDesc[] = {
    0x05, 0x20, 0x09, 0x01, 0xA1, 0x01, 0x85, GI_INFORME, 0x05, 0x20, 0x09, 0x73, 0xA1, 0x00,      /* sensores: acelerometro de 3 ejes */
    /* ajustes: conexion, avisos, energia y estado */
    0x0A, 0x09, 0x03, 0x15, 0x01, 0x25, 0x03, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x30, 0x31, 0x32), 0xB1, 0x00, 0xC0,
    0x0A, 0x16, 0x03, 0x15, 0x01, 0x25, 0x06, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x40, 0x41, 0x42), ENUM3(0x43, 0x44, 0x45), 0xB1, 0x00, 0xC0,
    0x0A, 0x19, 0x03, 0x15, 0x01, 0x25, 0x06, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x50, 0x51, 0x52), ENUM3(0x53, 0x54, 0x55), 0xB1, 0x00, 0xC0,
    0x0A, 0x01, 0x02, 0x15, 0x01, 0x25, 0x07, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x00, 0x01, 0x02), ENUM3(0x03, 0x04, 0x05), 0x0A, 0x06, 0x08, 0xB1, 0x00, 0xC0,
    0x0A, 0x0E, 0x03, 0x15, 0x00, 0x27, 0xFF, 0xFF, 0xFF, 0x7F, 0x75, 0x20, 0x95, 0x01, 0x55, 0x00, 0xB1, 0x02,        /* cada cuantos ms */
    0x0A, 0x52, 0x14, 0x15, 0x00, 0x27, 0xFF, 0xFF, 0x00, 0x00, 0x75, 0x10, 0x95, 0x01, 0x55, 0x0D, 0xB1, 0x02,        /* cuanto tiene que cambiar */
    0x0A, 0x52, 0x24, 0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x01, 0x55, 0x0D, 0xB1, 0x02,              /* maximo */
    0x0A, 0x52, 0x34, 0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x01, 0x55, 0x0D, 0xB1, 0x02,              /* minimo */
    /* medidas: estado, por que, X, Y, Z */
    0x0A, 0x01, 0x02, 0x15, 0x01, 0x25, 0x07, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x00, 0x01, 0x02), ENUM3(0x03, 0x04, 0x05), 0x0A, 0x06, 0x08, 0x81, 0x00, 0xC0,
    0x0A, 0x02, 0x02, 0x15, 0x01, 0x25, 0x06, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x10, 0x11, 0x12), ENUM3(0x13, 0x14, 0x15), 0x81, 0x00, 0xC0,
    0x0A, 0x53, 0x04, 0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x01, 0x55, 0x0D, 0x81, 0x02,
    0x0A, 0x54, 0x04, 0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x01, 0x55, 0x0D, 0x81, 0x02,
    0x0A, 0x55, 0x04, 0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x01, 0x55, 0x0D, 0x81, 0x02,
    0xC0, 0xC0
};
#pragma pack(push, 1)
typedef struct { UCHAR Id, Conexion, Avisos, Energia, Estado; ULONG Cada; USHORT Cambio; SHORT Max, Min; } GI_AJUSTES;
typedef struct { UCHAR Id, Estado, Porque; SHORT V[3]; } GI_MEDIDA;
#pragma pack(pop)
C_ASSERT(sizeof(GI_AJUSTES) == 15 && sizeof(GI_MEDIDA) == 9);

/* Visto el 29 y el 30-dic: a veces Windows pide el primer informe del sensor, no le llega en 5 s (0x80070079) y lo deja sin arrancar hasta reiniciar.
 * Por eso no se le ensena hasta que el ADSP ha acabado con sus ficheros, y no se le manda nada en ese momento.  Si a los 9 s Windows no lo ha configurado,
 * se quita y se vuelve a poner, hasta tres veces. */
static WDFDEVICE g_Disp; static BOOLEAN g_SensQuieto;
typedef struct { volatile LONG Pide, Pone; LONGLONG T; ULONG Veces; } VIGIA;
static VIGIA g_GiV, g_LuV;
static BOOLEAN Vigila(VIGIA *V, BOOLEAN Va, PCSTR Que)          /* cada segundo.  TRUE: hay que quitarlo y volver a ponerlo */
{
    if (!Va || !V->T || Ahora() - V->T < 9 * g_Frec) return FALSE;
    V->T = 0;
    Log("%s: Windows lo ha leido %d veces y configurado %d", Que, V->Pide, V->Pone);
    if (V->Pone || V->Veces >= 3) return FALSE;
    V->Veces++; Log("%s: Windows no lo ha arrancado; se vuelve a poner (%u)", Que, V->Veces);
    return TRUE;
}
static VHFHANDLE g_Vhf; static BOOLEAN g_VhfVa; static KSPIN_LOCK g_GiLlave;
static struct { UCHAR Avisos, Energia; ULONG Cada; USHORT Cambio; SHORT V[3]; ULONG Dichos; } g_Gi = { 1, 2, 100, 0, { 0, 0, -1000 }, 0 };

static VOID GiPide(PVOID C, VHFOPERATIONHANDLE Op, PVOID X, PHID_XFER_PACKET P)
{
    NTSTATUS st = STATUS_INVALID_PARAMETER; KIRQL q;
    UNREFERENCED_PARAMETER(C); UNREFERENCED_PARAMETER(X);
    InterlockedIncrement(&g_GiV.Pide);
    if (P->reportId == GI_INFORME && P->reportBufferLen >= sizeof(GI_AJUSTES)) {
        GI_AJUSTES *r = (GI_AJUSTES *)P->reportBuffer;
        KeAcquireSpinLock(&g_GiLlave, &q);
        r->Id = GI_INFORME; r->Conexion = 1; r->Avisos = g_Gi.Avisos; r->Energia = g_Gi.Energia; r->Estado = 2; r->Cada = g_Gi.Cada; r->Cambio = g_Gi.Cambio; r->Max = 4000; r->Min = -4000;
        KeReleaseSpinLock(&g_GiLlave, q);
        st = STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(Op, st);
}
static VOID GiPone(PVOID C, VHFOPERATIONHANDLE Op, PVOID X, PHID_XFER_PACKET P)
{
    NTSTATUS st = STATUS_INVALID_PARAMETER; KIRQL q;
    UNREFERENCED_PARAMETER(C); UNREFERENCED_PARAMETER(X);
    InterlockedIncrement(&g_GiV.Pone);
    if (P->reportId == GI_INFORME && P->reportBufferLen >= sizeof(GI_AJUSTES)) {
        const GI_AJUSTES *r = (const GI_AJUSTES *)P->reportBuffer;
        KeAcquireSpinLock(&g_GiLlave, &q);
        if (r->Avisos >= 1 && r->Avisos <= 6) g_Gi.Avisos = r->Avisos;
        if (r->Energia >= 1 && r->Energia <= 6) g_Gi.Energia = r->Energia;
        if (r->Cada) g_Gi.Cada = r->Cada;
        g_Gi.Cambio = r->Cambio;
        KeReleaseSpinLock(&g_GiLlave, q);
        st = STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(Op, st);
    KeSetEvent(&g_Algo, 0, FALSE);
}
static VOID GiMide(PVOID C, VHFOPERATIONHANDLE Op, PVOID X, PHID_XFER_PACKET P)
{
    NTSTATUS st = STATUS_INVALID_PARAMETER; KIRQL q;
    UNREFERENCED_PARAMETER(C); UNREFERENCED_PARAMETER(X);
    if (P->reportId == GI_INFORME && P->reportBufferLen >= sizeof(GI_MEDIDA)) {
        GI_MEDIDA *r = (GI_MEDIDA *)P->reportBuffer;
        KeAcquireSpinLock(&g_GiLlave, &q);
        r->Id = GI_INFORME; r->Estado = 2; r->Porque = 5; RtlCopyMemory(r->V, g_Gi.V, 6);
        KeReleaseSpinLock(&g_GiLlave, q);
        st = STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(Op, st);
}
static VOID GiCrear(WDFDEVICE D)        /* al dar de alta el dispositivo; si falla, no hay giro pero lo demas sigue */
{
    VHF_CONFIG c; NTSTATUS st;
    VHF_CONFIG_INIT(&c, WdfDeviceWdmGetDeviceObject(D), sizeof(g_GiDesc), (PUCHAR)g_GiDesc);
    c.EvtVhfAsyncOperationGetFeature = GiPide; c.EvtVhfAsyncOperationSetFeature = GiPone; c.EvtVhfAsyncOperationGetInputReport = GiMide;
    c.VendorID = 0x0C62; c.ProductID = 0x0270; c.VersionNumber = 1;
    st = VhfCreate(&c, &g_Vhf);
    if (!NT_SUCCESS(st)) { g_Vhf = NULL; Log("giro: no se puede crear el sensor (%08X)", st); }
}
static VOID GiQuitar(VOID) { if (g_Vhf) { VhfDelete(g_Vhf, TRUE); g_Vhf = NULL; g_VhfVa = FALSE; } }
/* Medidas en el orden y signo de Windows */
static VOID GiMedida(const SHORT V[3])
{
    GI_MEDIDA r; HID_XFER_PACKET p; KIRQL q;
    KeAcquireSpinLock(&g_GiLlave, &q); RtlCopyMemory(g_Gi.V, V, 6); KeReleaseSpinLock(&g_GiLlave, q);
    if (!g_Vhf) return;
    if (!g_VhfVa) { NTSTATUS st; if (!g_SensQuieto) return; g_GiV.Pide = g_GiV.Pone = 0; g_GiV.T = Ahora(); st = VhfStart(g_Vhf); g_VhfVa = NT_SUCCESS(st); Log("giro: sensor para Windows: %08X", st); if (!g_VhfVa) GiQuitar(); return; }
    r.Id = GI_INFORME; r.Estado = 2; r.Porque = 4; RtlCopyMemory(r.V, V, 6);
    p.reportId = GI_INFORME; p.reportBuffer = (PUCHAR)&r; p.reportBufferLen = sizeof(r);
    VhfReadReportSubmit(g_Vhf, &p);
}
static BOOLEAN GiQuiere(ULONG *Cada)    /* quiere Windows medidas ahora?  Antes de ensenarle el sensor, si, para saber que va */
{
    KIRQL q; BOOLEAN si;
    if (!g_VhfVa) { *Cada = 100; return TRUE; }
    KeAcquireSpinLock(&g_GiLlave, &q);
    si = g_Gi.Energia == 2 && (g_Gi.Avisos == 2 || g_Gi.Avisos == 3 || g_Gi.Avisos == 5 || g_Gi.Avisos == 6); *Cada = g_Gi.Cada;
    KeReleaseSpinLock(&g_GiLlave, q);
    return si;
}
