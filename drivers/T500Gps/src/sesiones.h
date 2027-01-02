/*
 * sesiones.h - T500Gps: las sesiones que abre Windows y que posicion toca darle a cada una.  Sin nada de WDF: se prueba en un PC (prueba/).
 * Reglas: learn.microsoft.com, GNSS driver design guide.  Una sesion por clase; cada peticion de posicion se contesta una vez, cuando hay algo nuevo.
 * Los decimales se copian en bits: en el nucleo no se hacen cuentas con ellos.
 */
#pragma once
enum { S_UNA, S_SEGUIDO, S_ULTIMA, S_CLASES };
typedef struct { BOOLEAN Va, Nueva, Fallo; ULONG Id, Exacta, Cada, Desde, Dada; PVOID Dueno; } SESION;      /* Exacta en m, Cada en ms */
static SESION g_Ses[S_CLASES];
static T500GPS_DATO g_Dato; static BOOLEAN g_HayDato; static ULONG g_DatoEs, g_Primera;     /* cuando llego, y la primera desde que se encendio */

#define NAN64 0x7FF8000000000000ull
static ULONG64 Doble(ULONG F)                   /* float -> double, en bits */
{
    const ULONG64 s = (ULONG64)(F >> 31) << 63; const ULONG e = (F >> 23) & 255; const ULONG64 m = F & 0x7FFFFF;
    if (!e) return s;                           /* cero, y los tan pequenos que da igual */
    if (e == 255) return NAN64;
    return s | ((ULONG64)(e + 896) << 52) | (m << 29);
}
static ULONG Entero(ULONG F)                    /* float positivo -> entero, hacia arriba */
{
    const ULONG e = (F >> 23) & 255; ULONG64 m = (F & 0x7FFFFF) | 0x800000;
    if (F >> 31 || !e) return 0;
    if (e >= 158) return 0x7FFFFFFF;
    if (e >= 150) return (ULONG)(m << (e - 150));
    return 150 - e > 24 ? 1 : (ULONG)((m + ((1ull << (150 - e)) - 1)) >> (150 - e));
}
/* Windows la quiere con el 95 % de confianza y el receptor la da con menos (63 o 68 %): para un error circular, 1,73 veces mas */
static ULONG DudaM(VOID) { const ULONG m = Entero(g_Dato.Duda); return !(g_Dato.Vale & TG_DUDA) ? 0 : g_Dato.Confianza && g_Dato.Confianza < 90 && m < 1000000 ? (m * 173 + 99) / 100 : m; }

static LONG SesClase(ULONG Tipo) { return Tipo == GNSS_FixSession_SingleShot ? S_UNA : Tipo == GNSS_FixSession_ContinuousTracking ? S_SEGUIDO : Tipo == GNSS_FixSession_LKG ? S_ULTIMA : -1; }
static LONG SesDe(ULONG Id) { for (LONG i = 0; i < S_CLASES; i++) if (g_Ses[i].Va && g_Ses[i].Id == Id) return i; return -1; }
static BOOLEAN SesEncendido(VOID) { return g_Ses[S_UNA].Va || g_Ses[S_SEGUIDO].Va; }      /* la ultima conocida no necesita satelites */
static VOID SesPon(SESION *S, const GNSS_FIXSESSION_PARAM *P) { S->Exacta = P->HorizontalAccuracy; S->Cada = P->SessionType == GNSS_FixSession_ContinuousTracking ? min(P->ContinuousParam.PreferredInterval, 86400u) * 1000 : 0; }

static NTSTATUS SesEmpezar(const GNSS_FIXSESSION_PARAM *P, PVOID Dueno, ULONG Ahora)
{
    const LONG i = SesClase(P->SessionType); SESION *s;
    if (i < 0) return STATUS_NOT_SUPPORTED;
    s = &g_Ses[i];
    if (s->Va || SesDe(P->FixSessionID) >= 0) return STATUS_DEVICE_BUSY;
    if (!SesEncendido() && i != S_ULTIMA) g_Primera = 0;
    RtlZeroMemory(s, sizeof(*s)); SesPon(s, P);
    s->Va = TRUE; s->Id = P->FixSessionID; s->Desde = Ahora; s->Dueno = Dueno; s->Nueva = i == S_ULTIMA;
    return STATUS_SUCCESS;
}
static NTSTATUS SesCambiar(const GNSS_FIXSESSION_PARAM *P)
{
    const LONG i = SesDe(P->FixSessionID);
    if (i < 0 || i != SesClase(P->SessionType)) return STATUS_INVALID_DEVICE_STATE;
    SesPon(&g_Ses[i], P);
    return STATUS_SUCCESS;
}
/* Ha llegado una posicion */
static VOID SesLlega(const T500GPS_DATO *D, ULONG Ahora)
{
    RtlCopyMemory(&g_Dato, D, sizeof(g_Dato)); if (g_Dato.N > ARRAYSIZE(g_Dato.Sat)) g_Dato.N = ARRAYSIZE(g_Dato.Sat);
    g_HayDato = TRUE; g_DatoEs = Ahora;
    if (!g_Primera) g_Primera = NoCero(Ahora);
    if (g_Ses[S_UNA].Va) g_Ses[S_UNA].Nueva = TRUE;
    /* medio segundo de margen: llegan una por segundo y no siempre a la misma hora */
    if (g_Ses[S_SEGUIDO].Va && D->Final && (!g_Ses[S_SEGUIDO].Dada || Ahora - g_Ses[S_SEGUIDO].Dada + 500 >= g_Ses[S_SEGUIDO].Cada)) { g_Ses[S_SEGUIDO].Nueva = TRUE; g_Ses[S_SEGUIDO].Fallo = FALSE; }
}
/* Cada segundo.  TRUE: hay que decirle a alguien que no hay posicion (15 s mas de lo que tocaba) */
static BOOLEAN SesReloj(ULONG Ahora)
{
    SESION *s = &g_Ses[S_SEGUIDO]; const ULONG ult = s->Dada ? s->Dada : s->Desde;
    if (!s->Va || s->Nueva || s->Fallo || Ahora - ult < s->Cada + (s->Dada ? 15000u : 120000u)) return FALSE;      /* la primera, desde cero, puede tardar */
    s->Fallo = TRUE; s->Nueva = TRUE; s->Dada = NoCero(Ahora);
    return TRUE;
}
/* Rellena el aviso para la sesion i, que tiene algo nuevo */
static VOID SesDa(LONG I, GNSS_EVENT *E, ULONG Ahora)
{
    SESION *s = &g_Ses[I]; GNSS_FIXDATA *f = &E->FixData; const BOOLEAN mal = s->Fallo || !g_HayDato; const ULONG duda = DudaM(); ULONG64 v; LONG64 t;
    RtlZeroMemory(E, sizeof(*E));
    E->Size = sizeof(*E); E->Version = GNSS_DRIVER_VERSION_5; E->EventType = GNSS_Event_FixAvailable; E->EventDataSize = sizeof(*f);
    f->Size = sizeof(*f); f->Version = GNSS_DRIVER_VERSION_5; f->FixSessionID = s->Id;
    f->BasicData.Size = sizeof(f->BasicData); f->BasicData.Version = GNSS_DRIVER_VERSION_5; f->AccuracyData.Size = sizeof(f->AccuracyData); f->AccuracyData.Version = GNSS_DRIVER_VERSION_5;
    f->SatelliteData.Size = sizeof(f->SatelliteData); f->SatelliteData.Version = GNSS_DRIVER_VERSION_5;
    s->Nueva = FALSE; if (!mal) s->Dada = NoCero(Ahora);
    if (mal) { f->FixStatus = STATUS_NOT_FOUND; f->IsFinalFix = TRUE; KeQuerySystemTime((LARGE_INTEGER *)&t); RtlCopyMemory(&f->FixTimeStamp, &t, 8); return; }
    f->FixStatus = STATUS_SUCCESS; f->FixLevelOfDetails = GNSS_FIXDETAIL_BASIC | GNSS_FIXDETAIL_ACCURACY | GNSS_FIXDETAIL_SATELLITE;
    /* la de una vez: es la buena si cumple lo pedido, o si en 15 s desde la primera no mejora bastante; hasta entonces, provisional */
    f->IsFinalFix = I != S_UNA || (g_Dato.Final && ((duda && duda <= (s->Exacta ? s->Exacta : 50)) || Ahora - g_Primera > 15000));
    if (g_Dato.Vale & TG_HORA) t = ((LONG64)g_Dato.Utc + 11644473600000ll) * 10000; else KeQuerySystemTime((LARGE_INTEGER *)&t);
    RtlCopyMemory(&f->FixTimeStamp, &t, 8);
    RtlCopyMemory(&f->BasicData.Latitude, &g_Dato.Lat, 8); RtlCopyMemory(&f->BasicData.Longitude, &g_Dato.Lon, 8);
    v = g_Dato.Vale & TG_ALTURA ? Doble(g_Dato.Altura) : NAN64; RtlCopyMemory(&f->BasicData.Altitude, &v, 8);
    v = g_Dato.Vale & TG_VELOCIDAD ? Doble(g_Dato.Velocidad) : NAN64; RtlCopyMemory(&f->BasicData.Speed, &v, 8);
    v = g_Dato.Vale & TG_RUMBO ? Doble(g_Dato.Rumbo) : NAN64; RtlCopyMemory(&f->BasicData.Heading, &v, 8);
    f->AccuracyData.HorizontalAccuracy = f->AccuracyData.HorizontalErrorMajorAxis = f->AccuracyData.HorizontalErrorMinorAxis = duda; f->AccuracyData.HorizontalConfidence = 95;
    RtlCopyMemory(&f->AccuracyData.PositionDilutionOfPrecision, &g_Dato.Pdop, 4); RtlCopyMemory(&f->AccuracyData.HorizontalDilutionOfPrecision, &g_Dato.Hdop, 4); RtlCopyMemory(&f->AccuracyData.VerticalDilutionOfPrecision, &g_Dato.Vdop, 4);
    for (ULONG i = 0; i < g_Dato.N && i < GNSS_MAXSATELLITE; i++) {
        GNSS_SATELLITEINFO *q = &f->SatelliteData.SatelliteArray[i]; const T500GPS_SATELITE *x = &g_Dato.Sat[i];
        q->SatelliteId = x->Num; q->UsedInPositiong = x->Usado != 0;
        v = Doble(x->Altura); RtlCopyMemory(&q->Elevation, &v, 8); v = Doble(x->Rumbo); RtlCopyMemory(&q->Azimuth, &v, 8); v = Doble(x->Fuerza); RtlCopyMemory(&q->SignalToNoiseRatio, &v, 8);
        f->SatelliteData.SatelliteCount++;
    }
}
