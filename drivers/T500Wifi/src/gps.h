/*
 * gps.h - T500Wifi: la posicion.  El receptor de satelites es del modem, que ya esta en marcha para el Wi-Fi y ofrece el servicio 16 (LOC).  Lo incluye nucleo.c.
 * Fase 1, solo prueba: Parameters\Gps = segundos; si ya estaba en marcha, la para.  Se le pregunta como esta, se le da la hora y se le pide la posicion cada segundo.  No se espera nunca
 * una respuesta parados: el Wi-Fi va en el mismo hilo.
 * La posicion exacta NO va al registro (T500Wifi.log se comparte): se deja en Parameters (GpsLat, GpsLon, en diezmillonesimas de grado) y PROBAR-GPS la borra.
 * Datos de los mensajes: documentacion de libqmi (qmi-service-loc.json)
 */
#pragma once
#define P_GPS 0x4004u
enum { GPS_AVISOS, GPS_MODO_MODEM, GPS_BLOQUEO, GPS_ABRIR, GPS_SOLO, GPS_HORA, GPS_EMPEZAR, GPS_EN_MARCHA };
static struct {
    BOOLEAN Va, Espera, Fijado; ULONG Paso, Puerto, Modem, Desde, Mando, Dura, Dicho, DichoSat, Avisos, Vistos, Seguidos, Mejor; USHORT Num, Orden;
} g_Gps;

static ULONG GpsServicio(ULONG S) { for (ULONG i = 0; i < g_ServN && i < ARRAYSIZE(g_Serv); i++) if (g_Serv[i].Servicio == S) return g_Serv[i].Puerto; return 0; }
/* En el nucleo de Windows no se usan decimales: se sacan de los bits */
static LONG GpsMil(ULONG B)                     /* float -> milesimas */
{
    const ULONG e = (B >> 23) & 255; ULONG64 m = ((B & 0x7FFFFF) | 0x800000) * 1000ull;
    if (!e || e > 150) return 0;                /* cero, o de 16 millones para arriba: no nos llega nada asi */
    m = 150 - e >= 64 ? 0 : m >> (150 - e);
    if (m > 0x7FFFFFFF) m = 0x7FFFFFFF;
    return B >> 31 ? -(LONG)m : (LONG)m;
}
static LONG GpsGrados(const UCHAR *P)           /* double -> diezmillonesimas de grado */
{
    ULONG64 b, m; ULONG e;
    RtlCopyMemory(&b, P, 8);
    e = (ULONG)(b >> 52) & 2047; m = (((b & 0xFFFFFFFFFFFFFull) | 0x10000000000000ull) >> 13) * 10000000ull;
    if (e > 1030) return 0;                     /* de 256 grados para arriba */
    m = 1062 - e >= 64 ? 0 : m >> (1062 - e);
    return b >> 63 ? -(LONG)m : (LONG)m;
}
static VOID GpsManda(ULONG Puerto, USHORT Orden, UCHAR *M, ULONG N)
{
    if (!++g_Gps.Num) g_Gps.Num = 1;
    M[0] = 0; RtlCopyMemory(M + 1, &g_Gps.Num, 2); RtlCopyMemory(M + 3, &Orden, 2); M[5] = (UCHAR)(N - 7); M[6] = (UCHAR)((N - 7) >> 8);
    g_Gps.Orden = Orden; g_Gps.Espera = TRUE; g_Gps.Mando = Ms();
    if (!QMandar(P_GPS, Puerto, M, N)) { Log("GPS: no se puede mandar la orden %X", Orden); g_Gps.Espera = FALSE; }
}
static ULONG GpsPonHora(UCHAR *M)
{
    LARGE_INTEGER t; ULONG64 ms;
    KeQuerySystemTime(&t);
    ms = (ULONG64)t.QuadPart / 10000 - 11644473600000ull;       /* de 1601 a 1970 */
    return Pon32(M, Pon(M, 7, 1, &ms, 8), 2, 5000);              /* con 5 s de duda */
}
static VOID GpsEmpezar(ULONG Segundos)
{
    if (g_Gps.Va) return;
    RtlZeroMemory(&g_Gps, sizeof(g_Gps));
    g_Gps.Puerto = GpsServicio(16); g_Gps.Modem = GpsServicio(2);
    ParamPon(L"GpsSats", 0); ParamPon(L"GpsVistos", 0); ParamPon(L"GpsDuda", 0); ParamPon(L"GpsSegundos", 0);
    if (!g_Gps.Puerto) { Log("GPS: el modem no ofrece la posicion"); ParamPon(L"GpsEstado", 9); return; }
    g_Gps.Va = TRUE; g_Gps.Desde = Ms(); g_Gps.Dura = min(Segundos, 3600) * 1000;
    ParamPon(L"GpsEstado", 1);
    Log("GPS: a probar, %u s (posicion en el puerto %X, modem en el %X)", g_Gps.Dura / 1000, g_Gps.Puerto, g_Gps.Modem);
}
static VOID GpsFin(ULONG Estado)
{
    UCHAR m[16];
    if (!g_Gps.Va) return;
    if (g_Gps.Paso > GPS_EMPEZAR) GpsManda(g_Gps.Puerto, 0x23, m, Pon8(m, 7, 1, 1));
    g_Gps.Va = FALSE; ParamPon(L"GpsEstado", Estado);
    Log("GPS: parado a los %u s, %s; %u avisos", (Ms() - g_Gps.Desde) / 1000, g_Gps.Fijado ? "con posicion" : "sin posicion", g_Gps.Avisos);
}
static VOID GpsSatelites(const PAQ *P)
{
    ULONG n, sis[8] = { 0 }; const UCHAR *c = Campo(P, 0x10, &n); CHAR s[200]; size_t o = 0;
    if (!c || !n) return;
    g_Gps.Vistos = g_Gps.Seguidos = g_Gps.Mejor = 0; s[0] = 0;
    for (ULONG i = 0; i < c[0] && 1 + 28 * (i + 1) <= n; i++) {          /* que vale, sistema, numero, salud, estado, datos, altura, rumbo, fuerza */
        const UCHAR *q = c + 1 + 28 * i; const LONG f = L32(q) & 0x80 ? GpsMil(L32(q + 24)) / 1000 : 0;
        g_Gps.Vistos++; if (L32(q + 11) == 2) g_Gps.Seguidos++;
        if (f > (LONG)g_Gps.Mejor) g_Gps.Mejor = (ULONG)f;
        if (f > 0) { sis[L32(q + 4) & 7]++; if (o < sizeof(s) - 12) { (VOID)RtlStringCbPrintfA(s + o, sizeof(s) - o, " %u:%d", L16(q + 8), f); while (s[o]) o++; } }
    }
    if (Ms() - g_Gps.DichoSat < 5000) return;
    g_Gps.DichoSat = Ms();
    ParamPon(L"GpsVistos", g_Gps.Vistos); ParamPon(L"GpsSats", g_Gps.Seguidos); ParamPon(L"GpsFuerza", g_Gps.Mejor);
    Log("GPS: %u satelites, %u seguidos, el mejor a %u dB; con senal: GPS %u, Galileo %u, SBAS %u, BeiDou %u, GLONASS %u;%s", g_Gps.Vistos, g_Gps.Seguidos, g_Gps.Mejor, sis[1], sis[2], sis[3], sis[4], sis[5], s);
}
static VOID GpsPosicion(const PAQ *P)
{
    ULONG n, est = 99, tec = 0, duda = 0, usados = 0; const UCHAR *la, *lo, *c;
    Campo32(P, 1, &est); Campo32(P, 0x23, &tec);
    if ((c = Campo(P, 0x12, &n)) != NULL && n == 4) duda = (ULONG)GpsMil(L32(c)) / 1000;
    if ((c = Campo(P, 0x2C, &n)) != NULL && n) usados = c[0];
    la = Campo(P, 0x10, &n); if (la && n != 8) la = NULL;
    lo = Campo(P, 0x11, &n); if (lo && n != 8) lo = NULL;
    if (est == 0 && la && lo) {
        if (!g_Gps.Fijado) { g_Gps.Fijado = TRUE; ParamPon(L"GpsSegundos", (Ms() - g_Gps.Desde) / 1000); Log("GPS: HAY POSICION a los %u s", (Ms() - g_Gps.Desde) / 1000); g_Gps.Dicho = 0; }
        ParamPon(L"GpsLat", (ULONG)GpsGrados(la)); ParamPon(L"GpsLon", (ULONG)GpsGrados(lo)); ParamPon(L"GpsDuda", duda); ParamPon(L"GpsUsados", usados); ParamPon(L"GpsEstado", 2);
    }
    if (g_Gps.Dicho && Ms() - g_Gps.Dicho < 5000) return;
    g_Gps.Dicho = Ms() | 1;
    Log("GPS: aviso de posicion: estado %u, %s, duda de %u m, con %u satelites, tecnica %X", est, la && lo ? "con coordenadas" : "sin coordenadas", duda, usados, tec);
}
static VOID GpsLlega(const PAQ *P)
{
    ULONG orden, n, v = 0; const UCHAR *c;
    if (P->N < 7) return;
    orden = L16(P->D + 3);
    if (P->D[0] == 2) {
        LONG e = -1;
        if (L16(P->D + 1) != g_Gps.Num) return;
        if ((c = Campo(P, 2, &n)) != NULL && n >= 4) e = L16(c) ? (LONG)L16(c + 2) : 0;
        Log("GPS: orden %X: %d", orden, e);
        if (orden == 0x2D && (c = Campo(P, 1, &n)) != NULL && n) Log("GPS: modo del modem: %u (0 en marcha, 1 bajo consumo, 2 pruebas, 3 desconectado)", c[0]);
        g_Gps.Espera = FALSE;
        if (orden == 0x22 && e) GpsFin(8);
        return;
    }
    if (P->D[0] != 4) return;
    g_Gps.Avisos++;
    switch (orden) {
    case 0x24: GpsPosicion(P); return;
    case 0x25: GpsSatelites(P); return;
    case 0x26: return;
    case 0x28: Log("GPS: pide la hora"); if (g_Gps.Va && !g_Gps.Espera) { UCHAR m[64]; GpsManda(g_Gps.Puerto, 0x38, m, GpsPonHora(m)); } return;
    case 0x29: Log("GPS: pide las orbitas de los proximos dias (sin ellas tarda mas)"); return;
    case 0x2A: Log("GPS: pide una posicion aproximada"); return;
    case 0x2B: Campo32(P, 1, &v); Log("GPS: receptor %s", v == 1 ? "encendido" : v == 2 ? "apagado" : "?"); return;
    case 0x2C: Campo32(P, 1, &v); Log("GPS: sesion %s", v == 1 ? "empezada" : v == 2 ? "acabada" : "?"); return;
    case 0x3B: Campo32(P, 0x10, &v); Log("GPS: bloqueo %u (1 = sin bloqueo)", v); return;
    default: Campo32(P, 1, &v); Log("GPS: aviso %X, estado %u", orden, v); return;
    }
}
/* En cada vuelta del hilo */
static VOID GpsVuelta(VOID)
{
    UCHAR m[64]; ULONG o; ULONG64 av;
    if (!g_Gps.Va) return;
    if (Ms() - g_Gps.Desde > g_Gps.Dura) { GpsFin(g_Gps.Fijado ? 3 : 4); return; }
    if (g_Gps.Paso >= GPS_EN_MARCHA) return;
    if (g_Gps.Espera) { if (Ms() - g_Gps.Mando < 3000) return; Log("GPS: la orden %X no tiene respuesta", g_Gps.Orden); g_Gps.Espera = FALSE; }
    switch (g_Gps.Paso++) {
    case GPS_AVISOS: av = 0x1F3; GpsManda(g_Gps.Puerto, 0x21, m, Pon(m, 7, 1, &av, 8)); break;    /* posicion, satelites, lo que pide, receptor y sesion */
    case GPS_MODO_MODEM: if (g_Gps.Modem) GpsManda(g_Gps.Modem, 0x2D, m, 7); break;
    case GPS_BLOQUEO: GpsManda(g_Gps.Puerto, 0x3B, m, 7); break;
    case GPS_ABRIR: GpsManda(g_Gps.Puerto, 0x3A, m, Pon32(m, 7, 1, 1)); break;
    case GPS_SOLO: GpsManda(g_Gps.Puerto, 0x4A, m, Pon32(m, 7, 1, 4)); break;                     /* sin ayuda de la red movil: no hay */
    case GPS_HORA: GpsManda(g_Gps.Puerto, 0x38, m, GpsPonHora(m)); break;
    case GPS_EMPEZAR:                            /* sesion 1, seguido, lo mas preciso, con avisos intermedios, cada segundo */
        o = Pon8(m, 7, 1, 1); o = Pon32(m, o, 0x10, 1); o = Pon32(m, o, 0x11, 3); o = Pon32(m, o, 0x12, 1); o = Pon32(m, o, 0x13, 1000);
        GpsManda(g_Gps.Puerto, 0x22, m, o); break;
    }
}
