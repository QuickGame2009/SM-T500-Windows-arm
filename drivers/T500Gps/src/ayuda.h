/*
 * ayuda.h - T500Gps: la ayuda por internet.  Windows (lfsvc) sabe bajarse la hora, la posicion aproximada y las orbitas de los satelites para los proximos dias
 * (XTRA3, de Qualcomm): se le piden por IOCTL_GNSS_LISTEN_AGNSS y las da por IOCTL_GNSS_INJECT_AGNSS.  Se pasan a T500Wifi, que se las da al modem.
 * Sin ellas el receptor tiene que oirlas de cada satelite (30 s con buena senal).  Comprobado en GitHub: 31 KB en menos de un segundo.  Lo incluye gps.c.
 */
static const ULONG g_AyVale[TA_CLASES] = { 12 * 3600000u, 30 * 60000u, 24 * 3600000u };       /* hasta cuando no hace falta pedirla otra vez */
static struct { ULONG Pedida, Llego, Veces; } g_Ay[TA_CLASES]; static T500GPS_AYUDAS g_AyDato[TA_CLASES]; static UCHAR *g_Orb; static WDFTIMER g_RelojAy; static BOOLEAN g_RelojAyVa;
static const CHAR *const g_AyNom[TA_CLASES] = { "la hora", "la posicion aproximada", "las orbitas" };

/* Con el turno cogido: pedir lo que falte o se haya quedado viejo.  Devuelve si falta algo */
static BOOLEAN AyudaPedir(VOID)
{
    static const GNSS_AGNSS_REQUEST_TYPE tipo[TA_CLASES] = { GNSS_AGNSS_TimeInjection, GNSS_AGNSS_PositionInjection, GNSS_AGNSS_BlobInjection };
    BOOLEAN falta = FALSE; WDFREQUEST r; GNSS_EVENT *e; size_t n; NTSTATUS st;
    if (!g_Activado) return FALSE;
    for (ULONG i = 0; i < TA_CLASES; i++) {
        if (g_Ay[i].Llego && Ms() - g_Ay[i].Llego < g_AyVale[i]) continue;
        falta = TRUE;
        if (g_Ay[i].Pedida && Ms() - g_Ay[i].Pedida < 15000) continue;
        if (!NT_SUCCESS(WdfIoQueueRetrieveNextRequest(g_Ayuda, &r))) break;      /* en cuanto Windows vuelva a escuchar se sigue */
        st = WdfRequestRetrieveOutputBuffer(r, sizeof(*e), (PVOID *)&e, &n);
        if (!NT_SUCCESS(st)) { WdfRequestComplete(r, st); break; }
        RtlZeroMemory(e, sizeof(*e)); e->Size = sizeof(*e); e->Version = GNSS_DRIVER_VERSION_5; e->EventType = GNSS_Event_RequireAgnss; e->EventDataSize = sizeof(e->AgnssRequest);
        e->AgnssRequest.Size = sizeof(e->AgnssRequest); e->AgnssRequest.Version = GNSS_DRIVER_VERSION_5; e->AgnssRequest.RequestType = tipo[i]; e->AgnssRequest.BlobFormat = i == TA_ORBITAS ? GNSS_AGNSSFORMAT_XTRA3 : 0;
        g_Ay[i].Pedida = NoCero(Ms()); if (g_Ay[i].Veces++ < 5) Log("ayuda: se pide a Windows %s", g_AyNom[i]);
        WdfRequestCompleteWithInformation(r, STATUS_SUCCESS, sizeof(*e));
    }
    return falta;
}
/* Al encender, internet llega mas tarde: se insiste cada medio minuto durante un cuarto de hora; despues, cada vez que alguien quiera la posicion */
static ULONG g_AyVueltas;
static VOID EvtRelojAy(WDFTIMER T)
{
    Coge();
    if (g_RelojAyVa) { if (AyudaPedir() && g_AyVueltas++ < 30) WdfTimerStart(T, WDF_REL_TIMEOUT_IN_SEC(30)); else g_RelojAyVa = FALSE; }
    Deja();
}
static VOID AyudaSeguir(VOID) { if (AyudaPedir() && !g_RelojAyVa) { g_RelojAyVa = TRUE; g_AyVueltas = 0; WdfTimerStart(g_RelojAy, WDF_REL_TIMEOUT_IN_SEC(30)); } }

/* Windows la trae.  N: lo que ocupa de verdad */
static VOID AyudaLlega(const GNSS_AGNSS_INJECT *A, size_t N)
{
    const size_t cab = FIELD_OFFSET(GNSS_AGNSS_INJECT, BlobData.BlobData); const ULONG i = A->InjectionType == GNSS_AGNSS_TimeInjection ? TA_HORA : A->InjectionType == GNSS_AGNSS_PositionInjection ? TA_SITIO : TA_ORBITAS;
    T500GPS_AYUDAS d; UCHAR *b = NULL;
    if (A->InjectionStatus != STATUS_SUCCESS) { if (g_Ay[i].Veces < 5) Log("ayuda: Windows no tiene %s (%08X)", g_AyNom[i], A->InjectionStatus); return; }
    RtlZeroMemory(&d, sizeof(d)); d.Tam = sizeof(d); d.Clase = i;
    if (i == TA_HORA) {
        LARGE_INTEGER w, h;
        if (N < FIELD_OFFSET(GNSS_AGNSS_INJECT, Time) + sizeof(A->Time)) return;
        h.LowPart = A->Time.UtcTime.dwLowDateTime; h.HighPart = (LONG)A->Time.UtcTime.dwHighDateTime; KeQuerySystemTime(&w);
        if (h.QuadPart < 133485408000000000ll) return;                            /* antes de 2024: no vale */
        d.Hora = h.QuadPart - (LONG64)KeQueryInterruptTime();
        Log("ayuda: llega la hora, duda %u; el reloj de Windows va %d ms %s", A->Time.TimeUncertainty, (LONG)((w.QuadPart > h.QuadPart ? w.QuadPart - h.QuadPart : h.QuadPart - w.QuadPart) / 10000), w.QuadPart > h.QuadPart ? "adelantado" : "atrasado");
    } else if (i == TA_SITIO) {
        if (N < FIELD_OFFSET(GNSS_AGNSS_INJECT, Position) + sizeof(A->Position)) return;
        RtlCopyMemory(&d.Lat, &A->Position.BasicData.Latitude, 8); RtlCopyMemory(&d.Lon, &A->Position.BasicData.Longitude, 8); d.Duda = A->Position.AccuracyData.HorizontalAccuracy;
        Log("ayuda: llega la posicion aproximada, error de %u m, de hace %u s", d.Duda, A->Position.Age);
    } else {
        if (N < cab || A->BlobData.BlobSize > N - cab || A->BlobData.BlobSize < 1000 || A->BlobData.BlobSize > 512 * 1024 || A->BlobData.AgnssFormat != GNSS_AGNSSFORMAT_XTRA3) { Log("ayuda: las orbitas no valen"); return; }
        b = (UCHAR *)ExAllocatePool2(POOL_FLAG_PAGED, A->BlobData.BlobSize, 'GPST'); if (!b) return;
        RtlCopyMemory(b, A->BlobData.BlobData, A->BlobData.BlobSize); d.N = A->BlobData.BlobSize; d.Orbitas = b;
        Log("ayuda: llegan las orbitas, %u bytes", d.N);
    }
    Coge();
    if (b) { if (g_Orb) ExFreePool(g_Orb); g_Orb = b; }
    g_AyDato[i] = d; g_Ay[i].Llego = NoCero(Ms()); g_Ay[i].Veces = 0;
    AvisaCon(T500GPS_AYUDA, &d);
    Deja();
}
/* T500Wifi acaba de arrancar: lo que ya hay.  Con el turno cogido */
static VOID AyudaDar(ULONG I) { if (I < TA_CLASES && g_Ay[I].Llego) AvisaCon(T500GPS_AYUDA, &g_AyDato[I]); }
static VOID AyudaFin(VOID) { if (g_Orb) { ExFreePool(g_Orb); g_Orb = NULL; } RtlZeroMemory(g_Ay, sizeof(g_Ay)); RtlZeroMemory(g_AyDato, sizeof(g_AyDato)); }
