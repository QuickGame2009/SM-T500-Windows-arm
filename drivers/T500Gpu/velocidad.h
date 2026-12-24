/*
 * velocidad.h - T500Gpu: velocidades normales del nucleo.  Lo incluye orden.h.
 * Dos PLL del GPUCC (de 19,2 MHz a su frecuencia) y, entre 2, el nucleo.  La tension (VDD_CX) la pide T500Rpm; es de todo el chip: solo se
 * sube, nunca se baja de la normal.  Referencias (Linux): gpucc-sm6115.c, clk-alpha-pll.c y gpu_opp_table de sm6115.dtsi.
 */
#pragma once
typedef struct { ULONG MHz, Pll, Vco; ULONG Nivel; } VELOCIDAD;         /* Pll: 0 (de 1000 a 2000 MHz) o 1 (de 500 a 1000) */
static const VELOCIDAD g_Vel[] = {
    { 320, 1, 2, 0 },           /* le basta la tension mas baja: no se pide nada */
    { 465, 1, 2, 256 }, { 600, 0, 0, 256 }, { 745, 0, 0, 256 },         /* 256: normal */
    { 900, 0, 0, 384 },         /* 384: turbo.  Fusibles 200: Linux llega a 950, con mas tension de la que deja pedir T500Rpm */
};
static ULONG g_Pll = 0;         /* bits: los que estan encendidos */
static ULONG g_VelAhora, g_Freno;       /* g_Freno: por calor.  0: entre 2; 1: entre 3; 2: entre 4 */
static BOOLEAN PonNucleo(VOID) { return Rcg(0x101C, ((g_Vel[g_VelAhora].Pll ? 3u : 2u) << 8) | (3 + 2 * g_Freno)); }

static VOID PllQuita(ULONG N)
{
    const ULONG b = N * 0x100;
    W32(g_Cc, b, R32(g_Cc, b) & ~1u); KeStallExecutionProcessor(1);
    W32(g_Cc, b, R32(g_Cc, b) & ~7u);
    g_Pll &= ~(1u << N);
}
static BOOLEAN PllPon(ULONG N, ULONG MHz, ULONG Vco)
{
    const ULONG b = N * 0x100;
    const ULONG64 total = ((ULONG64)MHz * 10 << 40) / 192;              /* L y 40 bits de fraccion */
    W32(g_Cc, b + 0x04, (ULONG)(total >> 40));
    W32(g_Cc, b + 0x08, (ULONG)(total & 0xFFFFFFFF));
    W32(g_Cc, b + 0x0C, (ULONG)(total >> 32) & 0xFF);
    W32(g_Cc, b + 0x18, 0x4001055B);
    W32(g_Cc, b + 0x10, (1u << 24) | (Vco << 20) | 7);                  /* con fraccion; salidas principal y auxiliares, sin dividir */
    W32(g_Cc, b + 0x1C, 0); W32(g_Cc, b + 0x20, 1);
    g_Pll |= 1u << N;
    W32(g_Cc, b, R32(g_Cc, b) | 2); KeStallExecutionProcessor(10);
    W32(g_Cc, b, R32(g_Cc, b) | 4); KeStallExecutionProcessor(50);
    if (!Espera31(g_Cc, b, TRUE)) { Log("  la PLL%u no engancha a %u MHz (%08X)", N, MHz, R32(g_Cc, b)); return FALSE; }
    W32(g_Cc, b, R32(g_Cc, b) | 1);
    KeStallExecutionProcessor(5);
    return TRUE;
}

/* Cuenta los ciclos del nucleo durante 20 ms del reloj de 19,2 MHz */
static ULONG MedirMHz(VOID)
{
    ULONG64 c0, c1, t0, t1;
    GW(0x8D0, 0); Espera(1);                                            /* al elegirlo se pone a cero, y no al momento */
    t0 = GR(0x980) | ((ULONG64)GR(0x981) << 32); c0 = GR(0x400) | ((ULONG64)GR(0x401) << 32);
    Espera(20);
    t1 = GR(0x980) | ((ULONG64)GR(0x981) << 32); c1 = GR(0x400) | ((ULONG64)GR(0x401) << 32);
    return t1 > t0 ? (ULONG)((c1 - c0) * 192 / 10 / (t1 - t0)) : 0;
}

static BOOLEAN Velocidad(const VELOCIDAD *V)
{
    if (V->Nivel) {
        const NTSTATUS st = RpmRecurso(0x78637772 /* rwcx */, 0, 0x6C766C76 /* vlvl */, V->Nivel);
        Log("  tension %u: %s (%08X)", V->Nivel, NT_SUCCESS(st) ? "aceptada" : st == STATUS_ACCESS_DENIED ? "el T500Rpm en marcha es el antiguo: reinicia la tablet y repite" : "NO", st);
        if (!NT_SUCCESS(st)) return FALSE;
        Espera(2);
    }
    if (!Rcg(0x101C, (5u << 8) | 5)) return FALSE;                      /* mientras cambia la PLL, a 200 MHz */
    g_Rapido = TRUE;
    if (g_Pll & (1u << V->Pll)) PllQuita(V->Pll);
    if (!PllPon(V->Pll, V->MHz * 2, V->Vco)) return FALSE;
    g_VelAhora = (ULONG)(V - g_Vel);
    if (!PonNucleo()) return FALSE;
    if (!g_Callado) Log("  nucleo a %u MHz; medidos %u", V->MHz, MedirMHz());
    return TRUE;
}
static VOID VelocidadQuita(VOID)
{
    if (g_Rapido) { Rcg(0x101C, 0); g_Rapido = FALSE; }
    for (ULONG n = 0; n < 2; n++) if (g_Pll & (1u << n)) PllQuita(n);
}

static BOOLEAN Velocidades(VOID)
{
    Log("  medidos a 200 MHz: %u", MedirMHz());
    for (ULONG i = 0; i < ARRAYSIZE(g_Vel); i++) {
        CHAR n[32];
        RtlStringCbPrintfA(n, sizeof(n), "a %u MHz", g_Vel[i].MHz);
        Paso(101 + i * 10, n);
        if (!Velocidad(&g_Vel[i])) return FALSE;
        Paso(102 + i * 10, "motor 2D");
        for (ULONG y = 0; y < ALTO; y++) for (ULONG x = 0; x < ANCHO; x++) ((volatile ULONG *)g_T[6].Va)[y * ANCHO + x] = Dibujo(x, y);
        if (!Tres(n)) return FALSE;
        Paso(103 + i * 10, "cubos");
        if (!Escena(L"cubo.t5g", L"cubo.bmp")) return FALSE;
    }
    Log("LA GPU VA A SUS VELOCIDADES NORMALES");
    return TRUE;
}
