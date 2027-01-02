/*
 * redes.h - T500Wifi: buscar redes y conectarse a una.  Lo incluye nucleo.c.
 * Conectarse es: poner la radio en el canal, dar de alta el punto de acceso, autenticarse, asociarse, contarle a la radio lo acordado y poner las claves.
 * El saludo de cuatro pasos de WPA2 y las cuentas de WPA3 las hace Windows; aqui solo pasan sus mensajes.
 * Referencia (Linux, ISC): drivers/net/wireless/ath/ath10k/mac.c, wmi-tlv.c; IEEE 802.11
 */
#pragma once
typedef struct { UCHAR Dir[6]; BOOLEAN Hay, Baliza, Nueva; ULONG Mhz, Canal, Cuando, N; LONG Dbm; UCHAR T[1600]; UCHAR Otra[1600]; ULONG OtraN, OtraCuando; UCHAR Wps; } RED;        /* T: la ultima trama entera, desde la cabecera; Otra: la ultima de la otra clase (baliza o respuesta) */
static RED g_Red[80];
static const UCHAR g_Todos[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

/* 1 = se puede llamar; 2 = solo escuchar (radar); 3 = solo escuchar al buscar, sin radar; potencia en dBm.  Normas europeas (ETSI) */
static const struct { USHORT Mhz; UCHAR Canal, Modo, Dbm; } g_Canales[] = {
    { 2412, 1, 1, 20 }, { 2417, 2, 1, 20 }, { 2422, 3, 1, 20 }, { 2427, 4, 1, 20 }, { 2432, 5, 1, 20 }, { 2437, 6, 1, 20 }, { 2442, 7, 1, 20 }, { 2447, 8, 1, 20 }, { 2452, 9, 1, 20 },
    { 2457, 10, 1, 20 }, { 2462, 11, 1, 20 }, { 2467, 12, 1, 20 }, { 2472, 13, 1, 20 },
    { 5180, 36, 1, 20 }, { 5200, 40, 1, 20 }, { 5220, 44, 1, 20 }, { 5240, 48, 1, 20 }, { 5260, 52, 2, 20 }, { 5280, 56, 2, 20 }, { 5300, 60, 2, 20 }, { 5320, 64, 2, 20 },
    { 5500, 100, 2, 23 }, { 5520, 104, 2, 23 }, { 5540, 108, 2, 23 }, { 5560, 112, 2, 23 }, { 5580, 116, 2, 23 }, { 5600, 120, 2, 23 }, { 5620, 124, 2, 23 }, { 5640, 128, 2, 23 }, { 5660, 132, 2, 23 },
    { 5680, 136, 2, 23 }, { 5700, 140, 2, 23 },
    { 5745, 149, 3, 14 }, { 5765, 153, 3, 14 }, { 5785, 157, 3, 14 }, { 5805, 161, 3, 14 }, { 5825, 165, 3, 14 },      /* 25 mW: los usan los moviles para compartir */
};
static ULONG MhzDe(ULONG Canal) { for (ULONG i = 0; i < ARRAYSIZE(g_Canales); i++) if (g_Canales[i].Canal == Canal) return g_Canales[i].Mhz; return 0; }

static const UCHAR *Ie(const UCHAR *P, ULONG N, UCHAR Id, ULONG *Tam)
{
    ULONG o = 0;
    *Tam = 0;
    while (o + 2 <= N) { ULONG t = P[o + 1]; if (t > N - o - 2) return NULL; if (P[o] == Id) { *Tam = t; return P + o + 2; } o += 2 + t; }
    return NULL;
}

/* El campo WPS: 0 no lo lleva; 1 si; 3 ademas espera ahora mismo a alguien (le han dado al boton) */
static UCHAR WpsEstado(const UCHAR *P, ULONG N)
{
    const UCHAR *r; ULONG k;
    for (; (r = Ie(P, N, 221, &k)) != NULL; N -= (ULONG)(r + k - P), P = r + k)
        if (k >= 4 && r[0] == 0 && r[1] == 0x50 && r[2] == 0xF2 && r[3] == 4) {
            BOOLEAN espera = FALSE;
            for (ULONG o = 4; o + 4 <= k; ) { const ULONG t = (r[o] << 8) | r[o + 1], l = (r[o + 2] << 8) | r[o + 3]; if (l > k - o - 4) break; if (t == 0x1041 && l == 1 && r[o + 4]) espera = TRUE; o += 4 + l; }
            return espera ? 3 : 1;
        }
    return 0;
}
/* ---- lo que llega de gestion ---- */
static struct { volatile BOOLEAN Hay; ULONG N; UCHAR T[1600]; } g_RespT[2];
#define g_Resp g_RespT[g_Cual]
       /* autenticacion o asociacion de nuestro punto de acceso */
static UCHAR g_ApT[2][6]; static ULONG g_ApCanalT[2]; static volatile BOOLEAN g_ConectadoT[2], g_CorteT[2]; static ULONG g_CorteMotivoT[2];
#define g_Ap          g_ApT[g_Cual]
#define g_ApCanal     g_ApCanalT[g_Cual]
#define g_Conectado   g_ConectadoT[g_Cual]
#define g_Corte       g_CorteT[g_Cual]
#define g_CorteMotivo g_CorteMotivoT[g_Cual]
static UCHAR g_MacDos[6]; static BOOLEAN g_PapelAlta;                   /* la direccion de la segunda conexion; si esta dada de alta en la radio */
static const UCHAR *Yo(VOID) { return g_Cual ? g_MacDos : g_Mac; }
static ULONG DeQuien(const UCHAR *Punto) { return !memcmp(Punto, g_ApT[1], 6) ? 1 : !memcmp(Punto, g_ApT[0], 6) ? 0 : g_Cual; }
static ULONG g_Balizas;
static BOOLEAN g_PtoVa;                         /* la segunda conexion es un punto de acceso nuestro, y esta abierto (punto.h) */
static VOID DbmPon(const UCHAR *Punto, LONG Dbm) { for (ULONG i = 0; i < 2; i++) if (!memcmp(Punto, g_ApT[i], 6)) { g_DbmT[i] = Dbm; return; } }
static BOOLEAN g_ClaveParT[2];
#define g_ClavePar g_ClaveParT[g_Cual]
                    /* ya esta puesta nuestra clave: lo que salga, cifrado */
static ULONG g_OyoAlgoT[2];
#define g_OyoAlgo g_OyoAlgoT[g_Cual]
                       /* ultima vez que se oyo al punto de acceso */
static BOOLEAN g_MfpT[2];
#define g_Mfp g_MfpT[g_Cual]
                         /* gestion protegida acordada */
static VOID GestionResponder(const UCHAR *D, ULONG N);
static BOOLEAN DirectoAccion(const UCHAR *D, ULONG N, ULONG Canal);          /* directo.h */

/* El canal que dice la propia red (0 si no lo dice): una que llega muy fuerte se oye tambien desde los canales de al lado */
static ULONG CanalDicho(const UCHAR *Ies, ULONG N)
{
    ULONG k; const UCHAR *p = Ie(Ies, N, 61, &k);
    if (p && k >= 1 && MhzDe(p[0])) return p[0];
    p = Ie(Ies, N, 3, &k);
    return p && k == 1 && MhzDe(p[0]) ? p[0] : 0;
}
static VOID GestionPunto(const UCHAR *D, ULONG N, UCHAR tipo);
static BOOLEAN PuntoLlega(const UCHAR *D, ULONG N, UCHAR Tipo, ULONG Canal);    /* wdi.h */
static VOID LuegoSaQuery(const UCHAR *D, ULONG N);
static VOID GestionLlega(const UCHAR *D, ULONG N, ULONG Canal, LONG Dbm)
{
    const UCHAR tipo = N ? D[0] & 0xFC : 0;
    if (N < 24) return;
    if (tipo == 0x80 || tipo == 0x50) {         /* baliza, o respuesta a nuestra llamada */
        ULONG i, viejo = 0; RED *r;
        if (N < 36) return;
        g_Balizas++;
        for (i = 0; i < 2; i++) if (g_ConectadoT[i] && !memcmp(D + 16, g_ApT[i], 6)) g_OyoAlgoT[i] = Ms();
        for (i = 0; i < ARRAYSIZE(g_Red); i++) { if (g_Red[i].Hay && !memcmp(g_Red[i].Dir, D + 16, 6)) break; if (!g_Red[i].Hay || (g_Red[viejo].Hay && g_Red[i].Cuando < g_Red[viejo].Cuando)) viejo = i; }
        r = &g_Red[i < ARRAYSIZE(g_Red) ? i : viejo];
        {
            const ULONG dice = CanalDicho(D + 36, N - 36);
            if (dice && dice != Canal && (dice > 14) == (Canal > 14)) {
                if (i < ARRAYSIZE(g_Red) && r->Canal == dice && Ms() - r->Cuando < 10000) return;       /* ya se la ha oido bien en el suyo */
                Canal = dice;
            }
        }
        if (i < ARRAYSIZE(g_Red)) { ULONG k; const UCHAR *s = Ie(D + 36, N - 36, 0, &k); if (tipo == 0x80 && !r->Baliza && (!s || !k || !s[0])) { r->Cuando = Ms(); r->Dbm = Dbm; return; } }   /* red oculta: vale mas la respuesta, que lleva el nombre */
        if (i >= ARRAYSIZE(g_Red)) { static ULONG vistas; r->OtraN = 0; r->Wps = 0; if (vistas++ < 60) Log("802.11: aparece una red en el canal %u, %d dBm%s", Canal, Dbm, MhzDe(Canal) ? "" : " (canal desconocido)"); }
        else if (r->Baliza != (tipo == 0x80)) { RtlCopyMemory(r->Otra, r->T, r->N); r->OtraN = r->N; r->OtraCuando = r->Cuando; }
        RtlCopyMemory(r->Dir, D + 16, 6); r->Canal = Canal; r->Mhz = MhzDe(Canal); r->Dbm = Dbm; r->Cuando = Ms(); r->Baliza = tipo == 0x80;
        { ULONG o = 36; const ULONG t = min(N, sizeof(r->T)); while (o + 2 <= t && o + 2 + D[o + 1] <= t) o += 2 + D[o + 1]; r->N = o; }     /* sin dejar un campo a medias */
        RtlCopyMemory(r->T, D, r->N); r->Hay = r->Mhz != 0; r->Nueva = TRUE;
        { const UCHAR w = WpsEstado(r->T + 36, r->N - 36); static ULONG dichos; if ((w == 3) != (r->Wps == 3) && dichos++ < 40) Log("WPS: el punto %02X:..:%02X (canal %u) %s", r->Dir[0], r->Dir[5], r->Canal, w == 3 ? "ESPERA A ALGUIEN: le han dado al boton" : "ya no espera"); r->Wps = w; }
        return;
    }
    if (PuntoLlega(D, N, tipo, Canal)) return;
    if (tipo == 0xD0 && DirectoAccion(D, N, Canal)) return;
    { const ULONG antes = g_Cual; g_Cual = DeQuien(D + 10); if (!memcmp(D + 10, g_Ap, 6)) GestionPunto(D, N, tipo); g_Cual = antes; }
}
static VOID GestionPunto(const UCHAR *D, ULONG N, UCHAR tipo)          /* del punto de acceso de la conexion que toca */
{
    g_OyoAlgo = Ms();
    if (tipo == 0xB0 || tipo == 0x10 || tipo == 0x30) { if (!g_Resp.Hay) { g_Resp.N = min(N, sizeof(g_Resp.T)); RtlCopyMemory(g_Resp.T, D, g_Resp.N); g_Resp.Hay = TRUE; } }
    else if (tipo == 0xD0) LuegoSaQuery(D, N);
    else if ((tipo == 0xC0 || tipo == 0xA0) && (!(g_Mfp && g_ClavePar) || (D[1] & 0x40))) {        /* con la gestion protegida, las que vengan sin proteger pueden ser de cualquiera */
        const ULONG o = D[1] & 0x40 ? 32 : 24;  /* la radio la descifra, pero deja puestos los 8 bytes de delante */
        g_CorteMotivo = N >= o + 2 ? L16(D + o) : 0; Log("802.11: el punto de acceso nos echa (motivo %u)", g_CorteMotivo); g_Corte = TRUE; }
}
static VOID SeCorto(ULONG Por) { if (g_Conectado) { g_CorteMotivo = Por; g_Corte = TRUE; } }

/* ---- buscar ---- */
static VOID CanalPon(ULONG *P, ULONG Mhz, ULONG Centro, ULONG Modo, ULONG Marcas, ULONG Dbm)
{
    P[0] = Mhz; P[1] = Centro; P[2] = 0; P[3] = Marcas | Modo; P[4] = (2 * Dbm << 8) | (2 * Dbm << 16); P[5] = 2 * Dbm << 8;       /* en medios dB */
}
static BOOLEAN RadioPreparar(VOID)              /* una vez: pais, canales y nuestra estacion */
{
    ORDEN o; ULONG *p, n = 0;
    o = Nueva(); p = Tlv(&o, 0x51, 24); p[1] = p[2] = p[3] = 0x37; p[4] = p[5] = 0x30;     /* ETSI */
    if (!WmiMandar(&o, 0x4001)) return FALSE;
    PdevPon(0x22, 1); PdevPon(0x0A, 1);         /* claves de gestion por calidad y ancho variable, como Linux */
    PdevPon(0x2C, 1);                           /* sin red, que la radio duerma */
    PdevPon(0x30, 0); PdevPon(0x23, 0); PdevPon(0x25, 1);        /* sin rafagas, ARP sin prioridad propia, ajuste al ruido */
    for (ULONG i = 0; i < ARRAYSIZE(g_Canales); i++) if (g_Canales[i].Mhz < 5000 || g_Alto5 >= g_Canales[i].Mhz) n++;
    o = Nueva(); p = Tlv(&o, 0x4F, 4); p[0] = n;
    p = Tlv(&o, 0x12, n * 28);
    for (ULONG i = 0; i < ARRAYSIZE(g_Canales); i++) {
        if (!(g_Canales[i].Mhz < 5000 || g_Alto5 >= g_Canales[i].Mhz)) continue;
        *p++ = 24 | (0x50u << 16);
        CanalPon(p, g_Canales[i].Mhz, g_Canales[i].Mhz, g_Canales[i].Mhz < 5000 ? 1 : 0, 0x1800 | (g_Canales[i].Modo == 2 ? 0x480 : g_Canales[i].Modo == 3 ? 0x80 : 0), g_Canales[i].Dbm); p += 6;
    }
    if (!WmiMandar(&o, 0x3003)) return FALSE;
    o = Nueva(); p = Tlv(&o, 0x56, 20); p[0] = 0; p[1] = 2; p[2] = 0; PonMac(p + 3, g_Mac);
    if (!WmiMandar(&o, 0x5001)) return FALSE;
    return VdevPon(0x30, 1) /* salen tramas nativas */ && VdevPon(0x22, 1) /* una antena */ && VdevPon(0x1, 2347);
}
static UCHAR g_LlamarIe[640]; static ULONG g_LlamarIeN;       /* lo que Windows quiere anadir a la llamada (por ejemplo, el WPS) */
static struct { ULONG N; UCHAR S[32]; } g_Llamar[4]; static ULONG g_LlamarN;         /* ademas de a todas, llamar a estas (para las ocultas) */
/* Las redes se van apuntando en g_Red */
static UCHAR g_Solo[12]; static ULONG g_SoloN;                    /* si hay, solo estos canales */
static BOOLEAN BuscarEmpezar(BOOLEAN SoloEscuchar)
{
    static ULONG num; ORDEN o = Nueva(); ULONG *p, n = 0, s = 1 + min(g_LlamarN, ARRAYSIZE(g_Llamar)), tubo[40]; const BOOLEAN directa = !SoloEscuchar && g_LlamarN == 1 && g_Llamar[0].N >= 7 && !memcmp(g_Llamar[0].S, "DIRECT-", 7);
    for (ULONG i = 0; i < ARRAYSIZE(g_Canales); i++) if (g_Canales[i].Mhz < 5000 || g_Alto5 >= g_Canales[i].Mhz) {
        BOOLEAN va = !g_SoloN;
        for (ULONG j = 0; j < g_SoloN; j++) if (g_Solo[j] == g_Canales[i].Canal) va = TRUE;
        if (va) tubo[n++] = g_Canales[i].Mhz;
    }
    if (SoloEscuchar) s = 0;
    if (directa) s = 1;                         /* Wi-Fi Direct: solo a "DIRECT-", nunca a todas */
    p = Tlv(&o, 0x4D, 100);
    p[0] = 0xA000 | (++num & 0xFFF); p[1] = 0xA001; p[2] = 0; p[3] = g_Conectado ? 1 : 3; p[4] = 0x11F; p[5] = 50; p[6] = 150; p[7] = 50; p[8] = 500; p[12] = 20000; p[13] = 5;
    p[14] = 0x10 | 0x20 | (s ? 0 : 1) | (directa ? 8 : 0);      /* 8: se anuncian velocidades OFDM; a quien solo diga las de 802.11b no se le contesta en Wi-Fi Direct */
    if (directa) p[5] = 100;
    p[16] = n; p[17] = 1; p[18] = s; p[19] = s ? g_LlamarIeN : 0; p[20] = 3;
    p = Tlv(&o, 0x10, 4 * n); RtlCopyMemory(p, tubo, 4 * n);
    p = Tlv(&o, 0x13, 36 * s);
    for (ULONG i = 1; i < s + directa; i++, p += 9) { p[0] = g_Llamar[i - 1].N; RtlCopyMemory(p + 1, g_Llamar[i - 1].S, 32); }        /* la ultima, vacia: a todas */
    p = Tlv(&o, 0x13, 8); PonMac(p, g_Todos);
    p = Tlv(&o, 0x11, s ? (g_LlamarIeN + 3) & ~3u : 0); if (s && g_LlamarIeN) RtlCopyMemory(p, g_LlamarIe, g_LlamarIeN);
    g_BuscaFin = FALSE; g_Buscando = 0xA000 | (num & 0xFFF);
    if (WmiMandar(&o, 0x3001)) return TRUE;
    g_Buscando = 0; return FALSE;
}
static VOID BuscarParar(VOID)
{
    ORDEN o = Nueva(); ULONG *p;
    if (!g_Buscando) return;
    p = Tlv(&o, 0x4E, 16); p[0] = 0xA001; p[1] = g_Buscando; p[2] = 0; p[3] = 0;
    WmiMandar(&o, 0x3002);
    RadioEspera(&g_BuscaFin, 2000); g_Buscando = 0;
}

/* ---- conectarse ---- */
typedef struct {
    UCHAR Dir[6], Ssid[32]; ULONG SsidN; const RED *R;
    ULONG Akm;                                  /* 0 abierta; si no, el numero de la lista de RSN: 2 PSK, 6 PSK-SHA256, 8 SAE, 1 y 5 802.1X, 18 OWE */
    ULONG Grupo, Pareja;                        /* cifrados: 2 TKIP, 4 CCMP */
    BOOLEAN Mfp; UCHAR Pmkid[16]; BOOLEAN ConPmkid;
    UCHAR Mas[512]; ULONG MasN;                 /* lo que Windows quiera anadir a la peticion */
    UCHAR Pide[1300], Contesta[1500]; ULONG PideN, ContestaN; ULONG Aid, Estado; ULONG Ancho, Centro, Modo; BOOLEAN Wmm, Wps; ULONG WpsPareja, WpsGrupo, Entrada;      /* Wps: sin clave todavia, solo para que el router nos la de */
} ENLACE;
static ENLACE g_EnT[2];
#define g_En g_EnT[g_Cual]
static BOOLEAN g_VdevVaT[2], g_ApAltaT[2];
#define g_VdevVa g_VdevVaT[g_Cual]
#define g_ApAlta g_ApAltaT[g_Cual]
static ULONG g_FueraMhz, g_GestionN;            /* para mandar en otro canal (directo.h); numero de la ultima que se mando */
static USHORT g_Num;                            /* numero de secuencia de lo que mandamos */

/* Una trama de gestion.  La radio la lee de un buffer nuestro */
static BOOLEAN GestionMandar(const UCHAR *D, ULONG N)
{
    static MEMO b[4]; static ULONG v; ORDEN o; ULONG *p, k = (min(N, 64) + 3) & ~3u; MEMO *m = &b[v++ & 3];
    if (N > 1600 || (!m->V && !Dma(m, 1664))) return FALSE;
    if (!TieneServicio(0x4C)) return HttMandar(D, N, NULL, 0, 17, !(D[1] & 0x40), TRUE);
    RtlCopyMemory(m->V, D, N); Dsb();
    o = Nueva(); p = Tlv(&o, 0x1A6, 28); p[0] = g_Cual; p[1] = g_GestionN = (v - 1) & 3; p[2] = g_FueraMhz; p[3] = (ULONG)m->F; p[4] = (ULONG)(m->F >> 32); p[5] = N; p[6] = k;
    p = Tlv(&o, 0x11, k); RtlCopyMemory(p, D, min(N, k));
    return WmiMandar(&o, 0x7008);
}
static ULONG Cabecera(UCHAR *B, UCHAR Tipo, const UCHAR *A)
{
    RtlZeroMemory(B, 24); B[0] = Tipo; RtlCopyMemory(B + 4, A, 6); RtlCopyMemory(B + 10, Yo(), 6); RtlCopyMemory(B + 16, A, 6);
    g_Num++; B[22] = (UCHAR)(g_Num << 4); B[23] = (UCHAR)(g_Num >> 4);
    return 24;
}
/* Gestion protegida: la cifra la radio, pero la cabecera de cifrado (con su cuenta) y el sitio de la firma los ponemos nosotros */
static BOOLEAN GestionProtegida(UCHAR Tipo, const UCHAR *D, ULONG N)
{
    static ULONG64 cuenta; UCHAR b[128]; const ULONG c = Cabecera(b, Tipo, g_Ap); const ULONG64 p = ++cuenta;
    if (N > 64) return FALSE;
    RtlZeroMemory(b + c, 16 + N); b[1] |= 0x40;
    b[c] = (UCHAR)p; b[c + 1] = (UCHAR)(p >> 8); b[c + 3] = 0x20; b[c + 4] = (UCHAR)(p >> 16); b[c + 5] = (UCHAR)(p >> 24); b[c + 6] = (UCHAR)(p >> 32); b[c + 7] = (UCHAR)(p >> 40);
    RtlCopyMemory(b + c + 8, D, N);
    return GestionMandar(b, c + 16 + N);
}
/* "Eres tu de verdad?" (SA Query): si no se contesta, el punto de acceso echa */
static VOID GestionResponder(const UCHAR *D, ULONG N)
{
    UCHAR r[4];
    if (!g_Mfp || !g_ClavePar || !(D[1] & 0x40) || N < 36 || D[32] != 8 || D[33] != 0) return;
    r[0] = 8; r[1] = 1; r[2] = D[34]; r[3] = D[35];
    GestionProtegida(0xD0, r, 4);
}
static BOOLEAN AutMandar(ULONG Algo, ULONG Vez, ULONG Estado, const UCHAR *D, ULONG N)
{
    static UCHAR b[1200]; ULONG o = Cabecera(b, 0xB0, g_Ap);
    if (N > 1100) return FALSE;
    b[o] = (UCHAR)Algo; b[o + 1] = 0; b[o + 2] = (UCHAR)Vez; b[o + 3] = 0; b[o + 4] = (UCHAR)Estado; b[o + 5] = 0;
    if (N) RtlCopyMemory(b + o + 6, D, N);
    return GestionMandar(b, o + 6 + N);
}
/* Que ancho y que modo se puede usar con este punto de acceso */
static VOID ElegirCanal(ENLACE *E)
{
    const UCHAR *ies = E->R->T + 36, *h, *v, *x; const ULONG n = E->R->N - 36; ULONG k, kv, kx; const BOOLEAN dos = E->R->Mhz < 5000;
    E->Ancho = 20; E->Centro = E->R->Mhz; E->Modo = dos ? 1 : 0;
    if (E->Pareja == 2) return;                                                 /* con TKIP no hay velocidades nuevas */
    h = Ie(ies, n, 45, &k); if (!h || k < 26 || !(g_HtCap & 1)) return;
    E->Modo = dos ? 5 : 4;
    x = Ie(ies, n, 61, &kx);
    if (!dos) { ULONG kz; const UCHAR *z = Ie(ies, n, 192, &kz); Log("802.11: el router anuncia HT %02X%02X, canal %u/%02X, ancho %u/%u/%u", h[1], h[0], x && kx >= 2 ? x[0] : 0, x && kx >= 2 ? x[1] : 0, z && kz >= 3 ? z[0] : 99, z && kz >= 3 ? z[1] : 0, z && kz >= 3 ? z[2] : 0); }
    if (x && kx >= 2 && !dos && ((x[1] & 3) == 1 || (x[1] & 3) == 3)) {           /* como Linux: vale con que diga a que lado esta el segundo canal */ E->Ancho = 40; E->Centro = E->R->Mhz + ((x[1] & 3) == 1 ? 10 : -10); E->Modo = 6; }
    if (dos || !g_VhtCap) return;
    v = Ie(ies, n, 191, &kv); if (!v || kv < 12) return;
    E->Modo = E->Ancho == 40 ? 9 : 8;
    x = Ie(ies, n, 192, &kx);
    if (x && kx >= 3 && x[0] >= 1 && x[1] && (E->Ancho == 40 || (x[1] > E->R->Canal ? x[1] - E->R->Canal : E->R->Canal - x[1]) <= 6)) { E->Ancho = 80; E->Centro = 5000 + 5 * x[1]; E->Modo = 10; }
}
static ULONG RsnMeter(UCHAR *B, const ENLACE *E)
{
    ULONG o = 2; static const UCHAR oui[3] = { 0x00, 0x0F, 0xAC };
#define SUITE(t) do { RtlCopyMemory(B + o, oui, 3); B[o + 3] = (UCHAR)(t); o += 4; } while (0)
    B[0] = 48; B[o++] = 1; B[o++] = 0; SUITE(E->Grupo); B[o++] = 1; B[o++] = 0; SUITE(E->Pareja); B[o++] = 1; B[o++] = 0; SUITE(E->Akm);
    B[o++] = E->Mfp ? (UCHAR)(0x80 | (E->Akm == 8 || E->Akm == 18 ? 0x40 : 0)) : 0; B[o++] = 0;
    if (E->ConPmkid || E->Mfp) { B[o++] = E->ConPmkid; B[o++] = 0; if (E->ConPmkid) { RtlCopyMemory(B + o, E->Pmkid, 16); o += 16; } }
    if (E->Mfp) SUITE(6);
#undef SUITE
    B[1] = (UCHAR)(o - 2);
    return o;
}
static ULONG HtMeter(UCHAR *B, const ENLACE *E)
{
    ULONG c;
    RtlZeroMemory(B, 28); B[0] = 45; B[1] = 26;
    /* lo que sabe la radio viene con otros numeros (WMI_HT_CAP_*) */
    c = 0x000C | (g_HtCap & 0x40 ? 1 : 0) | (g_HtCap & 2 ? 0x20 : 0) | (g_HtCap & 8 ? 0x80 : 0) | (((g_HtCap >> 4) & 3) << 8);
    if (E->Ancho >= 40) c |= 2 | (g_HtCap & 0x800 ? 0x40 : 0);
    B[2] = (UCHAR)c; B[3] = (UCHAR)(c >> 8);
    B[4] = 0x03 | (5 << 2);                     /* hasta 64 KB seguidos, 4 us entre tramas */
    B[5] = 0xFF;                                /* una antena: MCS 0 a 7 */
    return 28;
}
static ULONG VhtMeter(UCHAR *B)
{
    const ULONG c = (g_VhtCap & ~(0xCu | 0x005FF800u)) | 0x03800000u; const USHORT m = 0xFFFE;       /* 80 MHz, sin apuntar antenas; una antena, MCS 0 a 9 */
    B[0] = 191; B[1] = 12; RtlCopyMemory(B + 2, &c, 4); RtlCopyMemory(B + 6, &m, 2); B[8] = B[9] = 0; RtlCopyMemory(B + 10, &m, 2); B[12] = B[13] = 0;
    return 14;
}
static ULONG DirectoAsociar(UCHAR *B, const ENLACE *E);       /* directo.h: lo que dice de si uno que entra en un grupo */
static BOOLEAN AsocMandar(ENLACE *E)
{
    static UCHAR b[1300]; const UCHAR *ies = E->R->T + 36, *r; const ULONG n = E->R->N - 36; ULONG o, k, cap, t = 0; UCHAR vel[32];
    static const UCHAR todas[] = { 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x12, 0x18, 0x24, 0x30, 0x48, 0x60, 0x6C }; const BOOLEAN dos = E->R->Mhz < 5000;
    o = Cabecera(b, 0x00, E->Dir);
    cap = 0x0001 | (E->Akm || E->Wps ? 0x0010 : 0) | (dos ? 0x0420 & (L16(E->R->T + 34) | 0x0020) : 0) | (E->R->Canal >= 52 && E->R->Canal <= 144 && !dos ? 0x0100 : 0);
    b[o++] = (UCHAR)cap; b[o++] = (UCHAR)(cap >> 8); b[o++] = 10; b[o++] = 0;
    b[o++] = 0; b[o++] = (UCHAR)E->SsidN; RtlCopyMemory(b + o, E->Ssid, E->SsidN); o += E->SsidN;
    for (ULONG v = 0; v < 2; v++) {             /* las velocidades que tenemos los dos */
        r = Ie(ies, n, v ? 50 : 1, &k);
        for (ULONG i = 0; r && i < k && t < sizeof(vel); i++) for (ULONG j = dos ? 0 : 4; j < sizeof(todas); j++) if ((r[i] & 0x7F) == (todas[j] & 0x7F)) vel[t++] = r[i];
    }
    if (!t) return FALSE;
    b[o++] = 1; b[o++] = (UCHAR)min(t, 8); RtlCopyMemory(b + o, vel, min(t, 8)); o += min(t, 8);
    if (t > 8) { b[o++] = 50; b[o++] = (UCHAR)(t - 8); RtlCopyMemory(b + o, vel + 8, t - 8); o += t - 8; }
    if (cap & 0x100) {                          /* potencia y canales, que piden los canales con radar */
        b[o++] = 33; b[o++] = 2; b[o++] = 0; b[o++] = 20;
        b[o++] = 36; b[o++] = 6; b[o++] = 36; b[o++] = 8; b[o++] = 100; b[o++] = 11; b[o++] = 149; b[o++] = 1;
    }
    if (E->Akm && E->Pareja != 0) o += RsnMeter(b + o, E);
    if (E->Modo >= 4) o += HtMeter(b + o, E);
    if (E->Modo >= 8) o += VhtMeter(b + o);
    { static const UCHAR wmm[] = { 221, 7, 0x00, 0x50, 0xF2, 0x02, 0x00, 0x01, 0x00 }; RtlCopyMemory(b + o, wmm, sizeof(wmm)); o += sizeof(wmm); }
    if (o + E->MasN <= sizeof(b)) { RtlCopyMemory(b + o, E->Mas, E->MasN); o += E->MasN; }
    if (g_Cual && o + 200 <= sizeof(b)) o += DirectoAsociar(b + o, E);
    E->PideN = o - 24; RtlCopyMemory(E->Pide, b + 24, E->PideN);
    return GestionMandar(b, o);
}
static BOOLEAN VdevEmpezar(const ENLACE *E)
{
    ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x58, 72); ULONG modo = 2, dbm = 20;
    for (ULONG i = 0; i < ARRAYSIZE(g_Canales); i++) if (g_Canales[i].Mhz == E->R->Mhz) { modo = g_Canales[i].Modo; dbm = g_Canales[i].Dbm; }
    p[0] = g_Cual; p[2] = 100; p[3] = 1; p[4] = E->Mfp ? 2 : 0;
    p = Tlv(&o, 0x50, 24); CanalPon(p, E->R->Mhz, E->Centro, E->Modo, (E->Modo >= 4 ? 0x800 : 0) | (E->Modo >= 8 ? 0x1000 : 0) | (modo == 2 ? 0x400 : 0), dbm);
    if (E->Centro > E->R->Mhz) p[3] |= 0x40;
    Tlv(&o, 0x12, 0);
    g_VdevEmpezo = FALSE;
    if (!WmiMandar(&o, 0x5003)) return FALSE;
    g_VdevVa = TRUE;
    if (!RadioEspera(&g_VdevEmpezo, 5000) || g_VdevMal) { Log("WMI: el canal no arranca (%u)", g_VdevEmpezo ? g_VdevMal : 999); return FALSE; }
    return TRUE;
}
static BOOLEAN PuntoOrden(ULONG Tipo, ULONG Id, const UCHAR *A, ULONG N) { ORDEN o = Nueva(); ULONG *p = Tlv(&o, Tipo, N); p[0] = g_Cual; PonMac(p + 1, A); return WmiMandar(&o, Id); }
static VOID EquipoBaja(const UCHAR *A) { g_EquipoFuera = FALSE; if (PuntoOrden(0x62, 0x6002, A, 12) && TieneServicio(92)) RadioEspera(&g_EquipoFuera, 500); }     /* y espera a que se haya ido */
static BOOLEAN PuntoPon(ULONG Id, ULONG V) { ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x64, 20); p[0] = g_Cual; PonMac(p + 1, g_Ap); p[3] = Id; p[4] = V; return WmiMandar(&o, 0x6004); }

static UCHAR g_ConPermisoT[2];                   /* clases para las que el punto de acceso exige pedir permiso: no se usan */
/* Turnos para salir segun la prioridad (WMM), los que manda el punto de acceso; si no dice nada, los normales */
static VOID TurnosPoner(const UCHAR *Ies, ULONG N)
{
    /* en la radio van normal, fondo, video y voz, que es el orden del campo.  Cada uno: hueco, espera minima y maxima, tiempo seguido (32 us) */
    ULONG t[4][4] = { { 3, 15, 1023, 0 }, { 7, 15, 1023, 0 }, { 2, 7, 15, 94 }, { 2, 3, 7, 47 } }, k, *p; const UCHAR *w = Ies, *r; ORDEN o = Nueva();
    g_ConPermisoT[g_Cual] = 0;
    for (ULONG q = N; (r = Ie(w, q, 221, &k)) != NULL; q -= (ULONG)(r + k - w), w = r + k)
        if (k >= 24 && r[0] == 0 && r[1] == 0x50 && r[2] == 0xF2 && r[3] == 2 && r[4] == 1) {
            for (ULONG i = 0; i < 4; i++) { const UCHAR *a = r + 8 + 4 * i; const ULONG c = (a[0] >> 5) & 3; if (a[0] & 0x10) g_ConPermisoT[g_Cual] |= 1 << c; if ((a[0] & 15) < 2) continue; t[c][0] = a[0] & 15; t[c][1] = (1u << (a[1] & 15)) - 1; t[c][2] = (1u << (a[1] >> 4)) - 1; t[c][3] = L16(a + 2); }
            break;
        }
    p = Tlv(&o, 0xC7, 116); p[0] = g_Cual;
    for (ULONG i = 0; i < 4; i++) { ULONG *a = p + 1 + 7 * i; a[1] = t[i][1]; a[2] = t[i][2]; a[3] = t[i][0]; a[4] = t[i][3] * 32; }
    WmiMandar(&o, 0x500D);
}
/* La siesta: sin nada que mandar ni recibir durante SIESTA_MS, la radio se apaga entre baliza y baliza.  Lo hace ella sola: en cuanto sale algo se despierta,
   y si llega algo, el punto de acceso lo guarda y lo dice en la siguiente baliza.  Los mismos dos avisos que da Linux */
#define SIESTA_MS 200
static BOOLEAN g_SiestaVaT[2];
#define g_SiestaVa g_SiestaVaT[g_Cual]
static VOID SiestaPoner(BOOLEAN Si)
{
    if (Si) { ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x6D, 12); p[0] = g_Cual; p[1] = 3; p[2] = SIESTA_MS; if (!WmiMandar(&o, 0x9002)) return; }
    { ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x6C, 8); p[0] = g_Cual; p[1] = Si ? 1 : 0; if (WmiMandar(&o, 0x9001)) g_SiestaVa = Si; }
}
/* "Sigues ahi?": llamar a nuestro punto de acceso por su nombre.  Contesta con sus datos y eso cuenta como oirlo */
static VOID Llamarlo(const ENLACE *E)
{
    static const UCHAR vel[] = { 1, 8, 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C }; UCHAR b[80]; ULONG o = Cabecera(b, 0x40, g_Ap);
    b[o++] = 0; b[o++] = (UCHAR)E->SsidN; RtlCopyMemory(b + o, E->Ssid, E->SsidN); o += E->SsidN;
    RtlCopyMemory(b + o, vel, sizeof(vel)); o += sizeof(vel);
    GestionMandar(b, o);
}

/* Lo que hemos acordado con el punto de acceso, o con un cliente cuando el punto de acceso somos nosotros.  Un cliente dice todo lo que sabe hacer: a la
   radio solo se le cuenta lo que sabemos los dos, como mac80211 */
static BOOLEAN PuntoContar(ENLACE *E)
{
    const BOOLEAN cliente = g_Cual && g_PtoVa;
    const UCHAR *ies = E->Contesta + 6, *h = NULL, *v = NULL, *r, *w; const ULONG n = E->ContestaN - 6; ULONG k, marcas = 1, vel = 0, caps = 0, ht = 0, vht = 0, mpdu = 0xFFFF, nl = 0; UCHAR lv[32]; ORDEN o; ULONG *p; USHORT m1 = 0, m2 = 0, x1 = 0, x2 = 0;
    E->Wmm = FALSE;
    for (ULONG i = 0; i < 2; i++) { r = Ie(ies, n, i ? 50 : 1, &k); for (ULONG j = 0; r && j < k && nl < sizeof(lv); j++) lv[nl++] = r[j]; }
    w = ies; for (ULONG q = n; (r = Ie(w, q, 221, &k)) != NULL; ) { if (k >= 4 && r[0] == 0 && r[1] == 0x50 && r[2] == 0xF2 && r[3] == 2) { marcas |= 2; E->Wmm = TRUE; break; } q -= (ULONG)(r + k - w); w = r + k; }
    if (E->Modo >= 4 && (h = Ie(ies, n, 45, &k)) != NULL && k >= 26) {
        marcas |= 0x1002; E->Wmm = TRUE; ht = L16(h);
        if (cliente) {
            UCHAR m[28]; ULONG yo; HtMeter(m, E); yo = L16(m + 2);
            ht &= yo | ~0x1073u; if (!(yo & 0x80)) ht &= ~0x300u; if (!(yo & 0x300)) ht &= ~0x80u;
        }
        vel = 8; mpdu = (1u << (13 + (h[2] & 3))) - 1;
        if ((ht & 1) && (g_HtCap & 0x40)) marcas |= 0x10000;
        if (E->Ancho >= 40) { marcas |= 0x2000; vel |= 2; }
        if (ht & 0x60) vel |= 4;
        if (ht & 0x80) { vel |= 0x20; marcas |= 0x8000; }
        if (ht & 0x300) { vel |= ((ht >> 8) & 3) << 6; marcas |= 0x8000; }
    } else if (E->Modo >= 4) { E->Modo = E->R->Mhz < 5000 ? 1 : 0; E->Ancho = 20; }
    if (E->Modo >= 8 && (v = Ie(ies, n, 191, &k)) != NULL && k >= 12) {
        marcas |= 0x2000000; vht = L32(v); mpdu = max(mpdu, (1u << (13 + ((vht >> 23) & 7))) - 1);
        x1 = (USHORT)L16(v + 6); m1 = (USHORT)L16(v + 4); x2 = (USHORT)L16(v + 10); m2 = (USHORT)L16(v + 8);
        if (E->Ancho == 80) marcas |= 0x4000000;
        if (cliente) {
            UCHAR m[14]; ULONG yo; VhtMeter(m); yo = L32(m + 2);
            vht = (vht & 0x3FE00010) | min(vht & 3, yo & 3) | (vht & yo & 0x20) | (yo & 0x80 ? vht & 0x700 : 0) | (yo & 0x700 ? vht & 0x80 : 0);
            m1 |= 0xFFFC; m2 |= 0xFFFC;
        }
    }
    /* 4 = no le dejes pasar hasta que tenga clave.  A un cliente no se le pone, igual que Linux: junto con el permiso (1), la radio le quiere poner ya una
       clave que todavia no existe y se cae (wal_peer_set_param:2100).  Hasta que la tiene, lo que no sea el saludo lo tiran PuntoDatos y Windows */
    if (E->Akm && !cliente) marcas |= 4;
    if (E->Mfp) marcas |= 0x8000000;
    caps = L16(E->Contesta);
    if (cliente) Log("PUNTO: con %02X:..:%02X: marcas %X, HT %X, VHT %X", E->Dir[0], E->Dir[5], marcas, ht, vht);
    o = Nueva(); p = Tlv(&o, 0x65, 76);
    PonMac(p, E->Dir); p[2] = g_Cual; p[3] = 1; p[4] = E->Aid; p[5] = marcas; p[6] = caps; p[7] = 1; p[8] = ht; p[9] = mpdu; p[10] = h ? ((h[2] >> 2) & 7 ? 1u << (((h[2] >> 2) & 7) > 3 ? ((h[2] >> 2) & 7) - 3 : 0) : 0) : 0; p[11] = vel; p[12] = 1;
    p[13] = vht; p[14] = E->Modo; p[17] = nl; p[18] = h ? 8 : 0;
    p = Tlv(&o, 0x11, (nl + 3) & ~3u); RtlCopyMemory(p, lv, nl);
    p = Tlv(&o, 0x11, h ? 8 : 0); if (h) for (UCHAR i = 0; i < 8; i++) ((UCHAR *)p)[i] = i;
    p = Tlv(&o, 0x66, 16); if (v) { p[0] = x1 & 0x1FFF; p[1] = m1; p[2] = x2 & 0x1FFF; p[3] = m2 | 0xFFFC; }
    return WmiMandar(&o, 0x6005);
}
static VOID Desconectar(BOOLEAN Avisar)
{
    ORDEN o; ULONG *p;
    if (Avisar && g_ApAlta && !g_Corte) {
        UCHAR b[26]; Cabecera(b, 0xC0, g_Ap); b[24] = 3; b[25] = 0;
        if (g_Mfp && g_ClavePar) GestionProtegida(0xC0, b + 24, 2); else GestionMandar(b, 26);
        for (ULONG i = 0; i < 20; i++) { Vuelta(); Espera(1); }
    }
    if (g_Conectado) { o = Nueva(); p = Tlv(&o, 0x5E, 4); p[0] = g_Cual; WmiMandar(&o, 0x5007); }
    g_Conectado = g_ClavePar = g_Mfp = FALSE;
    if (g_ApAlta) { PuntoOrden(0x62, 0x6002, g_Ap, 12); g_ApAlta = FALSE; }
    if (g_VdevVa) { g_VdevParo = FALSE; o = Nueva(); p = Tlv(&o, 0x5D, 4); p[0] = g_Cual; WmiMandar(&o, 0x5006); RadioEspera(&g_VdevParo, 3000); g_VdevVa = FALSE; }
    RtlZeroMemory(g_Ap, 6);
}
/* Hasta el canal y el punto de acceso dado de alta */
static BOOLEAN EnlaceEmpezar(ENLACE *E)
{
    BuscarParar();
    Desconectar(TRUE);
    ElegirCanal(E);
    RtlCopyMemory(g_Ap, E->Dir, 6); g_ApCanal = E->R->Canal; g_Corte = FALSE; g_Resp.Hay = FALSE; E->Estado = 0;
    Log("802.11: canal %u, %u MHz de ancho (centro %u), modo %u, cifrado %u/%u, clave %u%s", E->R->Canal, E->Ancho, E->Centro, E->Modo, E->Pareja, E->Grupo, E->Akm, E->Mfp ? ", gestion protegida" : "");
    if (!VdevEmpezar(E)) return FALSE;
    g_EquipoHay = FALSE;
    if (!PuntoOrden(0x61, 0x6001, E->Dir, 16)) return FALSE;
    g_ApAlta = TRUE;
    if (!RadioEspera(&g_EquipoHay, 3000)) Log("HTT: no confirma el alta del punto de acceso; se sigue");
    return TRUE;
}
/* Espera una respuesta de gestion del tipo que toca; la deja en g_Resp */
static BOOLEAN EsperaGestion(UCHAR Tipo, ULONG Tope)
{
    const ULONG t0 = Ms();
    while (Ms() - t0 < Tope && !g_Corte) {
        if (!g_Resp.Hay) { if (!RadioEspera(&g_Resp.Hay, Tope - min(Tope, Ms() - t0))) return FALSE; }
        if ((g_Resp.T[0] & 0xFC) == Tipo) return TRUE;
        g_Resp.Hay = FALSE;
    }
    return FALSE;
}
static BOOLEAN AutAbierta(ENLACE *E)
{
    for (ULONG v = 0; v < 3; v++) {
        g_Resp.Hay = FALSE;
        if (!AutMandar(0, 1, 0, NULL, 0)) return FALSE;
        if (!EsperaGestion(0xB0, g_Cual ? 800 : 400)) continue;
        E->Estado = g_Resp.N >= 30 ? L16(g_Resp.T + 28) : 1;
        if (E->Estado) Log("802.11: autenticacion rechazada (%u)", E->Estado);
        return E->Estado == 0;
    }
    Log("802.11: no contesta a la autenticacion"); E->Estado = 0xFFFF;
    return FALSE;
}
static BOOLEAN Asociar(ENLACE *E)
{
    BOOLEAN esperado = FALSE;
    for (ULONG v = 0; v < 3; v++) {
        g_Resp.Hay = FALSE;
        if (!AsocMandar(E)) return FALSE;
        if (!EsperaGestion(0x10, g_Cual ? 1000 : 600)) continue;
        if (g_Resp.N < 30) return FALSE;
        E->ContestaN = min(g_Resp.N - 24, sizeof(E->Contesta)); RtlCopyMemory(E->Contesta, g_Resp.T + 24, E->ContestaN);
        E->Estado = L16(E->Contesta + 2); E->Aid = L16(E->Contesta + 4) & 0x3FFF;
        if (E->Estado == 30 && !esperado) {     /* "vuelve luego": aun nos tiene apuntados de antes.  Dice cuanto esperar, en 1,024 ms */
            ULONG k, ms = 200; const UCHAR *q = Ie(E->Contesta + 6, E->ContestaN - 6, 56, &k);
            if (q && k >= 5 && q[0] == 3) ms = min(L32(q + 1), 1500) + 20;
            Log("802.11: pide que esperemos %u ms", ms);
            esperado = TRUE; v = 0; { const ULONG t0 = Ms(); while (Ms() - t0 < ms && Vivo()) { Vuelta(); Espera(1); } }
            continue;
        }
        if (E->Estado) { Log("802.11: asociacion rechazada (%u)", E->Estado); return FALSE; }
        if (!PuntoContar(E)) return FALSE;
        { ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x5C, 16); p[0] = g_Cual; p[1] = E->Aid; PonMac(p + 2, E->Dir); if (!WmiMandar(&o, 0x5005)) return FALSE; }
        PuntoPon(0xFF, 1);
        if (E->Wmm) TurnosPoner(E->Contesta + 6, E->ContestaN - 6);
        SiestaPoner(FALSE);                     /* despierta hasta que la conexion este hecha del todo */
        g_Conectado = TRUE; g_Mfp = E->Mfp; g_OyoAlgo = Ms();
        Log("802.11: ASOCIADOS, numero %u", E->Aid);
        if (!E->Akm) PuntoPon(3, 1);
        return TRUE;
    }
    Log("802.11: no contesta a la asociacion"); E->Estado = 0xFFFF;
    return FALSE;
}
/* Cifrado: 2 TKIP, 4 CCMP.  Grupo: la clave comun de todos */
static BOOLEAN ClavePoner(BOOLEAN Grupo, ULONG Indice, ULONG Cifrado, const UCHAR *K, ULONG N)
{
    ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x60, 92); UCHAR b[32] = { 0 }; BOOLEAN ok;
    if (N > 32 || !N) return FALSE;
    RtlCopyMemory(b, K, N);
    p[0] = g_Cual; PonMac(p + 1, g_Ap); p[3] = Indice; p[4] = Grupo ? 1 : 0; p[5] = Cifrado; p[20] = N; if (Cifrado == 2) p[21] = p[22] = 8;
    p = Tlv(&o, 0x11, (N + 3) & ~3u); RtlCopyMemory(p, b, (N + 3) & ~3u);
    RtlSecureZeroMemory(b, sizeof(b));
    g_ClavePuesta = FALSE;
    ok = WmiMandar(&o, 0x5009);
    RtlSecureZeroMemory(g_Ord, sizeof(g_Ord));
    if (ok && !RadioEspera(&g_ClavePuesta, 3000)) Log("WMI: no confirma la clave; se sigue");
    if (ok && !Grupo) { PuntoPon(3, 1); g_ClavePar = TRUE; }
    Log("802.11: clave %s puesta", Grupo ? "de grupo" : "nuestra");
    return ok;
}
