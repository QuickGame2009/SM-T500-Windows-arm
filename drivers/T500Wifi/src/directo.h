/*
 * directo.h - T500Wifi: Wi-Fi Direct.  Fase 1: que admite la radio y que aparatos hay cerca (una tele con Miracast, por ejemplo).  Lo incluye wdi.h.
 * Parameters\\Directo = 1 empieza una busqueda de unos 30 s: primero todos los canales y luego, sin parar, el 1, el 6 y el 11, que es donde escuchan.
 * A Windows todavia no se le dice nada: los resultados van al registro, en lineas "DIRECTO:".
 * Referencia: Wi-Fi Peer-to-Peer, Wi-Fi Display y Wi-Fi Simple Configuration (Wi-Fi Alliance); Linux: ath10k (ISC)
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
    static const UCHAR wfd[] = { 221, 13, 0x50, 0x6F, 0x9A, 10,  0, 0, 6, 0x00, 0x10, 0x1C, 0x44, 0, 50 };               /* mandamos imagen, disponibles, puerto 7236, 50 Mbit/s */
    ULONG o = sizeof(antes);
    RtlCopyMemory(B, antes, o); B[1] = (UCHAR)(o - 2); RtlCopyMemory(B + 36, g_Mac, 6);
    C_ASSERT(sizeof(p2p) == 19 && sizeof(wfd) == 15);
    RtlCopyMemory(B + o, p2p, sizeof(p2p)); o += sizeof(p2p); RtlCopyMemory(B + o, wfd, sizeof(wfd)); return o + sizeof(wfd);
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
static VOID DirectoMirar(VOID)
{
    static const UCHAR social[] = { 1, 6, 11 };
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
static VOID DirectoBusqueda(VOID) { DirectoMirarRedes(); g_LlamarN = g_LlamarIeN = 0; g_Dir.Siguiente = Ms() + 150; }        /* ha acabado una vuelta */
