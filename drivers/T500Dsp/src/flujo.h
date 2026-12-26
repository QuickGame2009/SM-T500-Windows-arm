/*
 * flujo.h - T500Dsp: mandar sonido al ADSP.  Lo incluye dsp.c.
 *   ASM  el flujo: se le dan trozos de memoria con el sonido y avisa cuando ha gastado cada uno
 *   ADM  la ruta: del flujo al puerto de los altavoces
 * El ADSP lee esa memoria a traves del SMMU de las aplicaciones (flujo 0x1C1).  La entrada va a un contexto libre con la traduccion apagada:
 * la direccion que ve es la fisica.  En las ordenes la direccion lleva ademas un 1 en la mitad alta (los 4 bits bajos del flujo).
 * Referencias (Linux): sound/soc/qcom/qdsp6/q6asm.c, q6adm.c, q6asm-dai.c
 */
#pragma once
#define SVC_ASM  7
#define SVC_ADM  8
#define SESION   0x0101                 /* sesion 1, flujo 1 */
#define TROZO    4096u                  /* 1024 muestras: 21 ms */
#define TROZOS   8u
#define FLUJO_SID 0x1C1u

/* ---------------- SMMU ---------------- */
#define SMMU_FIS 0x0C600000ull
#define SMMU_TAM 0x80000u
#define SMR(n)   (0x800 + 4 * (n))
#define S2CR(n)  (0xC00 + 4 * (n))
#define CBAR(n)  (0x1000 + 4 * (n))
#define CBA2R(n) (0x1800 + 4 * (n))
#define CB(n)    (0x40000 + 0x1000 * (n))
static PUCHAR g_Smmu; static ULONG g_Cb, g_SmEnt, g_S2Antes, g_CbarAntes, g_SctlrAntes; static BOOLEAN g_SmSi;

static BOOLEAN SmmuAbrir(VOID)
{
    ULONG n, ncb, id1, libre = 0xFFFFFFFF; ULONG64 usados = 0;
    g_Smmu = Mapa(SMMU_FIS, SMMU_TAM, PAGE_NOCACHE);
    if (!g_Smmu) return FALSE;
    n = R32(g_Smmu, 0x20) & 0xFF; id1 = R32(g_Smmu, 0x24); ncb = id1 & 0xFF;
    if (n > 128 || ncb < 8 || ncb > 64 || (id1 >> 31) || ((id1 >> 28) & 7) != 5) { Log("SMMU: distinto del esperado (%08X)", id1); return FALSE; }
    for (ULONG i = 0; i < n; i++) {
        ULONG smr = R32(g_Smmu, SMR(i)), s2 = R32(g_Smmu, S2CR(i));
        if (!(smr & 0x80000000)) { libre = i; continue; }
        Log("SMMU: entrada %u: flujo %03X mascara %03X -> %05X", i, smr & 0x7FFF, (smr >> 16) & 0x7FFF, s2 & 0x3FFFF);
        if (((s2 >> 16) & 3) == 0 && (s2 & 0xFF) < 64) usados |= 1ull << (s2 & 0xFF);
        if (((FLUJO_SID ^ smr) & 0x7FFF & ~(smr >> 16)) == 0) { Log("SMMU: el flujo del sonido ya tiene entrada (%u)", i); return FALSE; }
    }
    for (g_Cb = ncb; g_Cb-- > 0; ) if (!(R32(g_Smmu, CB(g_Cb)) & 1) && !((usados >> g_Cb) & 1)) break;
    if (g_Cb >= ncb || libre == 0xFFFFFFFF) { Log("SMMU: no queda sitio"); return FALSE; }
    g_SmEnt = libre;
    g_S2Antes = R32(g_Smmu, S2CR(g_SmEnt)); g_CbarAntes = R32(g_Smmu, CBAR(g_Cb)); g_SctlrAntes = R32(g_Smmu, CB(g_Cb));
    W32(g_Smmu, CB(g_Cb), 0);                           /* traduccion apagada: pasa la direccion tal cual */
    W32(g_Smmu, CBAR(g_Cb), (1u << 16) | 0xF300);
    W32(g_Smmu, CB(g_Cb) + 0x58, 0xFFFFFFFF);           /* fallos viejos */
    W32(g_Smmu, S2CR(g_SmEnt), g_Cb); Dsb();
    W32(g_Smmu, SMR(g_SmEnt), 0x80000000 | FLUJO_SID); Dsb();
    g_SmSi = TRUE;
    Log("SMMU: entrada %u = %08X -> contexto %u (%08X)", g_SmEnt, R32(g_Smmu, SMR(g_SmEnt)), g_Cb, R32(g_Smmu, CB(g_Cb)));
    return R32(g_Smmu, SMR(g_SmEnt)) == (0x80000000 | FLUJO_SID);
}
static VOID SmmuCerrar(VOID)
{
    if (g_SmSi) {
        ULONG c = R32(g_Smmu, CB(g_Cb) + 0x58) & 0xC00001FE, g = R32(g_Smmu, 0x48);
        if (c || g) Log("SMMU: fallos: contexto %08X en %08X, globales %08X (flujo %08X)", c, R32(g_Smmu, CB(g_Cb) + 0x60), g, R32(g_Smmu, 0x54));
        W32(g_Smmu, SMR(g_SmEnt), 0); W32(g_Smmu, S2CR(g_SmEnt), g_S2Antes);
        W32(g_Smmu, CBAR(g_Cb), g_CbarAntes); W32(g_Smmu, CB(g_Cb), g_SctlrAntes & ~1u); Dsb();
        g_SmSi = FALSE;
    }
    if (g_Smmu) { MmUnmapIoSpace(g_Smmu, SMMU_TAM); g_Smmu = NULL; }
}

/* ---------------- pines del sonido (LPI) ---------------- */
#define LPI_FIS 0x0A7C0000ull
static PUCHAR g_Lpi; static ULONG g_LpiAntes[4], g_Voto; static BOOLEAN g_VotoSi, g_LpiSi;

static BOOLEAN Voto(VOID)               /* bloque 4, codec digital: mantiene encendidos los registros de los pines.  El 3 (macros) este ADSP no lo da, ni lo pide nadie en esta tableta */
{
    ULONG p[3] = { 4, 0x54353030, 0 };
    if (!AprPide(SVC_AFE, 0x100F4, 0, p, sizeof(p), "voto")) return FALSE;
    Log("AFE: voto: %08X (%08X %08X)", g_Res.Orden, g_Res.D[0], g_Res.D[1]);
    if (g_Res.Orden != 0x100F5) return FALSE;
    g_Voto = g_Res.D[0];
    return g_VotoSi = TRUE;
}
static VOID VotoFuera(VOID)
{
    ULONG p[2] = { 4, g_Voto };
    if (g_VotoSi) AprHaz(SVC_AFE, 0x100F6, 0, p, sizeof(p), "quitar el voto");
    g_VotoSi = FALSE;
}
static BOOLEAN PinesAbrir(VOID)         /* 6 reloj, 7 canal, 8 y 9 datos: funcion 2, 6 mA, como el DT */
{
    g_Lpi = Mapa(LPI_FIS, 0x13000, PAGE_NOCACHE);
    if (!g_Lpi) return FALSE;
    for (ULONG i = 0; i < 4; i++) { g_LpiAntes[i] = R32(g_Lpi, 0x1000 * (6 + i)); Log("LPI: pin %u antes %08X, valor %X", 6 + i, g_LpiAntes[i], R32(g_Lpi, 0x1000 * (6 + i) + 4)); }
    g_LpiSi = TRUE;
    for (ULONG i = 0; i < 4; i++) {
        W32(g_Lpi, 0x1000 * (6 + i) + 4, 2);
        W32(g_Lpi, 0x1000 * (6 + i), (g_LpiAntes[i] & ~0x3FFu) | (1u << 9) | (2u << 6) | (2u << 2));
        Log("LPI: pin %u ahora %08X", 6 + i, R32(g_Lpi, 0x1000 * (6 + i)));
    }
    return TRUE;
}
static VOID PinesCerrar(VOID)
{
    if (g_LpiSi) for (ULONG i = 0; i < 4; i++) W32(g_Lpi, 0x1000 * (6 + i), (g_LpiAntes[i] & ~0x3FFu) | (2u << 2) | 1);     /* como aud_sleep: a cero */
    g_LpiSi = FALSE;
    if (g_Lpi) { MmUnmapIoSpace(g_Lpi, 0x13000); g_Lpi = NULL; }
}
static VOID PinesMirar(VOID)            /* cuantas veces cambia cada uno mientras suena */
{
    ULONG n[4] = { 0 }, a[4];
    if (!g_Lpi) return;
    for (ULONG i = 0; i < 4; i++) a[i] = R32(g_Lpi, 0x1000 * (6 + i) + 4) & 1;
    for (ULONG k = 0; k < 4000; k++) for (ULONG i = 0; i < 4; i++) { ULONG v = R32(g_Lpi, 0x1000 * (6 + i) + 4) & 1; n[i] += v != a[i]; a[i] = v; }
    Log("LPI: cambios en 4000 miradas: reloj %u, canal %u, datos %u y %u", n[0], n[1], n[2], n[3]);
}

/* ---------------- flujo ---------------- */
static const SHORT g_Seno[48] = { 0, 4277, 8481, 12539, 16383, 19947, 23170, 25996, 28377, 30273, 31650, 32487, 32767, 32487, 31650, 30273, 28377, 25996, 23170, 19947, 16383, 12539, 8481, 4277, 0, -4277, -8481, -12539, -16383, -19947, -23170, -25996, -28377, -30273, -31650, -32487, -32767, -32487, -31650, -30273, -28377, -25996, -23170, -19947, -16384, -12539, -8481, -4277 };    /* 1 kHz a tope: siempre se baja con g_Fuerza */
static PUCHAR g_Son; static ULONG g_SonFis, g_SonMapa; static USHORT g_Copp; static BOOLEAN g_FlujoSi, g_CoppSi, g_PcmV2;
volatile LONG g_Gastados; volatile ULONG g_MalGastados;
static LONG g_Dados, g_Fuerza; static ULONG g_Sig, g_Fase, g_Huecos; static BOOLEAN g_Suena;
#define FUERZA_TOPE 4125               /* -18 dB: de aqui no se pasa en las pruebas */

static BOOLEAN FlujoMandar(ULONG I)     /* el trozo I; no se espera a nada */
{
    ULONG p[8] = { g_SonFis + I * TROZO, FLUJO_SID & 15, g_SonMapa, TROZO, I, 0, 0, 0 };
    SHORT *d = (SHORT *)(g_Son + I * TROZO); const LONG f = max(0, min(g_Fuerza, FUERZA_TOPE));
    for (ULONG k = 0; k < TROZO / 4; k++) { SHORT v = (SHORT)((g_Seno[g_Fase] * f) / 32768); d[2 * k] = v; d[2 * k + 1] = v; g_Fase = (g_Fase + 1) % 48; }
    Dsb();
    return AprManda(SVC_ASM, 0x10DAB, SESION, SESION, FICHA_TROZO | I, p, sizeof(p));
}

static BOOLEAN FlujoAbrir(VOID)
{
    PHYSICAL_ADDRESS alto, cero; ULONG p[16];
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    g_Son = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(TROZO * TROZOS, cero, alto, cero, MmWriteCombined);
    if (!g_Son) { Log("ASM: sin memoria"); return FALSE; }
    g_SonFis = (ULONG)MmGetPhysicalAddress(g_Son).QuadPart;
    RtlZeroMemory(g_Son, TROZO * TROZOS);
    Dsb();
    p[0] = 3 | (1 << 16); p[1] = 0; p[2] = g_SonFis; p[3] = FLUJO_SID & 15; p[4] = TROZO * TROZOS;
    if (!AprPide(SVC_ASM, 0x10D92, 0, p, 20, "ensenar la memoria")) return FALSE;
    Log("ASM: memoria %08X: %08X (%08X %08X)", g_SonFis, g_Res.Orden, g_Res.D[0], g_Res.D[1]);
    if (g_Res.Orden != 0x10D93) return FALSE;
    g_SonMapa = g_Res.D[0];
    p[0] = 0; p[1] = 16 << 16; p[2] = 0x10C68; p[3] = 0x13222;         /* a la matriz, 16 bits, sin efectos, PCM v5 */
    if (!AprHaz(SVC_ASM, 0x10DB3, SESION, p, 16, "abrir el flujo")) {   /* la forma de Samsung, y si no, la de Linux: PCM v2 */
        g_PcmV2 = TRUE; p[3] = 0x10DA5;
        if (!AprHaz(SVC_ASM, 0x10DB3, SESION, p, 16, "abrir el flujo, v2")) return FALSE;
    }
    g_FlujoSi = TRUE;
    p[0] = 0 | (1 << 16); p[1] = PRI_MI2S_RX | 0xFFFF0000; p[2] = 0x10312; p[3] = 2 | (16 << 16); p[4] = 48000; p[5] = 1 | (2 << 8); p[6] = 0;     /* reproducir, sin efectos, izquierda y derecha */
    if (!AprPide(SVC_ADM, 0x10326, PRI_MI2S_RX, p, 28, "abrir la ruta")) return FALSE;
    Log("ADM: ruta: %08X (%08X %08X)", g_Res.Orden, g_Res.D[0], g_Res.D[1]);
    if (g_Res.Orden != 0x10329 || g_Res.D[0]) {                         /* la de los ADSP nuevos (v8) */
        ULONG q[6 + 2 + 8] = { 0 };
        q[0] = 0 | (1 << 16); q[1] = 0x10312; q[2] = PRI_MI2S_RX | 0xFFFF0000; q[3] = 0xFFFF; q[4] = 2 | (16 << 16); q[5] = 48000; q[6] = 1 | (2 << 8);
        if (!AprPide(SVC_ADM, 0x1036A, PRI_MI2S_RX, q, 56, "abrir la ruta, v8")) return FALSE;
        Log("ADM: ruta v8: %08X (%08X %08X)", g_Res.Orden, g_Res.D[0], g_Res.D[1]);
        if (g_Res.Orden != 0x1036B) return FALSE;
    }
    if (g_Res.D[0] || (g_Res.D[1] & 0xFFFF) == 0xFF) return FALSE;
    g_Copp = (USHORT)g_Res.D[1]; g_CoppSi = TRUE;
    p[0] = 0; p[1] = 1; p[2] = 1 | (1 << 16); p[3] = g_Copp;            /* sesion 1 -> una ruta */
    return AprHaz(SVC_ADM, 0x10325, 0, p, 16, "unir flujo y ruta");
}

static BOOLEAN FlujoEmpezar(VOID)
{
    ULONG p[13] = { 0 };
    p[0] = 48; p[1] = 2 | (16 << 16); p[2] = 48000; p[3] = 1 | (16 << 16); p[4] = 0; p[5] = 1 | (2 << 8);          /* 32 canales posibles: 48 bytes */
    if (g_PcmV2) { p[0] = 20; p[3] = 1; p[4] = 1 | (2 << 8); p[5] = 0; }          /* 8 canales posibles: 20 bytes, sin las dos palabras de mas */
    if (!AprHaz(SVC_ASM, 0x10D98, SESION, p, g_PcmV2 ? 24 : 52, "formato")) return FALSE;
    RtlZeroMemory(p, sizeof(p));
    if (!AprHaz(SVC_ASM, 0x10DAA, SESION, p, 12, "reproducir")) return FALSE;
    g_Gastados = 0; g_MalGastados = 0; g_Dados = 0; g_Sig = 0; g_Huecos = 0; g_Suena = TRUE;
    return TRUE;
}

/* Reponer los trozos gastados.  Hay que llamarla cada menos de 150 ms */
static BOOLEAN FlujoAtender(VOID)
{
    if (!RxTodo() || (Smp2pEstado() & B_FATAL)) return FALSE;
    if (!g_Suena) return TRUE;
    if (g_Dados && g_Dados == g_Gastados) g_Huecos++;
    while (g_Dados - g_Gastados < (LONG)TROZOS) { if (!FlujoMandar(g_Sig)) return FALSE; g_Sig = (g_Sig + 1) % TROZOS; g_Dados++; }
    return TRUE;
}

static BOOLEAN FlujoEspera(ULONG Ms)    /* esperar sin que se corte el sonido */
{
    LARGE_INTEGER f, t0 = KeQueryPerformanceCounter(&f);
    do { if (!FlujoAtender()) return FALSE; Espera(1); } while ((ULONG)((KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart) < Ms);
    return TRUE;
}

static BOOLEAN FlujoComprobar(ULONG Ms) /* que se gaste a su ritmo: 48 muestras por milisegundo */
{
    LONG antes; ULONG hechos, ms; LARGE_INTEGER f, t0;
    if (!FlujoEspera(300)) return FALSE;
    antes = g_Gastados; t0 = KeQueryPerformanceCounter(&f);
    if (!FlujoEspera(Ms)) return FALSE;
    ms = (ULONG)((KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart); hechos = (ULONG)(g_Gastados - antes);
    Log("ASM: %u trozos gastados en %u ms (lo justo serian %u), %u con error, %u cortes", hechos, ms, ms * 48 / 1024, g_MalGastados, g_Huecos);
    return hechos * 10 > ms * 48 / 1024 * 8 && hechos * 10 < ms * 48 / 1024 * 12 && !g_MalGastados;
}

static VOID FlujoCerrar(VOID)
{
    g_Suena = FALSE;
    if (g_FlujoSi && AprHaz(SVC_ASM, 0x10BCD, SESION, NULL, 0, "cerrar el flujo")) g_FlujoSi = FALSE;
    if (g_CoppSi) { AprHaz2(SVC_ADM, 0x10327, PRI_MI2S_RX, g_Copp, NULL, 0, "cerrar la ruta"); g_CoppSi = FALSE; }
    if (g_SonMapa && AprHaz(SVC_ASM, 0x10D94, 0, &g_SonMapa, 4, "soltar la memoria")) g_SonMapa = 0;
}
static VOID FlujoMemoriaFuera(VOID)     /* solo si el ADSP ya la ha soltado */
{
    if (g_Son) { MmFreeContiguousMemorySpecifyCache(g_Son, TROZO * TROZOS, MmWriteCombined); g_Son = NULL; }
}
