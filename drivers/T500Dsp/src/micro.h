/*
 * micro.h - T500Dsp: los microfonos.  Lo incluye dsp.c, detras de sens.h.
 *   WCD9370  el codec: polariza los microfonos y convierte.  Se le habla por SoundWire (reloj y dos hilos, pines LPI 0 a 2)
 *   SWR      el controlador de SoundWire (0x0A740000, version 1.6)
 *   TX, VA   los "macros" del ADSP: TX filtra y baja a 48 kHz; VA da el ritmo comun
 *   AFE 0xB037 -> ADM -> ASM, sesion 2: de ahi a nuestra memoria
 * Datos de esta tablet: AMIC3 es el microfono principal (ADC2, polarizacion 3) y AMIC1 el segundo (ADC1, polarizacion 1); AMIC2, el de los auriculares.
 * Se encienden cuando un programa graba y se apagan a los 2 s de dejarlo.  Parameters\MicUsa: 0 los dos (izquierda AMIC1, el de arriba, que es el que mas se oye; derecha AMIC3), 1 o 3 uno solo.  MicDb: ganancia, 0 a 30.
 * Prueba, sin Windows de por medio: Parameters\Pruebas = 1 y Parameters\Micro = 1.  Graba 2 s de los dos en C:\Windows\T500Dsp-micro.wav.
 * Referencias (Linux): drivers/soundwire/qcom.c, sound/soc/codecs/wcd937x.c, lpass-tx-macro.c, lpass-va-macro.c.  De ahi solo registros y orden.
 */
#pragma once
#define MIC_PUERTO  0xB037              /* TX_CODEC_DMA_TX_3 */
#define MIC_SESION  0x0201
#define MIC_TROZO   1920u               /* 10 ms, 48 kHz, 16 bits, 2 canales */
#define MIC_TROZOS  8u
#define MIC_COLA    7                   /* pedidos por delante */
#define MIC_TAM     16384u
static PUCHAR g_MTx, g_MVa, g_MSw, g_MCc, g_MLp, g_MSl, g_MRe;
static PUCHAR g_Mic; static ULONG g_MicFis, g_MicMapa, g_MicSig, g_SwDev, g_SwHondo, g_SwBanco; static UCHAR g_SwNum;
static USHORT g_MicCopp; static BOOLEAN g_MicRuta, g_MicFlujo, g_MicPuerto, g_MicReloj;
static volatile LONG g_MicLlenos; static LONG g_MicPedidos, g_MicVistos; static ULONG g_MicMal;

static VOID MicLlega(const APR *H, const ULONG *D)      /* de Llega (apr.h): un trozo grabado */
{
    if (H->Orden == 0x10D9A && !D[0]) { g_MicLlenos++; return; }
    if (!g_MicMal++) Log("MIC: trozo %u: %08X (%08X %08X)", H->Ficha & 0xFF, H->Orden, D[0], D[1]);
}
static VOID Cambia(PUCHAR B, ULONG R, ULONG Masc, ULONG V) { W32(B, R, (R32(B, R) & ~Masc) | (V & Masc)); }
static BOOLEAN MicEspera(ULONG Ms)      /* sin dejar solo al ADSP */
{
    const LONGLONG t = Ahora() + (LONGLONG)Ms * g_Frec / 1000;
    do { if (!RxTodo() || (Smp2pEstado() & B_FATAL)) return FALSE; (VOID)SensAtender(); Entretanto(); Espera(1); } while (Ahora() < t);
    return TRUE;
}

static VOID MicPausa(ULONG Ms) { while (Ms--) { Entretanto(); Espera(1); } }           /* sin que se corte lo que suena */
#define MLog(...) do { if (!g_Callado) Log(__VA_ARGS__); } while (0)       /* las primeras veces, con detalle */

/* ---------------- SoundWire ---------------- */
static BOOLEAN SwHueco(ULONG Tope)      /* ordenes en cola */
{
    for (ULONG i = 0; i < 400; i++) { if (((R32(g_MSw, 0x30C) >> 8) & 31) < Tope) return TRUE; KeStallExecutionProcessor(50); }
    Log("SWR: la cola no se vacia (%08X)", R32(g_MSw, 0x30C)); return FALSE;
}
static BOOLEAN SwPon(ULONG Dev, ULONG Reg, UCHAR V)
{
    const ULONG num = Dev == 15 ? 15 : (g_SwNum = (UCHAR)(g_SwNum < 14 ? g_SwNum + 1 : 0));
    if (!SwHueco(g_SwHondo)) return FALSE;
    W32(g_MSw, 0x300, Reg | (num << 16) | (Dev << 20) | ((ULONG)V << 24));
    return SwHueco(1);
}
#define SwLlenos() ((R32(g_MSw, 0x30C) >> 16) & 31)      /* respuestas sin recoger */
static LONG SwLee(ULONG Dev, ULONG Reg)         /* visto el 30-dic: al encenderlo otra vez, la cola trae restos y las respuestas salen cambiadas.  Se vacia antes y se busca la nuestra por su numero */
{
    for (ULONG v = 0; v < 3; v++) {
        const ULONG num = g_SwNum = (UCHAR)(g_SwNum < 14 ? g_SwNum + 1 : 0); ULONG i, d;
        if (!SwHueco(1)) return -1;
        for (i = 0; i < 32 && SwLlenos(); i++) (VOID)R32(g_MSw, 0x318);
        W32(g_MSw, 0x304, Reg | (num << 16) | (Dev << 20) | (1u << 24));
        for (i = 0; i < 100; i++) {
            if (!SwLlenos()) { KeStallExecutionProcessor(50); continue; }
            d = R32(g_MSw, 0x318); if (((d >> 8) & 15) == num) return (LONG)(d & 0xFF);
        }
        W32(g_MSw, 0x308, 1); KeStallExecutionProcessor(500);           /* vaciar y otra vez */
    }
    return -1;
}
static BOOLEAN Cod(ULONG Reg, UCHAR Masc, UCHAR V)      /* cambia unos bits de un registro del codec */
{
    LONG a = 0;
    if (Masc != 0xFF && (a = SwLee(g_SwDev, Reg)) < 0) { Log("WCD: %04X no se lee", Reg); return FALSE; }
    return SwPon(g_SwDev, Reg, (UCHAR)((a & ~Masc) | (V & Masc)));
}
static BOOLEAN SwCambiaBanco(VOID)      /* lo preparado en el otro banco entra a la vez en los dos lados, al empezar una trama */
{
    const ULONG n = !g_SwBanco; ULONG i;
    W32(g_MSw, 0x101C + 0x40 * n, (R32(g_MSw, 0x101C + 0x40 * n) & ~0xFFu) | 0x0F);        /* 50 filas, 16 columnas */
    W32(g_MSw, 0x208, 1u << 10);
    if (!SwPon(15, n ? 0x70 : 0x60, 0x0F)) return FALSE;
    for (i = 0; i < 200 && !(R32(g_MSw, 0x200) & (1u << 10)); i++) KeStallExecutionProcessor(50);
    MicPausa(1);
    MLog("SWR: banco %u: orden %s, el controlador va por el %u", n, i < 200 ? "cumplida" : "sin confirmar", R32(g_MSw, 0x104C) & 1);
    g_SwBanco = n;
    return TRUE;
}
static BOOLEAN SwPuertos(BOOLEAN Si)    /* ADC1 por el puerto 1 y ADC2 por el 2, un canal cada uno, de un bit; intervalo 4 */
{
    static const UCHAR off[2] = { 1, 2 }; const ULONG n = !g_SwBanco, b = n ? 0x10 : 0;
    for (ULONG i = 0; i < 2; i++) {
        const ULONG p = 0x100 * (i + 1), m = 0x100 * i + 0x40 * n;
        if (Si) {
            if (!Cod(p + 2, 0x0F, 0) || !SwPon(g_SwDev, p + 3, 0) || !SwPon(g_SwDev, p + 0x22 + b, 3) || !SwPon(g_SwDev, p + 0x24 + b, off[i])) return FALSE;
            W32(g_MSw, 0x1124 + m, ((ULONG)off[i] << 8) | 3); W32(g_MSw, 0x1128 + m, 0); W32(g_MSw, 0x1134 + m, 0xF0); W32(g_MSw, 0x112C + 0x100 * i, 0);
        }
        if (!SwPon(g_SwDev, p + 0x20 + b, Si ? 1 : 0)) return FALSE;
        Cambia(g_MSw, 0x1124 + m, 0xFF000000, Si ? 1u << 24 : 0);
    }
    return SwCambiaBanco();
}
static ULONG g_MicModo;                 /* forma de encenderlo: 0 la normal; 1 el codec sale del reset con las tramas ya en marcha; 2 sin el reset de fuera */
static VOID CodecReset(BOOLEAN Fuera) { W32(g_MRe, 4, Fuera ? 2 : 0); MicPausa(2); }        /* GPIO 92 */
static BOOLEAN SwAbrir(VOID)
{
    ULONG v, i, est = 0;
    if (g_MicModo == 1) CodecReset(FALSE);
    if (g_MicModo != 2) { Cambia(g_MCc, 0x100, 2, 2); KeStallExecutionProcessor(500); Cambia(g_MCc, 0x100, 2, 0); KeStallExecutionProcessor(500); }
    W32(g_MSw, 0x08, 1); KeStallExecutionProcessor(200);                /* y el de dentro */
    v = R32(g_MSw, 0); MLog("SWR: version %08X, partes %08X", v, R32(g_MSw, 0x100));
    if ((v >> 24) != 1) { Log("SWR: no es el que se esperaba"); return FALSE; }
    g_SwHondo = (R32(g_MSw, 0x100) >> 10) & 31; if (!g_SwHondo) g_SwHondo = 8;
    W32(g_MSw, 0x101C, 0x0F); W32(g_MSw, 0x500, 1); W32(g_MSw, 0x204, 0x1FFFF);
    Cambia(g_MSw, 0x1048, 0x3E0000, 0x1Fu << 17);
    W32(g_MSw, 0x1044, 2); W32(g_MSw, 0x314, 0x80000007);
    W32(g_MSw, 0x04, 1); W32(g_MSw, 0x04, 2); W32(g_MSw, 0x208, 0xFFFFFFFF); W32(g_MSw, 0x210, 0); W32(g_MSw, 0x04, 3);
    for (i = 0; i < 100 && !(R32(g_MSw, 0x14) & 1); i++) KeStallExecutionProcessor(500);
    if (!g_Callado || i == 100) Log("SWR: tramas %s (%08X)", i < 100 ? "en marcha" : "PARADAS", R32(g_MSw, 0x14));
    if (i == 100) return FALSE;
    MLog("SWR: cola al empezar %08X", R32(g_MSw, 0x30C));
    W32(g_MSw, 0x308, 1); KeStallExecutionProcessor(200);
    for (i = 0; i < 32 && SwLlenos(); i++) (VOID)R32(g_MSw, 0x318);
    if (g_MicModo == 1) CodecReset(TRUE);
    for (i = 0; i < 200; i++) { est = R32(g_MSw, 0x1090); if (est & 0xFFFFFC) break; MicPausa(1); }
    MicPausa(3);
    MLog("SWR: presentes %08X a los %u ms, avisos %08X", est, i, R32(g_MSw, 0x200));
    g_SwDev = 0; g_SwBanco = R32(g_MSw, 0x104C) & 1;
    for (i = 1; i <= 11; i++) if ((est >> (2 * i)) & 3) {
        MLog("SWR: aparato %u: %08X %08X", i, R32(g_MSw, 0x530 + 8 * i), R32(g_MSw, 0x534 + 8 * i));
        if (!g_SwDev) g_SwDev = i;
    }
    return g_SwDev != 0;
}

/* ---------------- codec ---------------- */
static BOOLEAN WcdAbrir(VOID)
{
    LONG id[4], e16, e17, e29;
    for (ULONG i = 0; i < 4; i++) id[i] = SwLee(g_SwDev, 0x3401 + i);
    e16 = SwLee(g_SwDev, 0x34C0); e17 = SwLee(g_SwDev, 0x34C1); e29 = SwLee(g_SwDev, 0x34CD);
    MLog("WCD: identificacion %02X %02X %02X %02X, fabrica %02X %02X %02X", (UCHAR)id[0], (UCHAR)id[1], (UCHAR)id[2], (UCHAR)id[3], (UCHAR)e16, (UCHAR)e17, (UCHAR)e29);
    if (id[0] < 0 || e29 < 0) return FALSE;
    /* despertarlo */
    if (!Cod(0x3103, 0x0E, (UCHAR)(e16 == 2 || e17 > 9 ? e29 & 15 : 0x0E)) || !Cod(0x3103, 0x80, 0x80)) return FALSE;
    MicPausa(1); if (!Cod(0x3103, 0x40, 0x40)) return FALSE;
    MicPausa(1);
    if (!Cod(0x312A, 0x10, 0) || !Cod(0x3029, 0xF0, 0x80) || !Cod(0x3001, 0x80, 0x80) || !Cod(0x3001, 0x40, 0x40)) return FALSE;
    MicPausa(10);
    if (!Cod(0x3001, 0x40, 0) || !Cod(0x30E2, 0xFF, 0xD9)) return FALSE;
    for (ULONG r = 0x306B; r <= 0x3071; r += 3) if (!Cod(r, 0xFF, 0xFA) || !Cod(r + 1, 0x38, 0)) return FALSE;
    if (e16 == 1 || e16 == 2) { if (!Cod(0x3029, 0xF0, 0xB0)) return FALSE; }
    /* 2,4 V para los microfonos 1 y 3 */
    if (!Cod(0x3022, 0x3F, 28) || !Cod(0x3025, 0x3F, 28) || !Cod(0x3409, 0xF0, 0xF0) || !Cod(0x3408, 0x10, 0x10)) return FALSE;
    for (ULONG r = 0x306C; r <= 0x3072; r += 3) if (!Cod(r, 1, 1)) return FALSE;
    if (!Cod(0x3022, 0xC0, 0x40) || !Cod(0x3025, 0xC0, 0x40)) return FALSE;
    MicPausa(2);
    /* convertidores: ganancia de fabrica de Android; el 2 mira al microfono 3 */
    return Cod(0x300E, 0x1F, 10) && Cod(0x300F, 0x1F, 12) && Cod(0x3127, 0x80, 0x80) && Cod(0x3409, 0x80, 0x80) && Cod(0x3408, 0x18, 0x18) &&
        Cod(0x3457, 0x02, 0x02) && Cod(0x3457, 0x01, 0) && Cod(0x300F, 0x40, 0x40) && Cod(0x3011, 0x40, 0x40) && Cod(0x3409, 0x70, 0x70) &&
        Cod(0x300E, 0x80, 0x80) && Cod(0x300F, 0x40, 0) && Cod(0x300F, 0x80, 0x80) && Cod(0x3010, 0x80, 0x80);
}
static VOID WcdCerrar(VOID)
{
    (VOID)(Cod(0x300E, 0x80, 0) && Cod(0x300F, 0x80, 0) && Cod(0x3010, 0x80, 0) && Cod(0x3022, 0xC0, 0) && Cod(0x3025, 0xC0, 0) && Cod(0x3408, 0x18, 0) && Cod(0x3409, 0xF0, 0) && Cod(0x3001, 0x80, 0));
}

/* ---------------- macros ---------------- */
static VOID MacroAbrir(VOID)
{
    Cambia(g_MVa, 0x00, 1, 1); Cambia(g_MVa, 0x04, 3, 3); Cambia(g_MVa, 0x04, 3, 1); Cambia(g_MVa, 0x80, 2, 2);                 /* el ritmo comun */
    for (ULONG r = 0xD0; r <= 0xD8; r += 4) Cambia(g_MVa, r, 0xEE, 0xCC);
    Cambia(g_MVa, 0x08, 2, 2); Cambia(g_MVa, 0x08, 1, 1); Cambia(g_MVa, 0x08, 2, 0);
    Cambia(g_MTx, 0x90, 1, 1); Cambia(g_MTx, 0x00, 1, 1); Cambia(g_MTx, 0x04, 1, 1); Cambia(g_MTx, 0x08, 1, 1);
    MLog("TX: %X %X %X, VA: %X %X %X %X", R32(g_MTx, 0), R32(g_MTx, 4), R32(g_MTx, 8), R32(g_MVa, 0), R32(g_MVa, 4), R32(g_MVa, 8), R32(g_MVa, 0x80));
}
static VOID DecAbrir(ULONG N, ULONG Mic, UCHAR Db)      /* decimador N <- microfono Mic de SoundWire */
{
    const ULONG b = 0x400 + 0x80 * N;
    Cambia(g_MTx, 0x100 + 8 * N, 0x0F, Mic + 1); Cambia(g_MTx, 0x104 + 8 * N, 3, 1);
    Cambia(g_MTx, b + 4, 0x86, 0);                      /* analogico, modo normal */
    Cambia(g_MTx, b, 0x1F, 0x10 | 4);                   /* callado, 48 kHz */
    W32(g_MTx, b + 0x0C, Db);
    Cambia(g_MTx, b, 0x20, 0x20);
    Cambia(g_MTx, b + 4, 0x60, 2u << 5);                /* quitar graves deprisa al empezar */
    Cambia(g_MTx, b + 0x18, 3, 2); Cambia(g_MTx, b + 0x18, 3, 1);
}
static VOID DecSuena(ULONG N) { Cambia(g_MTx, 0x400 + 0x80 * N, 0x10, 0); }
static VOID DecGraves(ULONG N) { const ULONG b = 0x400 + 0x80 * N; Cambia(g_MTx, b + 4, 0x60, 1u << 5); Cambia(g_MTx, b + 0x18, 3, 2); Cambia(g_MTx, b + 0x18, 3, 1); }     /* 75 Hz */

static BOOLEAN MicRelojes(ULONG Hz)
{
    BOOLEAN ok = TRUE;
    for (ULONG id = 0x30C; id <= 0x30D; id++) {         /* TX_CORE y su NPL */
        ULONG p[4 + 3 + 6] = { 12 + 24, 0, 0, 0, 0x1028F, 0x10290, 24, 1, id, Hz, 1, Hz != 0, 0 };
        if (!AprHaz(SVC_AFE, 0x100F3, 0, p, 16 + 12 + 24, Hz ? "reloj de los microfonos" : "apagar el reloj de los microfonos")) ok = FALSE;
    }
    g_MicReloj = Hz != 0;
    return ok;
}
static BOOLEAN MicPines(VOID)           /* LPI 0 reloj, 1 y 2 datos: funcion 1, 10 mA, los de datos aguantando su valor.  Codec fuera de reset */
{
    static const ULONG tira[3] = { 0, 2, 2 };
    for (ULONG i = 0; i < 3; i++) W32(g_MLp, 0x1000 * i, (R32(g_MLp, 0x1000 * i) & ~0x3FFu) | (4u << 6) | (1u << 2) | tira[i]);
    Cambia(g_MSl, 0, 0x3F, 0x3F);
    MLog("LPI: %08X %08X %08X", R32(g_MLp, 0), R32(g_MLp, 0x1000), R32(g_MLp, 0x2000));
    W32(g_MRe, 4, 0); W32(g_MRe, 0, (1u << 9) | (7u << 6)); KeStallExecutionProcessor(50); MicPausa(1);
    W32(g_MRe, 4, 2); MicPausa(2);
    MLog("WCD: reset (GPIO 92) %08X %08X", R32(g_MRe, 0), R32(g_MRe, 4));
    return TRUE;
}

/* ---------------- del ADSP a la memoria ---------------- */
static BOOLEAN MicPide(VOID)            /* que rellene el siguiente trozo */
{
    ULONG p[5] = { g_MicFis + g_MicSig * MIC_TROZO, FLUJO_SID & 15, g_MicMapa, MIC_TROZO, g_MicSig };
    if (!AprManda(SVC_ASM, 0x10DAC, MIC_SESION, MIC_SESION, FICHA_TROZO | FICHA_MIC | g_MicSig, p, sizeof(p))) return FALSE;
    g_MicSig = (g_MicSig + 1) % MIC_TROZOS; g_MicPedidos++;
    return TRUE;
}
static BOOLEAN MicFlujoAbrir(VOID)
{
    PHYSICAL_ADDRESS alto, cero; ULONG p[16];
    if (!g_Mic) {
        cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
        g_Mic = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(MIC_TAM, cero, alto, cero, MmNonCached);
        if (!g_Mic) { Log("MIC: sin memoria"); return FALSE; }
        g_MicFis = (ULONG)MmGetPhysicalAddress(g_Mic).QuadPart; RtlZeroMemory(g_Mic, MIC_TAM); Dsb();
    }
    if (!g_MicMapa) {
        p[0] = 3 | (1 << 16); p[1] = 0; p[2] = g_MicFis; p[3] = FLUJO_SID & 15; p[4] = MIC_TAM;
        if (!AprPide(SVC_ASM, 0x10D92, 0, p, 20, "ensenar la memoria del microfono") || g_Res.Orden != 0x10D93) return FALSE;
        g_MicMapa = g_Res.D[0]; Log("MIC: memoria %08X: %08X", g_MicFis, g_MicMapa);
    }
    { ULONG q[4 + 3 + 4] = { MIC_PUERTO | ((12 + 16) << 16), 0, 0, 0, 0x1020C, 0x102B8, 16, 1, 48000, 16, 2 | (3 << 16) };
      if (!AprHaz(SVC_AFE, 0x100EF, 0, q, 16 + 12 + 16, "configurar el puerto del microfono")) return FALSE; }
    { ULONG q = MIC_PUERTO; g_MicPuerto = TRUE; if (!AprHaz(SVC_AFE, 0x100E5, 0, &q, 4, "abrir el puerto del microfono")) return FALSE; }
    p[0] = 0; p[1] = 0; p[2] = 0x10C68; p[3] = 0x10DA5; p[4] = 16;
    if (!AprHaz(SVC_ASM, 0x10DB4, MIC_SESION, p, 20, "abrir la grabacion")) return FALSE;
    g_MicFlujo = TRUE;
    p[0] = 0x10DA3; p[1] = 28; p[2] = 0; p[3] = 20; p[4] = 2 | (16 << 16); p[5] = 48000; p[6] = 1; p[7] = 1 | (2 << 8); p[8] = 0;
    if (!AprHaz(SVC_ASM, 0x10C10, MIC_SESION, p, 36, "formato de la grabacion")) return FALSE;
    p[0] = 0 | (2 << 16); p[1] = MIC_PUERTO | 0xFFFF0000; p[2] = 0x10312; p[3] = 2 | (16 << 16); p[4] = 48000; p[5] = 1 | (2 << 8); p[6] = 0;
    if (!AprPide(SVC_ADM, 0x10326, MIC_PUERTO, p, 28, "ruta del microfono")) return FALSE;
    MLog("ADM: ruta del microfono: %08X (%08X %08X)", g_Res.Orden, g_Res.D[0], g_Res.D[1]);
    if (g_Res.Orden != 0x10329 || g_Res.D[0] || (g_Res.D[1] & 0xFFFF) == 0xFF) return FALSE;
    g_MicCopp = (USHORT)g_Res.D[1]; g_MicRuta = TRUE;
    p[0] = 1; p[1] = 1; p[2] = 2 | (1 << 16); p[3] = g_MicCopp;         /* sesion 2 <- una ruta */
    if (!AprHaz(SVC_ADM, 0x10325, 0, p, 16, "unir la ruta y la grabacion")) return FALSE;
    RtlZeroMemory(p, sizeof(p));
    if (!AprHaz(SVC_ASM, 0x10DAA, MIC_SESION, p, 12, "grabar")) return FALSE;
    g_MicLlenos = 0; g_MicPedidos = g_MicVistos = 0; g_MicSig = 0; g_MicMal = 0;
    for (ULONG i = 0; i < MIC_COLA; i++) if (!MicPide()) return FALSE;
    return TRUE;
}
static VOID MicFlujoCerrar(VOID)
{
    if (g_MicFlujo) { AprHaz(SVC_ASM, 0x10BCD, MIC_SESION, NULL, 0, "cerrar la grabacion"); g_MicFlujo = FALSE; }
    if (g_MicRuta) { AprHaz2(SVC_ADM, 0x10327, MIC_PUERTO, g_MicCopp, NULL, 0, "cerrar la ruta del microfono"); g_MicRuta = FALSE; }
    if (g_MicPuerto) { ULONG q = MIC_PUERTO; AprHaz(SVC_AFE, 0x100E6, 0, &q, 4, "cerrar el puerto del microfono"); g_MicPuerto = FALSE; }
}

/* ---------------- encender y apagar ---------------- */
static BOOLEAN MicMapas(VOID)
{
    if (!g_MTx) g_MTx = Mapa(0x0A620000ull, 0x1000, PAGE_NOCACHE); if (!g_MVa) g_MVa = Mapa(0x0A730000ull, 0x1000, PAGE_NOCACHE);
    if (!g_MSw) g_MSw = Mapa(0x0A740000ull, 0x2000, PAGE_NOCACHE); if (!g_MCc) g_MCc = Mapa(0x0A7EC000ull, 0x1000, PAGE_NOCACHE);
    if (!g_MLp) g_MLp = Mapa(0x0A7C0000ull, 0x13000, PAGE_NOCACHE); if (!g_MSl) g_MSl = Mapa(0x0A95A000ull, 0x1000, PAGE_NOCACHE);
    if (!g_MRe) g_MRe = Mapa(0x0055C000ull, 0x1000, PAGE_NOCACHE);      /* GPIO 92, tesela WEST */
    return g_MTx && g_MVa && g_MSw && g_MCc && g_MLp && g_MSl && g_MRe;
}
static volatile BOOLEAN g_MicSi; static ULONG g_MicPaso, g_MicUsa, g_MicVeces; static BOOLEAN g_MicGraves; static LONG g_MicSube; static LONGLONG g_MicT0, g_MicTv;
static VOID MicCerrar(VOID)             /* desde donde se haya llegado */
{
    const ULONG p = g_MicPaso; const BOOLEAN vivo = !(Smp2pEstado() & B_FATAL);
    g_MicVa = FALSE;
    if (vivo && p >= 12) {
        MicFlujoCerrar();
        if (g_MicReloj) {
            if (p >= 16 && g_SwDev) { if (g_SwBanco) SwPuertos(FALSE); WcdCerrar(); }
            if (p >= 15) { Cambia(g_MTx, 0x400, 0x20, 0); Cambia(g_MTx, 0x480, 0x20, 0); W32(g_MSw, 0x04, 0); }
            if (p >= 14) W32(g_MRe, 4, 0);
            if (p >= 13) { Cambia(g_MTx, 0x08, 1, 0); Cambia(g_MTx, 0x04, 1, 0); Cambia(g_MTx, 0x00, 1, 0); Cambia(g_MVa, 0x08, 1, 0); Cambia(g_MVa, 0x80, 2, 0); Cambia(g_MVa, 0x04, 1, 0); Cambia(g_MVa, 0x00, 1, 0); }
            MicRelojes(0);
        }
        VotoFuera(VOTA_MICRO);
    }
    g_MicPaso = 0; g_MicSi = FALSE;
}
static ULONG MicAbrir(VOID)             /* 1 bien; si no, hasta donde ha llegado (y todo apagado).  Unos 200 ms */
{
    static BOOLEAN luz; const UCHAR db = (UCHAR)min(ParamLee(L"MicDb", 20), 30); ULONG i;
    g_MicSi = TRUE; g_MicPaso = 10;
    if (!luz) for (i = 0; i < 2; i++) { /* L9 (digital) y L14 (analogico), 1,8 V.  Se quedan encendidas: L9 la usan tambien otros */
        T500RPM_LDO l = { i ? 14 : 9, 1, 1800000, 0 }; const NTSTATUS st = RpmEnviar(IOCTL_T500RPM_LDO, &l, sizeof(l));
        Log("MIC: L%u a 1,8 V: %08X", l.Id, st); if (!NT_SUCCESS(st)) goto mal;
    }
    if (!luz) { luz = TRUE; MicPausa(5); }
    g_MicPaso = 11; if (!MicMapas()) goto mal;
    g_MicPaso = 12; if (!Voto(VOTA_MICRO) || !MicRelojes(19200000)) goto mal;
    g_MicPaso = 13; MacroAbrir();
    g_MicPaso = 14; if (!MicPines()) goto mal;
    g_MicPaso = 15; if (!SwAbrir()) goto mal;
    g_MicPaso = 16; if (!WcdAbrir()) goto mal;
    g_MicPaso = 17; DecAbrir(0, 4, db); DecAbrir(1, 0, db); if (!SwPuertos(TRUE)) goto mal;
    g_MicPaso = 18; if (!MicFlujoAbrir() || !MicEspera(110)) goto mal;
    DecSuena(0); DecSuena(1);
    g_MicUsa = ParamLee(L"MicUsa", 0); g_MicGraves = FALSE; g_MicSube = 0;
    g_MicVistos = g_MicLlenos;          /* lo de antes de quitar el silencio no vale */
    g_MicT0 = g_MicTv = Ahora();
    return 1;
mal:
    i = g_MicPaso;
    Log("MIC: se queda en el paso %u, forma %u", i, g_MicModo);
    if (i >= 15 && i <= 16) g_MicModo = (g_MicModo + 1) % 3;           /* a la siguiente, de otra manera */
    if (i >= 15) Log("SWR: estado %08X, avisos %08X, cola %08X, presentes %08X", R32(g_MSw, 0x14), R32(g_MSw, 0x200), R32(g_MSw, 0x30C), R32(g_MSw, 0x1090));
    MicCerrar();
    return i;
}
/* Recoger lo grabado y pedir mas.  Hay que llamarla cada menos de 60 ms.  Un microfono por cada lado, o el mismo por los dos */
static BOOLEAN MicAtender(VOID)
{
    static SHORT t[MIC_TROZO / 2];
    while (g_MicVistos < g_MicLlenos) {
        const SHORT *s = (const SHORT *)(g_Mic + ((ULONG)g_MicVistos % MIC_TROZOS) * MIC_TROZO);
        const ULONG iz = g_MicUsa != 3, de = g_MicUsa == 1; const LONG sube = min(g_MicSube, 20);       /* muchos programas solo cogen la izquierda */
        Dsb();
        for (ULONG i = 0; i < MIC_TROZO / 4; i++) { t[2 * i] = (SHORT)(s[2 * i + iz] * sube / 20); t[2 * i + 1] = (SHORT)(s[2 * i + de] * sube / 20); }
        g_MicSube++;                    /* los primeros 200 ms, subiendo: al quitar el silencio hay un chasquido */
        ClienteGraba((const UCHAR *)t);
        g_MicVistos++; g_MicTv = Ahora();
    }
    while (g_MicPedidos - g_MicVistos < MIC_COLA) if (!MicPide()) return FALSE;
    if (!g_MicGraves && Ahora() - g_MicT0 > 3 * g_Frec / 10) { g_MicGraves = TRUE; DecGraves(0); DecGraves(1); }
    return !g_MicMal && Ahora() - g_MicTv < g_Frec;
}

/* ---------------- la prueba ---------------- */
static VOID MicGuarda(const VOID *D, ULONG N)
{
    UNICODE_STRING us = RTL_CONSTANT_STRING(L"\\SystemRoot\\T500Dsp-micro.wav"); OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h;
    ULONG c[11] = { 0x46464952, 36 + N, 0x45564157, 0x20746D66, 16, 1 | (2 << 16), 48000, 192000, 4 | (16 << 16), 0x61746164, N };
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, 0, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) { Log("MIC: no se puede guardar"); return; }
    ZwWriteFile(h, NULL, NULL, NULL, &io, c, sizeof(c), NULL, NULL); ZwWriteFile(h, NULL, NULL, NULL, &io, (PVOID)D, N, NULL, NULL); ZwClose(h);
}
static VOID MicNivel(const SHORT *S, ULONG N, ULONG Seg)        /* N muestras por canal */
{
    LONG pico[2] = { 0, 0 }, media[2]; ULONG64 e[2] = { 0, 0 }; LONGLONG m[2] = { 0, 0 };
    for (ULONG i = 0; i < N; i++) for (ULONG c = 0; c < 2; c++) { const LONG v = S[2 * i + c]; m[c] += v; e[c] += (ULONG64)((LONGLONG)v * v); if (v > pico[c]) pico[c] = v; else if (-v > pico[c]) pico[c] = -v; }
    for (ULONG c = 0; c < 2; c++) { ULONG64 r = 0, q = e[c] / N; for (ULONG b = 1u << 15; b; b >>= 1) if ((r + b) * (r + b) <= q) r += b; e[c] = r; media[c] = (LONG)(m[c] / (LONGLONG)N); }
    Log("MIC: segundo %u: principal: pico %d, medio %u, centro %d; segundo micro: pico %d, medio %u, centro %d", Seg, pico[0], (ULONG)e[0], media[0], pico[1], (ULONG)e[1], media[1]);
}
static ULONG MicPrueba(VOID)            /* 1 bien; si no, hasta donde ha llegado */
{
    const ULONG tam = 2 * 192000; PUCHAR g; ULONG n = 0, hasta, i; LONGLONG t;
    Log("==== PRUEBA DE LOS MICROFONOS");
    hasta = MicAbrir();
    if (hasta != 1) return hasta;
    hasta = 19;
    g = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, tam, 'cMDT');
    if (g && MicEspera(300)) {
        DecGraves(0); DecGraves(1);
        g_MicVistos = g_MicLlenos;
        for (t = Ahora(); n < tam && Ahora() - t < 5 * g_Frec; ) {
            if (!MicEspera(1)) break;
            while (g_MicVistos < g_MicLlenos && n < tam) {
                const ULONG c = min(MIC_TROZO, tam - n);
                Dsb(); RtlCopyMemory(g + n, g_Mic + ((ULONG)g_MicVistos % MIC_TROZOS) * MIC_TROZO, c); n += c; g_MicVistos++;
            }
            while (g_MicPedidos - g_MicVistos < MIC_COLA) if (!MicPide()) break;
        }
        Log("MIC: %u de %u bytes en %u ms, %u trozos malos; SWR avisos %08X", n, tam, (ULONG)((Ahora() - t) * 1000 / g_Frec), g_MicMal, R32(g_MSw, 0x200));
        for (i = 0; i < n / 192000; i++) MicNivel((const SHORT *)(g + i * 192000), 48000, i + 1);
        if (n >= 48000) { MicGuarda(g, n); hasta = n == tam ? 1 : 20; }
    }
    MicCerrar();
    if (g) ExFreePoolWithTag(g, 'cMDT');
    Log("==== microfonos: %s", hasta == 1 ? "BIEN" : "MAL");
    return hasta;
}
