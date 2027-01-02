/*
 * qrtr.h - T500Wifi: mensajes con el modem.  Lo incluye nucleo.c.
 * Por debajo GLINK, como con el ADSP (T500Dsp/src/glink.h) pero con el canal IPCRTR; por encima QRTR: cada paquete lleva de que nodo y puerto sale y
 * a cual va, y cada lado anuncia que servicios ofrece.  Nodo 0 = modem, 1 = nosotros.
 * Todo desde un solo hilo.  Lo que llega se guarda en una lista y se atiende despues: atenderlo puede necesitar esperar mas mensajes.
 * Referencias (Linux): drivers/rpmsg/qcom_glink_native.c, net/qrtr/af_qrtr.c y ns.c
 */
#pragma once
enum { G_VER, G_VER_ACK, G_OPEN, G_CLOSE, G_OPEN_ACK, G_HUECO, G_LEIDO, G_PIDE, G_PIDE_ACK, G_DATOS, G_CLOSE_ACK = 11, G_DATOS_MAS, G_NOTIFICA, G_LEIDO_REUSA, G_SENALES };
#define COLA      0x4000u
#define TROZO     0x2000u               /* los mensajes mas largos van en trozos, como en Linux */
#define MIO       1                     /* nuestro numero de canal */
#define CANAL     "IPCRTR"
#define HUECO_MAX 0x12000u

static volatile ULONG *g_Desc;          /* salida: cola, cabeza; entrada: cola, cabeza */
static PUCHAR g_TxF, g_RxF; static ULONG g_TxL, g_RxL;
static ULONG g_Fun;                     /* funciones acordadas; 1 = los huecos se pueden repetir */
static struct { BOOLEAN Version, Suyo, Abierto, Roto; ULONG Rcid; LONG Pedido; struct { ULONG Id, Tam; BOOLEAN Hay, Usa; } H[128]; } g_Can;
static struct { PUCHAR B; ULONG Tam, N; } g_Hu[64]; static ULONG g_HuN;    /* los huecos que ofrecemos */

typedef struct { ULONG Version, Tipo, DeNodo, DePuerto, Confirma, Tam, ANodo, APuerto; } QCAB;
enum { Q_DATOS = 1, Q_HOLA, Q_ADIOS, Q_SERVICIO, Q_SIN_SERVICIO, Q_SIN_CLIENTE, Q_SIGUE };
#define Q_CONTROL 0xFFFFFFFEu
#define YO        1u
C_ASSERT(sizeof(QCAB) == 32);

typedef struct _PAQ { struct _PAQ *Sig; ULONG Tipo, DeNodo, DePuerto, APuerto, N; UCHAR D[1]; } PAQ;
static PAQ *g_PriPaq, *g_UltPaq; static ULONG g_Paqs;
static struct { ULONG Puerto, Van; BOOLEAN Usa; } g_Flujo[48];
static ULONG g_Nodo; static BOOLEAN g_Saludo;
static struct { ULONG Servicio, Instancia, Puerto; } g_Serv[128]; static ULONG g_ServN;
static BOOLEAN g_Wlfw; static ULONG g_WlfwPuerto;

/* en ficheros.h */
static VOID Servicios(VOID);            /* anunciar los nuestros */
static VOID Datos(const PAQ *P);
static VOID SeFue(ULONG Puerto);        /* un puerto del modem se ha cerrado */

static PVOID Pide(ULONG N) { return ExAllocatePool2(POOL_FLAG_PAGED, N, ETIQ); }
static VOID Suelta(PVOID P) { if (P) ExFreePoolWithTag(P, ETIQ); }
static ULONG Ms(VOID) { LARGE_INTEGER f, t = KeQueryPerformanceCounter(&f); return (ULONG)(t.QuadPart / (f.QuadPart / 1000)); }

/* ---------------- GLINK ---------------- */
static ULONG RxHay(VOID)
{
    ULONG h, c;
    if (!g_RxF) {
        ULONG t; PUCHAR f = (PUCHAR)SmemBuscar(480, &t);
        if (!f || t < 1024 || (t & 7)) return 0;
        g_RxF = f; g_RxL = t;
        Log("GLINK: cola de entrada de %u bytes", t);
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
        if (c >= g_TxL || h >= g_TxL) { Log("GLINK: indices rotos (%u, %u)", c, h); g_Can.Roto = TRUE; return FALSE; }
        hay = c <= h ? g_TxL - h + c : c - h;
        if (hay >= tot + 16) break;
        if (i == 1000) { Log("GLINK: cola de salida llena"); g_Can.Roto = TRUE; return FALSE; }
        if (i == 0) W32(g_Apcs, 8, AVISO_GLINK);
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
    W32(g_Apcs, 8, AVISO_GLINK);
    return TRUE;
}
static BOOLEAN TxOrden(ULONG Cmd, ULONG P1, ULONG P2) { ULONG m[2]; m[0] = Cmd | (P1 << 16); m[1] = P2; return TxDos(m, 8, NULL, 0); }
static BOOLEAN DarHueco(ULONG I) { ULONG m[4]; m[0] = G_HUECO | (MIO << 16); m[1] = 1; m[2] = g_Hu[I].Tam; m[3] = I + 1; return TxDos(m, 16, NULL, 0); }
static BOOLEAN NuevoHueco(ULONG Tam)
{
    if (g_HuN >= ARRAYSIZE(g_Hu) || !Tam || Tam > HUECO_MAX) return FALSE;
    g_Hu[g_HuN].B = (PUCHAR)Pide(Tam); g_Hu[g_HuN].Tam = Tam; g_Hu[g_HuN].N = 0;
    if (!g_Hu[g_HuN].B) return FALSE;
    return DarHueco(g_HuN++);
}

static BOOLEAN GlinkPreparar(VOID)
{
    ULONG t; volatile ULONG *d = (volatile ULONG *)SmemCrear(478, 32, &t);
    RtlZeroMemory(&g_Can, sizeof(g_Can)); g_Fun = 1; g_HuN = 0;
    if (!d || t != 32) { Log("GLINK: descriptor de %u bytes", t); return FALSE; }
    g_TxF = (PUCHAR)SmemCrear(479, COLA, &g_TxL); g_RxF = NULL; g_RxL = 0; g_Desc = d;
    if (!g_TxF || g_TxL < COLA || (g_TxL & 7)) return FALSE;
    d[2] = 0; d[1] = 0; Dsb();
    return TRUE;
}

static VOID QrtrLlega(const UCHAR *D, ULONG N);

/* Atiende todo lo que haya mandado el modem.  FALSE: algo que no se entiende, y se deja de hablar */
static BOOLEAN RxTodo(VOID)
{
    for (;;) {
        ULONG hay, m[2], cmd, p1, p2;
        if (g_Can.Roto) return FALSE;
        hay = RxHay();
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
            Log("GLINK: el modem abre el canal %u \"%s\"", p1, b);
            if (!strcmp(b, CANAL) && !g_Can.Suyo) {
                static const struct { ULONG a, b; CHAR n[8]; } abre = { G_OPEN | (MIO << 16), sizeof(CANAL), CANAL };
                g_Can.Suyo = TRUE; g_Can.Rcid = p1;
                TxOrden(G_OPEN_ACK, p1, 0);
                TxDos(&abre, 16, NULL, 0);
            }
            break;
        }
        case G_OPEN_ACK:
            RxPasa(8);
            Log("GLINK: canal %u aceptado", p1);
            if (p1 == MIO && !g_Can.Abierto) {          /* los huecos que pone el DT de la tablet para IPCRTR */
                static const USHORT tam[] = { 0x800, 0x800, 0x800, 0x800, 0x800, 0x2000, 0x2000, 0x2000, 0x4400, 0x4400 };
                g_Can.Abierto = TRUE;
                for (ULONG i = 0; i < ARRAYSIZE(tam); i++) NuevoHueco(tam[i]);
            }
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
            if (p1 == g_Can.Rcid && g_Can.Suyo) { BOOLEAN si = NuevoHueco(p2); Log("GLINK: el modem pide sitio para %u bytes: %s", p2, si ? "si" : "NO"); TxOrden(G_PIDE_ACK, MIO, si); }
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
            if (p1 == g_Can.Rcid && g_Can.Suyo && id < g_HuN) {
                if (h[2] <= g_Hu[id].Tam - g_Hu[id].N) { RxMira(g_Hu[id].B + g_Hu[id].N, 16, h[2]); g_Hu[id].N += h[2]; }
                else Log("GLINK: mensaje mas grande que su hueco");
                RxPasa(16 + h[2]);
                if (!h[3]) {
                    ULONG n = g_Hu[id].N;
                    g_Hu[id].N = 0;
                    QrtrLlega(g_Hu[id].B, n);
                    if (g_Fun & 1) TxOrden(G_LEIDO_REUSA, MIO, p2);
                    else { TxOrden(G_LEIDO, MIO, p2); DarHueco(id); }
                }
            } else RxPasa(16 + h[2]);
            break;
        }
        case G_CLOSE:
            RxPasa(8);
            Log("GLINK: el modem cierra el canal %u", p1);
            TxOrden(G_CLOSE_ACK, p1, 0);
            if (g_Can.Suyo && p1 == g_Can.Rcid) { g_Can.Roto = TRUE; return FALSE; }
            break;
        case G_NOTIFICA: RxPasa(8); W32(g_Apcs, 8, AVISO_GLINK); break;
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

static BOOLEAN CanalMandar(const UCHAR *D, ULONG N)
{
    for (ULONG v = 0; v < 3; v++) {
        ULONG mejor = 0xFFFFFFFF, m[4], hecho, t0; BOOLEAN pedido;
        for (ULONG k = 0; k < ARRAYSIZE(g_Can.H); k++) if (g_Can.H[k].Hay && !g_Can.H[k].Usa && g_Can.H[k].Tam >= N && (mejor == 0xFFFFFFFF || g_Can.H[k].Tam < g_Can.H[mejor].Tam)) mejor = k;
        if (mejor != 0xFFFFFFFF) {
            g_Can.H[mejor].Usa = TRUE;
            m[1] = g_Can.H[mejor].Id;
            for (hecho = 0; hecho < N; ) {
                ULONG n = min(N - hecho, TROZO);
                m[0] = (hecho ? G_DATOS_MAS : G_DATOS) | (MIO << 16); m[2] = n; m[3] = N - hecho - n;
                if (!TxDos(m, 16, D + hecho, n)) return FALSE;
                hecho += n;
            }
            return TRUE;
        }
        g_Can.Pedido = -1;
        if (!TxOrden(G_PIDE, MIO, N)) return FALSE;
        for (t0 = Ms(); g_Can.Pedido < 0 && Ms() - t0 < 2000; ) { if (!RxTodo()) return FALSE; if (g_Can.Pedido < 0) Espera(1); }
        pedido = g_Can.Pedido == 1;
        if (!pedido) { Log("GLINK: el modem no da sitio para %u bytes (%d)", N, g_Can.Pedido); return FALSE; }
        RxTodo();
    }
    Log("GLINK: el modem dice que si, pero no da sitio para %u bytes", N);
    return FALSE;
}

/* ---------------- QRTR ---------------- */
static UCHAR g_Sale[sizeof(QCAB) + 0x10010];

static BOOLEAN QMandar1(ULONG Tipo, ULONG DePuerto, ULONG ANodo, ULONG APuerto, const VOID *D, ULONG N, ULONG Confirma)
{
    QCAB *c = (QCAB *)g_Sale; ULONG n = (N + 3) & ~3u;
    if (n > sizeof(g_Sale) - sizeof(QCAB)) return FALSE;
    c->Version = 1; c->Tipo = Tipo; c->DeNodo = YO; c->DePuerto = DePuerto; c->Confirma = Confirma; c->Tam = N; c->ANodo = ANodo; c->APuerto = APuerto;
    RtlCopyMemory(g_Sale + sizeof(QCAB), D, N);
    if (n > N) RtlZeroMemory(g_Sale + sizeof(QCAB) + N, n - N);
    return CanalMandar(g_Sale, sizeof(QCAB) + n);
}
/* Datos a un puerto del modem: cada 5 se le pide que confirme, y con 10 sin confirmar se espera, como en Linux */
static BOOLEAN QMandar(ULONG DePuerto, ULONG APuerto, const VOID *D, ULONG N)
{
    ULONG i, libre = 0xFFFFFFFF, t0;
    for (i = 0; i < ARRAYSIZE(g_Flujo); i++) { if (g_Flujo[i].Usa && g_Flujo[i].Puerto == APuerto) break; if (!g_Flujo[i].Usa && libre == 0xFFFFFFFF) libre = i; }
    if (i == ARRAYSIZE(g_Flujo)) {
        i = libre == 0xFFFFFFFF ? 0 : libre;
        g_Flujo[i].Usa = TRUE; g_Flujo[i].Puerto = APuerto; g_Flujo[i].Van = 0;
    }
    for (t0 = Ms(); g_Flujo[i].Van >= 10 && g_Flujo[i].Usa; ) {
        if (!RxTodo()) return FALSE;
        if (g_Flujo[i].Van < 10) break;
        if (Ms() - t0 > 3000) { Log("QRTR: el puerto %X del modem no confirma; se sigue", APuerto); g_Flujo[i].Van = 0; break; }
        Espera(1);
    }
    g_Flujo[i].Van++;
    return QMandar1(Q_DATOS, DePuerto, g_Nodo, APuerto, D, N, g_Flujo[i].Van == 5);
}
static BOOLEAN QControl(ULONG Cmd, ULONG A, ULONG B, ULONG C, ULONG D)
{
    ULONG m[5]; m[0] = Cmd; m[1] = A; m[2] = B; m[3] = C; m[4] = D;
    return QMandar1(Cmd, Q_CONTROL, g_Nodo, Q_CONTROL, m, sizeof(m), 0);
}
static BOOLEAN QServicio(ULONG Servicio, ULONG Instancia, ULONG Puerto) { return QControl(Q_SERVICIO, Servicio, Instancia, YO, Puerto); }

static VOID QrtrLlega(const UCHAR *D, ULONG N)
{
    QCAB c; ULONG cab; PAQ *p;
    if (N >= 32 && D[0] == 1) { RtlCopyMemory(&c, D, 32); cab = 32; }
    else if (N >= 16 && D[0] == 3) {            /* la cabecera corta */
        const USHORT *s = (const USHORT *)(D + 8);
        c.Version = 3; c.Tipo = D[1]; c.Confirma = D[2] & 1; c.Tam = *(const ULONG *)(D + 4);
        c.DeNodo = s[0]; c.DePuerto = s[1] == 0xFFFE ? Q_CONTROL : s[1]; c.ANodo = s[2]; c.APuerto = s[3] == 0xFFFE ? Q_CONTROL : s[3];
        cab = 16 + D[3];
    } else { Log("QRTR: paquete raro (%u bytes, version %u)", N, N ? D[0] : 0); return; }
    if (cab > N || c.Tam > N - cab) { Log("QRTR: paquete cortado (%u de %u)", N, c.Tam); return; }
    if (c.Tipo == Q_SIGUE) {
        ULONG q = c.Tam >= 12 ? ((const ULONG *)(D + cab))[2] : 0;
        for (ULONG i = 0; i < ARRAYSIZE(g_Flujo); i++) if (g_Flujo[i].Usa && g_Flujo[i].Puerto == q) g_Flujo[i].Van = 0;
        return;
    }
    if (c.Tipo == Q_DATOS && c.ANodo != YO) { Log("QRTR: paquete para el nodo %u", c.ANodo); return; }
    if (g_Paqs >= 512 || (p = (PAQ *)Pide(FIELD_OFFSET(PAQ, D) + c.Tam + 1)) == NULL) { Log("QRTR: no cabe un paquete mas"); return; }
    p->Sig = NULL; p->Tipo = c.Tipo; p->DeNodo = c.DeNodo; p->DePuerto = c.DePuerto; p->APuerto = c.APuerto; p->N = c.Tam;
    RtlCopyMemory(p->D, D + cab, c.Tam); p->D[c.Tam] = 0;
    if (c.Confirma) p->Tipo |= 0x100;
    if (g_UltPaq) g_UltPaq->Sig = p; else g_PriPaq = p;
    g_UltPaq = p; g_Paqs++;
}

static PCSTR NombreServicio(ULONG S)
{
    static const struct { ULONG S; PCSTR N; } t[] = { { 1, "WDS" }, { 2, "DMS, ajustes" }, { 3, "NAS" }, { 10, "UIM" }, { 11, "PBM" }, { 16, "posicion" }, { 34, "reservas (coex)" }, { 43, "subsistema" }, { 52, "memoria" },
        { 66, "avisos de servicios" }, { 69, "WLFW: EL WI-FI" }, { 15, "pruebas" }, { 0x301, "servicio de arranque" } };
    for (ULONG i = 0; i < ARRAYSIZE(t); i++) if (t[i].S == S) return t[i].N;
    return "";
}

/* Atiende los paquetes guardados */
static VOID QrtrAtender(VOID)
{
    while (g_PriPaq && !g_Can.Roto) {
        PAQ *p = g_PriPaq; const ULONG *d = (const ULONG *)p->D; ULONG tipo = p->Tipo & 0xFF;
        g_PriPaq = p->Sig; if (!g_PriPaq) g_UltPaq = NULL;
        g_Paqs--;
        if (p->Tipo & 0x100) { ULONG m[5] = { Q_SIGUE, YO, 0, 0, 0 }; m[2] = p->APuerto; QMandar1(Q_SIGUE, p->APuerto, p->DeNodo, p->DePuerto, m, sizeof(m), 0); }
        switch (tipo) {
        case Q_HOLA:
            Log("QRTR: hola del nodo %u", p->DeNodo);
            g_Nodo = p->DeNodo;
            if (!g_Saludo) { g_Saludo = TRUE; QControl(Q_HOLA, 0, 0, 0, 0); Servicios(); }
            break;
        case Q_SERVICIO:
            if (p->N < 20 || !d[1]) break;
            if (g_ServN < ARRAYSIZE(g_Serv)) { g_Serv[g_ServN].Servicio = d[1]; g_Serv[g_ServN].Instancia = d[2]; g_Serv[g_ServN++].Puerto = d[4]; }
            Log("QRTR: servicio %u (version %u, instancia %u) en %u:%X  %s", d[1], d[2] & 0xFF, d[2] >> 8, d[3], d[4], NombreServicio(d[1]));
            if (d[1] == 69) { g_Wlfw = TRUE; g_WlfwPuerto = d[4]; }
            break;
        case Q_SIN_SERVICIO:
            if (p->N < 20) break;
            Log("QRTR: se va el servicio %u (%u:%X)", d[1], d[3], d[4]);
            for (ULONG i = 0; i < g_ServN; i++) if (g_Serv[i].Servicio == d[1] && g_Serv[i].Puerto == d[4]) { g_Serv[i] = g_Serv[--g_ServN]; break; }
            if (d[1] == 69 && d[4] == g_WlfwPuerto) g_Wlfw = FALSE;
            break;
        case Q_SIN_CLIENTE:
            if (p->N >= 12) { for (ULONG i = 0; i < ARRAYSIZE(g_Flujo); i++) if (g_Flujo[i].Puerto == d[2]) g_Flujo[i].Usa = FALSE; SeFue(d[2]); }
            break;
        case Q_ADIOS: Log("QRTR: adios del nodo %u", p->DeNodo); break;
        case Q_DATOS: Datos(p); break;
        default: Log("QRTR: paquete de tipo %u", tipo); break;
        }
        Suelta(p);
        RxTodo();
    }
}
