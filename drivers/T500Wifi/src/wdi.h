/*
 * wdi.h - T500Wifi: las ordenes de Windows (formato WDI: tipo, largo y valor, uno dentro de otro).  Lo incluye nucleo.c con T500_RED.
 * Lee cada orden, la hace con redes.h y escribe la respuesta.  No usa nada de Windows: se prueba entero en un PC.
 * Referencia: documentacion publica de Microsoft (WDI_TLV_*, WiFiCx)
 */
#pragma once

/* ---- leer y escribir campos ---- */
static const UCHAR *WTlv(const UCHAR *D, ULONG N, ULONG Que, ULONG K, ULONG *Tam)
{
    ULONG o = 0;
    *Tam = 0;
    while (o + 4 <= N) { const ULONG t = L16(D + o + 2); if (t > N - o - 4) return NULL; if (L16(D + o) == Que && !K--) { *Tam = t; return D + o + 4; } o += 4 + t; }
    return NULL;
}
static BOOLEAN EnLista(const UCHAR *D, ULONG N, ULONG V) { for (ULONG i = 0; i + 4 <= N; i += 4) if (L32(D + i) == V) return TRUE; return FALSE; }
static ULONG Primero(const UCHAR *D, ULONG N) { return N >= 4 ? L32(D) : 0; }

typedef struct { UCHAR *B; ULONG N, Cabe; BOOLEAN Mal; } TIRA;
static UCHAR g_Tira[9000];
static TIRA WNueva(VOID) { TIRA t; t.B = g_Tira; t.N = 0; t.Cabe = sizeof(g_Tira); t.Mal = FALSE; return t; }
static VOID WMas(TIRA *T, const VOID *D, ULONG N) { if (N > T->Cabe - T->N) { T->Mal = TRUE; return; } if (N) RtlCopyMemory(T->B + T->N, D, N); T->N += N; }
static VOID W32b(TIRA *T, ULONG V) { WMas(T, &V, 4); }
static VOID W8b(TIRA *T, UCHAR V) { WMas(T, &V, 1); }
static ULONG WAbre(TIRA *T, ULONG Que) { const USHORT c[2] = { (USHORT)Que, 0 }; WMas(T, c, 4); return T->N; }
static VOID WCierra(TIRA *T, ULONG Donde) { const USHORT n = (USHORT)(T->N - Donde); if (!T->Mal) RtlCopyMemory(T->B + Donde - 2, &n, 2); }
static VOID WPon(TIRA *T, ULONG Que, const VOID *D, ULONG N) { const ULONG a = WAbre(T, Que); WMas(T, D, N); WCierra(T, a); }

#define WDI_MEJOR 0x55
static USHORT g_Puerto;                         /* el de Windows para esta tarjeta */
static BOOLEAN g_Lista, g_Encendida = TRUE;     /* la radio ya anda; el usuario la tiene encendida */
static struct { BOOLEAN Va, Lanzada, Siempre, Nuestra, Directo; ULONG Tx, Desde, Conto; USHORT Puerto; } g_Esc;
static ULONG g_CalidadDichaT[2], g_CalidadCuandoT[2];
#define g_CalidadDicha  g_CalidadDichaT[g_Cual]
#define g_CalidadCuando g_CalidadCuandoT[g_Cual]

static VOID Avisar(ULONG Aviso, TIRA *T) { if (T->Mal) Log("WDI: el aviso %u no cabe", Aviso); else RedAviso(Aviso, 0, 0, g_Cual ? g_PPapel : g_Puerto, 0, T->B, T->N); }
static VOID Fin(ULONG Que, ULONG Tx, USHORT Puerto, LONG Estado) { RedAviso(A_FIN, Que, Tx, Puerto, Estado, NULL, 0); }
#define MAL ((LONG)0xC0000001)
static ULONG Calidad(LONG Dbm) { return Dbm <= -100 ? 0 : Dbm >= -50 ? 100 : (ULONG)(2 * (Dbm + 100)); }

/* ---- redes encontradas ---- */
static BOOLEAN DirectoEs(const RED *R);
static VOID RedesContar(VOID)
{
    for (ULONG i = 0; i < ARRAYSIZE(g_Red); i++) {
        RED *r = &g_Red[i]; TIRA t; ULONG a; LONG v[2];
        if (!r->Hay || !r->Nueva) continue;
        r->Nueva = FALSE;
        if (DirectoEs(r)) continue;             /* un aparato que se anuncia por Wi-Fi Direct no es una red */
        t = WNueva(); a = WAbre(&t, 0x8);
        WPon(&t, 0x2, r->Dir, 6);
        /* las dos clases de trama, si las hay: el WPS solo dice todo lo suyo en la respuesta */
        if (!r->Baliza) WPon(&t, 0x9, r->T + 24, r->N - 24);
        if (r->OtraN && Ms() - r->OtraCuando < 15000) WPon(&t, r->Baliza ? 0x9 : 0xA, r->Otra + 24, r->OtraN - 24);
        if (r->Baliza) WPon(&t, 0xA, r->T + 24, r->N - 24);
        v[0] = r->Dbm; v[1] = (LONG)Calidad(r->Dbm); WPon(&t, 0xB, v, 8);
        v[0] = (LONG)r->Canal; v[1] = r->Mhz < 5000 ? 1 : 2; WPon(&t, 0x3A, v, 8);
        WCierra(&t, a);
        Avisar(A_REDES, &t);
    }
    g_Esc.Conto = Ms();
}
/* ---- volver a 5 GHz ---- */
static BOOLEAN Hermana(const RED *R)            /* la misma red que la nuestra, en 5 GHz */
{
    ULONG k; const UCHAR *s;
    if (!R->Hay || R->Mhz < 5000 || !g_En.SsidN) return FALSE;
    s = Ie(R->T + 36, R->N - 36, 0, &k);
    return s && k == g_En.SsidN && !memcmp(s, g_En.Ssid, k);
}
static ULONG g_MejorCuando, g_MejorVeces;
static VOID Mejor(VOID)                         /* hemos mirado los canales de 5 GHz: si esta y llega bien, que lo sepa Windows */
{
    for (ULONG i = 0; i < ARRAYSIZE(g_Red); i++) if (Hermana(&g_Red[i]) && Ms() - g_Red[i].Cuando < 4000 && g_Red[i].Dbm >= -67 && g_Conectado && g_En.R && g_En.R->Mhz < 5000) {
        TIRA t = WNueva(); const ULONG porque = 10;             /* hay un punto de acceso mejor */
        Log("WDI: la red esta tambien en el canal %u, %d dBm: se lo decimos a Windows", g_Red[i].Canal, g_Red[i].Dbm);
        WPon(&t, WDI_MEJOR, &porque, 4); Avisar(A_MEJOR, &t);
        return;
    }
}
static VOID DirectoBusqueda(VOID);              /* directo.h */
static VOID BusquedaFin(LONG Estado)
{
    if (!g_Esc.Va) return;
    if (g_Lista) { RedesContar(); if (g_Esc.Lanzada && !g_BuscaFin) BuscarParar(); }
    g_Esc.Va = FALSE;
    if (!g_Esc.Nuestra) Fin(Q_BUSCAR, g_Esc.Tx, g_Esc.Puerto, Estado);
    else if (g_Esc.Directo) DirectoBusqueda();
    else if (g_SoloN) Mejor();
    g_SoloN = 0;
}
/* Nada mas estar lista la radio: que Windows sepa que redes hay sin tener que preguntar, y se conecte solo */
static VOID BusquedaNuestra(VOID)
{
    if (g_Esc.Va || !g_Encendida) return;
    RtlZeroMemory(&g_Esc, sizeof(g_Esc)); g_Esc.Va = g_Esc.Nuestra = TRUE; g_Esc.Puerto = g_Puerto; g_Esc.Desde = Ms(); g_LlamarN = g_LlamarIeN = g_SoloN = 0;
}
/* Conectados en 2,4 GHz y sin apenas trafico: cada 1 a 10 minutos, un vistazo (medio segundo) a los canales donde se ha visto nuestra red de 5 GHz y a los primeros de cada tramo */
static VOID MirarCinco(BOOLEAN Quieto)
{
    static const UCHAR fijos[] = { 36, 52, 100 }; const ULONG a = Ms(); ULONG n = 0; UCHAR c[12];
    if (g_PapelAlta || !g_En.R || g_En.R->Mhz > 5000 || g_En.Wps || g_En.Entrada + 30000 > a || g_Esc.Va) return;
    if (!Quieto || (g_MejorCuando && a - g_MejorCuando < 60000 * min(g_MejorVeces, 10))) return;
    for (ULONG i = 0; i < ARRAYSIZE(g_Red) && n < 8; i++) if (Hermana(&g_Red[i])) { ULONG j = 0; while (j < n && c[j] != g_Red[i].Canal) j++; if (j == n) c[n++] = (UCHAR)g_Red[i].Canal; }
    g_MejorCuando = a; g_MejorVeces++;
    if (!n) return;                             /* esta red no se ha visto nunca en 5 GHz */
    for (ULONG i = 0; i < sizeof(fijos); i++) { ULONG j = 0; while (j < n && c[j] != fijos[i]) j++; if (j == n) c[n++] = fijos[i]; }
    BusquedaNuestra();
    if (g_Esc.Va) { RtlCopyMemory(g_Solo, c, n); g_SoloN = n; }
}
static VOID BusquedaMirar(VOID)
{
    if (!g_Esc.Va) return;
    if (RedAbortar(g_Esc.Tx)) { BusquedaFin(0); return; }
    if (!g_Lista || !g_Encendida) { if (Ms() - g_Esc.Desde > 4000 || !g_Encendida) BusquedaFin(0); return; }   /* arrancando: sin redes por ahora; Windows volvera a preguntar */
    if (!g_Esc.Lanzada) {
        if (g_Buscando) BuscarParar();          /* estabamos escuchando (directo.h) */
        for (ULONG i = 0; i < ARRAYSIZE(g_Red); i++) g_Red[i].Nueva = FALSE;
        g_Esc.Desde = Ms(); g_Esc.Conto = Ms();
        if (!BuscarEmpezar(FALSE)) { BusquedaFin(MAL); return; }
        g_Esc.Lanzada = TRUE;
        return;
    }
    if (Ms() - g_Esc.Conto >= 500) RedesContar();
    if (g_BuscaFin) { if (g_Esc.Siempre) { RedesContar(); g_Esc.Lanzada = FALSE; } else BusquedaFin(0); }
    else if (Ms() - g_Esc.Desde > 25000) { Log("WDI: la busqueda no acaba"); BusquedaFin(0); }
}

/* ---- conectarse ---- */
static RED g_ElegidaT[2];
#define g_Elegida g_ElegidaT[g_Cual]
                         /* copia: la lista puede cambiar mientras */
static struct { ULONG Grupo, Parejas, Akms, Caps; } g_Rsn;             /* lo que admite el punto de acceso, un bit por numero */

static BOOLEAN RsnLeer(const RED *R)
{
    ULONG n, o = 2, k; const UCHAR *p = Ie(R->T + 36, R->N - 36, 48, &n);
    static const UCHAR oui[3] = { 0x00, 0x0F, 0xAC };
    if (!p || n < 2 || L16(p) != 1) return FALSE;
    g_Rsn.Grupo = 4; g_Rsn.Parejas = 1u << 4; g_Rsn.Akms = 1u << 1; g_Rsn.Caps = 0;
    if (o + 4 > n) return TRUE;
    g_Rsn.Grupo = memcmp(p + o, oui, 3) ? 99 : p[o + 3]; o += 4;
    for (ULONG v = 0; v < 2; v++) {
        ULONG m = 0;
        if (o + 2 > n) return TRUE;
        k = L16(p + o); o += 2;
        if (k > (n - o) / 4) return FALSE;
        for (; k; k--, o += 4) if (!memcmp(p + o, oui, 3) && p[o + 3] < 32) m |= 1u << p[o + 3];
        if (v) g_Rsn.Akms = m; else g_Rsn.Parejas = m;
    }
    if (o + 2 <= n) g_Rsn.Caps = L16(p + o);
    return TRUE;
}
static BOOLEAN EsWps(const UCHAR *P, ULONG N)
{
    const UCHAR *r; ULONG k;
    for (; (r = Ie(P, N, 221, &k)) != NULL; N -= (ULONG)(r + k - P), P = r + k) if (k >= 4 && r[0] == 0 && r[1] == 0x50 && r[2] == 0xF2 && r[3] == 4) return TRUE;
    return FALSE;
}
/* Prepara E con la red K de la orden.  Devuelve 0, o por que no se puede (WDI_ASSOC_STATUS) */
static ULONG Elegir(ENLACE *E, const UCHAR *C, ULONG Cn, const UCHAR *P, ULONG Pn, ULONG *Algo)
{
    ULONG n, k; const UCHAR *q, *nombre, *algos, *grupos, *parejas; ULONG na, ng, np; BOOLEAN mfp = FALSE; RED *r = NULL;
    RtlZeroMemory(E, sizeof(*E));
    q = WTlv(P, Pn, 0x2, 0, &n); if (!q || n < 6) return 1;
    RtlCopyMemory(E->Dir, q, 6);
    for (ULONG i = 0; i < ARRAYSIZE(g_Red); i++) if (g_Red[i].Hay && !memcmp(g_Red[i].Dir, E->Dir, 6)) r = &g_Red[i];
    if (r) g_Elegida = *r;
    else {                                      /* ya no la recordamos: con lo que nos da Windows */
        const UCHAR *f = WTlv(P, Pn, 0x9, 0, &n), *c = WTlv(P, Pn, 0x3A, 0, &k);
        if (!f || n < 12) f = WTlv(P, Pn, 0xA, 0, &n);
        if (!f || n < 12 || n > sizeof(g_Elegida.T) - 24 || !c || k < 4) return 31;
        RtlZeroMemory(&g_Elegida, sizeof(g_Elegida));
        RtlCopyMemory(g_Elegida.Dir, E->Dir, 6); RtlCopyMemory(g_Elegida.T + 24, f, n); g_Elegida.N = n + 24; g_Elegida.Canal = L32(c); g_Elegida.Mhz = MhzDe(g_Elegida.Canal);
        if (!g_Elegida.Mhz) return 31;
    }
    E->R = &g_Elegida;
    /* nombre: el de la red si esta en la lista; si la red es oculta, el primero de la lista */
    nombre = Ie(E->R->T + 36, E->R->N - 36, 0, &k);
    for (ULONG i = 0; (q = WTlv(C, Cn, 0x3B, i, &n)) != NULL; i++) {
        if (n > 32) continue;
        if (!i || (nombre && k == n && !memcmp(q, nombre, n))) { E->SsidN = n; RtlCopyMemory(E->Ssid, q, n); if (i || (k == n && nombre && !memcmp(q, nombre, n))) break; }
    }
    if (nombre && k && nombre[0] && (k != E->SsidN || memcmp(nombre, E->Ssid, k))) return 42;
    q = WTlv(C, Cn, 0x3F, 0, &n); if (q && n >= 4) mfp = q[3] != 0;
    algos = WTlv(C, Cn, 0x3C, 0, &na); grupos = WTlv(C, Cn, 0x3D, 0, &ng); parejas = WTlv(C, Cn, 0x3E, 0, &np);
    *Algo = Primero(algos, na);
    for (ULONG v = 0; v < 2; v++) {
        q = v == 0 ? WTlv(C, Cn, 0x40, 0, &n) : WTlv(P, Pn, 0x40, 0, &n);
        if (q && n <= sizeof(E->Mas) - E->MasN) { RtlCopyMemory(E->Mas + E->MasN, q, n); E->MasN += n; }
    }
    if (EnLista(algos, na, 1) && (EsWps(E->Mas, E->MasN) || (EnLista(parejas, np, 0x101) && E->R->Wps && RsnLeer(E->R)))) {      /* boton WPS: se entra sin clave, aunque la red la tenga, y el router se la da a Windows */
        static const UCHAR pide[] = { 221, 14, 0x00, 0x50, 0xF2, 0x04, 0x10, 0x4A, 0, 1, 0x10, 0x10, 0x3A, 0, 1, 1 };      /* version 1.0, "quiero que me des la clave" */
        const BOOLEAN lleva = EsWps(E->Mas, E->MasN);
        if (!lleva && sizeof(pide) <= sizeof(E->Mas) - E->MasN) { RtlCopyMemory(E->Mas + E->MasN, pide, sizeof(pide)); E->MasN += sizeof(pide); }
        E->Wps = TRUE; *Algo = 1; E->WpsPareja = Primero(parejas, np); E->WpsGrupo = Primero(grupos, ng);
        Log("WDI: entrar por WPS (cifrado %X/%X, campo %s)", E->WpsPareja, E->WpsGrupo, lleva ? "de Windows" : "nuestro");
    } else if (RsnLeer(E->R)) {
        static const struct { UCHAR Algo, Akm; } a[] = { { 9, 8 }, { 7, 2 }, { 7, 6 }, { 11, 5 }, { 6, 1 }, { 6, 5 }, { 10, 18 } };
        ULONG i;
        for (i = 0; i < ARRAYSIZE(a); i++) if (EnLista(algos, na, a[i].Algo) && (g_Rsn.Akms & (1u << a[i].Akm))) break;
        if (i == ARRAYSIZE(a)) { Log("WDI: la red no admite esa seguridad (%u; %X)", *Algo, g_Rsn.Akms); return 42; }
        *Algo = a[i].Algo; E->Akm = a[i].Akm;
        E->Pareja = (g_Rsn.Parejas & 0x10) && EnLista(parejas, np, 4) ? 4 : (g_Rsn.Parejas & 4) && EnLista(parejas, np, 2) ? 2 : 0;
        E->Grupo = g_Rsn.Grupo;
        if (!E->Pareja || (E->Grupo != 4 && E->Grupo != 2) || !EnLista(grupos, ng, E->Grupo)) { Log("WDI: cifrado que no tenemos (%X, %u)", g_Rsn.Parejas, g_Rsn.Grupo); return 42; }
        E->Mfp = E->Akm == 8 || E->Akm == 18 || (mfp && (g_Rsn.Caps & 0x80));
        if ((g_Rsn.Caps & 0x40) && !E->Mfp) return 42;
    } else {
        if (!EnLista(algos, na, 1) || (L16(E->R->T + 34) & 0x10)) { Log("WDI: seguridad antigua, sin poder usarla"); return 42; }
        *Algo = 1;
    }
    q = WTlv(P, Pn, 0x9F, 0, &n); if (q && n == 16 && E->Akm) { E->ConPmkid = TRUE; RtlCopyMemory(E->Pmkid, q, 16); }
    q = E->Akm == 18 ? WTlv(C, Cn, 0x16A, 0, &n) : NULL; if (q && n <= sizeof(E->Mas) - E->MasN) { RtlCopyMemory(E->Mas + E->MasN, q, n); E->MasN += n; }
    return 0;
}

/* WPA3: las cuentas las hace Windows.  Se le pide que mandar, se manda, y se le da lo que contesten */
static VOID SaeAvisar(const UCHAR *Dir, ULONG Tipo, BOOLEAN Trama, ULONG Estado)
{
    TIRA t = WNueva();
    WPon(&t, 0x2, Dir, 6); WPon(&t, 0x14B, &Tipo, 4);
    if (Trama) WPon(&t, Tipo == 1 ? 0x14D : 0x14E, g_Resp.T + 24, g_Resp.N - 24);
    if (Tipo == 3) WPon(&t, 0x14C, &Estado, 4);
    Avisar(A_SAE, &t);
}
static BOOLEAN SaeRespuesta(ULONG Vez, ULONG Tope)
{
    for (ULONG t0 = Ms(); Ms() - t0 < Tope; g_Resp.Hay = FALSE) {
        if (!EsperaGestion(0xB0, Tope - min(Tope, Ms() - t0))) return FALSE;
        if (g_Resp.N >= 30 && L16(g_Resp.T + 24) == 3 && L16(g_Resp.T + 26) == Vez) return TRUE;
    }
    return FALSE;
}
static BOOLEAN Sae(ENLACE *E, ULONG Tx)
{
    static UCHAR b[1100]; ENCARGO *e; ULONG fallos = 0;
    while ((e = RedEncargo(TRUE)) != NULL) RedSuelta(e, 0);             /* restos de otro intento */
    SaeAvisar(E->Dir, 0, FALSE, 0);
    for (ULONG v = 0; v < 12; v++) {
        ULONG tipo, n, k, o = 0, estado = 0, t0; const UCHAR *p, *q; BOOLEAN hay = FALSE;
        for (t0 = Ms(); (e = RedEncargo(TRUE)) == NULL; ) { Vuelta(); if (g_Corte || !Vivo() || !g_Wlfw || RedAbortar(Tx) || Ms() - t0 > 8000) { Log("WPA3: Windows no contesta"); E->Estado = 0xFFFF; return FALSE; } Espera(1); }
        p = WTlv(e->D, e->N, 0x14F, 0, &n); tipo = p && n >= 4 ? L32(p) : 2;
        if (tipo == 0 || tipo == 4) {           /* compromiso */
            p = WTlv(e->D, e->N, 0x150, 0, &n);
            if (p) {
                q = WTlv(p, n, 0x152, 0, &k); if (q && k >= 2) { RtlCopyMemory(b, q, 2); o = 2; }
                q = WTlv(p, n, 0x155, 0, &k); if (tipo == 0 && q && k && k < 300) { RtlCopyMemory(b + o, q, k); o += k; }
                for (ULONG c = 0x153; c <= 0x154; c++) { q = WTlv(p, n, c, 0, &k); if (q && k < 300) { RtlCopyMemory(b + o, q, k); o += k; } }
                q = WTlv(p, n, 0x16F, 0, &k); if (tipo == 4 && q && k && k < 100) { b[o] = 255; b[o + 1] = (UCHAR)(k + 1); b[o + 2] = 92; RtlCopyMemory(b + o + 3, q, k); o += 3 + k; }     /* grupos que no quisieron */
                q = WTlv(p, n, 0x155, 0, &k); if (tipo == 4 && q && k && k < 250) { b[o] = 255; b[o + 1] = (UCHAR)(k + 1); b[o + 2] = 93; RtlCopyMemory(b + o + 3, q, k); o += 3 + k; }
            }
            k = 0; q = p ? WTlv(p, n, 0x208, 0, &k) : NULL; estado = q && k >= 2 ? L16(q) : tipo == 4 ? 126 : 0;
            RedSuelta(e, 0);
            if (o < 10) { E->Estado = 0xFFFF; return FALSE; }
            for (ULONG i = 0; i < 3 && !hay && !g_Corte; i++) { g_Resp.Hay = FALSE; if (!AutMandar(3, 1, estado, b, o)) return FALSE; hay = SaeRespuesta(1, 1000); }
            if (!hay) { Log("WPA3: no contesta al compromiso"); E->Estado = 0xFFFF; SaeAvisar(E->Dir, 3, FALSE, 51); return FALSE; }
            Log("WPA3: compromiso contestado, estado %u", L16(g_Resp.T + 28));
            SaeAvisar(E->Dir, 1, TRUE, 0);
        } else if (tipo == 1) {                 /* confirmacion */
            p = WTlv(e->D, e->N, 0x151, 0, &n);
            if (p) { q = WTlv(p, n, 0x156, 0, &k); if (q && k >= 2) { RtlCopyMemory(b, q, 2); o = 2; } q = WTlv(p, n, 0x157, 0, &k); if (q && k < 200) { RtlCopyMemory(b + o, q, k); o += k; } }
            RedSuelta(e, 0);
            if (o < 10) { E->Estado = 0xFFFF; return FALSE; }
            g_Resp.Hay = FALSE;
            if (!AutMandar(3, 2, 0, b, o)) return FALSE;
            if (SaeRespuesta(2, 1000)) { Log("WPA3: confirmacion contestada, estado %u", L16(g_Resp.T + 28)); SaeAvisar(E->Dir, 2, TRUE, 0); }
            else if (++fallos < 3 && !g_Corte) SaeAvisar(E->Dir, 4, FALSE, 0);
            else { Log("WPA3: no contesta a la confirmacion"); E->Estado = 0xFFFF; SaeAvisar(E->Dir, 3, FALSE, 52); return FALSE; }
        } else {
            p = WTlv(e->D, e->N, 0x14C, 0, &n); estado = p && n >= 4 ? L32(p) : 0;
            RedSuelta(e, 0);
            Log("WPA3: Windows dice %s (%u)", tipo == 3 ? "que vale" : "que no", estado);
            if (tipo != 3) E->Estado = g_Resp.N >= 30 && L16(g_Resp.T + 28) ? L16(g_Resp.T + 28) : 1;
            return tipo == 3;
        }
    }
    return FALSE;
}
/* Lo mas rapido que puede ir, en kbit/s, con una antena y lo acordado */
static ULONG VelTope(const ENLACE *E) { return E->Modo >= 8 ? (E->Ancho == 80 ? 433300 : E->Ancho == 40 ? 200000 : 86700) : E->Modo >= 4 ? (E->Ancho == 40 ? 150000 : 72200) : 54000; }

/* La velocidad a la que va de verdad lo que mandamos y lo que recibimos: se le pregunta a la radio cada 5 s, si hay trafico */
static ULONG g_VelSube, g_VelBaja, g_VelDicha;
static ULONG Velocidad(const ENLACE *E, ULONG V) { const ULONG t = VelTope(E); return E == &g_EnT[0] && V >= 1000 && V <= t ? V : t; }
static VOID CuentasPedir(VOID)
{
    static ULONG cuando; static ULONG64 antes; ORDEN o; ULONG *p; const ULONG64 c = g_Cuenta[0] + g_Cuenta[1];
    if (!g_ConectadoT[0]) { g_VelSube = g_VelBaja = 0; return; }
    if (Ms() - cuando < 5000) return;
    cuando = Ms();
    if (c - antes < 100) { antes = c; return; }
    antes = c;
    o = Nueva(); p = Tlv(&o, 0x8F, 20); p[0] = 1; p[1] = 0; PonMac(p + 2, g_ApT[0]); WmiMandar(&o, 0x16001);
}
static VOID CuentasLlegan(const UCHAR *D, ULONG N)
{
    ULONG t; const UCHAR *e = Marca(D, N, 0x46, 0, &t), *p; static ULONG dichos;
    if (!e || t < 16 || !(L32(e) & 1) || L32(e + 4) || L32(e + 8)) return;          /* solo interesa la cuenta de los equipos, sola */
    p = Marca(D, N, 0x11, 0, &t);
    for (ULONG i = 0; p && i < L32(e + 12) && 20 * (i + 1) <= t; i++) if (!memcmp(p + 20 * i, g_ApT[0], 6)) {
        g_VelSube = L32(p + 20 * i + 12); g_VelBaja = L32(p + 20 * i + 16);
        if (dichos++ < 6) Log("WMI: velocidad de verdad: sube a %u, baja a %u (tope %u)", g_VelSube, g_VelBaja, VelTope(&g_EnT[0]));
    }
}
static VOID EnlaceContar(VOID)
{
    TIRA t = WNueva(); const ULONG a = WAbre(&t, 0x56), c = Calidad(g_Dbm), v = Velocidad(&g_En, g_VelSube), v2 = Velocidad(&g_En, g_VelBaja);
    if (!g_Cual) g_VelDicha = v;
    WMas(&t, g_En.Dir, 6); W32b(&t, v); W32b(&t, v2); W8b(&t, (UCHAR)c); WCierra(&t, a);
    if (g_En.R) {                               /* los detalles, que desde WiFiCx son obligatorios */
        const ULONG b = WAbre(&t, 0x204), mcs = g_En.Modo >= 8 ? 9 : 7;
        W32b(&t, 0); WMas(&t, Yo(), 6); WMas(&t, g_En.Dir, 6); W32b(&t, g_En.R->Canal); W32b(&t, g_En.R->Mhz < 5000 ? 1 : 2); W32b(&t, (ULONG)g_Dbm); W32b(&t, g_En.Ancho); W32b(&t, mcs); W32b(&t, mcs);
        WCierra(&t, b);
    }
    g_CalidadDicha = c; g_CalidadCuando = Ms();
    Avisar(A_ENLACE, &t);
}
static VOID AsociadoContar(const ENLACE *E, ULONG Estado, ULONG Algo)
{
    TIRA t = WNueva(); const ULONG a = WAbre(&t, 0x35); ULONG b, fis = E->Modo >= 8 ? 8 : E->Modo >= 4 ? 7 : E->R && E->R->Mhz >= 5000 ? 4 : 6;
    WPon(&t, 0x2, E->Dir, 6);
    b = WAbre(&t, 0x2D);
    W32b(&t, Estado); W32b(&t, Estado ? E->Estado : 0); W8b(&t, 0); W32b(&t, Algo); W32b(&t, E->Wps ? E->WpsPareja : E->Pareja); W32b(&t, E->Wps ? E->WpsGrupo : E->Grupo); W32b(&t, E->Mfp ? 6 : 0);
    W8b(&t, 0); W8b(&t, 0); W8b(&t, E->Wmm); W32b(&t, 3); W32b(&t, 0); W32b(&t, E->R && E->R->Mhz >= 5000 ? 2 : 1); W32b(&t, 0); W32b(&t, 0);
    WCierra(&t, b);
    if (E->PideN) WPon(&t, 0x2E, E->Pide, E->PideN);
    if (E->ContestaN) WPon(&t, 0x2F, E->Contesta, E->ContestaN);
    if (E->R) WPon(&t, 0x30, E->R->T + 24, E->R->N - 24);
    WPon(&t, 0x19, &fis, 4);
    WCierra(&t, a);
    Avisar(A_ASOCIADO, &t);
}
static VOID DesasociadoContar(const UCHAR *Dir, ULONG Estado)
{
    TIRA t = WNueva(); const ULONG a = WAbre(&t, 0xBC);
    WMas(&t, Dir, 6); W32b(&t, Estado); WCierra(&t, a);
    Avisar(A_DESASOCIADO, &t);
}
static ULONG g_LlamadoT[2];
#define g_Llamado g_LlamadoT[g_Cual]
                       /* veces que se ha llamado al punto de acceso porque no se le oia */
/* Si estabamos conectados, se corta y se dice */
static VOID Soltar(BOOLEAN Despedirse, ULONG Estado)
{
    const BOOLEAN estaba = g_Conectado; UCHAR d[6];
    RtlCopyMemory(d, g_Ap, 6);
    if (g_Lista && (g_Conectado || g_ApAlta || g_VdevVa)) Desconectar(Despedirse);
    g_Corte = FALSE; g_SinBalizas = g_Llamado = 0;
    RtlSecureZeroMemory(g_En.Pmkid, sizeof(g_En.Pmkid));
    if (estaba) DesasociadoContar(d, Estado);
}
static ULONG Nota(const UCHAR *D, ULONG N, ULONG K)       /* 1 si es de 5 GHz y llega con fuerza de sobra */
{
    ULONG n = 0, t = 0; const UCHAR *p = WTlv(D, N, 0x34, K, &n), *q = p ? WTlv(p, n, 0x2, 0, &t) : NULL;
    if (!q || t < 6) return 0;
    for (ULONG i = 0; i < ARRAYSIZE(g_Red); i++) if (g_Red[i].Hay && !memcmp(g_Red[i].Dir, q, 6)) {
        Log("WDI: candidata %u: canal %u, %d dBm", K, g_Red[i].Canal, g_Red[i].Dbm);
        return g_Red[i].Mhz > 5000 && g_Red[i].Dbm >= -70 ? 1 : 0;
    }
    return 0;
}
static LONG Conectar(const ENCARGO *O)
{
    ENLACE *e = &g_En; const UCHAR *c, *p; ULONG cn, pn, algo = 0, k = 0, n = 0, orden[8] = { 0 }, nota[8] = { 0 };
    if (!g_Lista || !g_Encendida) return MAL;
    BusquedaFin(0);
    Soltar(TRUE, 10);
    c = WTlv(O->D, O->N, 0x33, 0, &cn);
    if (!c) return MAL;
    while (n < 8 && WTlv(O->D, O->N, 0x34, n, &pn) != NULL) { orden[n] = n; n++; }
    /* Windows las da por fuerza de la senal, y deja cambiar el orden: si la de 5 GHz llega bien, primero, que corre mucho mas */
    for (ULONG i = 0; i < n; i++) nota[i] = Nota(O->D, O->N, i);
    for (ULONG i = 1; i < n; i++) for (ULONG j = i; j && nota[orden[j]] > nota[orden[j - 1]]; j--) { const ULONG z = orden[j]; orden[j] = orden[j - 1]; orden[j - 1] = z; }
    for (; k < n && (p = WTlv(O->D, O->N, 0x34, orden[k], &pn)) != NULL; k++) {
        ULONG mal = Elegir(e, c, cn, p, pn, &algo); BOOLEAN ok = FALSE;
        if (RedAbortar(O->Tx) || !Vivo()) return MAL;
        for (ULONG v = 0; v < 2 && !ok && !mal; v++) {
            const BOOLEAN sae = e->Akm == 8 && !e->ConPmkid;
            if (!EnlaceEmpezar(e)) { mal = 1; break; }
            if (sae ? !Sae(e, O->Tx) : !AutAbierta(e)) mal = e->Estado == 0xFFFF ? 41 : 44;
            else if (!Asociar(e)) mal = e->Estado == 0xFFFF ? 51 : e->Estado ? 54 : 55;
            else ok = TRUE;
            if (!ok) {
                Desconectar(FALSE);
                if (e->Akm == 8 && e->ConPmkid && !RedAbortar(O->Tx)) { e->ConPmkid = FALSE; mal = 0; }     /* la clave recordada no le vale: desde el principio */
            }
        }
        if (RedAbortar(O->Tx) && !ok) mal = 5;
        Log("WDI: red %u: %s (%u, %u)", k, ok ? "CONECTADOS" : "no", mal, e->Estado);
        if (e->Estado == 0xFFFF) e->Estado = 0;
        AsociadoContar(e, ok ? 0 : mal ? mal : 1, algo);
        if (ok) { e->Entrada = Ms(); if (e->R->Mhz > 5000) g_MejorVeces = g_MejorCuando = 0; EnlaceContar(); return 0; }
        if (mal == 5) break;
    }
    return MAL;
}

/* ---- claves ---- */
static ULONG Salir(VOID);
typedef BOOLEAN CLIENTE_CLAVE;
static CLIENTE_CLAVE *ClienteClave(const UCHAR *Dir); static VOID ClaveDeTodos(VOID);       /* punto.h */
static LONG Claves(const ENCARGO *O)
{
    const UCHAR *p, *q, *t; ULONG n, k, tn; LONG mal = 0;
    const BOOLEAN punto = g_Cual && g_PtoVa;
    if (!g_Conectado && !punto) { Log("WDI: claves sin estar conectados"); return MAL; }
    for (ULONG i = 0; (p = WTlv(O->D, O->N, 0x52, i, &n)) != NULL; i++) {
        ULONG cifrado, tipo, id = 0; UCHAR b[32]; ULONG bn = 0;
        t = WTlv(p, n, 0x4E, 0, &tn);
        if (!t || tn < 13) { mal = MAL; continue; }
        cifrado = L32(t); tipo = L32(t + 9);
        q = WTlv(p, n, 0x4D, 0, &k); if (q && k >= 4) id = L32(q);
        if (tipo == 3) { Log("WDI: clave de gestion de grupo: guardada por Windows, la radio no la usa"); continue; }
        if (cifrado == 4) { q = WTlv(p, n, 0x50, 0, &k); if (q && k == 16) { RtlCopyMemory(b, q, 16); bn = 16; } }
        else if (cifrado == 2 && (t = WTlv(p, n, 0x4B, 0, &tn)) != NULL) {
            q = WTlv(t, tn, 0x49, 0, &k);
            if (q && k == 16) {
                RtlCopyMemory(b, q, 16);
                q = WTlv(t, tn, 0x4A, 0, &k);
                if (q && k == 16) { RtlCopyMemory(b + 16, q + 8, 8); RtlCopyMemory(b + 24, q, 8); bn = 32; }        /* Windows da primero la de recibir; la radio quiere primero la de mandar */
            }
        }
        if (!bn) { Log("WDI: clave que no entendemos (cifrado %u, tipo %u)", cifrado, tipo); mal = MAL; continue; }
        if (tipo == 1) {                        /* que salga antes, sin cifrar, el ultimo mensaje del saludo */
            const ULONG t0 = Ms();
            do { Salir(); Vuelta(); if (g_TxLibres == N_ENVIOS) break; Espera(1); } while (Ms() - t0 < 100);
        }
        if (punto) {                            /* la de un cliente, a su nombre; la de todos, al nuestro */
            CLIENTE_CLAVE *c = NULL;
            q = WTlv(p, n, 0x4C, 0, &k); if (tipo == 1 && q && k >= 6) c = ClienteClave(q);
            if (tipo == 1 && !c) { Log("PUNTO: clave para alguien que no esta"); RtlSecureZeroMemory(b, sizeof(b)); mal = MAL; continue; }
            RtlCopyMemory(g_Ap, tipo == 1 ? q : g_MacDos, 6);
            if (!ClavePoner(tipo == 2, tipo == 2 ? id : 0, cifrado, b, bn)) mal = MAL; else if (c) *c = TRUE; else ClaveDeTodos();
            RtlZeroMemory(g_Ap, 6); g_ClavePar = FALSE;
        } else
        if (!ClavePoner(tipo == 2, tipo == 2 ? id : 0, cifrado, b, bn)) mal = MAL;
        RtlSecureZeroMemory(b, sizeof(b));
    }
    return mal;
}

/* ---- paquetes ---- */
/* La prioridad de un paquete, como Linux: la que lleva en su cabecera IP (DSCP).  16 = el otro no sabe de prioridades */
static ULONG Prioridad(const UCHAR *B, ULONG N, BOOLEAN Wmm)
{
    static const UCHAR clase[8] = { 0, 1, 1, 0, 2, 2, 3, 3 }; ULONG t = 0;
    if (!Wmm) return 16;
    if (N >= 52 && B[30] == 0x08 && B[31] == 0x00 && (B[32] >> 4) == 4) t = B[33] >> 5;
    else if (N >= 72 && B[30] == 0x86 && B[31] == 0xDD && (B[32] >> 4) == 6) t = (B[32] & 15) >> 1;
    return g_ConPermisoT[g_Cual] & (1 << clase[t]) ? 0 : t;
}
static BOOLEAN PuntoSale(UCHAR *B, ULONG N); static BOOLEAN PuntoDatos(const UCHAR *D, ULONG N, ULONG Suma);        /* punto.h */
static ULONG SalirDe(VOID)                      /* de Windows a la radio, los de la conexion que toca; devuelve cuantos */
{
    /* turnandose entre dos canales, los de uno esperan mientras la radio esta en el otro: que no se queden con todos los sitios */
    const ULONG tope = g_VdevVaT[0] && g_VdevVaT[1] ? N_ENVIOS / 2 : N_ENVIOS;
    static UCHAR b[1664]; ULONG n, van = 0;
    while (van < 256 && g_TxLibres && CeLibres(4) >= 4 && g_TxVan[g_Cual] < tope && (n = RedSaca(g_Cual, b, sizeof(b))) != 0) {
        if (g_Cual && g_PtoVa) { if (n >= 32 && n <= sizeof(b) && !PuntoSale(b, n)) break; }
        else if (g_Conectado && n >= 32 && n <= sizeof(b)) {
            if (!HttMandar(b, n, NULL, 0, Prioridad(b, n, g_En.Wmm), !g_ClavePar, FALSE)) break;
            g_Cuenta[0]++; g_Cuenta[4] += n;
        } else g_Cuenta[2]++;
        RedSacado(g_Cual); van++;
    }
    return van;
}
static ULONG Salir(VOID) { const ULONG a = g_Cual; ULONG van = 0; for (g_Cual = 0; g_Cual < 2; g_Cual++) van += SalirDe(); g_Cual = a; return van; }
static ULONG g_Ahorro = 1;                      /* Parameters\\Ahorro: 0 = como antes, la radio siempre despierta y mirando mas a menudo */
static ULONG g_Meneo;                           /* ultima vez que hubo paquetes */
static ULONG g_VueltaMax, g_LibresMin = N_ENVIOS;
static LONGLONG g_Ocupado; static ULONG g_Vueltas, g_Sumas;     /* cuanto trabaja el hilo; paquetes con la suma ya comprobada por la radio */
/* Cada 5 s, si ha habido movimiento, como va: para encontrar que frena */
static VOID TraficoContar(VOID)
{
    static ULONG t0, ant, dichos; static ULONG64 c[6], mal, sale; const ULONG a = Ms(); ULONG dt; LARGE_INTEGER hz;
    if (ant && a - ant > g_VueltaMax) g_VueltaMax = a - ant;
    ant = a;
    if (g_TxLibres < g_LibresMin) g_LibresMin = g_TxLibres;
    if ((dt = a - t0) < 5000) return;
    KeQueryPerformanceCounter(&hz);
    if (t0 && g_Cuenta[1] + g_Cuenta[0] - c[1] - c[0] > 2000 && dichos++ < 60)
        Log("TRAFICO: baja %u kbit/s (%u), sube %u (%u); sin sitio %u, malos %u, salida mal %u/%u; vuelta %u ms, huecos %u, senal %d; hilo %u%% en %u vueltas, sumas %u",
            (ULONG)((g_Cuenta[5] - c[5]) * 8 / dt), (ULONG)(g_Cuenta[1] - c[1]), (ULONG)((g_Cuenta[4] - c[4]) * 8 / dt), (ULONG)(g_Cuenta[0] - c[0]), (ULONG)(g_Cuenta[3] - c[3]), (ULONG)(g_RxMal - mal),
            (ULONG)(g_Cuenta[2] - c[2]), (ULONG)(g_TxMal - sale), g_VueltaMax, g_LibresMin, g_Dbm, (ULONG)(g_Ocupado * 100000 / hz.QuadPart / dt), g_Vueltas, g_Sumas);
    for (ULONG i = 0; i < 6; i++) c[i] = g_Cuenta[i];
    mal = g_RxMal; sale = g_TxMal; t0 = a; g_VueltaMax = 0; g_LibresMin = N_ENVIOS; g_Ocupado = 0; g_Vueltas = g_Sumas = 0;
}
static VOID DatosDe(const UCHAR *D, ULONG N, ULONG Suma)
{
    UCHAR b[24]; const ULONG h = N && (D[0] & 0x80) ? 26 : 24;
    if (!g_Conectado || N < h + 8 || N > 2048 || (D[0] & 0x0C) != 0x08 || (D[0] & 0x40)) return;     /* solo datos, y con algo dentro */
    g_OyoAlgo = Ms(); if (!(D[4] & 1) || !g_Ahorro) g_Meneo = Ms();        /* los avisos a todos, que no paran, no son motivo para correr */
    if (!memcmp(D + 16, Yo(), 6)) return;      /* nuestro propio aviso a todos, que el punto de acceso repite */
    RtlCopyMemory(b, D, 24);
    b[0] &= 0x0F; b[1] &= ~0x40;                /* sin prioridad en la cabecera, y ya descifrado */
    if (RedMete(g_Cual, b, 24, D + h, N - h, Suma)) { g_Cuenta[1]++; g_Cuenta[5] += N; if (Suma & 2) g_Sumas++; } else g_Cuenta[3]++;
}
static VOID DatosLlegan(const UCHAR *D, ULONG N, ULONG Suma) { const ULONG a = g_Cual; if (N < 24) return; if (g_PtoVa && (D[1] & 3) == 1 && !memcmp(D + 4, g_MacDos, 6)) { PuntoDatos(D, N, Suma); return; } g_Cual = DeQuien(D + 10); if (!memcmp(D + 10, g_Ap, 6)) DatosDe(D, N, Suma); g_Cual = a; }
static VOID Salirse(VOID);                      /* directo.h: dejar el grupo de Wi-Fi Direct */
static VOID DatosSalieron(VOID) { g_Meneo = Ms(); }

#include "directo.h"
#include "punto.h"

/* ---- repartir ---- */
static VOID Atender(ENCARGO *O)
{
    LONG r = 0; ULONG n; const UCHAR *p;
    if (O->Puerto != SIN_PUERTO && (O->Puerto == g_PAparato || O->Puerto == g_PPapel)) { DirectoAtender(O); return; }
    g_Puerto = O->Puerto;
    switch (O->Que) {
    case Q_BUSCAR:
        BusquedaFin(0);
        RtlZeroMemory(&g_Esc, sizeof(g_Esc)); g_Esc.Va = TRUE; g_Esc.Tx = O->Tx; g_Esc.Puerto = O->Puerto; g_Esc.Desde = Ms();
        p = WTlv(O->D, O->N, 0x6, 0, &n); g_Esc.Siempre = p && n && p[0] == 0;
        g_LlamarN = g_LlamarIeN = g_SoloN = 0;
        p = WTlv(O->D, O->N, 0x5, 0, &n); if (p && n <= sizeof(g_LlamarIe)) { RtlCopyMemory(g_LlamarIe, p, n); g_LlamarIeN = n; }
        { static ULONG dichos; if (EsWps(g_LlamarIe, g_LlamarIeN) && dichos++ < 60) Log("WDI: Windows busca con WPS"); }
        for (ULONG i = 0; g_LlamarN < ARRAYSIZE(g_Llamar) && (p = WTlv(O->D, O->N, 0x3B, i, &n)) != NULL; i++) if (n && n <= 32) { RtlZeroMemory(g_Llamar[g_LlamarN].S, 32); RtlCopyMemory(g_Llamar[g_LlamarN].S, p, n); g_Llamar[g_LlamarN++].N = n; }
        RedSuelta(O, 0);
        return;                                 /* el fin, cuando acabe */
    case Q_CONECTAR: case Q_CAMBIAR: r = Conectar(O); Fin(O->Que, O->Tx, O->Puerto, r); break;
    case Q_DESCONECTAR: Log("WDI: Windows pide desconectar"); Soltar(TRUE, 7); Fin(O->Que, O->Tx, O->Puerto, 0); break;
    case Q_REINICIAR: if (g_Conectado) Log("WDI: Windows pide empezar de cero"); BusquedaFin(0); Soltar(TRUE, 7); Fin(O->Que, O->Tx, O->Puerto, 0); break;
    case Q_MODO: Fin(O->Que, O->Tx, O->Puerto, 0); break;
    case Q_RADIO: {
        TIRA t = WNueva(); UCHAR e[2] = { 1, 1 };
        p = WTlv(O->D, O->N, 0xA0, 0, &n); if (p && n) e[1] = p[0] != 0;
        Log("WDI: Wi-Fi %s", e[1] ? "encendido" : "apagado");
        if (!e[1]) { BusquedaFin(0); PuntoCerrar(3); Salirse(); Soltar(TRUE, 3); }
        if (g_Encendida != e[1]) { g_Encendida = e[1]; WPon(&t, 0xA1, e, 2); Avisar(A_RADIO, &t); }
        Fin(O->Que, O->Tx, O->Puerto, 0);
        break;
    }
    case Q_CLAVES: r = g_Lista ? Claves(O) : MAL; RtlSecureZeroMemory(O->D, O->N); break;
    case Q_CLAVES_FUERA: break;                 /* se borran solas al desconectar, y las nuevas pisan a las viejas */
    }
    RedSuelta(O, r);
}
/* Mientras la radio no esta lista (o si no llega a estarlo) */
static VOID RedSinRadio(VOID)
{
    ENCARGO *e;
    if (g_Lista) return;
    while ((e = RedEncargo(FALSE)) != NULL) Atender(e);
    BusquedaMirar();
}
/* Que la radio duerma cuando no hay nada: solo con la conexion hecha y si Windows no tiene prisa */
static VOID SiestaMirar(VOID)
{
    static ULONG cuando, malas, dichos, prisa; static BOOLEAN castigo; const ULONG a = Ms(); BOOLEAN si;
    if (prisa != g_Prisa) { prisa = g_Prisa; if (dichos++ < 60) Log("ahorro: Windows pide %u", prisa); }
    if (g_SiestaVa && g_SinBalizas) { castigo = TRUE; cuando = a; malas++; Log("ahorro: se pierden balizas durmiendo (%u veces): despierta %s", malas, malas < 5 ? "un minuto" : "hasta reiniciar"); }
    if (castigo && malas < 5 && a - cuando > 60000) castigo = FALSE;
    si = g_Ahorro && !g_VdevVaT[1] && !g_PtoVa && !castigo && g_Prisa <= 1 && !g_En.Wps && (g_ClavePar || !g_En.Akm) && a - g_En.Entrada > 10000;
    if (si != g_SiestaVa) { SiestaPoner(si); if (dichos++ < 60) Log("ahorro: la radio %s", g_SiestaVa ? "duerme cuando no hay nada" : "siempre despierta"); }
}
/* Cuanto esperar hasta la siguiente vuelta, en ms.  Lo que sale despierta al hilo en el acto; esto es lo que puede tardar en verse algo que llega sin haberlo pedido */
static ULONG RedRitmo(BOOLEAN Movida)
{
    if (Movida) return g_Denso ? 2 : 1;
    if (!g_Ahorro) return g_Conectado ? 5 : 20;
    if (g_Conectado && Ms() - g_Meneo < 1000) return 10;
    return g_PantallaFuera ? 40 : 25;
}
/* Una vuelta.  Devuelve si hay movimiento */
static BOOLEAN RedVuelta(VOID)
{
    ENCARGO *e;
    g_Cual = 0;
    if (g_Lista && (!Vivo() || !g_Wlfw)) {
        Log("WDI: la radio ha dejado de contestar");
        for (g_Cual = 0; g_Cual < 2; g_Cual++) if (g_Conectado) { g_Conectado = FALSE; DesasociadoContar(g_Ap, 62); }
        g_Cual = 0; g_PtoVa = FALSE; g_TardeN = 0;
        for (ULONG i = 0; i < N_CLI; i++) if (g_Cli[i].Aso) { g_Cual = 1; DesasociadoContar(g_Cli[i].Dir, 62); g_Cual = 0; g_Cli[i].Usa = g_Cli[i].Aso = FALSE; }
        g_Lista = FALSE; BusquedaFin(MAL);
    }
    if (!g_Lista) { RedSinRadio(); return FALSE; }
    if (Salir()) g_Meneo = Ms();
    while ((e = RedEncargo(FALSE)) != NULL) { Atender(e); RedToca(); if (Salir()) g_Meneo = Ms(); }
    LuegoMirar(); BusquedaMirar(); DirectoMirar(); PuntoMirar(); CuentasPedir();
    for (g_Cual = 0; g_Cual < 2; g_Cual++) if (g_Conectado) {
        const ULONG a = Ms();
        if (!g_Cual) SiestaMirar();
        if (g_SinBalizas) {                     /* la radio dice que no lo oye: se le llama, y solo si calla 4 s se da por perdido */
            static ULONG desdeT[2], dichos;
#define desde desdeT[g_Cual]
            if (!g_Llamado) { desde = a; if (g_OyoAlgo == a) g_OyoAlgo = a - 1; }
            if (g_Llamado && (LONG)(g_OyoAlgo - desde) >= 0) { if (dichos++ < 20) Log("WDI: el punto de acceso sigue ahi (llamado %u veces)", g_Llamado); g_SinBalizas = g_Llamado = 0; }
            else if (a - desde > 4000) { g_Corte = TRUE; g_CorteMotivo = 0; g_SinBalizas = g_Llamado = 0; }
            else if (a - desde >= g_Llamado * 500) { g_Llamado++; Llamarlo(&g_En); }
#undef desde
        }
        if (g_Corte) { Log("WDI: conexion %u cortada (motivo %u)", g_Cual, g_CorteMotivo); Soltar(FALSE, g_CorteMotivo ? 13 : 62); }
        else if (a - g_CalidadCuando > 2000) { const LONG d = (LONG)Calidad(g_Dbm) - (LONG)g_CalidadDicha; const ULONG v = Velocidad(&g_En, g_VelSube); if (d >= 5 || d <= -5 || (!g_Cual && (v > g_VelDicha + g_VelDicha / 4 || v + v / 4 < g_VelDicha))) EnlaceContar(); else g_CalidadCuando = a; }
    }
    g_Cual = 0;
    RedToca();
    if (g_Conectado) {
        static ULONG t0; static ULONG64 antes; static BOOLEAN quieto; const ULONG a = Ms(); const ULONG64 c = g_Cuenta[0] + g_Cuenta[1];
        if (a - t0 >= 5000) { quieto = c - antes < 300 && t0; antes = c; t0 = a; MirarCinco(quieto); }
    }
    TraficoContar();
    {   /* por un paquete suelto no hace falta correr mucho rato */
        static ULONG64 ant; static ULONG tanda; const ULONG64 c = g_Cuenta[0] + g_Cuenta[1]; const ULONG va = Ms() - g_Meneo;
        if (va > 400) tanda = 0; else tanda = min(tanda + (ULONG)(c - ant), 1000);
        ant = c;
        return g_Esc.Va || va < (!g_Ahorro ? 1000u : tanda >= 20 ? 400u : 150u);
    }
}
