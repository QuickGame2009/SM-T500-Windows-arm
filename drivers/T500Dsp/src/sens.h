/*
 * sens.h - T500Dsp: los sensores.  Los lleva el ADSP; se le piden por QRTR al servicio 400, con mensajes QMI que llevan dentro Protobuf.  Lo incluye dsp.c.
 *   1. ensenarle sus ficheros (rpc.h) para que encienda los sensores      2. preguntar cual es el acelerometro
 *   3. pedirle medidas cuando Windows las quiera                          4. girarlas y darselas a Windows (giro.h)
 * Referencia del protocolo: github.com/qualcomm/sensinghub (BSD): sns_client.proto, sns_suid.proto, sns_std_sensor.proto y sns_client_api_v01
 */
#pragma once
typedef struct { ULONG Version, Tipo, DeNodo, DePuerto, Confirma, Tam, ANodo, APuerto; } QCAB;
enum { Q_DATOS = 1, Q_HOLA, Q_ADIOS, Q_SERVICIO, Q_SIN_SERVICIO, Q_SIN_CLIENTE, Q_SIGUE };
#define Q_CONTROL 0xFFFFFFFEu
#define YO        1u
#define P_REG     0x4002u
#define P_SENS    0x4010u
C_ASSERT(sizeof(QCAB) == 32);

static ULONG g_Nodo; static BOOLEAN g_Saludo;
static struct { BOOLEAN Hay, Si, Pedido, Va; ULONG Puerto, Van, Cada, Preguntas, Medidas, Ejes, Dichas; ULONG64 Id[2]; LONGLONG Cuando, Desde, Leido, Tarde; SHORT Ult[3]; } g_Se;
/* el sensor de luz.  Orden: 514, avisa cuando cambia; 513, cada tanto.  No se sabe cual lleva el suyo: se prueba una y luego la otra */
static struct { BOOLEAN Si, Va; ULONG Preguntas, Orden, Vueltas, Medidas, Lux; ULONG64 Id[2]; LONGLONG Cuando, Desde; } g_Lz;
static BOOLEAN g_SensQuieto;            /* el ADSP ya no lee ficheros (giro.h) */
static BOOLEAN g_Sens;                  /* en marcha */
static ULONG g_Arriba;                  /* que lado de la pantalla apaisada esta arriba: 0 el de siempre, 1 el derecho, 2 el de abajo, 3 el izquierdo.  Lo usan los altavoces (g_Giro) */

static ULONG L16(const UCHAR *P) { return P[0] | ((ULONG)P[1] << 8); }
static ULONG L32(const UCHAR *P) { return L16(P) | (L16(P + 2) << 16); }
static ULONG64 L64(const UCHAR *P) { return L32(P) | ((ULONG64)L32(P + 4) << 32); }

static BOOLEAN QMandar1(ULONG Tipo, ULONG De, ULONG ANodo, ULONG A, const VOID *D, ULONG N, ULONG Confirma)
{
    static UCHAR b[sizeof(QCAB) + 1100]; QCAB *c = (QCAB *)b; const ULONG n = (N + 3) & ~3u;
    if (n > sizeof(b) - sizeof(QCAB)) return FALSE;
    c->Version = 1; c->Tipo = Tipo; c->DeNodo = YO; c->DePuerto = De; c->Confirma = Confirma; c->Tam = N; c->ANodo = ANodo; c->APuerto = A;
    RtlCopyMemory(b + sizeof(QCAB), D, N); if (n > N) RtlZeroMemory(b + sizeof(QCAB) + N, n - N);
    return CanalMandar(C_QRTR, b, sizeof(QCAB) + n);
}
static BOOLEAN QControl(ULONG Cmd, ULONG A, ULONG B, ULONG C, ULONG D) { ULONG m[5]; m[0] = Cmd; m[1] = A; m[2] = B; m[3] = C; m[4] = D; return QMandar1(Cmd, Q_CONTROL, g_Nodo, Q_CONTROL, m, sizeof(m), 0); }

/* ---------------- protobuf, lo justo ---------------- */
typedef struct { UCHAR B[256]; ULONG N; } PB;
static VOID PbB(PB *P, UCHAR V) { if (P->N < sizeof(P->B)) P->B[P->N++] = V; }
static VOID PbVar(PB *P, ULONG64 V) { while (V >= 0x80) { PbB(P, (UCHAR)(V | 0x80)); V >>= 7; } PbB(P, (UCHAR)V); }
static VOID PbNum(PB *P, ULONG C, ULONG64 V) { PbVar(P, C << 3); PbVar(P, V); }
static VOID PbFijo(PB *P, ULONG C, ULONG64 V, ULONG N) { PbVar(P, (C << 3) | (N == 8 ? 1 : 5)); for (ULONG i = 0; i < N; i++) PbB(P, (UCHAR)(V >> (8 * i))); }
static VOID PbTrozo(PB *P, ULONG C, const VOID *D, ULONG N) { PbVar(P, (C << 3) | 2); PbVar(P, N); for (ULONG i = 0; i < N; i++) PbB(P, ((const UCHAR *)D)[i]); }
typedef struct { const UCHAR *P, *Fin; ULONG C, T; ULONG64 V; const UCHAR *D; ULONG N; } PL;      /* leer: campo, tipo y valor, o trozo */
static BOOLEAN PlVar(PL *L, ULONG64 *V)
{
    ULONG64 v = 0;
    for (ULONG s = 0; s < 64; s += 7) { UCHAR b; if (L->P >= L->Fin) return FALSE; b = *L->P++; v |= (ULONG64)(b & 0x7F) << s; if (!(b & 0x80)) { *V = v; return TRUE; } }
    return FALSE;
}
static BOOLEAN PlSigue(PL *L)
{
    ULONG64 v;
    if (L->P >= L->Fin || !PlVar(L, &v)) return FALSE;
    L->C = (ULONG)(v >> 3); L->T = (ULONG)v & 7; L->D = NULL; L->N = 0; L->V = 0;
    switch (L->T) {
    case 0: return PlVar(L, &L->V);
    case 1: if (L->Fin - L->P < 8) return FALSE; L->V = L64(L->P); L->P += 8; return TRUE;
    case 5: if (L->Fin - L->P < 4) return FALSE; L->V = L32(L->P); L->P += 4; return TRUE;
    case 2: if (!PlVar(L, &v) || v > (ULONG64)(L->Fin - L->P)) return FALSE; L->D = L->P; L->N = (ULONG)v; L->P += v; return TRUE;
    }
    return FALSE;
}
static PL PlDe(const UCHAR *D, ULONG N) { PL l = { 0 }; l.P = D; l.Fin = D + N; return l; }

/* ---------------- pedir cosas a los sensores ---------------- */
static BOOLEAN SnPide(ULONG64 Bajo, ULONG64 Alto, ULONG Orden, const PB *Carga)
{
    static USHORT num; static PB m; PB s = { 0 }; UCHAR q[7 + 5 + sizeof(m.B)]; ULONG n;
    RtlZeroMemory(&m, sizeof(m));
    PbFijo(&s, 1, Bajo, 8); PbFijo(&s, 2, Alto, 8); PbTrozo(&m, 1, s.B, s.N);           /* a que sensor */
    PbFijo(&m, 2, Orden, 4);
    s.N = 0; PbNum(&s, 1, 1); PbNum(&s, 2, 0); PbTrozo(&m, 3, s.B, s.N);                /* somos el procesador principal, y que nos despierte */
    s.N = 0; if (Carga) PbTrozo(&s, 2, Carga->B, Carga->N); PbTrozo(&m, 4, s.B, s.N);
    if (m.N >= sizeof(m.B)) return FALSE;
    n = m.N + 5; num++;
    q[0] = 0; q[1] = (UCHAR)num; q[2] = (UCHAR)(num >> 8); q[3] = 0x20; q[4] = 0; q[5] = (UCHAR)n; q[6] = (UCHAR)(n >> 8);
    q[7] = 1; q[8] = (UCHAR)(m.N + 2); q[9] = (UCHAR)((m.N + 2) >> 8); q[10] = (UCHAR)m.N; q[11] = (UCHAR)(m.N >> 8);
    RtlCopyMemory(q + 12, m.B, m.N);
    g_Se.Van++;
    return QMandar1(Q_DATOS, P_SENS, g_Nodo, g_Se.Puerto, q, 12 + m.N, g_Se.Van % 5 == 0);
}
static BOOLEAN SnBusca(PCSTR Tipo, BOOLEAN Todos)
{
    PB p = { 0 };
    PbTrozo(&p, 1, Tipo, (ULONG)strlen(Tipo)); PbNum(&p, 2, 1); PbNum(&p, 3, !Todos);
    return SnPide(0xABABABABABABABABull, 0xABABABABABABABABull, 512, &p);
}
static ULONG Coma(ULONG N)              /* un entero pequeno, en coma flotante de 32 bits */
{
    ULONG e = 31;
    if (!N) return 0;
    while (!(N >> e)) e--;
    return ((e + 127) << 23) | ((N << (23 - e)) & 0x7FFFFF);
}
static LONG Milig(ULONG F)              /* de m/s2 en coma flotante a milesimas de g, sin usar la coma flotante del nucleo */
{
    const LONG e = (LONG)((F >> 23) & 0xFF) - 150; ULONG64 v = (ULONG64)((F & 0x7FFFFF) | 0x800000) * 101972;
    if (!(F & 0x7F800000) || e > 0) return (F & 0x7F800000) ? ((F >> 31) ? -32000 : 32000) : 0;
    v = -e > 60 ? 0 : v >> -e; v = min((v + 500) / 1000, 32000);
    return (F >> 31) ? -(LONG)v : (LONG)v;
}
static VOID SnArriba(LONG X, LONG Y)    /* tumbada o en diagonal, se queda como estaba; si no, tiene que durar un poco */
{
    static ULONG cand; static LONGLONG desde; const LONG ax = X < 0 ? -X : X, ay = Y < 0 ? -Y : Y; const LONGLONG t = Ahora();
    ULONG k = g_Arriba;
    if (max(ax, ay) > 500 && max(ax, ay) > 2 * min(ax, ay)) k = ax > ay ? (X > 0 ? 1 : 3) : Y > 0 ? 0 : 2;
    if (k != cand) { cand = k; desde = t; }
    else if (k != g_Arriba && t - desde > g_Frec / 2) g_Arriba = k;
}
static VOID SnMedida(const UCHAR *D, ULONG N)
{
    PL l = PlDe(D, N); LONG a[3] = { 0 }; ULONG k = 0; SHORT v[3]; LONG x, y;
    while (PlSigue(&l) && k < 3) if (l.C == 1) { if (l.T == 5) a[k++] = Milig((ULONG)l.V); else if (l.T == 2) for (ULONG i = 0; i + 4 <= l.N && k < 3; i += 4) a[k++] = Milig(L32(l.D + i)); }
    if (k < 3) return;
    g_Se.Medidas++; g_Se.Tarde = Ahora();
    /* Ejes: cuantos cuartos de vuelta hay entre la tablet de pie (como mide el sensor) y como Windows cree que es la pantalla */
    x = a[0]; y = a[1];
    switch (g_Se.Ejes & 3) { case 1: x = -a[1]; y = a[0]; break; case 2: x = -a[0]; y = -a[1]; break; case 3: x = a[1]; y = -a[0]; break; }
    if (g_Se.Ejes & 4) x = -x;          /* y 4: en espejo */
    SnArriba(x, y);
    for (ULONG i = 0; i < 3; i++) g_Se.Ult[i] = (SHORT)a[i];
    v[0] = (SHORT)-x; v[1] = (SHORT)-y; v[2] = (SHORT)-a[2];
    if (g_Se.Medidas <= 3) Log("sensores: acelerometro: %d %d %d (milesimas de g)", a[0], a[1], a[2]);
    GiMedida(v);
}
static ULONG Decimas(ULONG F)           /* de lux en coma flotante a decimas */
{
    const LONG e = (LONG)((F >> 23) & 0xFF) - 150; const ULONG64 v = (ULONG64)((F & 0x7FFFFF) | 0x800000) * 10;
    if ((F >> 31) || !(F & 0x7F800000) || e < -40) return 0;
    if (e > 4) return 0x7FFFFFFF;
    return (ULONG)min(e >= 0 ? v << e : v >> -e, 0x7FFFFFFF);
}
static VOID LzMedida(const UCHAR *D, ULONG N)
{
    PL l = PlDe(D, N); ULONG f = 0; BOOLEAN si = FALSE;
    while (!si && PlSigue(&l)) if (l.C == 1) { if (l.T == 5) { f = (ULONG)l.V; si = TRUE; } else if (l.T == 2 && l.N >= 4) { f = L32(l.D); si = TRUE; } }
    if (!si) return;
    g_Lz.Lux = Decimas(f); g_Lz.Medidas++;
    if (g_Lz.Medidas <= 4) Log("luz: %u,%u lux", g_Lz.Lux / 10, g_Lz.Lux % 10);
    LuMedida(g_Lz.Lux);
}
static VOID SnSuceso(ULONG64 Bajo, ULONG64 Alto, ULONG Orden, const UCHAR *D, ULONG N)
{
    if (Orden == 768 && Bajo == 0xABABABABABABABABull) {        /* donde esta cada sensor */
        PL l = PlDe(D, N); CHAR t[32] = { 0 }; ULONG64 id[2] = { 0 }; ULONG n = 0;
        while (PlSigue(&l)) {
            if (l.C == 1 && l.T == 2) RtlCopyMemory(t, l.D, min(l.N, sizeof(t) - 1));
            else if (l.C == 2 && l.T == 2) { PL s = PlDe(l.D, l.N); while (PlSigue(&s)) if (s.T == 1 && s.C >= 1 && s.C <= 2 && !n) id[s.C - 1] = s.V; n++; }
        }
        if (n || g_Se.Dichas < 12) { g_Se.Dichas++; Log("sensores: \"%s\": %u", t, n); }
        if (n && !strcmp(t, "accel") && !g_Se.Si) { g_Se.Id[0] = id[0]; g_Se.Id[1] = id[1]; g_Se.Si = TRUE; g_Se.Va = FALSE; }
        if (n && !strcmp(t, "ambient_light") && !g_Lz.Si) { g_Lz.Id[0] = id[0]; g_Lz.Id[1] = id[1]; g_Lz.Si = TRUE; g_Lz.Va = FALSE; }
    } else if (g_Lz.Si && Bajo == g_Lz.Id[0] && Alto == g_Lz.Id[1]) {
        static ULONG dichos;
        if (Orden == 1025) LzMedida(D, N);
        else if (Orden == 130) { PL l = PlDe(D, N); PlSigue(&l); if (dichos++ < 10) Log("luz: el sensor dice error %u", (ULONG)l.V); }
        else if (dichos++ < 10) Log("luz: aviso %u (%u bytes)", Orden, N);
    } else if (g_Se.Si && Bajo == g_Se.Id[0] && Alto == g_Se.Id[1]) {
        if (Orden == 1025) SnMedida(D, N);
        else if (Orden == 130) { PL l = PlDe(D, N); PlSigue(&l); Log("sensores: el acelerometro dice error %u", (ULONG)l.V); g_Se.Va = FALSE; g_Se.Cuando = Ahora(); }
        else if (g_Se.Dichas < 14) { g_Se.Dichas++; Log("sensores: aviso %u del acelerometro (%u bytes)", Orden, N); }
    }
}
static VOID SnAviso(const UCHAR *D, ULONG N)            /* sns_client_event_msg */
{
    PL l = PlDe(D, N); ULONG64 id[2] = { 0 };
    while (PlSigue(&l)) {
        PL s;
        if (l.T != 2) continue;
        s = PlDe(l.D, l.N);
        if (l.C == 1) { while (PlSigue(&s)) if (s.T == 1 && s.C >= 1 && s.C <= 2) id[s.C - 1] = s.V; }
        else if (l.C == 2) { ULONG orden = 0, n = 0; const UCHAR *c = NULL; while (PlSigue(&s)) { if (s.C == 1 && s.T == 5) orden = (ULONG)s.V; else if (s.C == 3 && s.T == 2) { c = s.D; n = s.N; } } SnSuceso(id[0], id[1], orden, c, n); }
    }
}
static VOID SnLlega(const UCHAR *D, ULONG N)            /* QMI: tipo, numero, orden, largo y campos */
{
    ULONG o = 7, orden;
    if (N < 7) return;
    orden = L16(D + 3);
    while (o + 3 <= N) {
        const ULONG t = L16(D + o + 1); const UCHAR *c = D + o + 3;
        if (t > N - o - 3) break;
        if (D[0] == 4 && (orden == 0x21 || orden == 0x22) && D[o] == 2 && t >= 2) SnAviso(c + 2, min(L16(c), t - 2));
        if (D[0] == 2 && D[o] == 2 && t >= 4 && L16(c)) Log("sensores: peticion rechazada (%u)", L16(c + 2));
        o += 3 + t;
    }
}

/* ---------------- donde esta cada servicio: el ADSP lo pregunta, como el modem (los .jsn de la tablet) ---------------- */
static VOID RegLlega(ULONG Puerto, const UCHAR *D, ULONG N)
{
    static const struct { PCSTR Servicio, Donde; } t[] = { { "tms/servreg", "msm/adsp/root_pd" }, { "tms/servreg", "msm/adsp/sensor_pd" }, { "tms/servreg", "msm/adsp/audio_pd" }, { "avs/audio", "msm/adsp/audio_pd" } };
    UCHAR r[400]; CHAR s[65]; ULONG n, o, orden, q = 7; USHORT cuantos = 0, uno = 1; const ULONG inst = 74;
    if (N < 10 || D[0] != 0 || D[7] != 1) return;
    orden = L16(D + 3); n = min(min(L16(D + 8), N - 10), 64); RtlCopyMemory(s, D + 10, n); s[n] = 0;
    RtlZeroMemory(r, sizeof(r)); r[0] = 2; RtlCopyMemory(r + 1, D + 1, 4);
    r[q] = 2; r[q + 1] = 4; q += 7;
    if (orden == 0x21) {
        const ULONG ini = q + 5 + 5; o = ini + 4;               /* 0x10 cuantos, 0x11 revision, 0x12 la lista */
        for (ULONG i = 0; i < ARRAYSIZE(t); i++) if (!strcmp(t[i].Servicio, s)) { const ULONG k = (ULONG)strlen(t[i].Donde); r[o] = (UCHAR)k; RtlCopyMemory(r + o + 1, t[i].Donde, k); RtlCopyMemory(r + o + 1 + k, &inst, 4); o += 10 + k; cuantos++; }
        r[q] = 0x10; r[q + 1] = 2; RtlCopyMemory(r + q + 3, &cuantos, 2); q += 5;
        r[q] = 0x11; r[q + 1] = 2; RtlCopyMemory(r + q + 3, &uno, 2); q += 5;
        if (cuantos) { const ULONG l = o - ini - 3; r[q] = 0x12; r[q + 1] = (UCHAR)l; r[q + 2] = (UCHAR)(l >> 8); r[q + 3] = (UCHAR)cuantos; q = o; }
    }
    Log("sensores: el ADSP pregunta donde esta \"%s\" (%X): %u", s, orden, cuantos);
    r[5] = (UCHAR)(q - 7); r[6] = (UCHAR)((q - 7) >> 8);
    QMandar1(Q_DATOS, P_REG, g_Nodo, Puerto, r, q, 0);
}

/* ---------------- lo que llega por QRTR.  Se guarda y se atiende despues, porque contestar puede necesitar leer mas ---------------- */
typedef struct _PAQ { struct _PAQ *Sig; ULONG Tipo, DeNodo, DePuerto, APuerto, N; UCHAR D[1]; } PAQ;
static PAQ *g_PriPaq, *g_UltPaq; static ULONG g_Paqs;
static VOID QrtrLlega(const UCHAR *D, ULONG N)
{
    QCAB c; ULONG cab; PAQ *p;
    if (N >= 32 && D[0] == 1) { RtlCopyMemory(&c, D, 32); cab = 32; }
    else if (N >= 16 && D[0] == 3) {
        c.Version = 3; c.Tipo = D[1]; c.Confirma = D[2] & 1; c.Tam = L32(D + 4); c.DeNodo = L16(D + 8); c.DePuerto = L16(D + 10); c.ANodo = L16(D + 12); c.APuerto = L16(D + 14); cab = 16 + D[3];
        if (c.DePuerto == 0xFFFE) c.DePuerto = Q_CONTROL;
        if (c.APuerto == 0xFFFE) c.APuerto = Q_CONTROL;
    } else { Log("QRTR: paquete raro (%u bytes)", N); return; }
    if (cab > N || c.Tam > N - cab || c.Tipo == Q_SIGUE) return;
    if (g_Paqs >= 200 || (p = (PAQ *)ExAllocatePool2(POOL_FLAG_PAGED, FIELD_OFFSET(PAQ, D) + c.Tam + 1, 'psDT')) == NULL) return;
    p->Sig = NULL; p->Tipo = c.Tipo | (c.Confirma ? 0x100 : 0); p->DeNodo = c.DeNodo; p->DePuerto = c.DePuerto; p->APuerto = c.APuerto; p->N = c.Tam; RtlCopyMemory(p->D, D + cab, c.Tam);
    if (g_UltPaq) g_UltPaq->Sig = p; else g_PriPaq = p;
    g_UltPaq = p; g_Paqs++;
}
static VOID QrtrAtender(VOID)
{
    for (ULONG v = 0; v < 50 && g_PriPaq; v++) {
        PAQ *p = g_PriPaq; const UCHAR *d = p->D;
        g_PriPaq = p->Sig; if (!g_PriPaq) g_UltPaq = NULL;
        g_Paqs--;
        if (p->Tipo & 0x100) { ULONG m[5] = { Q_SIGUE, YO, 0, 0, 0 }; m[2] = p->APuerto; QMandar1(Q_SIGUE, p->APuerto, p->DeNodo, p->DePuerto, m, sizeof(m), 0); }
        switch (p->Tipo & 0xFF) {
        case Q_HOLA: g_Nodo = p->DeNodo; Log("QRTR: hola del nodo %u", g_Nodo); if (!g_Saludo) { g_Saludo = TRUE; QControl(Q_HOLA, 0, 0, 0, 0); QControl(Q_SERVICIO, 64, 0x101, YO, P_REG); } break;
        case Q_SERVICIO:
            if (p->N < 20 || !L32(d + 4)) break;
            Log("QRTR: servicio %u (version %u, instancia %u) en %u:%X%s", L32(d + 4), L32(d + 8) & 0xFF, L32(d + 8) >> 8, L32(d + 12), L32(d + 16), L32(d + 4) == 400 ? "  LOS SENSORES" : "");
            if (L32(d + 4) == 400) { g_Se.Hay = TRUE; g_Se.Puerto = L32(d + 16); g_Se.Si = g_Se.Va = FALSE; g_Se.Preguntas = 0; g_Se.Cuando = 0; RtlZeroMemory(&g_Lz, sizeof(g_Lz)); }
            break;
        case Q_SIN_SERVICIO: if (p->N >= 20 && L32(d + 4) == 400) { Log("QRTR: se van los sensores"); g_Se.Hay = g_Se.Si = g_Se.Va = g_Lz.Si = g_Lz.Va = FALSE; } break;
        case Q_DATOS: if (p->APuerto == P_SENS) SnLlega(d, p->N); else if (p->APuerto == P_REG) RegLlega(p->DePuerto, d, p->N); break;
        }
        ExFreePoolWithTag(p, 'psDT');
    }
}

/* ---------------- de vez en cuando ---------------- */
static VOID SnMirar(VOID)
{
    const LONGLONG a = Ahora(); ULONG cada; BOOLEAN quiere;
    if (a - g_Se.Leido > 3 * g_Frec) {
        g_Se.Leido = a; g_Se.Ejes = ParamLee(L"Ejes", 1);
        if (ParamLee(L"Medir", 0)) {    /* lo pide el instalador, para saber como esta puesta la tablet */
            ParamApunta(L"Medida", ((ULONG)(USHORT)(g_Se.Ult[0] / 4 + 0x200) & 0x3FF) | (((ULONG)(USHORT)(g_Se.Ult[1] / 4 + 0x200) & 0x3FF) << 10) | (((ULONG)(USHORT)(g_Se.Ult[2] / 4 + 0x200) & 0x3FF) << 20));
            ParamApunta(L"Medidas", g_Se.Medidas); ParamApunta(L"LuzLux", g_Lz.Lux); ParamApunta(L"LuzMedidas", g_Lz.Medidas);
        }
    }
    if (!g_Se.Hay) return;
    if (!g_Se.Si) {                     /* al principio aun no los ha encendido: se insiste */
        static const PCSTR otros[] = { "gyro", "mag", "hall", "device_orient" };
        if (a - g_Se.Cuando < 2 * g_Frec || g_Se.Preguntas > 60) return;
        g_Se.Cuando = a;
        if (++g_Se.Preguntas == 61) { Log("sensores: no aparece el acelerometro"); return; }
        SnBusca("accel", FALSE);
        if (g_Se.Preguntas == 3) for (ULONG i = 0; i < ARRAYSIZE(otros); i++) SnBusca(otros[i], FALSE);
        return;
    }
    quiere = GiQuiere(&cada); cada = max(20, min(cada, 200));
    if (quiere && g_Se.Va && cada == g_Se.Cada) {       /* se ha quedado callado? */
        if (a - g_Se.Tarde > 5 * g_Frec) { static ULONG dichos; if (dichos++ < 10) Log("sensores: el acelerometro se ha callado; se le vuelve a pedir"); g_Se.Va = FALSE; }
        return;
    }
    if (quiere) {
        PB p = { 0 };
        if (a - g_Se.Desde < g_Frec) return;
        PbFijo(&p, 1, Coma(1000 / cada), 4);
        g_Se.Desde = g_Se.Tarde = a;
        if (SnPide(g_Se.Id[0], g_Se.Id[1], 513, &p)) { static ULONG dichos; g_Se.Va = TRUE; g_Se.Cada = cada; if (dichos++ < 5) Log("sensores: medidas cada %u ms", cada); }
    } else if (g_Se.Va) { static ULONG dichos; if (SnPide(g_Se.Id[0], g_Se.Id[1], 10, NULL)) { g_Se.Va = FALSE; if (dichos++ < 5) Log("sensores: Windows no quiere medidas: se paran"); } }
}
static VOID LzMirar(VOID)               /* la luz: despues del acelerometro */
{
    const LONGLONG a = Ahora(); static ULONG dichos;
    if (!g_Luz || !g_Se.Si) return;
    if (!g_Lz.Si) {
        if (a - g_Lz.Cuando < 2 * g_Frec || g_Lz.Preguntas > 20) return;
        g_Lz.Cuando = a;
        if (++g_Lz.Preguntas == 21) { Log("luz: no aparece el sensor"); return; }
        SnBusca("ambient_light", g_Lz.Preguntas % 2 == 0);
        return;
    }
    if (LuQuiere()) {
        if (g_Lz.Va) {                  /* si no llega a dar ninguna, probar de la otra forma */
            if (g_Lz.Medidas || a - g_Lz.Desde < 4 * g_Frec || g_Lz.Vueltas >= 6) return;
            SnPide(g_Lz.Id[0], g_Lz.Id[1], 10, NULL);
            if (g_Lz.Vueltas == 5) Log("luz: el sensor esta, pero no da medidas");
        } else if (g_Lz.Desde && a - g_Lz.Desde < g_Frec) return;
        if (!g_Lz.Medidas) g_Lz.Orden = g_Lz.Vueltas++ % 2 ? 513 : 514;
        g_Lz.Desde = a;
        {
            PB p = { 0 };
            if (g_Lz.Orden == 513) PbFijo(&p, 1, Coma(5), 4);
            g_Lz.Va = SnPide(g_Lz.Id[0], g_Lz.Id[1], g_Lz.Orden, g_Lz.Orden == 513 ? &p : NULL);
        }
        if (dichos++ < 10) Log("luz: medidas, forma %u", g_Lz.Orden);
    } else if (g_Lz.Va && SnPide(g_Lz.Id[0], g_Lz.Id[1], 10, NULL)) { g_Lz.Va = FALSE; if (dichos++ < 10) Log("luz: Windows no quiere medidas"); }
}
/* Devuelve si hay prisa: el ADSP esta leyendo sus ficheros */
static BOOLEAN SensAtender(VOID)
{
    static LONGLONG ult; static BOOLEAN contado; const LONGLONG t0 = Ahora();
    if (!g_Sens) return FALSE;
    QrtrAtender();
    while (g_Es.Vivo && Ahora() - t0 < g_Frec / 125) {          /* hasta 8 ms seguidos, para no cortar el sonido */
        if (EscuchaAtender()) ult = Ahora();
        else if (Ahora() - ult > g_Frec / 500) break;
        else KeStallExecutionProcessor(20);
        if (!RxTodo()) return FALSE;
    }
    if (!contado && g_Es.Hechas && Ahora() - ult > 3 * g_Frec) { contado = g_SensQuieto = TRUE; Log("sensores: el ADSP ha acabado con sus ficheros: %u llamadas, %u leidos, %u que no estan, %u escritos y tirados", g_Es.Hechas, g_FiAbre, g_FiFalta, g_FiTira); }
    SnMirar(); LzMirar();
    return g_Es.Vivo && Ahora() - ult < g_Frec / 2;
}
static VOID SensEmpezar(VOID)
{
    PUCHAR b; ULONG n, f; LONGLONG t0;
    if (!DiscoLee("persist/registry/sns_reg_config", &b, &n, &f)) { Log("sensores: faltan sus ficheros; sin giro automatico"); return; }      /* sin ellos el ADSP se cae entero, sonido incluido */
    ExFreePoolWithTag(b, 'psDT');
    for (t0 = Ahora(); (!g_Ca[C_RPC].Abierto || !g_Ca[C_QRTR].Abierto) && Ahora() - t0 < 5 * g_Frec; ) { if (!RxTodo()) return; Espera(1); }
    if (!g_Ca[C_RPC].Abierto || !g_Ca[C_QRTR].Abierto) { Log("sensores: no se abren los canales (%u, %u)", g_Ca[C_RPC].Abierto, g_Ca[C_QRTR].Abierto); return; }
    if (!RpcAbrir() || !EscuchaEmpieza()) return;
    g_Sens = TRUE;
}
