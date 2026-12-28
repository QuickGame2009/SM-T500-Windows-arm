// rotador.h - el rotador de la pantalla (SDE ROT, SM6115): copia un rectangulo de la RAM a otro sitio girandolo 90, 180 o 270 grados.
// Lo incluye dpu.cxx.  No mezcla ni amplia.  Gira ARGB de 32 bits y NV12.
//
// Lee la RAM por el SMMU (flujo 0x43C) con tablas propias, asi que puede coger memoria hecha de paginas sueltas:
//   0x51A00000-0x537FFFFF  la zona reservada, tal cual: de ahi lee la DPU y ahi se escribe siempre
//   ROT_VENTANA(n)         ventanas de 16 MB donde se ponen las paginas de lo que se va a girar
// Referencias (Linux): rotador de ROCKNIX para SM6115 y sde_rotator_r3.c del kernel de la tablet; dispcc-bengal.c; arm-smmu.
//
// Como se combinan girar e invertir no se da por sabido: al empezar se prueban las combinaciones con una imagen de 64x32 y se
// comprueba punto a punto con la CPU.  Si algo no cuadra, el rotador no se usa y todo sigue como antes.

#define ROT_FIS      0x05EA8000
#define ROT_TAM      0x4000
#define ROT_ZONA     0x51A00000
#define ROT_ZONA_FIN 0x53800000
#define ROT_VENTANA(n) (0x80000000u + (n) * 0x1000000u)
#define ROT_VENTANAS 3
#define ROT_FLUJO    0x43C
#define ROT_SID      0x1C               // lo que se suma al flujo de la pantalla (0x420)

#define RT(o)  (0x800 + (o))            // general
#define RS(o)  (0x900 + (o))            // lectura
#define RW(o)  (0xB00 + (o))            // escritura

#define F_ARGB  0x000237FF              // mismos numeros que en las capas de la DPU
#define U_ARGB  0x03020001              // B, G, R, A en memoria
#define U_ABGR  0x03010002              // R, G, B, A en memoria: la de un juego a pantalla completa
#define F_NV12  0x0192923F
#define U_NV12  0x00000201

static struct {
    volatile PUCHAR B;                  // NULL = no hay rotador
    PUCHAR Vbif, Sid, Cc, Smmu;
    ULONG64 *L1, *L2[4], *L3[ROT_VENTANAS][8];
    ULONG Cb, Ent, SctlrAntes, CbarAntes, Cba2Antes, S2Antes, CfgAntes, RelojAntes;
    BOOLEAN CbNuestro, EntNuestra, RelojNuestro, Escritorio, Nv12, SinIrq, Listo;
    ULONG Op[5], Mhz, Fallos, SinAviso;
    volatile LONG Esperando, Acabado;
    KMUTEX Cerrojo;
    KEVENT Fin;
} g_Rot;

#define RR(o)    R32(g_Rot.B, o)
#define RP(o, v) W32(g_Rot.B, o, v)
#define SR(o)    R32(g_Rot.Smmu, o)
#define SP(o, v) W32(g_Rot.Smmu, o, v)
#define CTX(o)   (0x40000 + 0x1000 * g_Rot.Cb + (o))

static ULONG64* RotTabla(VOID)
{
    PHYSICAL_ADDRESS cero, alto;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFFFll;
    ULONG64* t = (ULONG64*)MmAllocateContiguousMemorySpecifyCache(PAGE_SIZE, cero, alto, cero, MmWriteCombined);
    if (t) RtlZeroMemory(t, PAGE_SIZE);
    return t;
}
static VOID RotTablaFuera(ULONG64** T) { if (*T) MmFreeContiguousMemorySpecifyCache(*T, PAGE_SIZE, MmWriteCombined); *T = NULL; }
static ULONG64 RotFis(PVOID P) { return (ULONG64)MmGetPhysicalAddress(P).QuadPart; }

static BOOLEAN RotTablas(VOID)
{
    if ((g_Rot.L1 = RotTabla()) == NULL) return FALSE;
    for (ULONG i = 1; i < 4; i++) {
        if ((g_Rot.L2[i] = RotTabla()) == NULL) return FALSE;
        g_Rot.L1[i] = RotFis(g_Rot.L2[i]) | 3;
    }
    for (ULONG a = ROT_ZONA; a < ROT_ZONA_FIN; a += 0x200000) g_Rot.L2[a >> 30][(a >> 21) & 511] = (ULONG64)a | 0x441;     // de 2 en 2 MB, sin cache
    for (ULONG v = 0; v < ROT_VENTANAS; v++) for (ULONG k = 0; k < 8; k++) {
        const ULONG a = ROT_VENTANA(v) + k * 0x200000;
        if ((g_Rot.L3[v][k] = RotTabla()) == NULL) return FALSE;
        g_Rot.L2[a >> 30][(a >> 21) & 511] = RotFis(g_Rot.L3[v][k]) | 3;
    }
    return TRUE;
}

static VOID RotOlvidar(VOID)            // que el SMMU olvide traducciones viejas
{
    __dsb(_ARM64_BARRIER_SY);
    if (!g_Rot.CbNuestro) return;
    SP(CTX(0x618), 0);
    SP(CTX(0x7F0), 0);
    for (ULONG i = 0; i < 10000 && (SR(CTX(0x7F4)) & 1); i++) KeStallExecutionProcessor(1);
}

// Pone N paginas en la ventana V.  Lo que sobre de la vez anterior se quita: el rotador no puede salirse.
static VOID RotPaginas(ULONG V, const PFN_NUMBER* Pfn, ULONG N)
{
    static ULONG antes[ROT_VENTANAS];
    N = min(N, 4096u);
    for (ULONG i = 0; i < max(N, antes[V]); i++) g_Rot.L3[V][i >> 9][i & 511] = i < N ? ((ULONG64)Pfn[i] << 12) | 0x443 : 0;
    antes[V] = N;
    RotOlvidar();
}

static VOID RotSmmuFuera(VOID)
{
    if (!g_Rot.Smmu) return;
    if (g_Rot.EntNuestra) { SP(0x800 + 4 * g_Rot.Ent, 0); SP(0xC00 + 4 * g_Rot.Ent, g_Rot.S2Antes); g_Rot.EntNuestra = FALSE; }
    if (g_Rot.CbNuestro) {
        SP(CTX(0), g_Rot.SctlrAntes & ~1u); RotOlvidar();
        SP(0x1000 + 4 * g_Rot.Cb, g_Rot.CbarAntes); SP(0x1800 + 4 * g_Rot.Cb, g_Rot.Cba2Antes);
        g_Rot.CbNuestro = FALSE;
    }
    MmUnmapIoSpace(g_Rot.Smmu, 0x80000);
    g_Rot.Smmu = NULL;
}

#include "../common/t500smmu.h"
// Un contexto de traduccion libre para el flujo del rotador.  Igual que hw.h de T500Venus, donde ya esta probado.
static BOOLEAN RotSmmu1(VOID)
{
    ULONG id0, id1, id2, n, ncb, ent = MAXULONG;
    ULONG64 usados = 0;
    g_Rot.Smmu = Mapa(0x0C600000, 0x80000, PAGE_NOCACHE);
    if (!g_Rot.Smmu) return FALSE;
    id0 = SR(0x20); id1 = SR(0x24); id2 = SR(0x28);
    n = id0 & 0xFF; ncb = id1 & 0xFF;
    if (n > 128 || ncb < 8 || ncb > 64 || (id1 >> 31) || ((id1 >> 28) & 7) != 5 || !(id2 & (1u << 12))) { T5Log("ROT: SMMU distinto del esperado (%08X %08X)", id0, id1); return FALSE; }
    for (ULONG i = 0; i < n; i++) {
        const ULONG smr = SR(0x800 + 4 * i), s2 = SR(0xC00 + 4 * i);
        if (!(smr >> 31)) { ent = i; continue; }
        if (((s2 >> 16) & 3) == 0 && (s2 & 0xFF) < 64) usados |= 1ull << (s2 & 0xFF);
        if (((0x420 ^ smr) & 0x7FFF & ~(smr >> 16)) == 0) T5Log("ROT: la pantalla va por la entrada %u: %08X %08X", i, smr, s2);
        if (((ROT_FLUJO ^ smr) & 0x7FFF & ~(smr >> 16)) == 0) { T5Log("ROT: el flujo %03X ya tiene entrada (%u: %08X %08X)", ROT_FLUJO, i, smr, s2); return FALSE; }
    }
    if (ent == MAXULONG) { T5Log("ROT: sin entradas libres en el SMMU"); return FALSE; }
    for (g_Rot.Cb = ncb; g_Rot.Cb-- > 0; ) if (!((usados >> g_Rot.Cb) & 1) && !(SR(CTX(0)) & 1)) break;
    if (g_Rot.Cb >= ncb) { T5Log("ROT: sin contextos libres en el SMMU"); return FALSE; }
    g_Rot.SctlrAntes = SR(CTX(0)); g_Rot.CbarAntes = SR(0x1000 + 4 * g_Rot.Cb); g_Rot.Cba2Antes = SR(0x1800 + 4 * g_Rot.Cb); g_Rot.CbNuestro = TRUE;
    const ULONG64 t = RotFis(g_Rot.L1) | ((ULONG64)g_Rot.Cb << 48);
    SP(CTX(0), 0);
    SP(0x1800 + 4 * g_Rot.Cb, 1);                           // tablas AArch64
    SP(0x1000 + 4 * g_Rot.Cb, (1u << 16) | 0xF300);
    SP(CTX(4), SR(CTX(4)) & ~2u);
    SP(CTX(0x10), (7u << 15) | (1u << 4) | min((id2 >> 4) & 15, 1u));
    SP(CTX(0x30), (1u << 23) | (2u << 12) | 32);
    SP(CTX(0x20), (ULONG)t); SP(CTX(0x24), (ULONG)(t >> 32)); SP(CTX(0x28), 0); SP(CTX(0x2C), 0);
    SP(CTX(0x38), 0xF404FF44); SP(CTX(0x3C), 0);
    SP(CTX(0x58), 0xFFFFFFFF);
    RotOlvidar();
    SP(CTX(0), (1u << 12) | (1u << 5) | 7);
    __dsb(_ARM64_BARRIER_SY);
    if (!(SR(CTX(0)) & 1) || SR(CTX(0x20)) != (ULONG)t) { T5Log("ROT: el SMMU no deja traducir (%08X)", SR(CTX(0))); return FALSE; }
    g_Rot.Ent = ent; g_Rot.S2Antes = SR(0xC00 + 4 * ent); g_Rot.EntNuestra = TRUE;
    SP(0xC00 + 4 * ent, g_Rot.Cb);
    SP(0x800 + 4 * ent, 0x80000000 | ROT_FLUJO);
    if (SR(0x800 + 4 * ent) != (0x80000000 | ROT_FLUJO) || (SR(0xC00 + 4 * ent) & 0x300FF) != g_Rot.Cb) { T5Log("ROT: el SMMU no deja escribir la entrada"); return FALSE; }
    T5Log("ROT: SMMU: contexto %u, entrada %u", g_Rot.Cb, ent);
    return TRUE;
}

static BOOLEAN RotSmmu(VOID) { const HANDLE t = SmmuTurno(); const BOOLEAN ok = RotSmmu1(); SmmuFin(t); return ok; }

// El reloj del rotador puede salir de los mismos PLL que el de la DPU (768 o 600 MHz).  Se le pone la misma velocidad que lleva ella,
// sin pasar de 307 MHz: las dos piden la misma tension a la misma velocidad, asi que no hay que pedir mas.
static BOOLEAN RotReloj(VOID)
{
    PUCHAR c = g_Rot.Cc;
    const ULONG mdp = R32(c, 0x2078);
    const ULONG pll = (mdp >> 8) & 7, mhz = pll == 1 ? 768 : 600;
    ULONG div = mdp & 0x1F;             // 2 * divisor - 1
    T5Log("ROT: reloj de la DPU %08X, del rotador %08X %08X", mdp, R32(c, 0x2090), R32(c, 0x2010));
    if ((pll != 1 && pll != 4) || div < 1) { T5Log("ROT: la DPU no va con el PLL esperado"); return FALSE; }
    div = max(div, pll == 1 ? 4u : 3u);
    g_Rot.CfgAntes = R32(c, 0x2090); g_Rot.RelojAntes = R32(c, 0x2010); g_Rot.RelojNuestro = TRUE;
    W32(c, 0x2090, (pll << 8) | div);
    W32(c, 0x208C, R32(c, 0x208C) | 1);
    for (ULONG i = 0; i < 500 && (R32(c, 0x208C) & 1); i++) KeStallExecutionProcessor(1);
    if (R32(c, 0x208C) & 1) { T5Log("ROT: el reloj no cambia (%08X)", R32(c, 0x208C)); return FALSE; }
    W32(c, 0x2010, R32(c, 0x2010) | 1);
    for (ULONG i = 0; i < 500 && (R32(c, 0x2010) >> 31); i++) KeStallExecutionProcessor(1);
    if (R32(c, 0x2010) >> 31) { T5Log("ROT: el reloj no arranca (%08X)", R32(c, 0x2010)); return FALSE; }
    g_Rot.Mhz = mhz * 2 / (div + 1);
    return TRUE;
}

static VOID RotVbif(VOID)               // prioridad y limites en el bus, como el kernel de la tablet
{
    PUCHAR v = g_Rot.Vbif;
    for (ULONG x = 10; x <= 11; x++) for (ULONG n = 0; n < 8; n++) for (ULONG r = 0x550; r <= 0x590; r += 0x40) {
        const ULONG o = r + 4 + n * 8, s = (x & 7) * 4;
        W32(v, o, (R32(v, o) & ~(7u << s)) | (3u << s));
    }
    W32(v, 0x0B8, (R32(v, 0x0B8) & ~(0xFFu << 16)) | (32u << 16));      // lectura (10)
    W32(v, 0x0C8, (R32(v, 0x0C8) & ~(0xFFu << 24)) | (32u << 24));      // escritura (11)
    W32(v, 0x0AC, R32(v, 0x0AC) | (1u << 11));
}

// Se ha quedado a medias: parar sus dos accesos a la RAM y reiniciarlo.
static VOID RotReiniciar(VOID)
{
    PUCHAR v = g_Rot.Vbif;
    for (ULONG x = 10; x <= 11; x++) {
        W32(v, 0x200, R32(v, 0x200) | (1u << x));
        for (ULONG i = 0; i < 1000 && !(R32(v, 0x204) & (1u << x)); i++) KeStallExecutionProcessor(10);
    }
    RP(RT(0x28), 1); KeStallExecutionProcessor(10); RP(RT(0x28), 0);
    W32(v, 0x200, R32(v, 0x200) & ~(3u << 10));
}

typedef struct {
    ULONG Src, SrcUv, PasoS, SrcAn, SrcAl;      // origen entero
    ULONG Dst, DstUv, PasoD, DstAn, DstAl;      // destino entero
    ZONA  Z;                                    // que trozo del origen; cae en Girada(Z, Giro, DstAn, DstAl)
    ULONG Giro;
    BOOLEAN Nv12, Rgba;
} ROT;

// Con g_Rot.Cerrojo cogido.  Op: invertir (bits 13 y 14).  Espera a que acabe; Mirando = sin contar con la interrupcion.
static BOOLEAN RotOrden(const ROT* T, ULONG Op, BOOLEAN Mirando)
{
    const BOOLEAN lado = DeLado(T->Giro);
    const ZONA d = Girada(T->Z, T->Giro, T->DstAn, T->DstAl);
    const ULONG f = T->Nv12 ? F_NV12 : F_ARGB, u = T->Nv12 ? U_NV12 : U_ARGB;
    const ULONG tz = ((ULONG)T->Z.Al << 16) | T->Z.An, td = ((ULONG)d.Al << 16) | d.An;
    LARGE_INTEGER t0, tq;
    ULONG st;
    W32(g_Rot.Sid, 0x20, ROT_SID); W32(g_Rot.Sid, 0x24, ROT_SID);
    RP(RT(0x40), 0);
    RP(RS(0x00), tz); RP(RS(0x04), (T->SrcAl << 16) | T->SrcAn); RP(RS(0x08), ((ULONG)T->Z.Y << 16) | T->Z.X); RP(RS(0x0C), tz); RP(RS(0x10), 0);
    RP(RS(0x14), T->Src); RP(RS(0x18), T->Nv12 ? T->SrcUv : 0); RP(RS(0x1C), 0); RP(RS(0x20), 0);
    RP(RS(0x24), T->PasoS | (T->Nv12 ? T->PasoS << 16 : 0)); RP(RS(0x28), 0);
    RP(RS(0x30), f | (lado ? 1u << 11 : 0)); RP(RS(0x34), T->Rgba && !T->Nv12 ? U_ABGR : u); RP(RS(0x38), 0x80000000 | Op);
    RP(RS(0x44), 0); RP(RS(0x48), 0x87); RP(RS(0x70), 0); RP(RS(0x74), 0); RP(RS(0x78), 0); RP(RS(0x60), 0); RP(RS(0x64), 0xFFFF); RP(RS(0x134), 9);
    RP(RW(0x00), T->Nv12 ? f : 0x000037FF); RP(RW(0x04), 0); RP(RW(0x08), u);
    RP(RW(0x0C), T->Dst); RP(RW(0x10), T->Nv12 ? T->DstUv : 0); RP(RW(0x14), 0); RP(RW(0x18), 0);
    RP(RW(0x1C), T->PasoD | (T->Nv12 ? T->PasoD << 16 : 0)); RP(RW(0x20), 0);
    RP(RW(0x74), td); RP(RW(0x2C0), (T->DstAl << 16) | T->DstAn); RP(RW(0x2C4), ((ULONG)d.Y << 16) | d.X);
    RP(RW(0x48), (d.An == (LONG)T->DstAn && !(T->PasoD & 31) && !((T->Nv12 ? d.An : 4 * d.An) & 31)) ? 1u << 10 : 0);
    RP(RW(0x2B0), 0); RP(RW(0x98), 0); RP(RW(0x9C), 0); RP(RW(0x84), 0); RP(RW(0x88), 0xFFFF); RP(RW(0x2B4), 9);
    RP(RT(0x4C), 0);
    RP(RT(0x48), 1 | (lado ? 2 : 0));
    Mirando = Mirando || g_Rot.SinIrq;
    KeClearEvent(&g_Rot.Fin);
    InterlockedExchange(&g_Rot.Esperando, Mirando ? 0 : 1);
    RP(RT(0x38), 1);
    RP(RT(0x30), Mirando ? 0 : 1);
    __dsb(_ARM64_BARRIER_SY);
    t0 = KeQueryPerformanceCounter(NULL);
    RP(RT(0x40), 1);
    if (Mirando) {
        while (!((st = RR(RT(0x34))) & 1) && Us(t0) < 50000) KeStallExecutionProcessor(20);
        st &= 1;
        RP(RT(0x38), 1);
    } else {
        tq.QuadPart = -500000;          // 50 ms
        st = KeWaitForSingleObject(&g_Rot.Fin, Executive, KernelMode, FALSE, &tq) == STATUS_SUCCESS;
        InterlockedExchange(&g_Rot.Esperando, 0);
        RP(RT(0x30), 0);
        if (!st && (RR(RT(0x34)) & 1)) {        // habia acabado, pero no ha llegado el aviso
            RP(RT(0x38), 1);
            st = 1;
            if (++g_Rot.SinAviso >= 3) { g_Rot.SinIrq = TRUE; T5Log("ROT: no llegan sus interrupciones; se espera mirando"); }
        }
    }
    W32(g_Rot.Sid, 0x20, 0); W32(g_Rot.Sid, 0x24, 0);
    if (st) return TRUE;
    T5Log("ROT: no acaba: estado %08X, aviso %08X; SMMU %08X en %08X, global %08X; %dx%d en %d,%d, giro %u%s", RR(RT(0x44)), RR(RT(0x34)), SR(CTX(0x58)) & 0xC00001FE, SR(CTX(0x60)),
          SR(0x48), T->Z.An, T->Z.Al, T->Z.X, T->Z.Y, T->Giro, T->Nv12 ? ", NV12" : "");
    SP(CTX(0x58), 0xFFFFFFFF);
    RotReiniciar();
    return FALSE;
}

// Gira.  Con tres fallos deja de usarse hasta reiniciar el driver.
static BOOLEAN RotGirar(const ROT* T)
{
    BOOLEAN ok = FALSE;
    if (!g_Rot.Listo || T->Giro < 1 || T->Giro > 4 || (T->Nv12 ? !g_Rot.Nv12 : !g_Rot.Escritorio)) return FALSE;
    KeWaitForSingleObject(&g_Rot.Cerrojo, Executive, KernelMode, FALSE, NULL);
    if (g_Rot.Listo) {
        ok = RotOrden(T, g_Rot.Op[T->Giro], FALSE);
        if (!ok && ++g_Rot.Fallos >= 3) { g_Rot.Listo = FALSE; T5Log("ROT: tres fallos: deja de usarse"); }
    }
    KeReleaseMutex(&g_Rot.Cerrojo, FALSE);
    return ok;
}

// Desde la interrupcion de la pantalla, que comparten.  TRUE si era suya.
static BOOLEAN RotInterrupcion(VOID)
{
    if (!g_Rot.Esperando || !(RR(RT(0x34)) & 1)) return FALSE;
    RP(RT(0x38), 1);
    RP(RT(0x30), 0);
    (VOID)RR(RT(0x34));
    InterlockedExchange(&g_Rot.Esperando, 0);
    InterlockedExchange(&g_Rot.Acabado, 1);     // DpuDpc despierta a quien espera
    return TRUE;
}

// Prueba con imagenes de 64x32 en el ultimo MB de la zona reservada, que no usa nadie mas.
#define PRB      0x53700000
#define PRB_SAL  0x40000
static ULONG RotComprobar(const PUCHAR M, const ROT* T)
{
    const ZONA d = Girada(T->Z, T->Giro, T->DstAn, T->DstAl);
    ULONG mal = 0;
    const ULONG planos = T->Nv12 ? 2 : 1;
    for (ULONG p = 0; p < planos; p++) {
        const ULONG e = T->Nv12 ? p + 1 : 4, r = p;     // el color: la mitad de puntos, de 2 bytes
        const PUCHAR s = M + (p ? T->SrcUv - T->Src : 0), q = M + PRB_SAL + (p ? T->DstUv - T->Dst : 0);
        for (LONG y = 0; y < T->Z.Al >> r; y++) for (LONG x = 0; x < T->Z.An >> r; x++) {
            ZONA u = { x, y, 1, 1 };
            u = Girada(u, T->Giro, d.An >> r, d.Al >> r);
            const PUCHAR a = s + ((T->Z.Y >> r) + y) * T->PasoS + ((T->Z.X >> r) + x) * e, b = q + ((d.Y >> r) + u.Y) * T->PasoD + ((d.X >> r) + u.X) * e;
            for (ULONG k = 0; k < e; k++) { const int dif = (int)a[k] - b[k]; if (dif > 2 || dif < -2) { mal++; break; } }
        }
    }
    return mal;
}

static VOID RotProbar(VOID)
{
    PUCHAR m = Mapa(PRB, 0x80000, PAGE_WRITECOMBINE);
    ULONG bien = 0, x = 0x12345678;
    ROT t = {};
    if (!m) return;
    for (ULONG i = 0; i < 0x4000; i += 4) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; *(ULONG*)(m + i) = x; }
    t.Src = PRB; t.Dst = PRB + PRB_SAL; t.PasoS = 256; t.SrcAn = 64; t.SrcAl = 32; t.Z.An = 64; t.Z.Al = 32;
    for (t.Giro = 1; t.Giro <= 4; t.Giro++) {
        const BOOLEAN lado = DeLado(t.Giro);
        ULONG peor[4];
        t.DstAn = lado ? 32 : 64; t.DstAl = lado ? 64 : 32; t.PasoD = t.DstAn * 4;
        ULONG c;
        for (c = 0; c < 4; c++) {
            RtlZeroMemory(m + PRB_SAL, 0x4000);
            __dsb(_ARM64_BARRIER_SY);
            if (!RotOrden(&t, c << 13, TRUE)) { MmUnmapIoSpace(m, 0x80000); return; }
            if ((peor[c] = RotComprobar(m, &t)) == 0) break;
        }
        if (c == 4) {
            T5Log("ROT: giro %u: ninguna combinacion cuadra (%u %u %u %u puntos mal de 2048); origen %08X %08X, sale %08X %08X", t.Giro, peor[0], peor[1], peor[2], peor[3],
                  *(ULONG*)m, *(ULONG*)(m + 4), *(ULONG*)(m + PRB_SAL), *(ULONG*)(m + PRB_SAL + 4));
            continue;
        }
        g_Rot.Op[t.Giro] = c << 13;
        // solo un trozo, como cuando cambia una parte del escritorio
        t.Z.X = 16; t.Z.Y = 16; t.Z.An = 32; t.Z.Al = 16;
        RtlZeroMemory(m + PRB_SAL, 0x4000);
        __dsb(_ARM64_BARRIER_SY);
        const BOOLEAN va = RotOrden(&t, c << 13, TRUE);
        const ULONG mal = va ? RotComprobar(m, &t) : MAXULONG, fuera = *(ULONG*)(m + PRB_SAL) | *(ULONG*)(m + PRB_SAL + t.PasoD * t.DstAl - 4);
        t.Z.X = t.Z.Y = 0; t.Z.An = 64; t.Z.Al = 32;
        T5Log("ROT: giro %u: combinacion %u; un trozo: %u puntos mal, fuera %08X", t.Giro, c, mal, fuera);
        if (!mal && !fuera) bien |= 1u << t.Giro;
    }
    g_Rot.Escritorio = bien == 0x1E;
    if (g_Rot.Escritorio) {
        for (ULONG i = 0; i < 0x4000; i += 4) *(ULONG*)(m + i) = 0xFF3377BB;
        t.Giro = 1; t.DstAn = 32; t.DstAl = 64; t.PasoD = 128; t.Rgba = TRUE;
        __dsb(_ARM64_BARRIER_SY);
        const BOOLEAN va = RotOrden(&t, g_Rot.Op[1], TRUE);
        T5Log("ROT: RGBA FF3377BB -> %08X (FFBB7733 es lo bueno), %u", *(ULONG*)(m + PRB_SAL), va);
        t.Rgba = FALSE;
        x = 0x12345678;
        for (ULONG i = 0; i < 0x4000; i += 4) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; *(ULONG*)(m + i) = x; }
        t.Nv12 = TRUE; t.PasoS = 64; t.SrcUv = PRB + 64 * 32;
        for (t.Giro = 1, bien = 0; t.Giro <= 4; t.Giro++) {
            t.DstAn = DeLado(t.Giro) ? 32 : 64; t.DstAl = DeLado(t.Giro) ? 64 : 32; t.PasoD = 64; t.DstUv = t.Dst + 64 * t.DstAl;
            RtlZeroMemory(m + PRB_SAL, 0x4000);
            __dsb(_ARM64_BARRIER_SY);
            const ULONG mal = RotOrden(&t, g_Rot.Op[t.Giro], TRUE) ? RotComprobar(m, &t) : MAXULONG;
            if (!mal) bien |= 1u << t.Giro;
            else T5Log("ROT: NV12, giro %u: %u mal de 2560; brillo %08X -> %08X, color %08X -> %08X", t.Giro, mal, *(ULONG*)m, *(ULONG*)(m + PRB_SAL), *(ULONG*)(m + 2048), *(ULONG*)(m + PRB_SAL + 64 * t.DstAl));
        }
        g_Rot.Nv12 = bien == 0x1E;
    }
    T5Log("ROT: escritorio %s, NV12 %s", g_Rot.Escritorio ? "BIEN" : "MAL", g_Rot.Nv12 ? "BIEN" : "MAL");
    MmUnmapIoSpace(m, 0x80000);
}

static VOID RotCerrar(VOID)
{
    g_Rot.Listo = FALSE;
    if (g_Rot.B) { RP(RT(0x30), 0); RP(RT(0x38), 1); }
    if (g_Rot.Sid) { W32(g_Rot.Sid, 0x20, 0); W32(g_Rot.Sid, 0x24, 0); }
    RotSmmuFuera();
    if (g_Rot.B) { PUCHAR b = g_Rot.B; g_Rot.B = NULL; MmUnmapIoSpace(b, ROT_TAM); }
    if (g_Rot.RelojNuestro) {
        W32(g_Rot.Cc, 0x2010, g_Rot.RelojAntes & 1);
        W32(g_Rot.Cc, 0x2090, g_Rot.CfgAntes);
        W32(g_Rot.Cc, 0x208C, R32(g_Rot.Cc, 0x208C) | 1);
        g_Rot.RelojNuestro = FALSE;
    }
    if (g_Rot.Vbif) { MmUnmapIoSpace(g_Rot.Vbif, 0x1000); g_Rot.Vbif = NULL; }
    if (g_Rot.Sid) { MmUnmapIoSpace(g_Rot.Sid, 0x1000); g_Rot.Sid = NULL; }
    if (g_Rot.Cc) { MmUnmapIoSpace(g_Rot.Cc, 0x4000); g_Rot.Cc = NULL; }
    for (ULONG v = 0; v < ROT_VENTANAS; v++) for (ULONG k = 0; k < 8; k++) RotTablaFuera(&g_Rot.L3[v][k]);
    for (ULONG i = 0; i < 4; i++) RotTablaFuera(&g_Rot.L2[i]);
    RotTablaFuera(&g_Rot.L1);
}

static VOID RotAbrir(VOID)
{
    RtlZeroMemory(&g_Rot, sizeof(g_Rot));
    KeInitializeMutex(&g_Rot.Cerrojo, 0);
    KeInitializeEvent(&g_Rot.Fin, SynchronizationEvent, FALSE);
    g_Rot.Cc = Mapa(0x05F00000, 0x4000, PAGE_NOCACHE);
    g_Rot.Vbif = Mapa(0x05EB0000, 0x1000, PAGE_NOCACHE);
    g_Rot.Sid = Mapa(0x05E8F000, 0x1000, PAGE_NOCACHE);
    if (!g_Rot.Cc || !g_Rot.Vbif || !g_Rot.Sid || !RotTablas() || !RotSmmu() || !RotReloj()) { T5Log("ROT: no se puede usar"); RotCerrar(); return; }
    g_Rot.B = Mapa(ROT_FIS, ROT_TAM, PAGE_NOCACHE);
    if (!g_Rot.B) { RotCerrar(); return; }
    T5Log("ROT: version %08X, estado %08X, %u MHz", RR(RT(0)), RR(RT(0x44)), g_Rot.Mhz);
    RotVbif();
    RotProbar();
    if (!g_Rot.Escritorio) { RotCerrar(); return; }
    g_Rot.Listo = TRUE;
}
