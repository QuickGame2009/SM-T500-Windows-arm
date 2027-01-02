/*
 * glink.h - T500Dsp: canales de mensajes con el ADSP (GLINK por SMEM).  Lo incluye dsp.c.
 * Dos colas de 16 KB en SMEM.  Para mandar algo hace falta un hueco («intent») que ofrezca el otro lado, y al reves.
 * Aviso al ADSP: bit 8 de 0x0F111008.  De momento se mira la cola cada poco, sin interrupcion (seria la SPI 277).
 * Referencias (Linux): drivers/rpmsg/qcom_glink_native.c, qcom_glink_smem.c
 */
#pragma once
enum { G_VER, G_VER_ACK, G_OPEN, G_CLOSE, G_OPEN_ACK, G_HUECO, G_LEIDO, G_PIDE, G_PIDE_ACK, G_DATOS, G_CLOSE_ACK = 11, G_DATOS_MAS, G_NOTIFICA, G_LEIDO_REUSA, G_SENALES };
#define COLA     0x4000u
/* los canales que usamos.  Los huecos son los del DT de la tablet */
enum { C_APR, C_RPC, C_QRTR, CANALES }; /* sonido, llamadas (FastRPC) y servicios (QRTR).  Nuestro numero de canal es este mas 1 */
static const struct { PCSTR Nombre; ULONG N[3], T[3]; } g_Can0[CANALES] = {
    { "apr_audio_svc", { 20 }, { 512 } }, { "fastrpcglink-apps-dsp", { 64 }, { 100 } }, { "IPCRTR", { 5, 3, 2 }, { 0x800, 0x2000, 0x4400 } } };
#define HUECOS   80
#define HUECO_MAX 0x12000u

static volatile ULONG *g_Desc;          /* salida: cola, cabeza; entrada: cola, cabeza */
static PUCHAR g_TxF, g_RxF; static ULONG g_TxL, g_RxL;
static ULONG g_Fun;                     /* funciones acordadas; 1 = los huecos se pueden repetir */
static struct { BOOLEAN Version, Roto; } g_Can;
typedef struct { BOOLEAN Suyo, Abierto; ULONG Rcid; LONG Pedido; struct { ULONG Id, Tam; BOOLEAN Hay, Usa; } H[80]; ULONG HuN; struct { PUCHAR B; ULONG Tam, N; } Hu[HUECOS]; } CANAL;
static CANAL g_Ca[CANALES];
static ULONG g_Quiero = 1u << C_APR;    /* los canales que se aceptan */

static VOID Llega(const UCHAR *D, ULONG N);         /* apr.h: un mensaje entero */
static VOID RpcLlega(const UCHAR *D, ULONG N);      /* rpc.h */
static VOID QrtrLlega(const UCHAR *D, ULONG N);     /* sens.h */

static BOOLEAN GlinkPreparar(VOID)
{
    ULONG t; volatile ULONG *d = (volatile ULONG *)SmemCrear(478, 32, &t);
    RtlZeroMemory(&g_Can, sizeof(g_Can)); RtlZeroMemory(g_Ca, sizeof(g_Ca)); g_Fun = 1;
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
static BOOLEAN DarHueco(ULONG C, ULONG I) { ULONG m[4]; m[0] = G_HUECO | ((C + 1) << 16); m[1] = 1; m[2] = g_Ca[C].Hu[I].Tam; m[3] = I + 1; return TxDos(m, 16, NULL, 0); }
static BOOLEAN NuevoHueco(ULONG C, ULONG Tam)
{
    CANAL *c = &g_Ca[C];
    if (c->HuN >= HUECOS || !Tam || Tam > HUECO_MAX) return FALSE;
    c->Hu[c->HuN].B = (PUCHAR)ExAllocatePool2(POOL_FLAG_PAGED, Tam, 'psDT'); c->Hu[c->HuN].Tam = Tam; c->Hu[c->HuN].N = 0;
    if (!c->Hu[c->HuN].B) return FALSE;
    return DarHueco(C, c->HuN++);
}
static ULONG CualEs(ULONG Rcid) { for (ULONG i = 0; i < CANALES; i++) if (g_Ca[i].Suyo && g_Ca[i].Rcid == Rcid) return i; return CANALES; }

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
            for (ULONG i = 0; i < CANALES; i++) if (((g_Quiero >> i) & 1) && !strcmp(b, g_Can0[i].Nombre) && !g_Ca[i].Suyo) {
                ULONG k = (ULONG)strlen(b) + 1; struct { ULONG a, b; CHAR n[32]; } abre = { 0 };
                abre.a = G_OPEN | ((i + 1) << 16); abre.b = k; RtlCopyMemory(abre.n, b, k);
                g_Ca[i].Suyo = TRUE; g_Ca[i].Rcid = p1;
                TxOrden(G_OPEN_ACK, p1, 0);
                TxDos(&abre, 8 + ((k + 7) & ~7u), NULL, 0);
            }
            break;
        }
        case G_OPEN_ACK:
            RxPasa(8);
            Log("GLINK: canal %u aceptado", p1);
            if (p1 && p1 <= CANALES && !g_Ca[p1 - 1].Abierto) { g_Ca[p1 - 1].Abierto = TRUE; for (ULONG k = 0; k < 3; k++) for (ULONG i = 0; i < g_Can0[p1 - 1].N[k]; i++) NuevoHueco(p1 - 1, g_Can0[p1 - 1].T[k]); }
            break;
        case G_HUECO: {
            ULONG n = p2, par[2], c = CualEs(p1);
            if (n > 256) goto mal;
            if (hay < 8 + 8 * n) return TRUE;
            for (ULONG i = 0; i < n; i++) {
                RxMira(par, 8 + 8 * i, 8);
                if (c < CANALES) for (ULONG k = 0; k < ARRAYSIZE(g_Ca[c].H); k++) if (!g_Ca[c].H[k].Hay) {
                    g_Ca[c].H[k].Hay = TRUE; g_Ca[c].H[k].Usa = FALSE; g_Ca[c].H[k].Tam = par[0]; g_Ca[c].H[k].Id = par[1]; break;
                }
            }
            RxPasa(8 + 8 * n);
            break;
        }
        case G_LEIDO: case G_LEIDO_REUSA: {
            const ULONG c = CualEs(p1);
            RxPasa(8);
            if (c < CANALES) for (ULONG k = 0; k < ARRAYSIZE(g_Ca[c].H); k++) if (g_Ca[c].H[k].Hay && g_Ca[c].H[k].Id == p2) { g_Ca[c].H[k].Usa = FALSE; if (cmd == G_LEIDO) g_Ca[c].H[k].Hay = FALSE; break; }
            break;
        }
        case G_PIDE: {
            const ULONG c = CualEs(p1); BOOLEAN si;
            RxPasa(8);
            if (c >= CANALES) break;
            si = c != C_APR && NuevoHueco(c, p2);           /* para el sonido, solo los 20 de siempre, que se repiten */
            Log("GLINK: el ADSP pide sitio para %u bytes (%s): %s", p2, g_Can0[c].Nombre, si ? "si" : "no");
            TxOrden(G_PIDE_ACK, c + 1, si);
            break;
        }
        case G_PIDE_ACK: {
            const ULONG c = CualEs(p1);
            RxPasa(8);
            if (c < CANALES) g_Ca[c].Pedido = p2 ? 1 : 0;
            break;
        }
        case G_DATOS: case G_DATOS_MAS: {
            ULONG h[4], id; const ULONG c = CualEs(p1);
            if (hay < 16) return TRUE;
            RxMira(h, 0, 16);
            if (h[2] > g_RxL - 32) goto mal;
            if (hay < 16 + h[2]) return TRUE;
            id = p2 - 1;
            if (c < CANALES && id < g_Ca[c].HuN) {
                if (h[2] <= g_Ca[c].Hu[id].Tam - g_Ca[c].Hu[id].N) { RxMira(g_Ca[c].Hu[id].B + g_Ca[c].Hu[id].N, 16, h[2]); g_Ca[c].Hu[id].N += h[2]; }
                else Log("GLINK: mensaje mas grande que su hueco");
                RxPasa(16 + h[2]);
                if (!h[3]) {
                    const ULONG n = g_Ca[c].Hu[id].N; const UCHAR *b = g_Ca[c].Hu[id].B;
                    g_Ca[c].Hu[id].N = 0;
                    if (c == C_APR) Llega(b, n); else if (c == C_RPC) RpcLlega(b, n); else QrtrLlega(b, n);
                    if (g_Fun & 1) TxOrden(G_LEIDO_REUSA, c + 1, p2);
                    else { TxOrden(G_LEIDO, c + 1, p2); DarHueco(c, id); }
                }
            } else RxPasa(16 + h[2]);
            break;
        }
        case G_CLOSE: {
            const ULONG c = CualEs(p1);
            RxPasa(8);
            Log("GLINK: el ADSP cierra el canal %u", p1);
            TxOrden(G_CLOSE_ACK, p1, 0);
            if (c < CANALES) g_Ca[c].Suyo = g_Ca[c].Abierto = FALSE;
            break;
        }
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

static VOID Entretanto(VOID);           /* dsp.c: seguir dando de comer al sonido y al microfono mientras se espera */
static BOOLEAN Hasta(volatile BOOLEAN *Que, ULONG Ms)
{
    LARGE_INTEGER f, t0 = KeQueryPerformanceCounter(&f);
    for (;;) {
        if (!RxTodo()) return FALSE;
        if (*Que) return TRUE;
        if ((ULONG)((KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart) >= Ms) return FALSE;
        if (Smp2pEstado() & B_FATAL) return FALSE;
        Entretanto();
        Espera(1);
    }
}

static BOOLEAN CanalMandar(ULONG C, const VOID *D, ULONG N)
{
    CANAL *c = &g_Ca[C];
    for (ULONG v = 0; v < 3 && c->Abierto; v++) {
        ULONG mejor = 0xFFFFFFFF, m[4]; BOOLEAN pedido;
        for (ULONG k = 0; k < ARRAYSIZE(c->H); k++) if (c->H[k].Hay && !c->H[k].Usa && c->H[k].Tam >= N && (mejor == 0xFFFFFFFF || c->H[k].Tam < c->H[mejor].Tam)) mejor = k;
        if (mejor != 0xFFFFFFFF) {
            c->H[mejor].Usa = TRUE;
            m[0] = G_DATOS | ((C + 1) << 16); m[1] = c->H[mejor].Id; m[2] = N; m[3] = 0;
            return TxDos(m, 16, D, N);
        }
        c->Pedido = -1;
        if (!TxOrden(G_PIDE, C + 1, N)) return FALSE;
        for (ULONG i = 0; i < 1000 && c->Pedido < 0; i++) { if (!RxTodo()) return FALSE; if (c->Pedido < 0) Espera(1); }
        pedido = c->Pedido == 1;
        for (ULONG i = 0; i < 20; i++) { RxTodo(); Espera(1); }       /* el hueco puede venir despues del si */
        if (!pedido) { Log("GLINK: el ADSP no da sitio para %u bytes (%s)", N, g_Can0[C].Nombre); return FALSE; }
    }
    return FALSE;
}
