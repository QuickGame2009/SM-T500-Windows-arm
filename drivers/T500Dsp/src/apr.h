/*
 * apr.h - T500Dsp: hablar con los servicios de sonido del ADSP (APR, sobre el canal apr_audio_svc).  Lo incluye dsp.c.
 * Referencias (Linux): drivers/soc/qcom/apr.c, sound/soc/qcom/qdsp6/q6core.c, q6afe.c
 */
#pragma once
#define SVC_CORE 3                      /* q6core: estado y versiones */
#define SVC_AFE  4                      /* q6afe: puertos y relojes de sonido */
#define PRI_MI2S_RX 0x1000              /* el puerto de los cuatro amplificadores (bengal.c) */
#pragma pack(push, 1)
typedef struct { USHORT Campo, Tam; UCHAR DeSvc, DeDom; USHORT DePuerto; UCHAR ASvc, ADom; USHORT APuerto; ULONG Ficha, Orden; } APR;
#pragma pack(pop)
C_ASSERT(sizeof(APR) == 20);

static struct { volatile BOOLEAN Hay; ULONG Orden, N; ULONG D[124]; } g_Res;
static ULONG g_Ficha;

static VOID Llega(const UCHAR *D, ULONG N)
{
    APR h; ULONG c, n;
    if (N < sizeof(h)) { Log("APR: mensaje de %u bytes", N); return; }
    RtlCopyMemory(&h, D, sizeof(h));
    c = ((h.Campo >> 4) & 15) * 4;
    if (c < sizeof(h) || h.Tam > N || h.Tam < c) { Log("APR: cabecera rara (%04X, %u de %u)", h.Campo, h.Tam, N); return; }
    n = min(h.Tam - c, sizeof(g_Res.D));
    if (h.Ficha != g_Ficha || g_Res.Hay) {
        ULONG d[2] = { 0 };
        RtlCopyMemory(d, D + c, min(n, 8u));
        Log("APR: aviso del servicio %u: %08X (%08X %08X)", h.DeSvc, h.Orden, d[0], d[1]);
        return;
    }
    RtlZeroMemory(g_Res.D, sizeof(g_Res.D));
    RtlCopyMemory(g_Res.D, D + c, n);
    g_Res.N = n; g_Res.Orden = h.Orden;
    g_Res.Hay = TRUE;
}

/* Manda una orden y espera la respuesta, que queda en g_Res */
static BOOLEAN AprPide(ULONG Svc, ULONG Orden, const VOID *D, ULONG N, PCSTR Que)
{
    UCHAR b[256]; APR *h = (APR *)b;
    if (N > sizeof(b) - sizeof(APR)) return FALSE;
    RtlZeroMemory(b, sizeof(b));
    h->Campo = 0x250; h->Tam = (USHORT)(sizeof(APR) + N);              /* orden, cabecera de 5 palabras, version 0 */
    h->DeSvc = h->ASvc = (UCHAR)Svc; h->DeDom = 5; h->ADom = 4;
    h->Ficha = ++g_Ficha; h->Orden = Orden;
    if (N) RtlCopyMemory(b + sizeof(APR), D, N);
    g_Res.Hay = FALSE;
    if (!CanalMandar(b, h->Tam)) { Log("APR: %s: no se puede mandar", Que); return FALSE; }
    if (!Hasta(&g_Res.Hay, 3000)) { Log("APR: %s: no contesta", Que); return FALSE; }
    return TRUE;
}

/* Para ordenes que solo contestan bien o mal */
static BOOLEAN AprHaz(ULONG Svc, ULONG Orden, const VOID *D, ULONG N, PCSTR Que)
{
    BOOLEAN ok;
    if (!AprPide(Svc, Orden, D, N, Que)) return FALSE;
    ok = g_Res.Orden == 0x110E8 && g_Res.D[0] == Orden && g_Res.D[1] == 0;
    Log("APR: %s: %s (%08X: %08X, %X)", Que, ok ? "bien" : "MAL", g_Res.Orden, g_Res.D[0], g_Res.D[1]);
    return ok;
}

static BOOLEAN AprPresentarse(VOID)
{
    ULONG lista = 0;
    for (ULONG v = 0; v < 20 && !lista; v++) {
        if (!AprPide(SVC_CORE, 0x1290C, NULL, 0, "estado")) return FALSE;
        if (g_Res.Orden == 0x110E8) { Log("APR: no dice su estado (%X)", g_Res.D[1]); break; }
        lista = g_Res.D[0];
        if (!lista) Espera(100);
    }
    Log("APR: servicios de sonido %s", lista ? "LISTOS" : "sin confirmar");
    if (AprPide(SVC_CORE, 0x1292C, NULL, 0, "versiones") && g_Res.Orden == 0x1292D) {
        ULONG n = min(g_Res.D[4], (ARRAYSIZE(g_Res.D) - 5) / 3);
        Log("APR: version %u.%u.%u.%u, %u servicios", g_Res.D[0], g_Res.D[1], g_Res.D[2], g_Res.D[3], g_Res.D[4]);
        for (ULONG i = 0; i < n; i++) Log("APR:   servicio %u, version %u.%u", g_Res.D[5 + 3 * i], g_Res.D[6 + 3 * i], g_Res.D[7 + 3 * i]);
    } else if (AprPide(SVC_CORE, 0x12905, NULL, 0, "versiones antiguas") && g_Res.Orden == 0x12906) {
        ULONG n = min(g_Res.D[1], (ARRAYSIZE(g_Res.D) - 2) / 2);
        Log("APR: version %08X, %u servicios", g_Res.D[0], g_Res.D[1]);
        for (ULONG i = 0; i < n; i++) Log("APR:   servicio %u, version %08X", g_Res.D[2 + 2 * i], g_Res.D[3 + 2 * i]);
    }
    return lista != 0;
}

/* Reloj del puerto de los altavoces: 48000 x 16 bits x 2 = 1,536 MHz; 0 = apagarlo */
static BOOLEAN AfeReloj(ULONG Hz)
{
    ULONG p[4 + 3 + 6] = { 12 + 24, 0, 0, 0, 0x1028F, 0x10290, 24, 1, 0x100, Hz, 1 /* sin relacion con otro */, Hz != 0, 0 };
    return AprHaz(SVC_AFE, 0x100F3, p, 16 + 12 + 24, Hz ? "encender el reloj" : "apagar el reloj");
}

static BOOLEAN AfePuerto(BOOLEAN On)
{
    if (On) {
        ULONG p[4 + 3 + 6] = { PRI_MI2S_RX | ((12 + 24) << 16), 0, 0, 0, 0x1020C, 0x1020D, 24, 1, 16 | (1 << 16) /* linea 0 */, 1 | (1 << 16) /* estereo, manda el ADSP */, 48000, 0, 0 };
        if (!AprHaz(SVC_AFE, 0x100EF, p, 16 + 12 + 24, "configurar el puerto")) return FALSE;
    }
    { ULONG q = PRI_MI2S_RX; return AprHaz(SVC_AFE, On ? 0x100E5 : 0x100E6, &q, 4, On ? "abrir el puerto" : "cerrar el puerto"); }
}
