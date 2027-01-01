/*
 * wlfw.h - T500Wifi, fase 3: despertar la radio.  El firmware del Wi-Fi, ya en marcha dentro del modem, atiende el servicio 69 (WLFW).
 * Se le da su memoria (reservada en el DT), la calibracion de la placa (bdwlan.bin) y como son las colas; al final dice que esta listo.
 * Referencia (Linux, ISC): drivers/net/wireless/ath/ath10k/qmi.c, qmi_wlfw_v01.c, snoc.c
 */
#pragma once
#define MSA_FIS  0x51900000ull
#define MSA_TAM  0x100000u

static struct { UCHAR B[1100]; ULONG N; USHORT Num; volatile BOOLEAN Llego; } g_Qr;
static BOOLEAN g_MsaLista, g_RadioLista;
static struct { ULONG Chip, Familia, Placa, Soc, Version; } g_Chip;

static VOID WlfwLlega(const PAQ *P)
{
    ULONG orden;
    if (P->N < 7) return;
    orden = L16(P->D + 3);
    if (P->D[0] == 4) {                         /* aviso */
        Log("WLFW: aviso %X", orden);
        if (orden == 0x2B) g_MsaLista = TRUE;
        if (orden == 0x21) g_RadioLista = TRUE;
    } else if (P->D[0] == 2 && L16(P->D + 1) == g_Qr.Num) { g_Qr.N = min(P->N, sizeof(g_Qr.B)); RtlCopyMemory(g_Qr.B, P->D, g_Qr.N); g_Qr.Llego = TRUE; }
}
static const UCHAR *QCampo(UCHAR Num, ULONG *N)
{
    ULONG o = 7;
    *N = 0;
    while (o + 3 <= g_Qr.N) { ULONG t = L16(g_Qr.B + o + 1); if (t > g_Qr.N - o - 3) return NULL; if (g_Qr.B[o] == Num) { *N = t; return g_Qr.B + o + 3; } o += 3 + t; }
    return NULL;
}
/* Espera a que algo pase sin dejar de atender al modem.  FALSE si pasan Ms milisegundos o el modem se cae */
static BOOLEAN g_Cerrando;                      /* recogiendo para pasarle la radio al siguiente driver (relevo.h): todavia hay que esperar respuestas */
static BOOLEAN Vivo(VOID) { return !g_Can.Roto && !(Smp2pEstado() & B_FATAL) && (g_Cerrando || !KeReadStateEvent(&g_Fin)); }
static BOOLEAN EsperaA(volatile BOOLEAN *Que, ULONG Tope)
{
    for (ULONG t0 = Ms(); !*Que; ) { RxTodo(); QrtrAtender(); if (*Que) break; if (!Vivo() || Ms() - t0 > Tope) return FALSE; Espera(1); }
    return TRUE;
}
/* Una peticion: M = 7 bytes libres y los campos detras.  Devuelve el error del otro lado, 0 = bien, -1 = no contesta */
static LONG QPide(ULONG Orden, UCHAR *M, ULONG N)
{
    static USHORT num; ULONG n; const UCHAR *c;
    g_Qr.Num = ++num ? num : ++num; g_Qr.Llego = FALSE;
    M[0] = 0; M[1] = (UCHAR)g_Qr.Num; M[2] = (UCHAR)(g_Qr.Num >> 8); M[3] = (UCHAR)Orden; M[4] = (UCHAR)(Orden >> 8); M[5] = (UCHAR)(N - 7); M[6] = (UCHAR)((N - 7) >> 8);
    if (!QMandar(P_WLFW, g_WlfwPuerto, M, N) || !EsperaA(&g_Qr.Llego, 15000)) { Log("WLFW: la orden %X no tiene respuesta", Orden); return -1; }
    c = QCampo(2, &n);
    if (!c || n < 4) { Log("WLFW: respuesta rara a %X", Orden); return -1; }
    return L16(c) ? (LONG)(L16(c + 2) ? L16(c + 2) : 1) : 0;
}
static ULONG Pon(UCHAR *M, ULONG O, UCHAR Num, const VOID *D, ULONG N) { M[O] = Num; M[O + 1] = (UCHAR)N; M[O + 2] = (UCHAR)(N >> 8); RtlCopyMemory(M + O + 3, D, N); return O + 3 + N; }
static ULONG Pon32(UCHAR *M, ULONG O, UCHAR Num, ULONG V) { return Pon(M, O, Num, &V, 4); }
static ULONG Pon8(UCHAR *M, ULONG O, UCHAR Num, UCHAR V) { return Pon(M, O, Num, &V, 1); }

static BOOLEAN RadioDespertar(VOID)
{
    static UCHAR m[6300]; ULONG o, n, tam; const UCHAR *c; LONG e; ULONG64 dir = MSA_FIS; PUCHAR bdf;
    g_MsaLista = g_RadioLista = FALSE;
    o = Pon8(m, 7, 0x10, 1); o = Pon8(m, o, 0x13, 1); o = Pon32(m, o, 0x15, 0x4B4E454C);
    e = QPide(0x20, m, o);
    if (e) { Log("WLFW: avisos: %d", e); return FALSE; }
    c = QCampo(0x10, &n);
    if (c && n == 8) { Log("WLFW: estado %08X%08X", L32(c + 4), L32(c)); if (L32(c) & 2) g_RadioLista = TRUE; }
    if (!g_RadioLista) {
        e = QPide(0x34, m, Pon32(m, 7, 0x10, 0));
        if (e > 0 && e != 94) e = QPide(0x34, m, Pon8(m, 7, 0x10, 0));      /* algunos firmware lo quieren en un byte */
        Log("WLFW: que sabemos hacer: %d", e);
        if (e < 0) return FALSE;
        o = Pon(m, 7, 1, &dir, 8); o = Pon32(m, o, 2, MSA_TAM);
        e = QPide(0x2D, m, o);
        c = QCampo(3, &n);
        Log("WLFW: memoria: %d, %u zonas", e, c && n ? c[0] : 0);
        if (e) return FALSE;
        for (ULONG i = 0; c && i < c[0] && 1 + 13 * (i + 1) <= n; i++) Log("  %08X, %X bytes, %u", L32(c + 1 + 13 * i), L32(c + 9 + 13 * i), c[13 + 13 * i]);
        Espera(20);
        e = QPide(0x2E, m, 7);
        if (e) { Log("WLFW: memoria lista: %d", e); return FALSE; }
    }
    e = QPide(0x24, m, 7);
    if (e) { Log("WLFW: como es el chip: %d", e); return FALSE; }
    if ((c = QCampo(0x10, &n)) != NULL && n >= 8) { g_Chip.Chip = L32(c); g_Chip.Familia = L32(c + 4); }
    if ((c = QCampo(0x11, &n)) != NULL && n >= 4) g_Chip.Placa = L32(c);
    if ((c = QCampo(0x12, &n)) != NULL && n >= 4) g_Chip.Soc = L32(c);
    if ((c = QCampo(0x13, &n)) != NULL && n >= 4) g_Chip.Version = L32(c);
    Log("RADIO: chip %X, familia %X, placa %X, soc %X, firmware %X", g_Chip.Chip, g_Chip.Familia, g_Chip.Placa, g_Chip.Soc, g_Chip.Version);
    if ((c = QCampo(0x14, &n)) != NULL) { CHAR b[129]; n = min(n, 128); RtlCopyMemory(b, c, n); b[n] = 0; Log("RADIO: %s", b); }
    if (g_RadioLista) return TRUE;
    if (!EsperaA(&g_MsaLista, 15000)) { Log("WLFW: no dice que su memoria este lista"); return FALSE; }
    /* la calibracion de la placa, UNA SOLA VEZ: mandarla dos veces hace fallar al firmware (visto en Linux en esta tablet) */
    if (!DiscoLee("bdwlan.bin", &bdf, &tam) || !tam) { Log("falta bdwlan.bin"); return FALSE; }
    for (ULONG v = 0, i = 0; v < tam; i++) {
        const ULONG k = min(tam - v, 6144); USHORT k16 = (USHORT)k;
        o = Pon8(m, 7, 1, 1); o = Pon32(m, o, 0x10, 0); o = Pon32(m, o, 0x11, tam); o = Pon32(m, o, 0x12, i);
        m[o] = 0x13; m[o + 1] = (UCHAR)(k + 2); m[o + 2] = (UCHAR)((k + 2) >> 8); RtlCopyMemory(m + o + 3, &k16, 2); RtlCopyMemory(m + o + 5, bdf + v, k); o += 5 + k;
        v += k;
        e = QPide(0x25, m, Pon8(m, o, 0x14, v == tam));
        if (e && !(v == tam && e > 0)) {       /* en el ultimo, un error de suma no importa */ Log("WLFW: calibracion, trozo %u: %d", i, e); Suelta(bdf); return FALSE; }
    }
    Suelta(bdf);
    Log("WLFW: calibracion de la placa, %u bytes", tam);
    e = QPide(0x26, m, Pon8(m, 7, 1, 0));
    if (e) { Log("WLFW: informe de calibracion: %d", e); return FALSE; }
    if (!EsperaA(&g_RadioLista, 30000)) { Log("WLFW: la radio no llega a estar lista"); return FALSE; }
    Log("RADIO LISTA");
    return TRUE;
}

/* ---- como son las colas ---- */
static BOOLEAN RadioEncender(VOID)
{
    enum { ENT = 1, SAL = 2, DOS = 3 };
    static const ULONG tubos[12][5] = { { 0, SAL, 32, 2048, 0 }, { 1, ENT, 32, 2048, 0 }, { 2, ENT, 64, 2048, 0 }, { 3, SAL, 32, 2048, 0 }, { 4, SAL, 256, 256, 8 }, { 5, SAL, 1024, 64, 8 },
        { 6, DOS, 32, 16384, 0 }, { 7, 4, 0, 0, 8 }, { 8, ENT, 32, 2048, 0 }, { 9, ENT, 32, 2048, 0 }, { 10, ENT, 32, 2048, 0 }, { 11, ENT, 32, 2048, 0 } };
    static const ULONG serv[][3] = { { 0x104, SAL, 3 }, { 0x104, ENT, 2 }, { 0x102, SAL, 3 }, { 0x102, ENT, 2 }, { 0x101, SAL, 3 }, { 0x101, ENT, 2 }, { 0x103, SAL, 3 }, { 0x103, ENT, 2 }, { 0x100, SAL, 3 }, { 0x100, ENT, 2 },
        { 0x001, SAL, 0 }, { 0x001, ENT, 2 }, { 0xFE00, SAL, 0 }, { 0xFE00, ENT, 2 }, { 0x300, SAL, 4 }, { 0x300, ENT, 1 }, { 0xFE00, SAL, 5 }, { 0x301, ENT, 9 }, { 0x302, ENT, 10 }, { 0x600, ENT, 11 }, { 0, 0, 0 } };
    static const USHORT sombra[12][2] = { { 0, 0x3C }, { 3, 0x3C }, { 4, 0x3C }, { 5, 0x3C }, { 7, 0x3C }, { 1, 0x40 }, { 2, 0x40 }, { 7, 0x40 }, { 8, 0x40 }, { 9, 0x40 }, { 10, 0x40 }, { 11, 0x40 } };
    static UCHAR m[900]; ULONG o = 7; LONG e;
    m[o] = 0x11; m[o + 1] = 241; m[o + 2] = 0; m[o + 3] = 12; RtlCopyMemory(m + o + 4, tubos, 240); o += 244;
    m[o] = 0x12; m[o + 1] = (UCHAR)(1 + sizeof(serv)); m[o + 2] = (UCHAR)((1 + sizeof(serv)) >> 8); m[o + 3] = ARRAYSIZE(serv); RtlCopyMemory(m + o + 4, serv, sizeof(serv)); o += 4 + sizeof(serv);
    m[o] = 0x13; m[o + 1] = 49; m[o + 2] = 0; m[o + 3] = 12; RtlCopyMemory(m + o + 4, sombra, 48); o += 52;
    e = QPide(0x23, m, o);
    if (e) { Log("WLFW: colas: %d", e); return FALSE; }
    o = Pon32(m, 7, 1, 0); o = Pon8(m, o, 0x10, 0);
    e = QPide(0x22, m, o);
    Log("WLFW: encender la radio: %d", e);
    return e == 0;
}
