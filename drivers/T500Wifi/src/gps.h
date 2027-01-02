/*
 * gps.h - T500Wifi: la posicion.  El receptor de satelites es del modem, que ya esta en marcha para el Wi-Fi y ofrece el servicio 16 (LOC).  Lo incluye nucleo.c.
 * Lo usa T500Gps, que es el GPS que ve Windows (t500gps.h): se enciende cuando alguien pide la posicion y se apaga 5 s despues de que nadie la quiera.
 * Para pruebas, sin Windows: Parameters\Gps = segundos; si ya estaba en marcha, la para.  Se le pregunta como esta, se le da la hora y se le pide la posicion cada segundo.  No se espera nunca
 * una respuesta parados: el Wi-Fi va en el mismo hilo.
 * La posicion exacta NO va al registro (T500Wifi.log se comparte): se deja en Parameters (GpsLat, GpsLon, en diezmillonesimas de grado) y PROBAR-GPS la borra.
 * Datos de los mensajes: documentacion de libqmi (qmi-service-loc.json)
 */
#pragma once
#include "../../common/t500gps.h"
#define P_GPS 0x4004u
enum { GPS_AVISOS, GPS_MODO_MODEM, GPS_BLOQUEO, GPS_ABRIR, GPS_SOLO, GPS_HORA, GPS_SITIO, GPS_EMPEZAR, GPS_EN_MARCHA };
static struct {
    BOOLEAN Va, Espera, Fijado, Prueba; ULONG Paso, Puerto, Modem, Desde, Mando, Dura, Dicho, DichoSat, Avisos, Vistos, Seguidos, Mejor, Sesiones; USHORT Num, Orden;
} g_Gps;
static volatile LONG g_GpsQuiere, g_GpsPregunta;   /* los pone T500Gps desde su hilo: quiere posicion; pregunta si estamos */
static ULONG g_GpsSobra, g_GpsOtra; static BOOLEAN g_GpsDicho;
static T500GPS_DATO g_GpsDato;
static VOID GpsAvisa(ULONG Que, PVOID Dato);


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
static ULONG GpsPonHora(UCHAR *M);
#include "ayuda.h"
static ULONG GpsPonHora(UCHAR *M)
{
    LARGE_INTEGER t; ULONG64 ms; const BOOLEAN buena = g_AyHora != 0;
    if (buena) t.QuadPart = g_AyHora + (LONG64)KeQueryInterruptTime(); else KeQuerySystemTime(&t);       /* la de internet, si la hay */
    ms = (ULONG64)t.QuadPart / 10000 - 11644473600000ull;       /* de 1601 a 1970 */
    return Pon32(M, Pon(M, 7, 1, &ms, 8), 2, buena ? 2000 : 5000);       /* ms de duda */
}
/* Segundos = 0: para Windows, hasta que no la quiera nadie */
static VOID GpsEmpezar(ULONG Segundos)
{
    const ULONG puerto = GpsServicio(16);
    if (Segundos) { ParamPon(L"GpsSats", 0); ParamPon(L"GpsVistos", 0); ParamPon(L"GpsDuda", 0); ParamPon(L"GpsSegundos", 0); ParamPon(L"GpsEstado", puerto ? 1 : 9); }
    if (!puerto) { Log("GPS: el modem no ofrece la posicion"); return; }
    if (!g_Gps.Va) {
        RtlZeroMemory(&g_Gps, sizeof(g_Gps)); RtlZeroMemory(&g_GpsDato, sizeof(g_GpsDato));
        g_Gps.Puerto = puerto; g_Gps.Modem = GpsServicio(2); g_Gps.Va = TRUE; g_Gps.Desde = Ms();
    }
    if (Segundos) { g_Gps.Prueba = TRUE; g_Gps.Fijado = FALSE; g_Gps.Desde = Ms(); g_Gps.Dura = min(Segundos, 3600) * 1000; }
    Log("GPS: en marcha, %s (posicion en el puerto %X, modem en el %X)", Segundos ? "prueba" : "lo pide Windows", g_Gps.Puerto, g_Gps.Modem);
}
static VOID GpsFin(ULONG Estado)
{
    UCHAR m[16];
    if (!g_Gps.Va) return;
    if (g_Gps.Prueba) { g_Gps.Prueba = FALSE; ParamPon(L"GpsEstado", Estado); }
    if (g_Gps.Paso > GPS_EMPEZAR) GpsManda(g_Gps.Puerto, 0x23, m, Pon8(m, 7, 1, 1));
    g_Gps.Va = FALSE;
    if (g_AyVa) { g_AyVa = g_AySeguir = FALSE; g_AyFalta |= 1 << TA_ORBITAS; }
    Log("GPS: parado a los %u s, %s; %u avisos", (Ms() - g_Gps.Desde) / 1000, g_Gps.Fijado ? "con posicion" : "sin posicion", g_Gps.Avisos);
}
static VOID GpsSatelites(const PAQ *P)
{
    ULONG n, sis[8] = { 0 }; const UCHAR *c = Campo(P, 0x10, &n); CHAR s[200]; size_t o = 0;
    if (!c || !n) return;
    g_Gps.Vistos = g_Gps.Seguidos = g_Gps.Mejor = 0; s[0] = 0; g_GpsDato.N = 0;
    for (ULONG i = 0; i < c[0] && 1 + 28 * (i + 1) <= n; i++) {          /* que vale, sistema, numero, salud, estado, datos, altura, rumbo, fuerza */
        const UCHAR *q = c + 1 + 28 * i; const LONG f = L32(q) & 0x80 ? GpsMil(L32(q + 24)) / 1000 : 0;
        g_Gps.Vistos++; if (L32(q + 11) == 2) g_Gps.Seguidos++;
        if (g_GpsDato.N < ARRAYSIZE(g_GpsDato.Sat)) {
            T500GPS_SATELITE *x = &g_GpsDato.Sat[g_GpsDato.N++]; const ULONG v = L32(q), num = L16(q + 8);
            x->Num = L32(q + 4) == 5 && num <= 32 ? num + 64 : num; x->Usado = 0;             /* GLONASS: 65 a 96, como en la lista de los usados */
            x->Altura = v & 0x20 ? L32(q + 16) : 0; x->Rumbo = v & 0x40 ? L32(q + 20) : 0; x->Fuerza = v & 0x80 ? L32(q + 24) : 0;
        }
        if (f > (LONG)g_Gps.Mejor) g_Gps.Mejor = (ULONG)f;
        if (f > 0) { sis[L32(q + 4) & 7]++; if (o < sizeof(s) - 12) { (VOID)RtlStringCbPrintfA(s + o, sizeof(s) - o, " %u:%d", L16(q + 8), f); while (s[o]) o++; } }
    }
    if (g_Gps.DichoSat && Ms() - g_Gps.DichoSat < (g_Gps.Prueba ? 5000u : 60000u)) return;
    g_Gps.DichoSat = NoCero(Ms());
    if (g_Gps.Prueba) { ParamPon(L"GpsVistos", g_Gps.Vistos); ParamPon(L"GpsSats", g_Gps.Seguidos); ParamPon(L"GpsFuerza", g_Gps.Mejor); }
    Log("GPS: %u satelites, %u seguidos, el mejor a %u dB; con senal: GPS %u, Galileo %u, SBAS %u, BeiDou %u, GLONASS %u;%s", g_Gps.Vistos, g_Gps.Seguidos, g_Gps.Mejor, sis[1], sis[2], sis[3], sis[4], sis[5], s);
}
static ULONG GpsFloat(const PAQ *P, UCHAR Num, ULONG Bit) { ULONG v = 0; if (Campo32(P, Num, &v)) g_GpsDato.Vale |= Bit; else v = 0; return v; }
/* La posicion, para Windows */
static VOID GpsPasa(const PAQ *P, BOOLEAN Final)
{
    ULONG n; const UCHAR *c; T500GPS_DATO *d = &g_GpsDato;
    d->Tam = sizeof(*d); d->Vale = 0; d->Final = Final; d->Confianza = 0; d->Utc = 0; d->Pdop = d->Hdop = d->Vdop = 0;
    RtlCopyMemory(&d->Lat, Campo(P, 0x10, &n), 8); RtlCopyMemory(&d->Lon, Campo(P, 0x11, &n), 8);
    d->Altura = GpsFloat(P, 0x1B, TG_ALTURA); d->Velocidad = GpsFloat(P, 0x18, TG_VELOCIDAD); d->Rumbo = GpsFloat(P, 0x20, TG_RUMBO); d->Duda = GpsFloat(P, 0x12, TG_DUDA);
    if ((c = Campo(P, 0x16, &n)) != NULL && n) d->Confianza = c[0];
    if ((c = Campo(P, 0x24, &n)) != NULL && n >= 12) { d->Pdop = L32(c); d->Hdop = L32(c + 4); d->Vdop = L32(c + 8); d->Vale |= TG_DOP; }
    if ((c = Campo(P, 0x25, &n)) != NULL && n == 8) { RtlCopyMemory(&d->Utc, c, 8); d->Vale |= TG_HORA; }
    for (ULONG i = 0; i < d->N; i++) d->Sat[i].Usado = 0;
    if ((c = Campo(P, 0x2C, &n)) != NULL && n) for (ULONG k = 0; k < c[0] && 1 + 2 * (k + 1) <= n; k++) for (ULONG i = 0; i < d->N; i++) if (d->Sat[i].Num == L16(c + 1 + 2 * k)) d->Sat[i].Usado = 1;
    GpsAvisa(T500GPS_POSICION, d);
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
        if (!g_Gps.Fijado) { g_Gps.Fijado = TRUE; if (g_Gps.Prueba) ParamPon(L"GpsSegundos", (Ms() - g_Gps.Desde) / 1000); Log("GPS: HAY POSICION a los %u s", (Ms() - g_Gps.Desde) / 1000); g_Gps.Dicho = 0; }
        if (g_Gps.Prueba) { ParamPon(L"GpsLat", (ULONG)GpsGrados(la)); ParamPon(L"GpsLon", (ULONG)GpsGrados(lo)); ParamPon(L"GpsDuda", duda); ParamPon(L"GpsUsados", usados); ParamPon(L"GpsEstado", 2); }
    }
    if (la && lo && est <= 1 && g_GpsQuiere) GpsPasa(P, est == 0);
    if (g_Gps.Dicho && Ms() - g_Gps.Dicho < (g_Gps.Prueba ? 5000u : 60000u)) return;
    g_Gps.Dicho = NoCero(Ms());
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
        if (orden != g_AyOrden || e) Log("GPS: orden %X: %d", orden, e);
        if (orden == 0x2D && (c = Campo(P, 1, &n)) != NULL && n) Log("GPS: modo del modem: %u (0 en marcha, 1 bajo consumo, 2 pruebas, 3 desconectado)", c[0]);
        g_Gps.Espera = FALSE;
        if (orden == g_AyOrden && e) AyudaFallo((ULONG)e);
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
    case 0x29: AyudaPideOrbitas(P); return;
    case 0x35: case 0xA7: if (orden == g_AyOrden) AyudaSigue(P); return;
    case 0x39: Campo32(P, 1, &v); Log("GPS: posicion aproximada %s (%u)", v ? "rechazada" : "aceptada", v); return;
    case 0x2A: if (g_AySitio.Duda) g_AyFalta |= 1 << TA_SITIO; else GpsAvisa(T500GPS_PIDE, NULL); Log("GPS: pide una posicion aproximada%s", g_AySitio.Duda ? "" : ", y no hay"); return;
    case 0x2B: Campo32(P, 1, &v); Log("GPS: receptor %s", v == 1 ? "encendido" : v == 2 ? "apagado" : "?"); return;
    case 0x2C: Campo32(P, 1, &v); if (++g_Gps.Sesiones <= 4) Log("GPS: sesion %s", v == 1 ? "empezada" : v == 2 ? "acabada" : "?"); return;
    case 0x3B: Campo32(P, 0x10, &v); Log("GPS: bloqueo %u (1 = sin bloqueo)", v); return;
    default: Campo32(P, 1, &v); Log("GPS: aviso %X, estado %u", orden, v); return;
    }
}
/* ---- con T500Gps ---- */
static PCALLBACK_OBJECT g_GpsObj; static PVOID g_GpsReg;
static VOID GpsOye(PVOID C, PVOID Que, PVOID Dato)            /* en el hilo de T500Gps: solo se apunta */
{
    const ULONG q = (ULONG)(ULONG_PTR)Que;
    UNREFERENCED_PARAMETER(C);
    if (q == T500GPS_AYUDA) { AyudaOye((const T500GPS_AYUDAS *)Dato); return; }
    if (q == T500GPS_EMPEZAR) g_GpsQuiere = 1; else if (q == T500GPS_PARAR) g_GpsQuiere = 0; else if (q == T500GPS_ESTAS) g_GpsPregunta = 1; else return;
    KeSetEvent(&g_Trabajo, 0, FALSE);
}
static VOID GpsAvisa(ULONG Que, PVOID Dato) { if (g_GpsObj) ExNotifyCallback(g_GpsObj, (PVOID)(ULONG_PTR)Que, Dato); }
static VOID GpsAbrir(VOID)
{
    UNICODE_STRING n = RTL_CONSTANT_STRING(T500GPS_OBJETO); OBJECT_ATTRIBUTES oa;
    g_GpsQuiere = g_GpsPregunta = 0; g_GpsDicho = FALSE;
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_PERMANENT | OBJ_KERNEL_HANDLE, NULL, NULL);
    if (NT_SUCCESS(ExCreateCallback(&g_GpsObj, &oa, TRUE, TRUE))) g_GpsReg = ExRegisterCallback(g_GpsObj, GpsOye, NULL); else g_GpsObj = NULL;
}
static VOID GpsCerrar(VOID)
{
    if (g_GpsDicho) GpsAvisa(T500GPS_NO_ESTA, NULL);
    if (g_GpsReg) { ExUnregisterCallback(g_GpsReg); g_GpsReg = NULL; }
    if (g_GpsObj) { ObDereferenceObject(g_GpsObj); g_GpsObj = NULL; }
    g_GpsDicho = FALSE; g_GpsQuiere = 0; AyudaFuera();
}
/* En cada vuelta del hilo.  Hay: la radio esta lista y el modem no se ha caido */
static VOID GpsVuelta(BOOLEAN Hay)
{
    UCHAR m[64]; ULONG o; ULONG64 av;
    if (!Hay) { if (g_GpsDicho) { g_GpsDicho = FALSE; GpsAvisa(T500GPS_NO_ESTA, NULL); } g_Gps.Va = FALSE; AyudaOtraVez(); return; }
    AyudaCoge();
    if (!g_GpsDicho || g_GpsPregunta) { g_GpsPregunta = 0; if (GpsServicio(16)) { g_GpsDicho = TRUE; GpsAvisa(T500GPS_LISTO, NULL); } }
    if (g_Gps.Prueba && Ms() - g_Gps.Desde > g_Gps.Dura) { if (g_GpsQuiere) { g_Gps.Prueba = FALSE; ParamPon(L"GpsEstado", g_Gps.Fijado ? 3 : 4); } else GpsFin(g_Gps.Fijado ? 3 : 4); }
    if (g_GpsQuiere) { g_GpsSobra = 0; if (!g_Gps.Va && (!g_GpsOtra || Ms() - g_GpsOtra > 10000)) { g_GpsOtra = NoCero(Ms()); GpsEmpezar(0); } }
    else { g_GpsOtra = 0; if (g_Gps.Va && !g_Gps.Prueba) { if (!g_GpsSobra) g_GpsSobra = NoCero(Ms()); else if (Ms() - g_GpsSobra > 5000) { g_GpsSobra = 0; GpsFin(0); } } }
    if (!g_Gps.Va) return;
    if (g_Gps.Espera) { if (Ms() - g_Gps.Mando < 3000) return; Log("GPS: la orden %X no tiene respuesta", g_Gps.Orden); g_Gps.Espera = FALSE; if (g_Gps.Orden == g_AyOrden) AyudaFallo(99); }
    if (g_Gps.Paso >= GPS_EN_MARCHA) { AyudaVuelta(); return; }
    switch (g_Gps.Paso++) {
    case GPS_AVISOS: av = 0x1F3; GpsManda(g_Gps.Puerto, 0x21, m, Pon(m, 7, 1, &av, 8)); break;    /* posicion, satelites, lo que pide, receptor y sesion */
    case GPS_MODO_MODEM: if (g_Gps.Modem) GpsManda(g_Gps.Modem, 0x2D, m, 7); break;
    case GPS_BLOQUEO: GpsManda(g_Gps.Puerto, 0x3B, m, 7); break;
    case GPS_ABRIR: GpsManda(g_Gps.Puerto, 0x3A, m, Pon32(m, 7, 1, 1)); break;
    case GPS_SOLO: GpsManda(g_Gps.Puerto, 0x4A, m, Pon32(m, 7, 1, 4)); break;                     /* sin ayuda de la red movil: no hay */
    case GPS_HORA: g_AyFalta &= ~(1u << TA_HORA); GpsManda(g_Gps.Puerto, 0x38, m, GpsPonHora(m)); break;
    case GPS_SITIO: if (g_AyFalta & 1 << TA_SITIO) AyudaSitio(); break;
    case GPS_EMPEZAR:                            /* sesion 1, seguido, lo mas preciso, con avisos intermedios, cada segundo */
        o = Pon8(m, 7, 1, 1); o = Pon32(m, o, 0x10, 1); o = Pon32(m, o, 0x11, 3); o = Pon32(m, o, 0x12, 1); o = Pon32(m, o, 0x13, 1000);
        GpsManda(g_Gps.Puerto, 0x22, m, o); break;
    }
}
