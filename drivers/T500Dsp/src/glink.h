/*
 * glink.h - T500Dsp: canales de mensajes con el ADSP (GLINK por SMEM).  Lo incluye dsp.c.
 * Dos colas de 16 KB en SMEM.  Para mandar algo hace falta un hueco («intent») que ofrezca el otro lado, y al reves.
 * Aviso al ADSP: bit 8 de 0x0F111008.  De momento se mira la cola cada poco, sin interrupcion (seria la SPI 277).
 * Referencias (Linux): drivers/rpmsg/qcom_glink_native.c, qcom_glink_smem.c
 */
#pragma once
enum { G_VER, G_VER_ACK, G_OPEN, G_CLOSE, G_OPEN_ACK, G_HUECO, G_LEIDO, G_PIDE, G_PIDE_ACK, G_DATOS, G_CLOSE_ACK = 11, G_DATOS_MAS, G_NOTIFICA, G_LEIDO_REUSA, G_SENALES };
#define COLA     0x4000u
#define HUECOS   20                     /* los del DT de la tablet para apr_audio_svc: 20 de 512 bytes */
#define HUECO_T  512u
#define MIO      1                      /* nuestro numero de canal */

static volatile ULONG *g_Desc;          /* salida: cola, cabeza; entrada: cola, cabeza */
static PUCHAR g_TxF, g_RxF; static ULONG g_TxL, g_RxL;
static ULONG g_Fun;                     /* funciones acordadas; 1 = los huecos se pueden repetir */
static struct { BOOLEAN Version, Suyo, Abierto, Roto; ULONG Rcid; LONG Pedido; struct { ULONG Id, Tam; BOOLEAN Hay, Usa; } H[64]; } g_Can;
static UCHAR g_Buf[HUECOS][HUECO_T]; static ULONG g_BufN[HUECOS];
static ULONG g_Dado;                    /* huecos extra que ha pedido el ADSP */

static VOID Llega(const UCHAR *D, ULONG N);     /* apr.h: un mensaje entero */

static BOOLEAN GlinkPreparar(VOID)
{
    ULONG t; volatile ULONG *d = (volatile ULONG *)SmemCrear(478, 32, &t);
    RtlZeroMemory(&g_Can, sizeof(g_Can)); RtlZeroMemory(g_BufN, sizeof(g_BufN)); g_Fun = 1; g_Dado = 0;
    if (!d || t != 32) { Log("GLINK: descriptor de %u bytes", t); return FALSE; }
    g_TxF = (PUCHAR)SmemCrear(479, COLA, &g_TxL); g_RxF = NULL; g_RxL = 0; g_Desc = d;
    if (!g_TxF || g_TxL < 1024 || (g_TxL & 7)) return FALSE;
    d[2] = 0; d[1] = 0; Dsb();
    return TRUE;
}

static ULONG RxHay(VOID)
{
    ULONG h, c;
    if (!g_RxF) {
        ULONG t; PUCHAR f = (PUCHAR)SmemBuscar(480, &t);
        if (!f || t < 1024 || (t & 7)) return 0;
        g_RxF = f; g_RxL = t;
    }
    h = g_Desc[3]; c = g_Desc[2]; Dsb();
    if (h >= g_RxL || c >= g_RxL) return 0;
    return h < c ? g_RxL - c + h : h - c;
}
static VOID RxMira(PVOID D, ULONG Off, ULONG N)
{
    ULONG c = (g_Desc[2] + Off) % g_RxL, a = min(N, g_RxL - c);
    RtlCopyMemory(D, g_RxF + c, a);
    if (a < N) RtlCopyMemory((PUCHAR)D + a, g_RxF, N - a);
}
static VOID RxPasa(ULONG N) { Dsb(); g_Desc[2] = (g_Desc[2] + ((N + 7) & ~7u)) % g_RxL; Dsb(); }

static BOOLEAN TxDos(const VOID *A, ULONG Na, const VOID *B, ULONG Nb)
{
    ULONG h, c, hay = 0, tot = (Na + Nb + 7) & ~7u;
    for (ULONG i = 0; ; i++) {
        h = g_Desc[1]; c = g_Desc[0];
        if (c >= g_TxL || h >= g_TxL) { Log("GLINK: indices rotos (%u, %u)", c, h); return FALSE; }
        hay = c <= h ? g_TxL - h + c : c - h;
        if (hay >= tot + 16) break;
        if (i == 500) { Log("GLINK: cola de salida llena"); return FALSE; }
        Espera(1);
    }
    for (ULONG v = 0; v < 2; v++) {
        const UCHAR *s = v ? B : A; ULONG n = v ? Nb : Na, a = min(n, g_TxL - h);
        if (!n) continue;
        RtlCopyMemory(g_TxF + h, s, a);
        if (a < n) RtlCopyMemory(g_TxF, s + a, n - a);
        h = (h + n) % g_TxL;
    }
    h = ((h + 7) & ~7u) % g_TxL;
    Dsb(); g_Desc[1] = h; Dsb();
    W32(g_Apcs, 8, 1u << 8);
    return TRUE;
}
static BOOLEAN TxOrden(ULONG Cmd, ULONG P1, ULONG P2) { ULONG m[2]; m[0] = Cmd | (P1 << 16); m[1] = P2; return TxDos(m, 8, NULL, 0); }
static BOOLEAN DarHueco(ULONG Id, ULONG Tam) { ULONG m[4]; m[0] = G_HUECO | (MIO << 16); m[1] = 1; m[2] = Tam; m[3] = Id; return TxDos(m, 16, NULL, 0); }

/* Atiende todo lo que haya mandado el ADSP.  FALSE: algo que no se entiende, y se deja de hablar */
static BOOLEAN RxTodo(VOID)
{
    for (;;) {
        ULONG hay = RxHay(), m[2], cmd, p1, p2;
        if (g_Can.Roto) return FALSE;
        if (hay < 8) return TRUE;
        RxMira(m, 0, 8);
        cmd = m[0] & 0xFFFF; p1 = m[0] >> 16; p2 = m[1];
        switch (cmd) {
        case G_VER:
            Log("GLINK: version %u, funciones %X", p1, p2);
            RxPasa(8); g_Fun &= p2; TxOrden(G_VER_ACK, 1, g_Fun);
            break;
        case G_VER_ACK:
            Log("GLINK: version aceptada %u, funciones %X", p1, p2);
            RxPasa(8);
            if (p1 && p2 != g_Fun) { g_Fun &= p2; TxOrden(G_VER, 1, g_Fun); }
            g_Can.Version = TRUE;
            break;
        case G_OPEN: {
            CHAR b[36] = { 0 }; ULONG n = p2 & 0xFFFF;
            if (n > 64) goto mal;
            if (hay < ((8 + n + 7) & ~7u)) return TRUE;
            RxMira(b, 8, min(n, 32)); RxPasa(8 + n);
            Log("GLINK: el ADSP abre el canal %u \"%s\"", p1, b);
            if (!strcmp(b, "apr_audio_svc") && !g_Can.Suyo) {
                static const struct { ULONG a, b; CHAR n[16]; } abre = { G_OPEN | (MIO << 16), 14, "apr_audio_svc" };
                g_Can.Suyo = TRUE; g_Can.Rcid = p1;
                TxOrden(G_OPEN_ACK, p1, 0);
                TxDos(&abre, 24, NULL, 0);
            }
            break;
        }
        case G_OPEN_ACK:
            RxPasa(8);
            Log("GLINK: canal %u aceptado", p1);
            if (p1 == MIO) { g_Can.Abierto = TRUE; for (ULONG i = 0; i < HUECOS; i++) DarHueco(i + 1, HUECO_T); }
            break;
        case G_HUECO: {
            ULONG n = p2, par[2];
            if (n > 256) goto mal;
            if (hay < 8 + 8 * n) return TRUE;
            for (ULONG i = 0; i < n; i++) {
                RxMira(par, 8 + 8 * i, 8);
                if (p1 == g_Can.Rcid && g_Can.Suyo) for (ULONG k = 0; k < ARRAYSIZE(g_Can.H); k++) if (!g_Can.H[k].Hay) {
                    g_Can.H[k].Hay = TRUE; g_Can.H[k].Usa = FALSE; g_Can.H[k].Tam = par[0]; g_Can.H[k].Id = par[1]; break;
                }
            }
            RxPasa(8 + 8 * n);
            break;
        }
        case G_LEIDO: case G_LEIDO_REUSA:
            RxPasa(8);
            if (p1 == g_Can.Rcid) for (ULONG k = 0; k < ARRAYSIZE(g_Can.H); k++) if (g_Can.H[k].Hay && g_Can.H[k].Id == p2) { g_Can.H[k].Usa = FALSE; if (cmd == G_LEIDO) g_Can.H[k].Hay = FALSE; break; }
            break;
        case G_PIDE:
            RxPasa(8);
            Log("GLINK: el ADSP pide sitio para %u bytes (canal %u)", p2, p1);
            if (p1 == g_Can.Rcid && g_Can.Suyo) TxOrden(G_PIDE_ACK, MIO, 0);    /* solo los 20 huecos de siempre, que se repiten */
            break;
        case G_PIDE_ACK:
            RxPasa(8);
            if (p1 == g_Can.Rcid) g_Can.Pedido = p2 ? 1 : 0;
            break;
        case G_DATOS: case G_DATOS_MAS: {
            ULONG h[4], id;
            if (hay < 16) return TRUE;
            RxMira(h, 0, 16);
            if (h[2] > g_RxL - 32) goto mal;
            if (hay < 16 + h[2]) return TRUE;
            id = p2 - 1;
            if (p1 == g_Can.Rcid && g_Can.Suyo && id < HUECOS) {
                if (g_BufN[id] + h[2] <= HUECO_T) { RxMira(g_Buf[id] + g_BufN[id], 16, h[2]); g_BufN[id] += h[2]; }
                else Log("GLINK: mensaje mas grande que su hueco");
                RxPasa(16 + h[2]);
                if (!h[3]) {
                    ULONG n = g_BufN[id];
                    g_BufN[id] = 0;
                    Llega(g_Buf[id], n);
                    if (g_Fun & 1) TxOrden(G_LEIDO_REUSA, MIO, p2);
                    else { TxOrden(G_LEIDO, MIO, p2); DarHueco(p2, HUECO_T); }
                }
            } else RxPasa(16 + h[2]);
            break;
        }
        case G_CLOSE:
            RxPasa(8);
            Log("GLINK: el ADSP cierra el canal %u", p1);
            TxOrden(G_CLOSE_ACK, p1, 0);
            if (p1 == g_Can.Rcid) { g_Can.Suyo = g_Can.Abierto = FALSE; }
            break;
        case G_NOTIFICA: RxPasa(8); W32(g_Apcs, 8, 1u << 8); break;
        case G_CLOSE_ACK: case G_SENALES: RxPasa(8); break;
        default: goto mal;
        }
        continue;
mal:
        Log("GLINK: orden que no se entiende (%08X %08X); se deja de hablar", m[0], m[1]);
        g_Can.Roto = TRUE;
        return FALSE;
    }
}

static BOOLEAN Hasta(volatile BOOLEAN *Que, ULONG Ms)
{
    LARGE_INTEGER f, t0 = KeQueryPerformanceCounter(&f);
    for (;;) {
        if (!RxTodo()) return FALSE;
        if (*Que) return TRUE;
        if ((ULONG)((KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart) >= Ms) return FALSE;
        if (Smp2pEstado() & B_FATAL) return FALSE;
        Espera(1);
    }
}

static BOOLEAN CanalMandar(const VOID *D, ULONG N)
{
    for (ULONG v = 0; v < 3; v++) {
        ULONG mejor = 0xFFFFFFFF, m[4]; BOOLEAN pedido;
        for (ULONG k = 0; k < ARRAYSIZE(g_Can.H); k++) if (g_Can.H[k].Hay && !g_Can.H[k].Usa && g_Can.H[k].Tam >= N && (mejor == 0xFFFFFFFF || g_Can.H[k].Tam < g_Can.H[mejor].Tam)) mejor = k;
        if (mejor != 0xFFFFFFFF) {
            g_Can.H[mejor].Usa = TRUE;
            m[0] = G_DATOS | (MIO << 16); m[1] = g_Can.H[mejor].Id; m[2] = N; m[3] = 0;
            return TxDos(m, 16, D, N);
        }
        g_Can.Pedido = -1;
        if (!TxOrden(G_PIDE, MIO, N)) return FALSE;
        for (ULONG i = 0; i < 1000 && g_Can.Pedido < 0; i++) { if (!RxTodo()) return FALSE; if (g_Can.Pedido < 0) Espera(1); }
        pedido = g_Can.Pedido == 1;
        for (ULONG i = 0; i < 20; i++) { RxTodo(); Espera(1); }       /* el hueco puede venir despues del si */
        if (!pedido) { Log("GLINK: el ADSP no da sitio para %u bytes", N); return FALSE; }
    }
    return FALSE;
}
