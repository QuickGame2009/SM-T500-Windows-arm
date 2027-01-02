/* ayuda.h - T500Gps: EXPERIMENTO: que da Windows si se le pide ayuda */
#define ORB_FORMATOS (GNSS_AGNSSFORMAT_XTRA1 | GNSS_AGNSSFORMAT_XTRA2 | GNSS_AGNSSFORMAT_XTRA3 | GNSS_AGNSSFORMAT_XTRA3_1 | GNSS_AGNSSFORMAT_XTRA3_2 | GNSS_AGNSSFORMAT_XTRA_INT)
static ULONG g_Van;
static VOID AyudaPedir(VOID)
{
    static const struct { GNSS_AGNSS_REQUEST_TYPE T; ULONG F; } q[] = { { GNSS_AGNSS_PositionInjection, 0 }, { GNSS_AGNSS_TimeInjection, 0 }, { GNSS_AGNSS_BlobInjection, 8 }, { GNSS_AGNSS_BlobInjection, 16 }, { GNSS_AGNSS_BlobInjection, 32 }, { GNSS_AGNSS_BlobInjection, 64 }, { GNSS_AGNSS_BlobInjection, 2 }, { GNSS_AGNSS_BlobInjection, 1 } };
    WDFREQUEST r; GNSS_EVENT *e; size_t n; NTSTATUS st;
    if (g_Van >= ARRAYSIZE(q) || !g_Activado || !NT_SUCCESS(WdfIoQueueRetrieveNextRequest(g_Ayuda, &r))) return;
    st = WdfRequestRetrieveOutputBuffer(r, sizeof(*e), (PVOID *)&e, &n);
    Log("ayuda: se pide la clase %u, formato %X (%08X)", q[g_Van].T, q[g_Van].F, st);
    if (!NT_SUCCESS(st)) { WdfRequestComplete(r, st); return; }
    RtlZeroMemory(e, sizeof(*e)); e->Size = sizeof(*e); e->Version = GNSS_DRIVER_VERSION_5; e->EventType = GNSS_Event_RequireAgnss; e->EventDataSize = sizeof(e->AgnssRequest);
    e->AgnssRequest.Size = sizeof(e->AgnssRequest); e->AgnssRequest.Version = GNSS_DRIVER_VERSION_5; e->AgnssRequest.RequestType = q[g_Van].T; e->AgnssRequest.BlobFormat = q[g_Van].F; g_Van++;
    WdfRequestCompleteWithInformation(r, STATUS_SUCCESS, sizeof(*e));
}
static VOID AyudaLlega(const GNSS_AGNSS_INJECT *A, size_t N)
{
    Log("ayuda: llega la clase %u, estado %08X, %u bytes de %u", A->InjectionType, A->InjectionStatus, A->InjectionDataSize, (ULONG)N);
    if (A->InjectionStatus == 0 && A->InjectionType == GNSS_AGNSS_BlobInjection) { const UCHAR *b = A->BlobData.BlobData; Log("   orbitas: oui %X, version %u, formato %X, %u bytes: %02X %02X %02X %02X %02X %02X %02X %02X", A->BlobData.BlobOui, A->BlobData.BlobVersion, A->BlobData.AgnssFormat, A->BlobData.BlobSize, b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]); }
    if (A->InjectionStatus == 0 && A->InjectionType == GNSS_AGNSS_PositionInjection) Log("   sitio: hace %u s, error de %u m", A->Position.Age, A->Position.AccuracyData.HorizontalAccuracy);
}
