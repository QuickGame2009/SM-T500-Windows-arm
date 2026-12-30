/*
 * luz.h - T500Dsp: ensenar el sensor de luz a Windows, como otro sensor HID (VHF).  Con el, Windows ajusta el brillo solo.  Lo incluye dsp.c, detras de giro.h.
 * No se le ensena hasta que da la primera medida: sin medidas de verdad, Windows creeria que esta a oscuras.  Decimas de lux.
 */
#pragma once
static const UCHAR g_LuDesc[] = {
    0x05, 0x20, 0x09, 0x01, 0xA1, 0x01, 0x85, GI_INFORME, 0x05, 0x20, 0x09, 0x41, 0xA1, 0x00,      /* sensores: luz ambiente */
    0x0A, 0x09, 0x03, 0x15, 0x01, 0x25, 0x03, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x30, 0x31, 0x32), 0xB1, 0x00, 0xC0,
    0x0A, 0x16, 0x03, 0x15, 0x01, 0x25, 0x06, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x40, 0x41, 0x42), ENUM3(0x43, 0x44, 0x45), 0xB1, 0x00, 0xC0,
    0x0A, 0x19, 0x03, 0x15, 0x01, 0x25, 0x06, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x50, 0x51, 0x52), ENUM3(0x53, 0x54, 0x55), 0xB1, 0x00, 0xC0,
    0x0A, 0x01, 0x02, 0x15, 0x01, 0x25, 0x07, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x00, 0x01, 0x02), ENUM3(0x03, 0x04, 0x05), 0x0A, 0x06, 0x08, 0xB1, 0x00, 0xC0,
    0x0A, 0x0E, 0x03, 0x15, 0x00, 0x27, 0xFF, 0xFF, 0xFF, 0x7F, 0x75, 0x20, 0x95, 0x01, 0x55, 0x00, 0xB1, 0x02,        /* cada cuantos ms */
    0x0A, 0xD1, 0xE4, 0x15, 0x00, 0x27, 0x10, 0x27, 0x00, 0x00, 0x75, 0x10, 0x95, 0x01, 0x55, 0x0E, 0xB1, 0x02,        /* cuanto tiene que cambiar, en centesimas de por ciento */
    0x0A, 0xD1, 0x24, 0x15, 0x00, 0x27, 0xFF, 0xFF, 0xFF, 0x7F, 0x75, 0x20, 0x95, 0x01, 0x55, 0x0F, 0xB1, 0x02,        /* maximo */
    0x0A, 0xD1, 0x34, 0x15, 0x00, 0x27, 0xFF, 0xFF, 0xFF, 0x7F, 0x75, 0x20, 0x95, 0x01, 0x55, 0x0F, 0xB1, 0x02,        /* minimo */
    0x0A, 0x01, 0x02, 0x15, 0x01, 0x25, 0x07, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x00, 0x01, 0x02), ENUM3(0x03, 0x04, 0x05), 0x0A, 0x06, 0x08, 0x81, 0x00, 0xC0,
    0x0A, 0x02, 0x02, 0x15, 0x01, 0x25, 0x06, 0x75, 0x08, 0x95, 0x01, 0xA1, 0x02, ENUM3(0x10, 0x11, 0x12), ENUM3(0x13, 0x14, 0x15), 0x81, 0x00, 0xC0,
    0x0A, 0xD1, 0x04, 0x15, 0x00, 0x27, 0xFF, 0xFF, 0xFF, 0x7F, 0x75, 0x20, 0x95, 0x01, 0x55, 0x0F, 0x81, 0x02,        /* la luz */
    0xC0, 0xC0
};
#pragma pack(push, 1)
typedef struct { UCHAR Id, Conexion, Avisos, Energia, Estado; ULONG Cada; USHORT Cambio; ULONG Max, Min; } LU_AJUSTES;
typedef struct { UCHAR Id, Estado, Porque; ULONG Lux; } LU_MEDIDA;
#pragma pack(pop)
C_ASSERT(sizeof(LU_AJUSTES) == 19 && sizeof(LU_MEDIDA) == 7);
#define LU_MAX 655350u

static VHFHANDLE g_LuVhf; static BOOLEAN g_LuVa;
static struct { UCHAR Avisos, Energia; ULONG Cada; USHORT Cambio; ULONG Lux; } g_Lu = { 1, 2, 250, 500, 0 };

static VOID LuPide(PVOID C, VHFOPERATIONHANDLE Op, PVOID X, PHID_XFER_PACKET P)
{
    NTSTATUS st = STATUS_INVALID_PARAMETER; KIRQL q;
    UNREFERENCED_PARAMETER(C); UNREFERENCED_PARAMETER(X);
    InterlockedIncrement(&g_LuV.Pide);
    if (P->reportId == GI_INFORME && P->reportBufferLen >= sizeof(LU_AJUSTES)) {
        LU_AJUSTES *r = (LU_AJUSTES *)P->reportBuffer;
        KeAcquireSpinLock(&g_GiLlave, &q);
        r->Id = GI_INFORME; r->Conexion = 1; r->Avisos = g_Lu.Avisos; r->Energia = g_Lu.Energia; r->Estado = 2; r->Cada = g_Lu.Cada; r->Cambio = g_Lu.Cambio; r->Max = LU_MAX; r->Min = 0;
        KeReleaseSpinLock(&g_GiLlave, q);
        st = STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(Op, st);
}
static VOID LuPone(PVOID C, VHFOPERATIONHANDLE Op, PVOID X, PHID_XFER_PACKET P)
{
    NTSTATUS st = STATUS_INVALID_PARAMETER; KIRQL q;
    UNREFERENCED_PARAMETER(C); UNREFERENCED_PARAMETER(X);
    InterlockedIncrement(&g_LuV.Pone);
    if (P->reportId == GI_INFORME && P->reportBufferLen >= sizeof(LU_AJUSTES)) {
        const LU_AJUSTES *r = (const LU_AJUSTES *)P->reportBuffer;
        KeAcquireSpinLock(&g_GiLlave, &q);
        if (r->Avisos >= 1 && r->Avisos <= 6) g_Lu.Avisos = r->Avisos;
        if (r->Energia >= 1 && r->Energia <= 6) g_Lu.Energia = r->Energia;
        if (r->Cada) g_Lu.Cada = r->Cada;
        g_Lu.Cambio = r->Cambio;
        KeReleaseSpinLock(&g_GiLlave, q);
        st = STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(Op, st);
    KeSetEvent(&g_Algo, 0, FALSE);
}
static VOID LuMide(PVOID C, VHFOPERATIONHANDLE Op, PVOID X, PHID_XFER_PACKET P)
{
    NTSTATUS st = STATUS_INVALID_PARAMETER; KIRQL q;
    UNREFERENCED_PARAMETER(C); UNREFERENCED_PARAMETER(X);
    if (P->reportId == GI_INFORME && P->reportBufferLen >= sizeof(LU_MEDIDA)) {
        LU_MEDIDA *r = (LU_MEDIDA *)P->reportBuffer;
        KeAcquireSpinLock(&g_GiLlave, &q);
        r->Id = GI_INFORME; r->Estado = 2; r->Porque = 5; r->Lux = g_Lu.Lux;
        KeReleaseSpinLock(&g_GiLlave, q);
        st = STATUS_SUCCESS;
    }
    VhfAsyncOperationComplete(Op, st);
}
static VOID LuCrear(WDFDEVICE D)        /* despues de GiCrear */
{
    static WCHAR cual[] = L"luz"; VHF_CONFIG c; NTSTATUS st;
    VHF_CONFIG_INIT(&c, WdfDeviceWdmGetDeviceObject(D), sizeof(g_LuDesc), (PUCHAR)g_LuDesc);
    c.EvtVhfAsyncOperationGetFeature = LuPide; c.EvtVhfAsyncOperationSetFeature = LuPone; c.EvtVhfAsyncOperationGetInputReport = LuMide;
    c.VendorID = 0x0C62; c.ProductID = 0x0271; c.VersionNumber = 1; c.InstanceID = cual; c.InstanceIDLength = sizeof(cual);
    st = VhfCreate(&c, &g_LuVhf);
    if (!NT_SUCCESS(st)) { g_LuVhf = NULL; Log("luz: no se puede crear el sensor (%08X)", st); }
}
static VOID LuQuitar(VOID) { if (g_LuVhf) { VhfDelete(g_LuVhf, TRUE); g_LuVhf = NULL; g_LuVa = FALSE; } }
static VOID LuMedida(ULONG Lux)         /* en decimas */
{
    LU_MEDIDA r; HID_XFER_PACKET p; KIRQL q;
    Lux = min(Lux, LU_MAX);
    KeAcquireSpinLock(&g_GiLlave, &q); g_Lu.Lux = Lux; KeReleaseSpinLock(&g_GiLlave, q);
    if (!g_LuVhf) return;
    if (!g_LuVa) { NTSTATUS st; if (!g_SensQuieto) return; g_LuV.Pide = g_LuV.Pone = 0; g_LuV.T = Ahora(); st = VhfStart(g_LuVhf); g_LuVa = NT_SUCCESS(st); Log("luz: sensor para Windows: %08X", st); if (!g_LuVa) LuQuitar(); return; }
    r.Id = GI_INFORME; r.Estado = 2; r.Porque = 4; r.Lux = Lux;
    p.reportId = GI_INFORME; p.reportBuffer = (PUCHAR)&r; p.reportBufferLen = sizeof(r);
    VhfReadReportSubmit(g_LuVhf, &p);
}
static BOOLEAN LuQuiere(VOID)
{
    KIRQL q; BOOLEAN si;
    if (!g_LuVa) return TRUE;
    KeAcquireSpinLock(&g_GiLlave, &q);
    si = g_Lu.Energia == 2 && (g_Lu.Avisos == 2 || g_Lu.Avisos == 3 || g_Lu.Avisos == 5 || g_Lu.Avisos == 6);
    KeReleaseSpinLock(&g_GiLlave, q);
    return si;
}
