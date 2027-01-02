/*
 * directo.h - T500Wifi: Wi-Fi Direct.  Lo incluye wdi.h.
 * Fase 1: que admite la radio y que aparatos hay cerca (una tele con Miracast, por ejemplo).  Parameters\\Directo = 1 empieza una busqueda de unos 30 s:
 * primero todos los canales y luego, sin parar, el 1, el 6 y el 11, que es donde escuchan.  Los resultados van al registro, en lineas "DIRECTO:".
 * Fase 2: con Parameters\\Directa = 1 se le ofrece a Windows, que pide buscar (Q_DESCUBRIR) y emparejarse (Q_PEDIR: "provision discovery").
 * Entrar en el grupo de otro (Q_CONECTAR a la tarjeta del papel): con una segunda conexion de la radio, sin soltar la red de casa.  Si estan en canales
 * distintos, la radio se turna ella sola.  Primero con WPS (Windows recibe asi la clave) y luego otra vez, con ella.
 * Llevar un grupo, negociar quien lo lleva y que nos encuentren: todavia no.
 * Referencia: Wi-Fi Peer-to-Peer, Wi-Fi Display y Wi-Fi Simple Configuration (Wi-Fi Alliance); documentacion WDI de Microsoft; Linux: ath10k (ISC)
 */
#pragma once
#define DIRECTO_MS 30000
static struct { BOOLEAN Va; ULONG Desde, Veces, Siguiente, N; struct { UCHAR Dir[6]; BOOLEAN Tele; } A[16]; } g_Dir;

/* Junta los trozos de un campo de la Wi-Fi Alliance (50:6F:9A): 9 = Wi-Fi Direct, 10 = pantalla.  Devuelve cuantos bytes */
static ULONG CampoWfa(const UCHAR *P, ULONG N, UCHAR Tipo, UCHAR *B, ULONG Cabe)
{
    const UCHAR *r; ULONG k, n = 0;
    for (; (r = Ie(P, N, 221, &k)) != NULL; N -= (ULONG)(r + k - P), P = r + k)
        if (k >= 4 && r[0] == 0x50 && r[1] == 0x6F && r[2] == 0x9A && r[3] == Tipo && k - 4 <= Cabe - n) { RtlCopyMemory(B + n, r + 4, k - 4); n += k - 4; }
    return n;
}
static BOOLEAN DirectoEs(const RED *R)          /* se anuncia, pero no es una red: su nombre es "DIRECT-" a secas */
{
    ULONG k; const UCHAR *s = Ie(R->T + 36, R->N - 36, 0, &k);
    return s && k == 7 && !memcmp(s, "DIRECT-", 7);
}
static const UCHAR g_Tele[] = { 221, 13, 0x50, 0x6F, 0x9A, 10,  0, 0, 6, 0x00, 0x10, 0x1C, 0x44, 0, 50 };               /* mandamos imagen, disponibles, puerto 7236, 50 Mbit/s */
static BOOLEAN PideTele(const UCHAR *D, ULONG N)  /* en la orden viene lo que anuncia el otro: es una pantalla? */
{
    for (ULONG i = 0; i + 13 <= N; i++) if (D[i] == 221 && D[i + 2] == 0x50 && D[i + 3] == 0x6F && D[i + 4] == 0x9A && D[i + 5] == 10 && D[i + 6] == 0 && (D[i + 10] & 3) != 0 && (D[i + 10] & 3) != 2) return TRUE;
    return FALSE;
}
static ULONG DirectoCampos(UCHAR *B)            /* lo que decimos de nosotros al llamar */
{
    static const UCHAR antes[] = { 221, 0, 0x00, 0x50, 0xF2, 0x04,
        0x10, 0x4A, 0, 1, 0x10,  0x10, 0x3A, 0, 1, 1,  0x10, 0x08, 0, 2, 0x23, 0x88,            /* version; quiero informacion; boton, clave en pantalla o en teclado */
        0x10, 0x47, 0, 16, 0x54, 0x35, 0x30, 0x30, 0x00, 0x00, 0x50, 0x00, 0x80, 0x00, 0, 0, 0, 0, 0, 0,      /* quien soy: lo ultimo, la direccion */
        0x10, 0x54, 0, 8, 0, 1, 0x00, 0x50, 0xF2, 0x04, 0, 9,  0x10, 0x3C, 0, 1, 3,             /* ordenador, tableta; las dos bandas */
        0x10, 0x02, 0, 2, 0, 0,  0x10, 0x09, 0, 2, 0, 0,  0x10, 0x12, 0, 2, 0, 0,               /* sin conexion previa, sin errores, clave por defecto */
        0x10, 0x11, 0, 7, 'S', 'M', '-', 'T', '5', '0', '0',
        0x10, 0x49, 0, 6, 0x00, 0x37, 0x2A, 0, 1, 0x20 };                                         /* WPS 2.0 */
    static const UCHAR p2p[] = { 221, 17, 0x50, 0x6F, 0x9A, 9,  2, 2, 0, 0x25, 0,  6, 5, 0, 'E', 'S', 4, 81, 6 };       /* que sabemos hacer; escuchamos en el canal 6 */
    ULONG o = sizeof(antes);
    RtlCopyMemory(B, antes, o); B[1] = (UCHAR)(o - 2); RtlCopyMemory(B + 36, g_Mac, 6);
    C_ASSERT(sizeof(p2p) == 19 && sizeof(g_Tele) == 15);
    RtlCopyMemory(B + o, p2p, sizeof(p2p)); o += sizeof(p2p); RtlCopyMemory(B + o, g_Tele, sizeof(g_Tele)); return o + sizeof(g_Tele);
}
static VOID DirectoContar(const RED *R, const UCHAR *P, ULONG N)
{
    static const PCSTR clase[] = { "manda imagen", "PANTALLA", "altavoz", "manda y recibe imagen" };
    UCHAR c[600]; CHAR nombre[33] = { 0 }; ULONG i, n = CampoWfa(P, N, 9, c, sizeof(c)), k, tam = 0, tipo = 0, cap = 0; UCHAR dir[6]; BOOLEAN tele; const UCHAR *s;
    if (!n) return;
    RtlCopyMemory(dir, R->Dir, 6);
    for (ULONG o = 0; o + 3 <= n; ) {           /* atributos: numero, largo (primero el byte bajo) y datos */
        const ULONG l = L16(c + o + 1); const UCHAR *d = c + o + 3;
        if (l > n - o - 3) break;
        if (c[o] == 2 && l >= 2) cap = L16(d);
        if ((c[o] == 13 || c[o] == 3) && l >= 6) RtlCopyMemory(dir, d, 6);
        if (c[o] == 13 && l >= 17) {
            ULONG q = 17 + 8 * d[16]; tipo = (d[8] << 8) | d[9];
            if (q + 4 <= l && d[q] == 0x10 && d[q + 1] == 0x11) { tam = min(min((ULONG)((d[q + 2] << 8) | d[q + 3]), l - q - 4), 32); for (k = 0; k < tam; k++) nombre[k] = d[q + 4 + k] < 32 || d[q + 4 + k] == '%' ? '.' : (CHAR)d[q + 4 + k]; }
        }
        o += 3 + l;
    }
    if (!nombre[0]) {                           /* los que ya llevan un grupo lo dicen solo en el campo WPS */
        const UCHAR *w = P; ULONG q = N;
        for (; (s = Ie(w, q, 221, &k)) != NULL; q -= (ULONG)(s + k - w), w = s + k) if (k >= 4 && s[0] == 0 && s[1] == 0x50 && s[2] == 0xF2 && s[3] == 4)
            for (ULONG o = 4; o + 4 <= k; ) { const ULONG l = (s[o + 2] << 8) | s[o + 3]; if (l > k - o - 4) break; if (s[o] == 0x10 && s[o + 1] == 0x11) for (ULONG x = 0; x < min(l, 32); x++) nombre[x] = s[o + 4 + x] < 32 || s[o + 4 + x] == '%' ? '.' : (CHAR)s[o + 4 + x]; o += 4 + l; }
    }
    n = CampoWfa(P, N, 10, c, sizeof(c)); tele = n >= 9 && c[0] == 0;
    for (i = 0; i < g_Dir.N; i++) if (!memcmp(g_Dir.A[i].Dir, dir, 6)) break;
    if (i == ARRAYSIZE(g_Dir.A) || (i < g_Dir.N && (g_Dir.A[i].Tele || !tele))) return;       /* ya dicho, y sin nada nuevo */
    if (i == g_Dir.N) g_Dir.N++;
    RtlCopyMemory(g_Dir.A[i].Dir, dir, 6); g_Dir.A[i].Tele = tele;
    s = Ie(P, N, 0, &k);
    Log("DIRECTO: aparato %u: \"%s\", canal %u, %d dBm, clase %u, capacidades %04X, %s (%02X:..:%02X)", i + 1, nombre, R->Canal, R->Dbm, tipo, cap, s && k > 7 ? "con grupo ya hecho" : "esperando", dir[0], dir[5]);
    if (tele) { const ULONG m = (c[3] << 8) | c[4]; Log("DIRECTO:   MIRACAST: %s, %s, puerto %u, hasta %u Mbit/s (%04X)", clase[m & 3], (m >> 4) & 3 ? "disponible" : "ocupado", (c[5] << 8) | c[6], (c[7] << 8) | c[8], m); }
}
static VOID DirectoMirarRedes(VOID)
{
    for (ULONG i = 0; i < ARRAYSIZE(g_Red); i++) {
        const RED *r = &g_Red[i];
        if (!r->Hay || r->N < 36 || (LONG)(r->Cuando - g_Dir.Desde) < 0) continue;
        DirectoContar(r, r->T + 36, r->N - 36);
        if (r->OtraN > 36 && (LONG)(r->OtraCuando - g_Dir.Desde) >= 0) DirectoContar(r, r->Otra + 36, r->OtraN - 36);
    }
}
/* Las conexiones de mentira que hacen falta para Wi-Fi Direct: se piden a la radio y se quitan.  No llegan a emitir */
static VOID DirectoProbar(VOID)
{
    if (g_PapelAlta) return;                    /* la segunda conexion ya esta en uso */
    static const struct { ULONG Tipo, Sub; PCSTR Que; } v[] = { { 2, 1, "buscar" }, { 2, 2, "entrar en un grupo" }, { 1, 3, "llevar el grupo" } };
    for (ULONG i = 0; i < ARRAYSIZE(v); i++) {
        ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x56, 20); UCHAR m[6]; BOOLEAN ok; ULONG t0;
        RtlCopyMemory(m, g_Mac, 6); m[0] |= 2; m[4] ^= (UCHAR)(0x80 + i);
        p[0] = 1; p[1] = v[i].Tipo; p[2] = v[i].Sub; PonMac(p + 3, m);
        ok = WmiMandar(&o, 0x5001);
        for (t0 = Ms(); ok && Ms() - t0 < 50; ) { Vuelta(); Espera(1); }
        if (ok) { o = Nueva(); p = Tlv(&o, 0x57, 4); p[0] = 1; ok = WmiMandar(&o, 0x5002); }
        for (t0 = Ms(); ok && Ms() - t0 < 50; ) { Vuelta(); Espera(1); }
        ok = ok && PdevPon(0x22, 1) && g_Wlfw && Vivo();       /* una orden cualquiera: si la acepta, sigue viva */
        Log("DIRECTO: otra conexion para %s: %s", v[i].Que, ok ? "la radio la admite" : "LA RADIO NO CONTESTA");
        if (!ok) return;
    }
}
static VOID DirectoEmpezar(VOID)
{
    if (!g_Lista || !g_Encendida) { Log("DIRECTO: el Wi-Fi esta %s", g_Lista ? "apagado" : "sin arrancar"); Log("DIRECTO: fin, 0 aparatos"); return; }
    if (g_Dir.Va) return;
    RtlZeroMemory(&g_Dir, sizeof(g_Dir)); g_Dir.Va = TRUE; g_Dir.Desde = g_Dir.Siguiente = Ms();
    Log("DIRECTO: a buscar, %u s%s", DIRECTO_MS / 1000, g_Conectado ? ", conectados a una red" : "");
}
/* ---- lo que pide Windows ---- */
static struct {
    BOOLEAN Va; ULONG Tx, Desde, Siguiente, Hechas, Repite, Entre, CanalN, IeN; USHORT Puerto; UCHAR Canal[12], Ie[256], Nombre[32]; ULONG NombreN;
} g_Des;                                        /* la busqueda en marcha */
static struct { UCHAR Nombre[32], Tipo[8], Pide[200]; ULONG NombreN, PideN, Metodos; UCHAR Cap; BOOLEAN Hay; } g_Yo;     /* lo que Windows quiere que digamos de la tablet */
static BOOLEAN LlevaWfa(const UCHAR *P, ULONG N, UCHAR Tipo) { const UCHAR *r; ULONG k; for (; (r = Ie(P, N, 221, &k)) != NULL; N -= (ULONG)(r + k - P), P = r + k) if (k >= 4 && r[0] == 0x50 && r[1] == 0x6F && r[2] == 0x9A && r[3] == Tipo) return TRUE; return FALSE; }

/* Los campos de la llamada: los de Windows y, de los nuestros, los que el no traiga */
static VOID DescubrirCampos(VOID)
{
    UCHAR n[256]; ULONG o = 0, total = DirectoCampos(n);
    g_LlamarIeN = 0;
    if (g_Des.IeN + g_Yo.PideN + total > sizeof(g_LlamarIe)) return;
    /* los de esta busqueda mandan; los de siempre, solo si no trae: con las dos cosas iban dos campos WPS distintos */
    if (g_Des.IeN) { RtlCopyMemory(g_LlamarIe, g_Des.Ie, g_Des.IeN); g_LlamarIeN = g_Des.IeN; }
    else { RtlCopyMemory(g_LlamarIe, g_Yo.Pide, g_Yo.PideN); g_LlamarIeN = g_Yo.PideN; }
    while (o + 6 <= total) {
        const ULONG l = 2 + n[o + 1]; const BOOLEAN wps = n[o + 2] == 0;
        if (!(wps ? EsWps(g_LlamarIe, g_LlamarIeN) : LlevaWfa(g_LlamarIe, g_LlamarIeN, n[o + 5]))) { RtlCopyMemory(g_LlamarIe + g_LlamarIeN, n + o, l); g_LlamarIeN += l; }
        o += l;
    }
}
/* Que nos ha llegado de cada uno: a Windows no le basta la baliza, que no lleva los datos del aparato (atributo 13) */
static VOID DirectoTramas(const RED *R)
{
    static ULONG dichas; static struct { UCHAR Dir[6]; UCHAR Que; } v[8]; static ULONG vn; ULONG i; const ULONG resp = !R->Baliza ? R->N : R->OtraN, bal = R->Baliza ? R->N : R->OtraN;
    const UCHAR *t[2] = { R->Baliza ? R->Otra : R->T, R->Baliza ? R->T : R->Otra }; const ULONG n[2] = { resp, bal }; const UCHAR que = (UCHAR)((resp > 36) | ((bal > 36) << 1) | ((R->Wps == 3) << 2));
    for (i = 0; i < vn; i++) if (!memcmp(v[i].Dir, R->Dir, 6)) break;
    if (i < vn && v[i].Que == que) return;
    if (i == vn) { if (vn == ARRAYSIZE(v)) return; vn++; RtlCopyMemory(v[i].Dir, R->Dir, 6); }
    v[i].Que = que;
    if (dichas++ > 20) return;
    Log("DIRECTO:   de %02X:..:%02X hay %s%s", R->Dir[0], R->Dir[5], resp > 36 ? "respuesta " : "", bal > 36 ? "baliza" : "");
    for (ULONG x = 0; x < 2; x++) if (n[x] > 36) {
        UCHAR c[600]; const ULONG m = CampoWfa(t[x] + 36, n[x] - 36, 9, c, sizeof(c)); CHAR s[100]; ULONG k = 0;
        for (ULONG o = 0; o + 3 <= m && k < 90; o += 3 + L16(c + o + 1)) { if (c[o] > 9) s[k++] = (CHAR)('0' + c[o] / 10 % 10); s[k++] = (CHAR)('0' + c[o] % 10); s[k++] = ' '; }
        s[k] = 0;
        NucleoVuelca(x ? "DIRECTO:   su baliza" : "DIRECTO:   su respuesta", 0, R->Canal, t[x] + 24, n[x] - 24); Log("DIRECTO:   atributos: %s", s);
    }
}
static VOID DescubrirContar(VOID)               /* a Windows, los aparatos: los que llevan el campo de Wi-Fi Direct */
{
    for (ULONG i = 0; i < ARRAYSIZE(g_Red); i++) {
        RED *r = &g_Red[i]; TIRA t; ULONG a; LONG v[2];
        if (!r->Hay || r->N < 36 || (LONG)(r->Cuando - g_Des.Desde) < 0) continue;
        if (!LlevaWfa(r->T + 36, r->N - 36, 9) && !(r->OtraN > 36 && LlevaWfa(r->Otra + 36, r->OtraN - 36, 9))) continue;
        DirectoContar(r, r->T + 36, r->N - 36); if (r->OtraN > 36) DirectoContar(r, r->Otra + 36, r->OtraN - 36);
        DirectoTramas(r);
        t = WNueva(); a = WAbre(&t, 0x8);
        WPon(&t, 0x2, r->Dir, 6);
        if (!r->Baliza) WPon(&t, 0x9, r->T + 24, r->N - 24);
        if (r->OtraN && Ms() - r->OtraCuando < 15000) WPon(&t, r->Baliza ? 0x9 : 0xA, r->Otra + 24, r->OtraN - 24);
        if (r->Baliza) WPon(&t, 0xA, r->T + 24, r->N - 24);
        v[0] = r->Dbm; v[1] = (LONG)Calidad(r->Dbm); WPon(&t, 0xB, v, 8);
        v[0] = (LONG)r->Canal; v[1] = r->Mhz < 5000 ? 1 : 2; WPon(&t, 0x3A, v, 8);
        WCierra(&t, a);
        if (!t.Mal) RedAviso(A_REDES, 0, 0, g_Des.Puerto, 0, t.B, t.N);
    }
}
static VOID DescubrirFin(LONG Estado)
{
    if (!g_Des.Va) return;
    g_Des.Va = FALSE;
    if (g_Esc.Va && g_Esc.Directo) BusquedaFin(0);
    g_LlamarN = g_LlamarIeN = 0;
    { static ULONG dichos; if (dichos++ < 40) Log("DIRECTO: Windows, busqueda acabada: %u vueltas", g_Des.Hechas); }
    Fin(Q_DESCUBRIR, g_Des.Tx, g_Des.Puerto, Estado);
}
static VOID Descubrir(const ENCARGO *O)
{
    const UCHAR *p, *q, *c; ULONG n, k, t;
    DescubrirFin(0);
    RtlZeroMemory(&g_Des, sizeof(g_Des)); g_Des.Va = TRUE; g_Des.Tx = O->Tx; g_Des.Puerto = O->Puerto; g_Des.Desde = g_Des.Siguiente = Ms(); g_Des.Repite = 1;
    if (!g_Dir.Va) { RtlZeroMemory(&g_Dir, sizeof(g_Dir)); g_Dir.Desde = g_Des.Desde; }     /* para apuntar cada aparato una vez por busqueda */
    p = WTlv(O->D, O->N, 0xA9, 0, &n);          /* tipo, entera, clase, servicios, veces, espera: sin huecos */
    if (p && n >= 18) { g_Des.Repite = p[13]; g_Des.Entre = L32(p + 14); if (L32(p) == 4) { static const UCHAR s[] = { 1, 6, 11 }; RtlCopyMemory(g_Des.Canal, s, 3); g_Des.CanalN = 3; } }
    for (ULONG i = 0; (p = WTlv(O->D, O->N, 0xE8, i, &n)) != NULL; i++) for (ULONG j = 0; (q = WTlv(p, n, 0x2C, j, &k)) != NULL; j++) if ((c = WTlv(q, k, 0x41, 0, &t)) != NULL)
        for (ULONG x = 0; x + 4 <= t && g_Des.CanalN < sizeof(g_Des.Canal); x += 4) { ULONG y = 0; while (y < g_Des.CanalN && g_Des.Canal[y] != (UCHAR)L32(c + x)) y++; if (y == g_Des.CanalN && MhzDe(L32(c + x))) g_Des.Canal[g_Des.CanalN++] = (UCHAR)L32(c + x); }
    p = WTlv(O->D, O->N, 0x3B, 0, &n);
    if (p && n > 7 && n <= 32 && !memcmp(p, "DIRECT-", 7)) {       /* a uno concreto, del que ya se sabe el canal: Windows lo repite hasta que el otro abre el boton */
        RtlCopyMemory(g_Des.Nombre, p, n); g_Des.NombreN = n;
        for (ULONG i = 0; i < ARRAYSIZE(g_Red) && !g_Des.CanalN; i++) { ULONG l = 0; const UCHAR *x = g_Red[i].Hay && g_Red[i].N > 36 ? Ie(g_Red[i].T + 36, g_Red[i].N - 36, 0, &l) : NULL; if (x && l == n && !memcmp(x, p, n)) { g_Des.Canal[0] = (UCHAR)g_Red[i].Canal; g_Des.CanalN = 1; } }
    }
    for (ULONG i = 0; (p = WTlv(O->D, O->N, 0x5, i, &n)) != NULL; i++) if (n <= sizeof(g_Des.Ie) - g_Des.IeN) { RtlCopyMemory(g_Des.Ie + g_Des.IeN, p, n); g_Des.IeN += n; }
    { static ULONG dichos; if (dichos++ < 40) Log("DIRECTO: Windows pide buscar: %u veces, cada %u ms, %u canales, %u bytes suyos", g_Des.Repite, g_Des.Entre, g_Des.CanalN, g_Des.IeN); }
}

/* ---- tramas de accion: pedir y contestar el emparejado ---- */
static const UCHAR g_Accion[6] = { 4, 9, 0x50, 0x6F, 0x9A, 9 };
/* Que clase es cada una en la trama (0 a 8), segun el numero de Windows (1 a 7) */
static const UCHAR g_Clase[8] = { 0xFF, 0, 1, 2, 3, 4, 7, 8 };
static struct { UCHAR Dir[6]; ULONG Clase, Ficha, Canal; BOOLEAN Hay; ULONG N; UCHAR D[700]; } g_Vino;      /* la ultima que ha llegado, con sus campos */
/* Escuchar: estar un rato de cada tanto en un canal por si otro nos busca o nos contesta mas tarde (una tele, mientras alguien acepta en ella) */
static struct { BOOLEAN Va; ULONG Estado, Canal, Cuando; } g_Escu;
static BOOLEAN DirectoAccion(const UCHAR *D, ULONG N, ULONG Canal)
{
    TIRA t; ULONG a, tipo; static ULONG dichos;
    if (N < 32 || (D[1] & 0x40) || memcmp(D + 24, g_Accion, 6) || memcmp(D + 4, g_Mac, 6)) return FALSE;
    for (tipo = 1; tipo < 8 && g_Clase[tipo] != D[30]; tipo++) ;
    if (dichos++ < 60) Log("DIRECTO: llega la trama %u de %02X:..:%02X, ficha %u, %u bytes", D[30], D[10], D[15], D[31], N);
    if (tipo == 8) return TRUE;
    RtlCopyMemory(g_Vino.Dir, D + 10, 6); g_Vino.Clase = D[30]; g_Vino.Ficha = D[31]; g_Vino.Canal = Canal; g_Vino.N = min(N - 32, sizeof(g_Vino.D)); RtlCopyMemory(g_Vino.D, D + 32, g_Vino.N); g_Vino.Hay = TRUE;
    NucleoVuelca("  sus campos", D[30], 0, D + 32, N - 32);
    if (g_PAparato == SIN_PUERTO) return TRUE;
    t = WNueva(); a = WAbre(&t, 0x79);
    { const ULONG b = WAbre(&t, 0x7A); W32b(&t, tipo); WMas(&t, D + 10, 6); W8b(&t, D[31]); WCierra(&t, b); }
    WPon(&t, 0x90, D + 32, N - 32);
    WCierra(&t, a);
    if (!t.Mal) RedAviso(A_ACCION, 0, 0, g_PAparato, 0, t.B, t.N);
    return TRUE;
}
/* Irse a un canal un rato, sin soltar la red de casa: una busqueda de un solo canal, callada, como hace Linux */
static BOOLEAN CanalLanzar(ULONG Mhz, ULONG Rato)
{
    static ULONG num; ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x4D, 100); const ULONG id = 0xA800 | (++num & 0x7FF);
    p[0] = id; p[1] = 0xA001; p[2] = g_Cual; p[3] = 3; p[4] = 0x11F; p[5] = p[6] = Rato; p[7] = 50; p[8] = 500; p[12] = Rato + 500;
    p[14] = 1 | 0x20; p[15] = Rato; p[16] = 1; p[17] = 1; p[20] = 3;
    p = Tlv(&o, 0x10, 4); p[0] = Mhz; Tlv(&o, 0x13, 0); p = Tlv(&o, 0x13, 8); PonMac(p, g_Todos); Tlv(&o, 0x11, 0);
    g_BuscaFin = g_EnCanal = FALSE; g_Buscando = id;
    if (WmiMandar(&o, 0x3001)) return TRUE;
    g_Buscando = 0; return FALSE;
}
static BOOLEAN CanalIr(ULONG Mhz, ULONG Rato) { return CanalLanzar(Mhz, Rato) && RadioEspera(&g_EnCanal, 1500); }
static VOID Rato(ULONG Cuanto, const volatile BOOLEAN *Hasta) { for (const ULONG t0 = Ms(); Ms() - t0 < Cuanto && !(Hasta && *Hasta) && Vivo(); ) { Vuelta(); Salir(); RedToca(); Espera(1); } }

static ULONG DirectoP2p(UCHAR *B, const UCHAR *Grupo, ULONG Gn, UCHAR CapGrupo)     /* nuestro campo de Wi-Fi Direct para una trama de accion */
{
    static const UCHAR tipo[8] = { 0, 1, 0x00, 0x50, 0xF2, 0x04, 0, 9 }; ULONG o = 6, n = g_Yo.NombreN ? g_Yo.NombreN : 7; const ULONG met = g_Yo.Metodos ? g_Yo.Metodos : 0x0188;
    B[0] = 221; B[2] = 0x50; B[3] = 0x6F; B[4] = 0x9A; B[5] = 9;
    B[o++] = 2; B[o++] = 2; B[o++] = 0; B[o++] = g_Yo.Hay ? g_Yo.Cap : 0x25; B[o++] = CapGrupo;
    B[o++] = 13; B[o++] = (UCHAR)(21 + n); B[o++] = 0; RtlCopyMemory(B + o, g_Mac, 6); o += 6; B[o++] = (UCHAR)(met >> 8); B[o++] = (UCHAR)met; RtlCopyMemory(B + o, g_Yo.Hay ? g_Yo.Tipo : tipo, 8); o += 8; B[o++] = 0;
    B[o++] = 0x10; B[o++] = 0x11; B[o++] = 0; B[o++] = (UCHAR)n; RtlCopyMemory(B + o, g_Yo.NombreN ? g_Yo.Nombre : (const UCHAR *)"SM-T500", n); o += n;
    if (Gn) { B[o++] = 15; B[o++] = (UCHAR)Gn; B[o++] = 0; RtlCopyMemory(B + o, Grupo, Gn); o += Gn; }
    B[1] = (UCHAR)(o - 2);
    return o;
}
/* Lo que dice de si uno que entra en un grupo: los datos del aparato y, si el otro es una pantalla, que queremos mandarle imagen */
static ULONG DirectoAsociar(UCHAR *B, const ENLACE *E)
{
    ULONG o = 0; const RED *r = E->R;
    if (!LlevaWfa(E->Mas, E->MasN, 9)) o = DirectoP2p(B, NULL, 0, 0);
    if (!LlevaWfa(E->Mas, E->MasN, 10) && (LlevaWfa(r->T + 36, r->N - 36, 10) || (r->OtraN > 36 && LlevaWfa(r->Otra + 36, r->OtraN - 36, 10)))) { RtlCopyMemory(B + o, g_Tele, sizeof(g_Tele)); o += sizeof(g_Tele); }
    return o;
}
/* La segunda conexion de la radio: como cliente de un grupo (estacion, subtipo 2), con la direccion que Windows le da a la tarjeta del papel */
static VOID PapelBaja(VOID);
static BOOLEAN g_PapelDueno;
static BOOLEAN PapelAlta(BOOLEAN Dueno)         /* Dueno: punto de acceso (subtipo 3); si no, cliente */
{
    ORDEN o; ULONG *p; const ULONG a = g_Cual; BOOLEAN ok; static BOOLEAN turnos;
    if (g_PapelAlta && g_PapelDueno != Dueno) PapelBaja();
    if (g_PapelAlta) return TRUE;
    /* que reparta bien el tiempo entre dos canales: Linux se lo pide al arrancar a las radios que saben */
    if (!turnos && TieneServicio(39)) { turnos = TRUE; o = Nueva(); p = Tlv(&o, 0xCF, 4); p[0] = 1; if (!WmiMandar(&o, 0x21001)) return FALSE; }
    RtlCopyMemory(g_MacDos, g_DirPapel, 6);
    o = Nueva(); p = Tlv(&o, 0x56, 20); p[0] = 1; p[1] = Dueno ? 1 : 2; p[2] = Dueno ? 3 : 2; PonMac(p + 3, g_MacDos);
    if (!WmiMandar(&o, 0x5001)) return FALSE;
    g_PapelAlta = TRUE; g_PapelDueno = Dueno; g_Cual = 1;
    ok = VdevPon(0x30, 1) && VdevPon(0x22, 1) && VdevPon(0x1, 2347);
    if (ok && Dueno) {                          /* el propio punto de acceso se da de alta: a su nombre va la clave de todos.  Y a quien no de senales en 2 minutos, fuera */
        g_EquipoHay = FALSE; ok = PuntoOrden(0x61, 0x6001, g_MacDos, 16);
        if (ok && !RadioEspera(&g_EquipoHay, 2000)) Log("HTT: no confirma el alta del punto de acceso; se sigue");
        ok = ok && PdevPon(0xD, 320) && VdevPon(0x28, 60) && VdevPon(0x29, 90) && VdevPon(0x2A, 120) && VdevPon(0x20, 1);      /* 0x20: entre clientes, los pasa la radio */
    }
    g_Cual = a;
    Log("DIRECTO: segunda conexion de la radio: %s", ok ? "dada de alta" : "NO");
    return ok;
}
static VOID PapelBaja(VOID)
{
    ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x57, 4);
    if (!g_PapelAlta) return;
    if (g_PapelDueno) { const ULONG a = g_Cual; g_Cual = 1; EquipoBaja(g_MacDos); g_Cual = a; o = Nueva(); p = Tlv(&o, 0x57, 4); }
    p[0] = 1; g_PapelAlta = FALSE; g_VdevFuera = FALSE;
    /* la quita cuando puede: si se le pide otra antes de que avise, se cae (wlan_vdev_create:906; 2-ene, al pasar de llevar un grupo a entrar en otro) */
    if (WmiMandar(&o, 0x5002) && !RadioEspera(&g_VdevFuera, TieneServicio(92) ? 3000 : 200) && TieneServicio(92)) Log("DIRECTO: la radio no confirma que ha quitado la segunda conexion");
}
/* ---- acordar quien lleva el grupo, e invitar: los atributos de cada trama (Wi-Fi Peer-to-Peer, tablas 4.2.9.x).  Numeros: primero el byte bajo ---- */
static UCHAR ClaseDe(ULONG Canal) { return Canal <= 13 ? 81 : Canal <= 48 ? 115 : Canal <= 64 ? 118 : Canal <= 144 ? 121 : 125; }
static ULONG AtPon(UCHAR *B, ULONG O, UCHAR Num, const VOID *D, ULONG N) { B[O] = Num; B[O + 1] = (UCHAR)N; B[O + 2] = (UCHAR)(N >> 8); if (N) RtlCopyMemory(B + O + 3, D, N); return O + 3 + N; }
static ULONG AtCanal(UCHAR *B, ULONG O, UCHAR Num, ULONG Canal) { const UCHAR c[5] = { 'E', 'S', 4, ClaseDe(Canal), (UCHAR)Canal }; return AtPon(B, O, Num, c, 5); }
static const UCHAR *AtBusca(const UCHAR *C, ULONG N, UCHAR Num, ULONG *Tam) { *Tam = 0; for (ULONG o = 0; o + 3 <= N; ) { const ULONG l = L16(C + o + 1); if (l > N - o - 3) return NULL; if (C[o] == Num) { *Tam = l; return C + o + 3; } o += 3 + l; } return NULL; }
/* El otro admite este canal?  Lista suya (atributo 11): pais y, por cada clase, cuantos y cuales */
static BOOLEAN AdmiteCanal(const UCHAR *L, ULONG N, ULONG Canal)
{
    if (!L) return TRUE;
    for (ULONG o = 3; o + 2 <= N; o += 2 + L[o + 1]) for (ULONG i = 0; i < L[o + 1] && o + 2 + i < N; i++) if (L[o + 2 + i] == Canal && ((Canal <= 14) == (L[o] == 81 || L[o] == 82 || L[o] == 83 || L[o] == 84))) return TRUE;
    return FALSE;
}
static BOOLEAN CanalVale(ULONG C); static ULONG CanalCasa(VOID);          /* punto.h */
/* En que canal queremos el grupo: el de casa; si el otro no lo tiene, uno de 2,4 GHz */
static ULONG CanalAcordar(const UCHAR *L, ULONG N)
{
    static const UCHAR c[] = { 6, 1, 11, 36, 40, 44, 48 }; const ULONG casa = CanalCasa();
    if (casa && AdmiteCanal(L, N, casa)) return casa;
    for (ULONG i = 0; i < sizeof(c); i++) if (CanalVale(c[i]) && AdmiteCanal(L, N, c[i])) return c[i];
    return 6;
}
static ULONG AtLista(UCHAR *B, ULONG O, const UCHAR *L, ULONG Ln)          /* los canales que admitimos; si se conocen los suyos, solo los de los dos */
{
    UCHAR c[40] = { 'E', 'S', 4 }; ULONG o = 3, n;
    for (ULONG v = 0; v < 2; v++) {
        n = 0; c[o] = v ? 115 : 81;
        for (ULONG k = v ? 36 : 1; k <= (v ? 48u : 13u); k += v ? 4 : 1) if (CanalVale(k) && AdmiteCanal(L, Ln, k)) c[o + 2 + n++] = (UCHAR)k;
        if (n) { c[o + 1] = (UCHAR)n; o += 2 + n; }
    }
    return AtPon(B, O, 11, c, o);
}
static ULONG AtAparato(UCHAR *B, ULONG O)      /* quienes somos */
{
    static const UCHAR tipo[8] = { 0, 1, 0x00, 0x50, 0xF2, 0x04, 0, 9 }; UCHAR d[60]; ULONG o = 0; const ULONG n = g_Yo.NombreN ? g_Yo.NombreN : 7, met = g_Yo.Metodos ? g_Yo.Metodos : 0x0188;
    RtlCopyMemory(d, g_Mac, 6); o = 6; d[o++] = (UCHAR)(met >> 8); d[o++] = (UCHAR)met; RtlCopyMemory(d + o, g_Yo.Hay ? g_Yo.Tipo : tipo, 8); o += 8; d[o++] = 0;
    d[o++] = 0x10; d[o++] = 0x11; d[o++] = 0; d[o++] = (UCHAR)n; RtlCopyMemory(d + o, g_Yo.NombreN ? g_Yo.Nombre : (const UCHAR *)"SM-T500", n); o += n;
    return AtPon(B, O, 13, d, o);
}
/* El campo de las tramas 1 a 5.  G: el grupo (direccion y nombre), si lo lleva.  Devuelve 0 si faltan datos en la orden */
static ULONG DirectoTrato(UCHAR *B, const ENCARGO *O, ULONG Tipo, ULONG *Mhz)
{
    static const struct { USHORT Todo, Datos, Min; } t[6] = { { 0 }, { 0x6D, 0x6E, 14 }, { 0x6F, 0x71, 15 }, { 0x88, 0xAA, 3 }, { 0x7B, 0x7C, 6 }, { 0x7E, 0x80, 5 } }; static UCHAR suyo[700];
    const UCHAR *q, *d, *c, *lista = NULL, *op = NULL, *g, *x; ULONG k, n = 0, m, o = 6, ln = 0, on = 0, sn = 0, canal; UCHAR grupo[40]; ULONG gn = 0, v[2]; const UCHAR cap = g_Yo.Hay ? g_Yo.Cap : 0x25;
    q = WTlv(O->D, O->N, t[Tipo].Todo, 0, &k); d = q ? WTlv(q, k, t[Tipo].Datos, 0, &n) : NULL;
    if (!d || n < t[Tipo].Min) return 0;
    c = WTlv(q, k, 0x82, 0, &m); if (c && m >= 8 && MhzDe(L32(c + 4)) && (Tipo == 1 || Tipo == 3)) *Mhz = MhzDe(L32(c + 4));        /* donde escucha el otro */
    g = WTlv(q, k, 0x75, 0, &m);
    if (g) { ULONG a1, a2; const UCHAR *h = WTlv(g, m, 0x91, 0, &a1), *s = WTlv(g, m, 0x3B, 0, &a2); if (h && a1 >= 6 && s && a2 <= 32) { RtlCopyMemory(grupo, h, 6); RtlCopyMemory(grupo + 6, s, a2); gn = 6 + a2; } }
    if (Tipo != 1 && Tipo != 4) { sn = CampoWfa(g_Vino.D, g_Vino.N, 9, suyo, sizeof(suyo)); lista = AtBusca(suyo, sn, 11, &ln); op = AtBusca(suyo, sn, 17, &on); }
    canal = CanalAcordar(lista, ln);
    if (c && Tipo >= 4 && (x = WTlv(q, k, 0x82, 0, &m)) != NULL && m >= 8 && CanalVale(L32(x + 4))) canal = L32(x + 4);      /* el del grupo que ya llevamos */
    else if (Tipo == 3 && !gn && op && on >= 5 && MhzDe(op[4])) canal = op[4];      /* lo lleva el otro: donde ha dicho el */
    B[0] = 221; B[2] = 0x50; B[3] = 0x6F; B[4] = 0x9A; B[5] = 9;
#define TIEMPOS(p) (v[0] = min(L16(p) / 10, 255), v[1] = min(L16((p) + 2) / 10, 255))       /* Windows los da en ms; van de 10 en 10 */
    if (Tipo <= 3) {
        const UCHAR *z = Tipo == 1 ? d : d + 1; UCHAR cg[2] = { cap, 0 };      /* en las respuestas, primero el estado */
        if (Tipo != 1) o = AtPon(B, o, 0, d, 1);
        cg[1] = Tipo == 3 ? d[1] : z[12]; o = AtPon(B, o, 2, cg, 2);
        if (Tipo <= 2) {
            const UCHAR ganas = (UCHAR)((z[0] << 1) | (z[1] & 1)); UCHAR ti[2];
            TIEMPOS(z + 2); ti[0] = (UCHAR)v[0]; ti[1] = (UCHAR)v[1];
            o = AtPon(B, o, 4, &ganas, 1); o = AtPon(B, o, 5, ti, 2);
            if (Tipo == 1) o = AtCanal(B, o, 6, g_Escu.Canal ? g_Escu.Canal : 6);
            o = AtPon(B, o, 9, z + 6, 6);
        }
        o = AtLista(B, o, lista, ln); if (Tipo <= 2) o = AtAparato(B, o);
        if (gn) o = AtPon(B, o, 15, grupo, gn);
        o = AtCanal(B, o, 17, canal);
    } else {
        const UCHAR *z = Tipo == 5 ? d + 1 : d; UCHAR ti[2];
        if (Tipo == 5) o = AtPon(B, o, 0, d, 1);
        TIEMPOS(z); ti[0] = (UCHAR)v[0]; ti[1] = (UCHAR)v[1]; o = AtPon(B, o, 5, ti, 2);
        x = WTlv(q, k, 0x73, 0, &m); if (x && m >= 6) o = AtPon(B, o, 7, x, 6);
        o = AtLista(B, o, lista, ln);
        if (Tipo == 4) { o = AtAparato(B, o); if (gn) o = AtPon(B, o, 15, grupo, gn); }
        if (Tipo == 4 || x) o = AtCanal(B, o, 17, canal);
        if (Tipo == 4) o = AtPon(B, o, 18, d + 4, 1);
    }
#undef TIEMPOS
    if (o > 255) return 0;
    B[1] = (UCHAR)(o - 2);
    return o;
}
static LONG Pedir(const ENCARGO *O)             /* devuelve 0 y avisa ella con lo que se ha mandado, o el fallo */
{
    static UCHAR b[1400]; const UCHAR *p, *q, *r; ULONG n, k, m, o, tipo, espera, rato, mhz = 0, gn = 0; UCHAR dir[6], ficha, g[40], cap = 0; BOOLEAN salio = FALSE, ya; TIRA t; ULONG a, x, veces = 0, t0;
    p = WTlv(O->D, O->N, O->Que == Q_PEDIR ? 0x8B : 0xAD, 0, &n);
    if (!p || n < 19 || !g_Lista || !g_Encendida) return MAL;
    tipo = L32(p); RtlCopyMemory(dir, p + 4, 6); ficha = p[10]; espera = min(L32(p + 11), 3000); rato = min(max(L32(p + 15), 100), 1000);
    q = WTlv(O->D, O->N, 0x8, 0, &k); if (q && (r = WTlv(q, k, 0x3A, 0, &m)) != NULL && m >= 4) mhz = MhzDe(L32(r));
    if (!mhz && g_Vino.Hay && !memcmp(g_Vino.Dir, dir, 6)) mhz = MhzDe(g_Vino.Canal);
    for (ULONG i = 0; i < ARRAYSIZE(g_Red) && !mhz; i++) if (g_Red[i].Hay && !memcmp(g_Red[i].Dir, dir, 6)) mhz = g_Red[i].Mhz;
    Log("DIRECTO: Windows pide mandar la trama %u a %02X:..:%02X, ficha %u, %u MHz, %u ms y %u ms", tipo, dir[0], dir[5], ficha, mhz, espera, rato);
    if (!tipo || tipo > 7 || (!mhz && tipo >= 6)) { Log("DIRECTO: no se sabe mandar"); return MAL; }
    q = WTlv(O->D, O->N, tipo == 6 ? 0x83 : 0x87, 0, &k);
    if (q) {
        r = WTlv(q, k, tipo == 6 ? 0x85 : 0x113, 0, &m); if (r && m >= 1) cap = r[0];
        r = WTlv(q, k, 0x75, 0, &m);            /* el grupo: la direccion de quien lo lleva y su nombre */
        if (r) { const UCHAR *d, *s; ULONG dn, sn; d = WTlv(r, m, 0x91, 0, &dn); s = WTlv(r, m, 0x3B, 0, &sn); if (d && dn >= 6 && s && sn <= 32) { RtlCopyMemory(g, d, 6); RtlCopyMemory(g + 6, s, sn); gn = 6 + sn; } }
    }
    o = Cabecera(b, 0xD0, dir); RtlCopyMemory(b + o, g_Accion, 6); o += 6; b[o++] = g_Clase[tipo]; b[o++] = ficha;
    x = o; n = tipo >= 6 ? DirectoP2p(b + o, g, gn, cap) : DirectoTrato(b + o, O, tipo, &mhz); o += n;
    if (!n || !mhz) { Log("DIRECTO: a la orden le faltan datos"); return MAL; }
    for (ULONG i = 0; (p = WTlv(O->D, O->N, 0x5, i, &n)) != NULL; i++) if (n <= 900 - o) { RtlCopyMemory(b + o, p, n); o += n; }
    if (tipo >= 6 && !EsWps(b + x, o - x)) { static const UCHAR wps[] = { 221, 10, 0x00, 0x50, 0xF2, 0x04, 0x10, 0x08, 0, 2, 0x00, 0x80 }; RtlCopyMemory(b + o, wps, sizeof(wps)); o += sizeof(wps); }        /* con el boton */
    /* a una pantalla se le dice que queremos mandarle imagen: sin esto contesta que si, pero no abre el boton (1-ene) */
    if (PideTele(O->D, O->N) && !LlevaWfa(b + x, o - x, 10)) { RtlCopyMemory(b + o, g_Tele, sizeof(g_Tele)); o += sizeof(g_Tele); }
    NucleoVuelca("  mandamos", tipo, 0, b + x, o - x);
    const BOOLEAN pide = O->Que == Q_PEDIR; const ULONG ventana = min(max(espera, 300), 1500);
    DescubrirFin(0); BusquedaFin(0);
    /* si ya estamos escuchando en ese canal, se contesta desde alli: el otro solo espera 100 ms */
    ya = g_Escu.Va && g_Buscando && g_EnCanal && !g_BuscaFin && MhzDe(g_Escu.Canal) == mhz && O->Que == Q_RESPONDER;
    if (!ya) BuscarParar();
    g_Escu.Va = FALSE;
    g_Vino.Hay = FALSE;
    /* NO se da de alta al otro en la conexion de casa: con firmware como este no hace falta (Linux, ath10k_mac_tx_frm_has_freq) y dejaba la red de casa muerta (1-ene).
       Si asi no saliera, por la segunda conexion */
    for (ULONG v = 0; v < 2 && !salio && !g_Vino.Hay && !RedAbortar(O->Tx) && Vivo(); v++) {
        if (v && g_PtoVa) break;       /* la segunda la ocupa nuestro grupo */
        if (v) { BuscarParar(); Log("DIRECTO: no sale por la conexion de casa: por la segunda"); if (!PapelAlta(FALSE)) break; }
        g_Cual = v; t0 = Ms();
        /* quien tambien esta buscando escucha en su canal solo a ratos de 100 a 300 ms (un movil, 2-ene): al pedir se insiste todo lo que deja Windows.  Al contestar, cinco veces */
        for (BOOLEAN primera = TRUE; primera || (pide && !salio && !g_Vino.Hay && Ms() - t0 < (v ? 1000u : espera) && !RedAbortar(O->Tx) && Vivo()); primera = FALSE) {
        const ULONG t2 = Ms();
        if (!primera) { BuscarParar(); Rato(60, &g_Vino.Hay); }
        if ((ya && !v && primera) || CanalIr(mhz, ventana + rato)) {
            g_FueraMhz = mhz;
            for (ULONG n2 = 0; (pide ? !n2 || Ms() - t2 < ventana : n2 < 5) && !salio && !g_Vino.Hay && (!n2 || Ms() - t0 < espera) && !RedAbortar(O->Tx) && Vivo(); n2++, veces++) {
                g_Salio = FALSE;
                if (!GestionMandar(b, o)) break;
                for (const ULONG t1 = Ms(); Ms() - t1 < 150 && !(g_Salio && g_SalioN == g_GestionN) && !g_Vino.Hay; ) { Vuelta(); Salir(); RedToca(); Espera(1); }
                salio = g_Salio && g_SalioN == g_GestionN && !g_SalioMal;
                if (!salio) Rato(20, &g_Vino.Hay);
            }
            g_FueraMhz = 0;
            if (salio || g_Vino.Hay) Rato(rato, tipo == 6 || tipo == 1 || tipo == 2 || tipo == 4 ? &g_Vino.Hay : NULL);
        } else { Log("DIRECTO: la radio no va a ese canal"); break; }
        }
        g_Cual = 0;
    }
    BuscarParar();
    Log("DIRECTO: la trama %s en %u veces (%u), %s", salio ? "ha llegado" : "NO ha llegado", veces, g_SalioMal, g_Vino.Hay ? "CONTESTA" : "sin contestacion");
    if (!salio && !g_Vino.Hay) return MAL;
    t = WNueva(); a = WAbre(&t, 0xAF);
    { const ULONG c = WAbre(&t, 0xAE); WMas(&t, dir, 6); W8b(&t, ficha); WCierra(&t, c); }
    WPon(&t, 0x90, b + x, o - x); WCierra(&t, a);
    RedAviso(A_FIN, O->Que, O->Tx, O->Puerto, 0, t.B, t.N);
    return 0;
}
static VOID Anunciar(const ENCARGO *O)          /* como quiere Windows que nos presentemos */
{
    const UCHAR *p, *q; ULONG n, k;
    if ((p = WTlv(O->D, O->N, 0x96, 0, &n)) != NULL) {
        q = WTlv(p, n, 0x86, 0, &k);
        if (q && k >= 16) { g_Yo.Metodos = L16(q + 6); g_Yo.Tipo[0] = q[9]; g_Yo.Tipo[1] = q[8]; RtlCopyMemory(g_Yo.Tipo + 2, q + 10, 4); g_Yo.Tipo[6] = q[15]; g_Yo.Tipo[7] = q[14]; }
        q = WTlv(p, n, 0x92, 0, &k); if (q && k) { g_Yo.NombreN = min(k, 32); RtlCopyMemory(g_Yo.Nombre, q, g_Yo.NombreN); }
    }
    if ((p = WTlv(O->D, O->N, 0x84, 0, &n)) != NULL && n >= 1) { g_Yo.Cap = p[0]; g_Yo.Hay = g_Yo.Tipo[3] != 0; }
    if ((p = WTlv(O->D, O->N, 0x8A, 0, &n)) != NULL) { q = WTlv(p, n, 0x70, 0, &k); g_Yo.PideN = q && k <= sizeof(g_Yo.Pide) ? k : 0; if (g_Yo.PideN) RtlCopyMemory(g_Yo.Pide, q, k); }
}
static VOID PuntoCerrar(ULONG Estado); static LONG PuntoAbrir(const ENCARGO *O); static VOID PuntoContestar(const ENCARGO *O); static VOID PuntoAnunciar(const ENCARGO *O); static VOID PuntoEchar(const ENCARGO *O); static VOID CanalContar(ULONG Canal);      /* punto.h */
static LONG Entrar(const ENCARGO *O)            /* en el grupo de otro */
{
    LONG r;
    if (!g_Lista || !g_Encendida) return MAL;
    DescubrirFin(0); BusquedaFin(0); BuscarParar();
    if (g_SiestaVa) SiestaPoner(FALSE);         /* turnandose, que no se duerma */
    PuntoCerrar(7);
    if (!PapelAlta(FALSE)) return MAL;
    g_Cual = 1; r = Conectar(O);
    if (!r) CanalContar(g_ApCanal);
    if (!r) Log("DIRECTO: DENTRO DEL GRUPO%s, canal %u (en casa, %u)", g_En.Wps ? " para pedir la clave (WPS)" : "", g_ApCanal, g_ConectadoT[0] ? g_ApCanalT[0] : 0);
    g_Cual = 0;
    return r;
}
static VOID Salirse(VOID) { g_Cual = 1; if (g_Conectado || g_ApAlta || g_VdevVa) { Log("DIRECTO: fuera del grupo"); Soltar(TRUE, 7); } g_Cual = 0; }
/* Las ordenes que Windows da a las dos piezas de Wi-Fi Direct */
static VOID DirectoAtender(ENCARGO *O)
{
    LONG r = 0; const BOOLEAN papel = O->Puerto == g_PPapel; const UCHAR *p; ULONG n;
    { static ULONG dichos; if (O->Que != Q_CLAVES && dichos++ < 80) NucleoVuelca(O->Puerto == g_PAparato ? "DIRECTO: orden al aparato" : "DIRECTO: orden al papel", O->Que, O->Puerto, O->D, O->N); }
    switch (O->Que) {
    case Q_DESCUBRIR:
        if (!g_Lista || !g_Encendida) { Fin(O->Que, O->Tx, O->Puerto, 0); break; }
        Descubrir(O); break;                    /* el fin, cuando acabe */
    case Q_PEDIR: case Q_RESPONDER: r = Pedir(O); if (r) Fin(O->Que, O->Tx, O->Puerto, r); r = 0; break;
    case Q_ANUNCIAR: Anunciar(O); if (papel) PuntoAnunciar(O); break;
    case Q_ESCUCHAR:
        p = WTlv(O->D, O->N, 0x81, 0, &n); g_Escu.Estado = p && n >= 4 ? L32(p) : 0;
        p = WTlv(O->D, O->N, 0x82, 0, &n); g_Escu.Canal = p && n >= 8 && L32(p + 4) <= 14 && MhzDe(L32(p + 4)) ? L32(p + 4) : 6;
        if (!g_Escu.Estado && g_Escu.Va) { BuscarParar(); g_Escu.Va = FALSE; }
        g_Escu.Cuando = Ms();
        break;
    case Q_CONECTAR: case Q_CAMBIAR: Fin(O->Que, O->Tx, O->Puerto, papel ? Entrar(O) : MAL); break;
    case Q_DESCONECTAR: if (papel && g_PtoVa) PuntoEchar(O); else if (papel) Salirse(); Fin(O->Que, O->Tx, O->Puerto, 0); break;
    case Q_GRUPO: Fin(O->Que, O->Tx, O->Puerto, papel ? PuntoAbrir(O) : MAL); break;
    case Q_CERRAR: PuntoCerrar(7); Fin(O->Que, O->Tx, O->Puerto, 0); break;
    case Q_DEJAR_ENTRAR: PuntoContestar(O); break;
    case Q_CLAVES: r = MAL; if (papel && g_Lista) { g_Cual = 1; r = Claves(O); g_Cual = 0; } RtlSecureZeroMemory(O->D, O->N); break;
    case Q_CLAVES_FUERA: break;
    case Q_REINICIAR:
        if (!papel) DescubrirFin(0);
        else {
            PuntoCerrar(7); Salirse();
            p = WTlv(O->D, O->N, 0x99, 0, &n);  /* con que direccion quiere Windows esta tarjeta */
            if (p && n >= 6 && !(p[0] & 1) && memcmp(p, g_DirPapel, 6)) { Log("DIRECTO: Windows cambia la direccion de la tarjeta del grupo"); PapelBaja(); RtlCopyMemory(g_DirPapel, p, 6); }
        }
        Fin(O->Que, O->Tx, O->Puerto, 0); break;
    default: Fin(O->Que, O->Tx, O->Puerto, 0); break;
    }
    RedSuelta(O, r);
}

/* Nos llaman mientras escuchamos ("DIRECT-"): se dice quienes somos */
static VOID EscuchaContestar(const UCHAR *D, ULONG N)
{
    static UCHAR b[900]; static ULONG cuando, veces; static const UCHAR v[] = { 1, 8, 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C }; ULONG k, o; const UCHAR *s = Ie(D + 24, N - 24, 0, &k);
    if (!g_Escu.Va || !s || k != 7 || memcmp(s, "DIRECT-", 7) || !LlevaWfa(D + 24, N - 24, 9)) return;
    if (Ms() - cuando > 1000) { cuando = Ms(); veces = 0; }
    if (++veces > 10) return;
    o = Cabecera(b, 0x50, D + 10); RtlCopyMemory(b + 16, g_Mac, 6); RtlZeroMemory(b + o, 12); b[o + 8] = 100; b[o + 10] = 0x20; o += 12;
    b[o++] = 0; b[o++] = 7; RtlCopyMemory(b + o, "DIRECT-", 7); o += 7; RtlCopyMemory(b + o, v, sizeof(v)); o += sizeof(v); b[o++] = 3; b[o++] = 1; b[o++] = (UCHAR)g_Escu.Canal;
    { UCHAR c[256]; const ULONG n = DirectoCampos(c); const ULONG w = 2 + (ULONG)c[1];       /* en una respuesta no va "que quiero" (0x103A), sino "que soy" (0x103B) */
      for (ULONG i = 6; i + 4 <= w; ) { const ULONG l = (c[i + 2] << 8) | c[i + 3]; if (c[i] == 0x10 && c[i + 1] == 0x3A) { c[i + 1] = 0x3B; c[i + 4] = 0; } i += 4 + l; }
      RtlCopyMemory(b + o, c, w); o += w; (void)n; }
    o += DirectoP2p(b + o, NULL, 0, 0); RtlCopyMemory(b + o, g_Tele, sizeof(g_Tele)); o += sizeof(g_Tele);
    g_FueraMhz = MhzDe(g_Escu.Canal); GestionMandar(b, o); g_FueraMhz = 0;
}
/* Alta disponibilidad (24): 300 ms de cada 400.  Automatica (16): medio segundo de cada cinco, lo minimo que pide Windows.  Con un grupo en marcha, no */
static VOID EscucharMirar(VOID)
{
    const BOOLEAN puede = g_Escu.Estado >= 16 && g_Encendida && !g_Esc.Va && !g_Des.Va && !g_Dir.Va && !g_PtoVa && !g_VdevVaT[1];
    if (g_Escu.Va && (!puede || !g_Buscando || g_BuscaFin)) { if (g_Buscando && !g_BuscaFin) BuscarParar(); g_Escu.Va = FALSE; g_Escu.Cuando = Ms(); }
    if (!puede || g_Escu.Va || g_Buscando || Ms() - g_Escu.Cuando < (g_Escu.Estado >= 24 ? 100u : 4500u)) return;
    g_Escu.Va = CanalLanzar(MhzDe(g_Escu.Canal), g_Escu.Estado >= 24 ? 300 : 500); g_Escu.Cuando = Ms();
}
static VOID DirectoMirar(VOID)
{
    static const UCHAR social[] = { 1, 6, 11 };
    if (g_PapelAlta && g_PPapel == SIN_PUERTO) { PuntoCerrar(7); g_Cual = 1; if (g_Conectado || g_ApAlta || g_VdevVa) Desconectar(TRUE); g_Cual = 0; PapelBaja(); }       /* Windows ha quitado la tarjeta del grupo */
    EscucharMirar();
    if (g_Des.Va) {
        if (RedAbortar(g_Des.Tx) || !g_Encendida) { DescubrirFin(0); return; }
        if (g_Esc.Va || (LONG)(Ms() - g_Des.Siguiente) < 0) return;
        /* una vez, para Windows, es todo lo pedido y tres repasos a los canales donde escuchan */
        if (g_Des.Repite && g_Des.Hechas >= (g_Des.CanalN ? 2u : 4u) * g_Des.Repite) { DescubrirFin(0); return; }
        BusquedaNuestra();
        if (!g_Esc.Va) { DescubrirFin(0); return; }
        g_Esc.Directo = TRUE;
        RtlZeroMemory(g_Llamar[0].S, 32); RtlCopyMemory(g_Llamar[0].S, "DIRECT-", 7); g_Llamar[0].N = 7; g_LlamarN = 1;
        if (g_Des.NombreN) { RtlCopyMemory(g_Llamar[0].S, g_Des.Nombre, g_Des.NombreN); g_Llamar[0].N = g_Des.NombreN; }
        DescubrirCampos();
        if (g_Des.CanalN) { RtlCopyMemory(g_Solo, g_Des.Canal, g_Des.CanalN); g_SoloN = g_Des.CanalN; }
        else if (g_Des.Hechas & 3) { RtlCopyMemory(g_Solo, social, sizeof(social)); g_SoloN = sizeof(social); }
        g_Des.Hechas++;
        return;
    }
    if (!g_Dir.Va || g_Esc.Va) return;
    if (!g_Encendida || Ms() - g_Dir.Desde > DIRECTO_MS) {
        g_Dir.Va = FALSE;
        if (g_Encendida) DirectoProbar();
        Log("DIRECTO: fin, %u aparatos en %u vueltas", g_Dir.N, g_Dir.Veces);
        return;
    }
    if ((LONG)(Ms() - g_Dir.Siguiente) < 0) return;
    BusquedaNuestra();
    if (!g_Esc.Va) return;
    g_Esc.Directo = TRUE;
    RtlZeroMemory(g_Llamar[0].S, 32); RtlCopyMemory(g_Llamar[0].S, "DIRECT-", 7); g_Llamar[0].N = 7; g_LlamarN = 1;
    C_ASSERT(sizeof(g_LlamarIe) >= 200); g_LlamarIeN = DirectoCampos(g_LlamarIe);
    if (g_Dir.Veces++) { RtlCopyMemory(g_Solo, social, sizeof(social)); g_SoloN = sizeof(social); }
}
static VOID DirectoBusqueda(VOID)
{
    if (g_Des.Va) { DescubrirContar(); g_LlamarN = g_LlamarIeN = 0; g_Des.Siguiente = Ms() + (g_Des.NombreN ? 400 : g_Des.CanalN || !(g_Des.Hechas & 3) ? min(g_Des.Entre, 5000) : 100); return; }
    DirectoMirarRedes(); g_LlamarN = g_LlamarIeN = 0; g_Dir.Siguiente = Ms() + 150;        /* ha acabado una vuelta */
}
