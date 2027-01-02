/*
 * radio.h - T500Wifi, fase 4: hablar con el firmware del Wi-Fi.  Lo incluye nucleo.c.
 *   CE   doce colas de memoria (Copy Engine), unas de ida y otras de vuelta
 *   HTC  reparte los mensajes de las colas entre servicios
 *   WMI  ordenes y avisos: buscar redes, conectarse, claves
 *   HTT  los datos
 * Todo desde un solo hilo, mirando las colas (sin interrupciones de momento).  La radio llega a la RAM por el SMMU de las aplicaciones, flujos 0x1A0 y
 * 0x1A1, con la traduccion apagada, como el sonido.  Los numeros salen de compilar las cabeceras de Linux, no estan copiados a mano.
 * Referencia (Linux, licencia ISC, (c) Atheros, Qualcomm): drivers/net/wireless/ath/ath10k/{ce,htc,htt*,wmi*}.c
 */
#pragma once
#define WLAN_FIS 0x0C800000ull
#define WLAN_TAM 0x800000u
#define WLAN_SID 0x000101A0u                /* 0x1A0, mascara 1 */
static PUCHAR g_W;                          /* registros de la radio */

/* ---------------- SMMU ---------------- */
#define SMMU_FIS 0x0C600000ull
#define SMMU_TAM 0x80000u
#define SMR(n)   (0x800 + 4 * (n))
#define S2CR(n)  (0xC00 + 4 * (n))
#define CBAR(n)  (0x1000 + 4 * (n))
#define CB(n)    (0x40000 + 0x1000 * (n))
static PUCHAR g_Smmu; static ULONG g_Cb, g_SmEnt;

static BOOLEAN SmmuAbrir(VOID)
{
    ULONG n, ncb, id1, libre = 0xFFFFFFFF; ULONG64 usados = 0;
    n = R32(g_Smmu, 0x20) & 0xFF; id1 = R32(g_Smmu, 0x24); ncb = id1 & 0xFF;
    if (n > 128 || ncb < 8 || ncb > 64 || (id1 >> 31) || ((id1 >> 28) & 7) != 5) { Log("SMMU: distinto del esperado (%08X)", id1); return FALSE; }
    for (ULONG i = 0; i < n; i++) {
        ULONG smr = R32(g_Smmu, SMR(i)), s2 = R32(g_Smmu, S2CR(i));
        if (!(smr & 0x80000000)) { libre = i; continue; }
        if (((s2 >> 16) & 3) == 0 && (s2 & 0xFF) < 64) usados |= 1ull << (s2 & 0xFF);
        if (((WLAN_SID ^ smr) & 0x7FFF & ~(smr >> 16) & ~1u) == 0) { Log("SMMU: el flujo del Wi-Fi ya tiene entrada (%u: %08X -> %05X)", i, smr, s2); return FALSE; }
    }
    for (g_Cb = ncb; g_Cb-- > 0; ) if (!(R32(g_Smmu, CB(g_Cb)) & 1) && !((usados >> g_Cb) & 1)) break;
    if (g_Cb >= ncb || libre == 0xFFFFFFFF) { Log("SMMU: no queda sitio"); return FALSE; }
    g_SmEnt = libre;
    W32(g_Smmu, CB(g_Cb), 0);
    W32(g_Smmu, CBAR(g_Cb), (1u << 16) | 0xF300);
    W32(g_Smmu, CB(g_Cb) + 0x58, 0xFFFFFFFF);
    W32(g_Smmu, S2CR(g_SmEnt), g_Cb); Dsb();
    W32(g_Smmu, SMR(g_SmEnt), 0x80000000 | WLAN_SID); Dsb();
    Log("SMMU: entrada %u = %08X -> contexto %u", g_SmEnt, R32(g_Smmu, SMR(g_SmEnt)), g_Cb);
    return R32(g_Smmu, SMR(g_SmEnt)) == (0x80000000 | WLAN_SID);
}

/* ---------------- memoria que ve la radio ---------------- */
typedef struct { PUCHAR V; ULONG64 F; } MEMO;
#define CACHO 0x40000u
static struct { MEMO M; ULONG Van; } g_Cacho[64]; static ULONG g_CachoN;

/* Trozos de 256 KB seguidos, repartidos en piezas alineadas a 64.  No se devuelven: la radio puede tener direcciones apuntadas */
static BOOLEAN Dma(MEMO *M, ULONG N)
{
    PHYSICAL_ADDRESS cero, alto; ULONG t = max(N, CACHO); PUCHAR v;
    N = (N + 63) & ~63u;
    for (ULONG i = 0; i < g_CachoN; i++) if (g_Cacho[i].Van + N <= CACHO) { M->V = g_Cacho[i].M.V + g_Cacho[i].Van; M->F = g_Cacho[i].M.F + g_Cacho[i].Van; g_Cacho[i].Van += N; return TRUE; }
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    t = ROUND_TO_PAGES(max(N, t));
    v = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(t, cero, alto, cero, MmWriteCombined);
    if (!v) { Log("RADIO: no hay %u KB seguidos", t >> 10); return FALSE; }
    RtlZeroMemory(v, t);
    M->V = v; M->F = (ULONG64)MmGetPhysicalAddress(v).QuadPart;
    if (N < CACHO && g_CachoN < ARRAYSIZE(g_Cacho)) { g_Cacho[g_CachoN].M = *M; g_Cacho[g_CachoN++].Van = N; }
    return TRUE;
}

/* Memoria con cache, solo para los paquetes que llegan: leerla sin cache es lento.  La radio no mira la cache, asi que se vacia a mano (como Linux):
 * antes de darle un trozo y otra vez antes de leer lo que ha escrito.  Mientras lo tiene la radio, nadie lo toca. */
static struct { PUCHAR V; ULONG64 F; } g_RxCacho[16]; static ULONG g_RxCachoN;
static VOID CacheVacia(const VOID *P, ULONG N) { for (ULONG64 a = (ULONG64)P & ~63ull; a < (ULONG64)P + N; a += 64) CacheLinea(a); Dsb(); }
static BOOLEAN DmaCache(MEMO *B, ULONG Cuantos, ULONG Tam)      /* Cuantos trozos de Tam (divisor de CACHO) */
{
    PHYSICAL_ADDRESS cero, alto; const ULONG caben = CACHO / Tam;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    for (ULONG i = 0; i < Cuantos; i++) {
        if (!(i % caben)) {
            PUCHAR v = g_RxCachoN < ARRAYSIZE(g_RxCacho) ? (PUCHAR)MmAllocateContiguousMemorySpecifyCache(CACHO, cero, alto, cero, MmCached) : NULL;
            if (!v) { Log("RADIO: no hay %u KB seguidos para recibir", CACHO >> 10); return FALSE; }
            RtlZeroMemory(v, CACHO); CacheVacia(v, CACHO);
            g_RxCacho[g_RxCachoN].V = v; g_RxCacho[g_RxCachoN++].F = (ULONG64)MmGetPhysicalAddress(v).QuadPart;
        }
        B[i].V = g_RxCacho[g_RxCachoN - 1].V + Tam * (i % caben); B[i].F = g_RxCacho[g_RxCachoN - 1].F + Tam * (i % caben);
    }
    return TRUE;
}

/* ---------------- CE ---------------- */
typedef struct { ULONG64 Dir; USHORT Bytes, Marcas; ULONG Hash; } CED;
C_ASSERT(sizeof(CED) == 16);
#define CEB(n) (0x240000u + 0x1000u * (n))
typedef struct { ULONG N, Pone, Lee, Tam; MEMO D; MEMO *B; } ANILLO;       /* B: un buffer fijo para cada hueco; en la cola 4 no hay */
static struct { ANILLO Va, Viene; } g_Ce[12];
static BOOLEAN g_CeVa;
static MEMO g_Rri;                          /* por donde va la radio en cada cola, que lo escribe ella en la RAM */
static const struct { USHORT Va, Viene, Tam; } g_CeCfg[12] = { { 16, 0, 2048 }, { 0, 512, 2048 }, { 0, 64, 2048 }, { 32, 0, 2048 }, { 2048, 0, 256 }, { 0, 512, 512 },
    { 0, 0, 0 }, { 2, 2, 2048 }, { 0, 128, 2048 }, { 0, 512, 2048 }, { 0, 512, 2048 }, { 0, 512, 2048 } };
static const ULONG g_Sombra[12] = { 0x32000, 0, 0, 0x3200C, 0x32010, 0x32014, 0, 0x3201C };

static VOID Cambia(ULONG R, ULONG Mascara, ULONG V) { W32(g_W, R, (R32(g_W, R) & ~Mascara) | V); }

static BOOLEAN CeReservar(VOID)
{
    if (!Dma(&g_Rri, 64)) return FALSE;
    for (ULONG i = 0; i < 12; i++) for (ULONG v = 0; v < 2; v++) {
        ANILLO *a = v ? &g_Ce[i].Viene : &g_Ce[i].Va;
        a->N = v ? g_CeCfg[i].Viene : g_CeCfg[i].Va; a->Tam = g_CeCfg[i].Tam;
        if (!a->N) continue;
        if (!Dma(&a->D, a->N * sizeof(CED))) return FALSE;
        if (i == 4) continue;
        a->B = (MEMO *)Pide(a->N * sizeof(MEMO));
        if (!a->B) return FALSE;
        for (ULONG k = 0; k < a->N; k++) if (!Dma(&a->B[k], a->Tam)) return FALSE;
    }
    return TRUE;
}
static VOID CeDar(ULONG C)                  /* un hueco mas para que escriba la radio */
{
    ANILLO *a = &g_Ce[C].Viene; volatile CED *d = (volatile CED *)a->D.V + a->Pone;
    d->Bytes = 0; d->Dir = a->B[a->Pone].F;
    a->Pone = (a->Pone + 1) & (a->N - 1);
}
static VOID CeEmpezar(VOID)
{
    W32(g_W, 0x24C004, (ULONG)g_Rri.F); W32(g_W, 0x24C008, (ULONG)(g_Rri.F >> 32) & 0x1F);
    for (ULONG i = 0; i < 12; i++) Cambia(CEB(i) + 0x18, 0, 0x80000);
    for (ULONG i = 0; i < 12; i++) {
        const ULONG b = CEB(i); ANILLO *a = &g_Ce[i].Va;
        if (a->N) {
            a->Lee = (((volatile ULONG *)g_Rri.V)[i] & 0xFFFF & (a->N - 1)); if (!(i == 4)) a->Lee = R32(g_W, b + 0x44) & (a->N - 1);
            a->Pone = R32(g_W, b + 0x3C) & (a->N - 1);
            W32(g_W, b + 0x00, (ULONG)a->D.F); W32(g_W, b + 0x04, (R32(g_W, b + 0x04) & ~0x1Fu) | ((ULONG)(a->D.F >> 32) & 0x1F));
            W32(g_W, b + 0x08, a->N); Cambia(b + 0x18, 0xFFFF, a->Tam); Cambia(b + 0x18, 0x20000, 0); Cambia(b + 0x4C, 0xFFFF0000, 0); Cambia(b + 0x4C, 0xFFFF, a->N);
        }
        a = &g_Ce[i].Viene;
        if (a->N) {
            a->Lee = R32(g_W, b + 0x48) & (a->N - 1);
            a->Pone = R32(g_W, b + 0x40) & (a->N - 1);
            W32(g_W, b + 0x0C, (ULONG)a->D.F); W32(g_W, b + 0x10, (R32(g_W, b + 0x10) & ~0x1Fu) | ((ULONG)(a->D.F >> 32) & 0x1F));
            W32(g_W, b + 0x14, a->N); Cambia(b + 0x18, 0x40000, 0); Cambia(b + 0x50, 0xFFFF0000, 0); Cambia(b + 0x50, 0xFFFF, a->N);
        }
    }
    for (ULONG i = 0; i < 12; i++) {
        ANILLO *a = &g_Ce[i].Viene;
        if (!a->N) continue;
        while (((a->Pone + 1) & (a->N - 1)) != a->Lee) CeDar(i);
        Dsb(); W32(g_W, CEB(i) + 0x40, a->Pone);
    }
    g_CeVa = TRUE;
}
static ULONG CeLibres(ULONG C)
{
    ANILLO *a = &g_Ce[C].Va;
    a->Lee = ((volatile ULONG *)g_Rri.V)[C] & 0xFFFF & (a->N - 1);
    return (a->Lee - a->Pone - 1) & (a->N - 1);
}
static VOID CePoner(ULONG C, ULONG64 F, ULONG N, BOOLEAN Sigue)
{
    ANILLO *a = &g_Ce[C].Va; volatile CED *d = (volatile CED *)a->D.V + a->Pone;
    d->Dir = (F & 0x7FFFFFFFFull) | (Sigue ? 0x8001000000000000ull : 0); d->Bytes = (USHORT)N; d->Marcas = Sigue ? 1 : 0; d->Hash = 0;
    a->Pone = (a->Pone + 1) & (a->N - 1);
    if (!Sigue) { Dsb(); W32(g_W, g_Sombra[C], a->Pone); }
}

/* ---------------- HTC ---------------- */
#define EP_NADA 0xFF
static UCHAR g_EpWmi = EP_NADA, g_EpHtt = EP_NADA, g_Seq[9]; static LONG g_Credito; static ULONG g_CreditoTam;
static UCHAR g_Ctl[256]; static ULONG g_CtlN; static volatile BOOLEAN g_CtlHay;
static VOID WmiLlega(const UCHAR *D, ULONG N);
static VOID HttLlega(const UCHAR *D, ULONG N);

static VOID HtcLlega(ULONG C, const UCHAR *D, ULONG N)
{
    ULONG len, tr = 0; UCHAR ep;
    if (N < 8) return;
    ep = D[0]; len = L16(D + 2);
    if (len > N - 8) { Log("HTC: mensaje cortado (%u de %u)", N, len); return; }
    if (D[1] & 2) {                         /* lleva detras los creditos que devuelve */
        const UCHAR *t; ULONG o = 0;
        tr = D[4];
        if (tr < 4 || tr > len) return;
        t = D + 8 + len - tr;
        while (o + 4 <= tr) {
            ULONG k = t[o + 1];
            if (o + 4 + k > tr) break;
            if (t[o] == 1) for (ULONG i = 0; i + 4 <= k; i += 4) if (t[o + 4 + i] == g_EpWmi) g_Credito += t[o + 5 + i];
            o += 4 + k;
        }
    }
    D += 8; N = len - tr;
    if (!N) return;
    if (C == 5) { HttLlega(D, N); return; }
    if (ep == 0) { g_CtlN = min(N, sizeof(g_Ctl)); RtlCopyMemory(g_Ctl, D, g_CtlN); g_CtlHay = TRUE; }
    else if (ep == g_EpWmi) WmiLlega(D, N);
    else if (ep == g_EpHtt) HttLlega(D, N);
}
static ULONG RadioMirar(BOOLEAN Todo)        /* lo que haya llegado; devuelve cuantos mensajes.  Sin Todo, solo las tres colas que se usan a menudo */
{
    static const UCHAR cual[] = { 2, 1, 5, 9, 10, 11, 8 }; static UCHAR b[2048]; ULONG tot = 0;
    if (!g_CeVa) return 0;
    for (ULONG k = 0; k < (Todo ? sizeof(cual) : 3); k++) {
        const ULONG c = cual[k]; ANILLO *a = &g_Ce[c].Viene; ULONG n, v = 0;
        for (; v < a->N; v++) {
            volatile CED *d = (volatile CED *)a->D.V + a->Lee;
            n = d->Bytes;
            if (!n) break;
            Dsb();
            n = min(n, a->Tam);
            RtlCopyMemory(b, a->B[a->Lee].V, n);
            d->Bytes = 0;
            a->Lee = (a->Lee + 1) & (a->N - 1);
            CeDar(c);
            if (c != 11 && c != 8) HtcLlega(c, b, n);
        }
        if (v) { Dsb(); W32(g_W, CEB(c) + 0x40, a->Pone); tot += v; }
    }
    return tot;
}
/* Una vuelta de todo: modem y radio */
static VOID RedSinRadio(VOID);              /* wdi.h: contestar a Windows mientras la radio arranca */
static VOID Vuelta(VOID) { RxTodo(); QrtrAtender(); RadioMirar(TRUE); RedSinRadio(); }
static BOOLEAN RadioEspera(volatile BOOLEAN *Que, ULONG Tope)
{
    for (ULONG t0 = Ms(); !*Que; ) { Vuelta(); if (*Que) break; if (!Vivo() || !g_Wlfw || Ms() - t0 > Tope) return FALSE; Espera(1); }
    return TRUE;
}
static BOOLEAN HtcMandar(ULONG C, UCHAR Ep, UCHAR Marcas, const VOID *A, ULONG Na, const VOID *B, ULONG Nb)
{
    static MEMO cuatro[8]; static ULONG v4; ANILLO *a = &g_Ce[C].Va; UCHAR *b; const ULONG n = Na + Nb; MEMO *m;
    for (ULONG i = 0; !CeLibres(C); i++) { if (i == 500 || !Vivo()) { Log("HTC: la cola %u esta llena", C); return FALSE; } Espera(1); }
    if (8 + n > a->Tam) { Log("HTC: mensaje de %u bytes, demasiado", n); return FALSE; }
    m = a->B ? &a->B[a->Pone] : &cuatro[v4++ & 7];     /* la cola de los datos no tiene buffers propios: para sus pocas ordenes, estos */
    if (!m->V && !Dma(m, a->Tam)) return FALSE;
    b = m->V;
    b[0] = Ep; b[1] = Marcas; b[2] = (UCHAR)n; b[3] = (UCHAR)(n >> 8); b[4] = 0; b[5] = g_Seq[Ep]++; b[6] = b[7] = 0;
    RtlCopyMemory(b + 8, A, Na); if (Nb) RtlCopyMemory(b + 8 + Na, B, Nb);
    CePoner(C, m->F, 8 + n, FALSE);
    return TRUE;
}
static UCHAR HtcServicio(ULONG Serv)
{
    UCHAR m[8] = { 0 };
    m[0] = 2; m[2] = (UCHAR)Serv; m[3] = (UCHAR)(Serv >> 8);
    if (Serv == 0x100) m[5] = 1; else m[4] = 8;                 /* la de ordenes, con un credito; las demas, sin control */
    g_CtlHay = FALSE;
    if (!HtcMandar(0, 0, 0, m, 8, NULL, 0) || !RadioEspera(&g_CtlHay, 3000)) { Log("HTC: el servicio %X no contesta", Serv); return EP_NADA; }
    if (g_CtlN < 8 || L16(g_Ctl) != 3 || g_Ctl[4] || g_Ctl[5] > 8) { Log("HTC: servicio %X: no (%u, %u)", Serv, L16(g_Ctl), g_CtlN > 4 ? g_Ctl[4] : 0); return EP_NADA; }
    Log("HTC: servicio %X en el punto %u", Serv, g_Ctl[5]);
    return g_Ctl[5];
}

/* ---------------- WMI ---------------- */
typedef struct { UCHAR *B; ULONG N, Cabe; } ORDEN;
static UCHAR g_Ord[2048];
static ULONG *Tlv(ORDEN *O, ULONG Marca, ULONG N)               /* a cero */
{
    UCHAR *p = O->B + O->N;
    if (O->N + 4 + N > O->Cabe) { O->Cabe = 0; return (ULONG *)(O->B + 4); }
    p[0] = (UCHAR)N; p[1] = (UCHAR)(N >> 8); p[2] = (UCHAR)Marca; p[3] = (UCHAR)(Marca >> 8);
    RtlZeroMemory(p + 4, N); O->N += 4 + N;
    return (ULONG *)(p + 4);
}
static ORDEN Nueva(VOID) { ORDEN o; o.B = g_Ord; o.N = 0; o.Cabe = 2036; return o; }
static BOOLEAN WmiMandar(ORDEN *O, ULONG Id)
{
    if (!O->Cabe) { Log("WMI: la orden %X no cabe", Id); return FALSE; }
    for (ULONG t0 = Ms(); g_Credito < 1; ) { Vuelta(); if (g_Credito >= 1) break; if (!Vivo() || !g_Wlfw || Ms() - t0 > 3000) { Log("WMI: la radio no hace caso (orden %X)", Id); return FALSE; } Espera(1); }
    g_Credito--;
    return HtcMandar(3, g_EpWmi, 1, &Id, 4, O->B, O->N);
}
static VOID PonMac(ULONG *P, const UCHAR *M) { RtlCopyMemory(P, M, 6); }

/* Busca la marca K-esima vez en un mensaje */
static const UCHAR *Marca(const UCHAR *D, ULONG N, ULONG Que, ULONG K, ULONG *Tam)
{
    ULONG o = 0;
    if (Tam) *Tam = 0;
    while (o + 4 <= N) { ULONG t = L16(D + o); if (t > N - o - 4) return NULL; if (L16(D + o + 2) == Que && !K--) { if (Tam) *Tam = t; return D + o + 4; } o += 4 + t; }
    return NULL;
}

static volatile BOOLEAN g_ServListo, g_RadioVa, g_VersionHtt, g_VdevEmpezo, g_VdevParo, g_ClavePuesta, g_BuscaFin, g_EnCanal, g_Salio, g_EquipoFuera, g_VdevFuera; static ULONG g_SalioN, g_SalioMal;
static ULONG g_Serv1[32], g_VdevMal, g_ReqN, g_VerHtt, g_Buscando; static struct { ULONG Id, Tam, Info, Uds; } g_Req[16];
static UCHAR g_Mac[6]; static ULONG g_Rd, g_HtCap, g_VhtCap, g_VhtMcs, g_Cadenas, g_Tx2, g_Bajo2, g_Alto2, g_Bajo5, g_Alto5;
#define TieneServicio(s) ((g_Serv1[(s) / 4] >> ((s) % 4)) & 1)

/* Dos conexiones a la vez: 0 = la red de casa, 1 = el grupo de Wi-Fi Direct.  Es tambien su numero en la radio (vdev).  Casi todo lo de una conexion esta
   repetido, y los nombres de siempre son los de la que toca: g_Cual.  Lo que llega se mira de quien es, y se cambia mientras se atiende */
static ULONG g_Cual;
static ULONG DeQuien(const UCHAR *Punto);                                     /* redes.h */
static VOID DbmPon(const UCHAR *Punto, LONG Dbm); static VOID NoContesta(const UCHAR *Dir); static VOID CuentasLlegan(const UCHAR *D, ULONG N);
static VOID GestionLlega(const UCHAR *D, ULONG N, ULONG Canal, LONG Dbm);     /* redes.h: una trama de gestion */
static ULONG g_SinBalizasT[2];
#define g_SinBalizas g_SinBalizasT[g_Cual]
                                /* cuando dejo de oirse el punto de acceso, o 0 */
static VOID SeCorto(ULONG Por);                                               /* el punto de acceso se ha ido */

static VOID WmiLlega(const UCHAR *D, ULONG N)
{
    ULONG id, t; const UCHAR *p;
    if (N < 4) return;
    id = L32(D) & 0xFFFFFF; D += 4; N -= 4;
    switch (id) {
    case 0x1: {     /* servicio listo */
        const UCHAR *r = Marca(D, N, 0x21, 0, NULL), *q;
        p = Marca(D, N, 0x20, 0, &t);
        if (!p || t < 84) { Log("WMI: aviso de servicio raro"); return; }
        g_HtCap = L32(p + 40); g_VhtCap = L32(p + 44); g_VhtMcs = L32(p + 48); g_Cadenas = L32(p + 36);
        Log("WMI: version %08X.%u, %u antenas, HT %X, VHT %X (%X), pide %u memorias", L32(p + 4), L32(p + 8), g_Cadenas, g_HtCap, g_VhtCap, g_VhtMcs, L32(p + 72));
        if (r) { g_Rd = L32(r); g_Bajo2 = L32(r + 20); g_Alto2 = L32(r + 24); g_Bajo5 = L32(r + 28); g_Alto5 = L32(r + 32); Log("WMI: pais %X, de %u a %u y de %u a %u MHz", g_Rd, g_Bajo2, g_Alto2, g_Bajo5, g_Alto5); }
        q = Marca(D, N, 0x10, 0, &t);
        if (q) RtlCopyMemory(g_Serv1, q, min(t, sizeof(g_Serv1)));
        { CHAR s[33]; for (ULONG i = 0; i < 32; i++) s[i] = "0123456789ABCDEF"[g_Serv1[i] & 15]; s[32] = 0; Log("WMI: servicios %s (cuatro por cifra, el primero en el bit 0)", s); }
        q = Marca(D, N, 0x12, 0, &t); g_ReqN = 0;
        if (q) for (ULONG i = 0; g_ReqN < ARRAYSIZE(g_Req); i++) { ULONG k; const UCHAR *m = Marca(q, t, 0x22, i, &k); if (!m || k < 16) break; g_Req[g_ReqN].Id = L32(m); g_Req[g_ReqN].Tam = L32(m + 4); g_Req[g_ReqN].Info = L32(m + 8); g_Req[g_ReqN++].Uds = L32(m + 12); }
        g_ServListo = TRUE;
        break;
    }
    case 0x2:       /* en marcha */
        p = Marca(D, N, 0x23, 0, &t);
        if (p && t >= 36) { RtlCopyMemory(g_Mac, p + 24, 6); Log("WMI: en marcha, estado %u", L32(p + 32)); }
        g_RadioVa = TRUE;
        break;
    case 0x3: break;
    case 0x3001:    /* como va la busqueda */
        p = Marca(D, N, 0x24, 0, &t);
        if (p && t >= 24) { const ULONG e = L32(p); if (e & 0x0C) g_EnCanal = TRUE; if (e & 0x52) { Log("WMI: busqueda acabada (%X, %u)", e, L32(p + 4)); g_BuscaFin = TRUE; g_Buscando = 0; } }
        break;
    case 0x7001: {  /* tramas de gestion */
        const UCHAR *f = Marca(D, N, 0x11, 0, &t); ULONG k = t;
        p = Marca(D, N, 0x2C, 0, &t);
        if (p && f && t >= 24 && !(L32(p + 20) & 0x29)) GestionLlega(f, min(k, L32(p + 16)), L32(p), (LONG)L32(p + 4) - 95);
        break;
    }
    case 0x5001: p = Marca(D, N, 0x28, 0, &t); g_VdevMal = p && t >= 16 ? L32(p + 12) : 99; g_VdevEmpezo = TRUE; break;
    case 0x5002: g_VdevParo = TRUE; break;
    case 0x5006: g_VdevFuera = TRUE; break;
    case 0x5003: g_ClavePuesta = TRUE; break;
    case 0xB001: p = Marca(D, N, 0x30, 0, &t); Log("WMI: cambio de cobertura, motivo %u", p && t >= 8 ? L32(p + 4) : 0); if (p && t >= 8 && (L32(p + 4) & 0xF) == 2) { const ULONG a = Ms(); g_SinBalizasT[L32(p) == 1] = a ? a : 1; } break;      /* antes, | 1: la mitad de las veces salia 1 ms del futuro y se daba la red por perdida al momento */
    case 0x7006: p = Marca(D, N, 0x1A7, 0, &t); if (p && t >= 8) { g_SalioN = L32(p); g_SalioMal = L32(p + 4); g_Salio = TRUE; } break;      /* una trama de gestion ha salido: 0 = y han dicho que la tienen */
    case 0x6001: p = Marca(D, N, 0x2B, 0, &t); if (p && t >= 6) NoContesta(p); else SeCorto(1); break;
    case 0x6007: g_EquipoFuera = TRUE; break;
    case 0x6006: break;                         /* lo acordado con un equipo, apuntado */
    case 0x1D004: CuentasLlegan(D, N); break;
    case 0x1D003: case 0x1D005: case 0x1D011: case 0x1D00D: case 0x4002: case 0x4003 /* pulsos de radar */: case 0x7007: case 0x1D00A: break;
    default: { static ULONG vistos; if (vistos++ < 30) Log("WMI: aviso %X, %u bytes", id, N); break; }
    }
}

#define N_PUNTOS 33u
#define N_VDEV   4u
#define N_ENVIOS 512u                       /* paquetes que pueden estar saliendo a la vez */
static BOOLEAN WmiIniciar(VOID)
{
    static MEMO trozo[16]; ORDEN o = Nueva(); ULONG *p, tam[16];
    for (ULONG i = 0; i < g_ReqN; i++) {
        ULONG u = g_Req[i].Info & 6 ? N_PUNTOS + 1 : g_Req[i].Info & 1 ? N_VDEV + 1 : g_Req[i].Uds;
        tam[i] = u * ((g_Req[i].Tam + 3) & ~3u);
        Log("WMI: memoria %u: %u de %u bytes", g_Req[i].Id, u, g_Req[i].Tam);
        if (!tam[i] || tam[i] > 0x400000 || (!trozo[i].V && !Dma(&trozo[i], tam[i]))) return FALSE;
    }
    p = Tlv(&o, 0x4A, 28);
    p[0] = 0x01000000; p[1] = 53; p[2] = 0x5F414351; p[3] = 0x4C4D; p[6] = g_ReqN;
    p = Tlv(&o, 0x4B, 176);
    p[0] = N_VDEV; p[1] = N_PUNTOS; p[2] = p[3] = TieneServicio(0x41) ? N_VDEV : 0; p[4] = 2; p[5] = N_PUNTOS * 2; p[6] = 16; p[7] = p[8] = 7;
    p[9] = p[10] = p[11] = 0x64; p[12] = 0x28; p[13] = 1 /* tramas nativas */; p[14] = 4; p[15] = p[16] = N_VDEV; p[17] = 8; p[21] = 0x400; p[22] = 2;
    p[27] = 2; p[28] = N_ENVIOS; p[29] = 2; p[30] = 1; p[31] = 0x20; p[32] = 2; p[33] = 5; p[34] = 22; p[35] = 6; p[37] = p[38] = 1; p[43] = 0x200;
    p = Tlv(&o, 0x12, g_ReqN * 20);
    for (ULONG i = 0; i < g_ReqN; i++, p += 5) { p[0] = 16 | (0x4Cu << 16); p[1] = g_Req[i].Id; p[2] = (ULONG)trozo[i].F; p[3] = tam[i]; p[4] = (ULONG)(trozo[i].F >> 32); }
    return WmiMandar(&o, 0x1);
}
static BOOLEAN PdevPon(ULONG Id, ULONG V) { ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x52, 12); p[1] = Id; p[2] = V; return WmiMandar(&o, 0x4003); }
static BOOLEAN VdevPon(ULONG Id, ULONG V) { ORDEN o = Nueva(); ULONG *p = Tlv(&o, 0x5F, 12); p[0] = g_Cual; p[1] = Id; p[2] = V; return WmiMandar(&o, 0x5008); }

/* ---------------- HTT ---------------- */
#define RX_N    2048u                       /* anillo */
#define RX_BUF  1023u                       /* buffers dentro: nunca mas de medio anillo */
#define RX_CAB  356u                        /* lo que pone la radio delante de cada paquete */
static volatile BOOLEAN g_EquipoHay;
static MEMO g_RxAn, g_RxIdx, g_RxB[RX_BUF], g_TxB[N_ENVIOS], g_TxCab, g_TxFrag;
static UCHAR g_TxDe[N_ENVIOS]; static ULONG g_TxVan[2];      /* de que conexion es cada paquete que esta saliendo, y cuantos hay de cada una */
static LONG g_DbmT[2];
#define g_Dbm g_DbmT[g_Cual]
                        /* fuerza de lo ultimo que ha llegado del punto de acceso */
static USHORT g_TxLibre[N_ENVIOS]; static ULONG g_TxLibres, g_RxPone;
static ULONG64 g_RxPaq, g_TxPaq, g_TxMal, g_RxMal;

static VOID DatosLlegan(const UCHAR *D, ULONG N, ULONG Suma);       /* redes.h: una trama de datos 802.11.  Suma: 1 = la de IP esta bien, 2 = la de TCP o UDP */
static VOID DatosSalieron(VOID);                        /* hay huecos otra vez */

static BOOLEAN HttReservar(VOID)
{
    if (!Dma(&g_RxAn, RX_N * 8) || !Dma(&g_RxIdx, 64) || !Dma(&g_TxCab, N_ENVIOS * 44) || !Dma(&g_TxFrag, N_ENVIOS * 72)) return FALSE;
    if (!DmaCache(g_RxB, RX_BUF, 2048)) return FALSE;
    for (ULONG i = 0; i < N_ENVIOS; i++) { if (!Dma(&g_TxB[i], 1664)) return FALSE; g_TxLibre[i] = (USHORT)i; }
    g_TxLibres = N_ENVIOS;
    for (g_RxPone = 0; g_RxPone < RX_BUF; g_RxPone++) ((volatile ULONG64 *)g_RxAn.V)[g_RxPone] = g_RxB[g_RxPone].F;
    Dsb(); *(volatile ULONG *)g_RxIdx.V = g_RxPone; Dsb();
    return TRUE;
}
static PUCHAR RxBuffer(ULONG64 F)           /* de direccion fisica a la nuestra */
{
    for (ULONG i = 0; i < g_RxCachoN; i++) if (F >= g_RxCacho[i].F && F < g_RxCacho[i].F + CACHO && !(F & 2047)) return g_RxCacho[i].V + (F - g_RxCacho[i].F);
    return NULL;
}
/* La radio comprueba las sumas de IP, TCP y UDP (como Linux, ath10k_htt_rx_get_csum_state).  Si dice que alguna esta mal, o es un trozo, que lo mire Windows */
static ULONG SumaBien(ULONG At, ULONG Info)
{
    if ((At & 0xC0000) || !(Info & 0xC00) || (Info & 0x4000)) return 0;
    return (Info & 0x400 ? 1 : 0) | (Info & 0x3000 ? 2 : 0);
}
static VOID HttLlega(const UCHAR *D, ULONG N)
{
    switch (D[0]) {
    case 0x0: if (N >= 3) g_VerHtt = ((ULONG)D[2] << 8) | D[1]; g_VersionHtt = TRUE; break;
    case 0x3: if (N >= 11) { Log("HTT: el equipo %u es %02X:%02X:%02X:..:%02X", L16(D + 3), D[5], D[6], D[7], D[10]); g_EquipoHay = TRUE; } break;
    case 0x7: {     /* paquetes que ya han salido */
        ULONG n;
        if (N < 4) break;
        n = min(D[2], (N - 4) / 2);
        if (D[1] & 7) g_TxMal += n;
        for (ULONG i = 0; i < n; i++) { ULONG id = L16(D + 4 + 2 * i); if (id < N_ENVIOS && g_TxLibres < N_ENVIOS) { g_TxLibre[g_TxLibres++] = (USHORT)id; if (g_TxVan[g_TxDe[id] & 1]) g_TxVan[g_TxDe[id] & 1]--; } }
        if (n) DatosSalieron();
        break;
    }
    case 0xB: g_ClavePuesta = TRUE; break;
    case 0x12: {    /* paquetes que han llegado, ya en orden */
        ULONG n;
        if (N < 8) break;
        n = min(L16(D + 6), (N - 8) / 12);
        for (ULONG i = 0; i < n; i++) {
            const UCHAR *q = D + 8 + 12 * i; const ULONG64 f = L32(q) | ((ULONG64)L32(q + 4) << 32); const ULONG tam = L16(q + 8); PUCHAR b = RxBuffer(f); ULONG at;
            if (!b) { g_RxMal++; if (g_RxMal < 5) Log("HTT: buffer desconocido %llX", f); continue; }
            CacheVacia(b, RX_CAB + min(tam, 2048 - RX_CAB));
            at = *(volatile ULONG *)b;
            if ((at & 0x80000000) && !(at & 0x70000000) && !(D[1] & 0x20) && tam <= 2048 - RX_CAB) { g_RxPaq++; if ((at & 1) && b[120] && b[120] < 0x80) DbmPon(b + RX_CAB + 10, (LONG)b[120] - 95); DatosLlegan(b + RX_CAB, tam, SumaBien(at, L32(b + 32))); } else g_RxMal++;
            *(volatile ULONG *)b = 0; CacheVacia(b, 4);
            ((volatile ULONG64 *)g_RxAn.V)[g_RxPone] = f; g_RxPone = (g_RxPone + 1) & (RX_N - 1);
        }
        Dsb(); *(volatile ULONG *)g_RxIdx.V = g_RxPone; Dsb();
        break;
    }
    case 0x5: case 0x6: case 0x2: case 0x4: case 0x8: case 0x9: case 0xF: case 0x15: break;
    default: { static ULONG vistos; if (vistos++ < 20) Log("HTT: mensaje %X, %u bytes", D[0], N); break; }
    }
}
/* D: trama 802.11 de datos sin QoS (24 bytes de cabecera y LLC).  Tid 16 = sin prioridad.  Gestion: tambien, con Tid 17 */
static BOOLEAN HttMandar(const UCHAR *A, ULONG Na, const UCHAR *B, ULONG Nb, ULONG Tid, BOOLEAN SinCifrar, BOOLEAN Gestion)
{
    ULONG id, n = Na + Nb, pre; PUCHAR c, f; ULONG64 fis;
    if (!g_TxLibres || n > 1664 || CeLibres(4) < 4) return FALSE;
    id = g_TxLibre[--g_TxLibres]; g_TxDe[id] = (UCHAR)g_Cual; g_TxVan[g_Cual]++;
    RtlCopyMemory(g_TxB[id].V, A, Na); if (Nb) RtlCopyMemory(g_TxB[id].V + Na, B, Nb);
    fis = g_TxB[id].F;
    f = g_TxFrag.V + 72 * id; RtlZeroMemory(f, 72);
    *(ULONG *)(f + 24) = (ULONG)fis; *(USHORT *)(f + 28) = (USHORT)(fis >> 32); *(USHORT *)(f + 30) = (USHORT)n;
    pre = (min(n, 50) + 3) & ~3u;
    c = g_TxCab.V + 44 * id; {
        UCHAR h[28]; const USHORT m1 = (USHORT)((Tid << 6) | 0x800 | g_Cual); const ULONG64 df = Gestion ? fis : g_TxFrag.F + 72 * id; const ULONG nadie = 0xFFFF;
        RtlZeroMemory(h, sizeof(h));
        h[0] = g_EpHtt; h[2] = (UCHAR)(20 + pre);
        h[8] = 1; h[9] = (UCHAR)(1 | ((Gestion ? 3 : 1) << 5) | (SinCifrar ? 4 : 0)); RtlCopyMemory(h + 10, &m1, 2); h[12] = (UCHAR)n; h[13] = (UCHAR)(n >> 8); h[14] = (UCHAR)id; h[15] = (UCHAR)(id >> 8);
        RtlCopyMemory(h + 16, &df, 8); RtlCopyMemory(h + 24, &nadie, 4);
        RtlCopyMemory(c + 16, h, 28);
    }
    g_TxPaq++;
    CePoner(4, g_TxCab.F + 44 * id + 16, 28, TRUE);
    CePoner(4, fis, pre, FALSE);
    return TRUE;
}
static BOOLEAN HttPreparar(VOID)
{
    UCHAR m[80] = { 0 }; ULONG o; USHORT v[10] = { 292 / 4, 356 / 4, 104 / 4, 144 / 4, 12 / 4, 100 / 4, 24 / 4, 44 / 4, 0, 4 / 4 }, x;
    g_VersionHtt = FALSE;
    if (!HtcMandar(4, g_EpHtt, 0, m, 4, NULL, 0)) return FALSE;
    if (!RadioEspera(&g_VersionHtt, 3000)) { Log("HTT: no dice su version"); return FALSE; }
    Log("HTT: version %u.%u", g_VerHtt >> 8, g_VerHtt & 0xFF);
    RtlZeroMemory(m, sizeof(m)); m[0] = 6; m[2] = 1; m[3] = 72; RtlCopyMemory(m + 4, &g_TxFrag.F, 8); x = N_ENVIOS - 1; RtlCopyMemory(m + 4 + 32 + 2, &x, 2);
    if (!HtcMandar(4, g_EpHtt, 0, m, 64, NULL, 0)) return FALSE;
    RtlZeroMemory(m, sizeof(m)); m[0] = 2; m[1] = 1; o = 4;
    RtlCopyMemory(m + o, &g_RxIdx.F, 8); RtlCopyMemory(m + o + 8, &g_RxAn.F, 8);
    x = RX_N; RtlCopyMemory(m + o + 16, &x, 2); x = 2048; RtlCopyMemory(m + o + 18, &x, 2); x = 0xFFFF; RtlCopyMemory(m + o + 20, &x, 2); x = (USHORT)g_RxPone; RtlCopyMemory(m + o + 22, &x, 2);
    RtlCopyMemory(m + o + 24, v, 20);
    if (!HtcMandar(4, g_EpHtt, 0, m, 48, NULL, 0)) return FALSE;
    RtlZeroMemory(m, sizeof(m)); m[0] = 5; m[1] = 64; m[2] = 3;
    return HtcMandar(4, g_EpHtt, 0, m, 4, NULL, 0);
}

/* ---------------- todo junto ---------------- */
static BOOLEAN RadioArrancar(VOID)
{
    ULONG t0 = Ms();
    { const HANDLE t = SmmuTurno(); const BOOLEAN ok = SmmuAbrir(); SmmuFin(t); if (!ok || !CeReservar() || !HttReservar()) return FALSE; }
    Log("RADIO: %u KB de memoria", g_CachoN * (CACHO >> 10));
    if (!RadioEncender()) return FALSE;
    g_CtlHay = g_ServListo = g_RadioVa = FALSE;
    CeEmpezar();
    if (!RadioEspera(&g_CtlHay, 5000)) {
        Log("HTC: la radio no saluda");
        for (ULONG i = 0; i < 12; i++) Log("  cola %u: pone %u/%u, lee %u/%u, errores %X", i, R32(g_W, CEB(i) + 0x3C), R32(g_W, CEB(i) + 0x40), R32(g_W, CEB(i) + 0x44), R32(g_W, CEB(i) + 0x48), R32(g_W, CEB(i) + 0x38));
        Log("  SMMU: fallo %08X en %08X%08X", R32(g_Smmu, CB(g_Cb) + 0x58), R32(g_Smmu, CB(g_Cb) + 0x64), R32(g_Smmu, CB(g_Cb) + 0x60));
        return FALSE;
    }
    if (g_CtlN < 6 || L16(g_Ctl) != 1) { Log("HTC: saludo raro (%u)", L16(g_Ctl)); return FALSE; }
    g_CreditoTam = L16(g_Ctl + 4);
    Log("HTC: la radio saluda, %u creditos de %u bytes", L16(g_Ctl + 2), g_CreditoTam);
    g_EpHtt = HtcServicio(0x300); if (g_EpHtt == EP_NADA) return FALSE;
    g_EpWmi = HtcServicio(0x100); if (g_EpWmi == EP_NADA) return FALSE;
    g_Credito = 1;
    { UCHAR m[12] = { 5 }; if (!HtcMandar(0, 0, 0, m, 12, NULL, 0)) return FALSE; }
    if (!RadioEspera(&g_ServListo, 5000)) { Log("WMI: no dice que esta listo"); return FALSE; }
    if (!WmiIniciar()) return FALSE;
    if (!RadioEspera(&g_RadioVa, 5000)) { Log("WMI: no se pone en marcha"); return FALSE; }
    if (!HttPreparar()) return FALSE;
    Log("RADIO EN MARCHA en %u ms", Ms() - t0);
    return TRUE;
}
