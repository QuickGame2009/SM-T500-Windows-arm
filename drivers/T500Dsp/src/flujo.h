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
#define TROZO    ((ULONG)T500DSP_TROZO)
#define TROZOS   8u
#define SON_TAM  16384u                 /* TROZO * TROZOS, en paginas enteras */
#define FLUJO_SID 0x1C1u

/* ---------------- SMMU ---------------- */
#define SMMU_FIS 0x0C600000ull
#define SMMU_TAM 0x80000u
#define SMR(n)   (0x800 + 4 * (n))
#define S2CR(n)  (0xC00 + 4 * (n))
#define CBAR(n)  (0x1000 + 4 * (n))
#define CBA2R(n) (0x1800 + 4 * (n))
#define CB(n)    (0x40000 + 0x1000 * (n))
static PUCHAR g_Smmu; static ULONG g_Cb, g_SmEnt; static BOOLEAN g_SmSi;

static BOOLEAN SmmuFlujo(ULONG Sid)     /* otro flujo por el mismo contexto */
{
    const ULONG n = R32(g_Smmu, 0x20) & 0xFF; ULONG libre = 0xFFFFFFFF;
    if (!g_SmSi) return FALSE;
    for (ULONG i = 0; i < n; i++) {
        const ULONG smr = R32(g_Smmu, SMR(i));
        if (!(smr & 0x80000000)) { libre = i; continue; }
        if (((Sid ^ smr) & 0x7FFF & ~(smr >> 16)) == 0) { if ((R32(g_Smmu, S2CR(i)) & 0x300FF) == g_Cb) return TRUE; Log("SMMU: el flujo %X ya tiene entrada (%u)", Sid, i); return FALSE; }
    }
    if (libre == 0xFFFFFFFF) { Log("SMMU: no queda sitio"); return FALSE; }
    W32(g_Smmu, S2CR(libre), g_Cb); Dsb();
    W32(g_Smmu, SMR(libre), 0x80000000 | Sid); Dsb();
    Log("SMMU: entrada %u = %08X -> contexto %u", libre, R32(g_Smmu, SMR(libre)), g_Cb);
    return R32(g_Smmu, SMR(libre)) == (0x80000000 | Sid);
}

static BOOLEAN SmmuAbrir(VOID)
{
    ULONG n, ncb, id1, libre = 0xFFFFFFFF; ULONG64 usados = 0;
    if (g_SmSi) return TRUE;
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
    W32(g_Smmu, CB(g_Cb), 0);                           /* traduccion apagada: pasa la direccion tal cual */
    W32(g_Smmu, CBAR(g_Cb), (1u << 16) | 0xF300);
    W32(g_Smmu, CB(g_Cb) + 0x58, 0xFFFFFFFF);           /* fallos viejos */
    W32(g_Smmu, S2CR(g_SmEnt), g_Cb); Dsb();
    W32(g_Smmu, SMR(g_SmEnt), 0x80000000 | FLUJO_SID); Dsb();
    g_SmSi = TRUE;
    Log("SMMU: entrada %u = %08X -> contexto %u (%08X)", g_SmEnt, R32(g_Smmu, SMR(g_SmEnt)), g_Cb, R32(g_Smmu, CB(g_Cb)));
    return R32(g_Smmu, SMR(g_SmEnt)) == (0x80000000 | FLUJO_SID);
}

/* ---------------- pines del sonido (LPI) ---------------- */
#define LPI_FIS 0x0A7C0000ull
static PUCHAR g_Lpi; static ULONG g_LpiAntes[4], g_Voto, g_Votan; static BOOLEAN g_LpiSi;

#define VOTA_SONIDO 1u
#define VOTA_MICRO  2u
static BOOLEAN Voto(ULONG Quien)        /* uno para los dos. bloque 4, codec digital: mantiene encendidos los registros de los pines.  El 3 (macros) este ADSP no lo da, ni lo pide nadie en esta tableta */
{
    ULONG p[3] = { 4, 0x54353030, 0 };
    if (g_Votan) { g_Votan |= Quien; return TRUE; }
    if (!AprPide(SVC_AFE, 0x100F4, 0, p, sizeof(p), "voto")) return FALSE;
    if (!g_Callado || g_Res.Orden != 0x100F5) Log("AFE: voto: %08X (%08X %08X)", g_Res.Orden, g_Res.D[0], g_Res.D[1]);
    if (g_Res.Orden != 0x100F5) return FALSE;
    g_Voto = g_Res.D[0];
    g_Votan = Quien;
    return TRUE;
}
static VOID VotoFuera(ULONG Quien)
{
    ULONG p[2] = { 4, g_Voto };
    if (!(g_Votan & Quien)) return;
    g_Votan &= ~Quien;
    if (!g_Votan) AprHaz(SVC_AFE, 0x100F6, 0, p, sizeof(p), "quitar el voto");
}
static BOOLEAN PinesAbrir(VOID)         /* 6 reloj, 7 canal, 8 y 9 datos: funcion 2, 6 mA, como el DT */
{
    g_Lpi = Mapa(LPI_FIS, 0x13000, PAGE_NOCACHE);
    if (!g_Lpi) return FALSE;
    for (ULONG i = 0; i < 4; i++) { g_LpiAntes[i] = R32(g_Lpi, 0x1000 * (6 + i)); if (!g_Callado) Log("LPI: pin %u antes %08X, valor %X", 6 + i, g_LpiAntes[i], R32(g_Lpi, 0x1000 * (6 + i) + 4)); }
    g_LpiSi = TRUE;
    for (ULONG i = 0; i < 4; i++) {
        W32(g_Lpi, 0x1000 * (6 + i) + 4, 2);
        W32(g_Lpi, 0x1000 * (6 + i), (g_LpiAntes[i] & ~0x3FFu) | (1u << 9) | (2u << 6) | (2u << 2));
        if (!g_Callado) Log("LPI: pin %u ahora %08X", 6 + i, R32(g_Lpi, 0x1000 * (6 + i)));
    }
    return TRUE;
}
static VOID PinesCerrar(VOID)
{
    if (g_LpiSi) for (ULONG i = 0; i < 4; i++) W32(g_Lpi, 0x1000 * (6 + i), (g_LpiAntes[i] & ~0x3FFu) | (2u << 2) | 1);     /* como aud_sleep: a cero */
    g_LpiSi = FALSE;
    if (g_Lpi) { MmUnmapIoSpace(g_Lpi, 0x13000); g_Lpi = NULL; }
}

/* ---------------- flujo ---------------- */
static PUCHAR g_Son; static ULONG g_SonFis, g_SonMapa; static USHORT g_Copp; static BOOLEAN g_FlujoSi, g_CoppSi, g_PcmV2;
volatile LONG g_Gastados; volatile ULONG g_MalGastados;
static LONG g_Dados; static ULONG g_Sig, g_Huecos, g_HuecoMs; static BOOLEAN g_Suena; static LONGLONG g_Desde;

/* ---------------- quien pone el sonido (T500Audio) ---------------- */
typedef struct { PUCHAR Base; ULONG Tam, Off, Cada, Falta; BOOLEAN Corre; ULONG64 Leido; LONGLONG T; T500DSP_AVISO *Aviso; PVOID Ctx; } CLIENTE;
static CLIENTE g_Cli, g_Gra;            /* el que suena y el que graba */
static KSPIN_LOCK g_CliCerrojo; static KEVENT g_Algo; static LONGLONG g_Frec; static volatile BOOLEAN g_Va, g_MicVa;     /* altavoces encendidos; microfono dando sonido */
static LONGLONG Ahora(VOID) { return KeQueryPerformanceCounter(NULL).QuadPart; }

static VOID CliAvanza(CLIENTE *C, LONGLONG T)       /* con el cerrojo */
{
    C->Off = (C->Off + TROZO) % C->Tam; C->Leido += TROZO; C->T = T;
    if (!C->Cada) return;
    if (C->Falta <= TROZO) { C->Falta += C->Cada - TROZO; C->Aviso(C->Ctx); } else C->Falta -= TROZO;
}
static VOID ClienteLee(PUCHAR D)        /* un trozo de lo que haya puesto Windows, o silencio */
{
    KIRQL q;
    KeAcquireSpinLock(&g_CliCerrojo, &q);
    if (g_Cli.Base && g_Cli.Corre && g_Va) {
        ULONG n = min(TROZO, g_Cli.Tam - g_Cli.Off);
        RtlCopyMemory(D, g_Cli.Base + g_Cli.Off, n);
        if (n < TROZO) RtlCopyMemory(D + n, g_Cli.Base, TROZO - n);
        CliAvanza(&g_Cli, Ahora());
    } else RtlZeroMemory(D, TROZO);
    KeReleaseSpinLock(&g_CliCerrojo, q);
}
static VOID ClienteGraba(const UCHAR *D)        /* un trozo grabado, para Windows */
{
    KIRQL q;
    KeAcquireSpinLock(&g_CliCerrojo, &q);
    if (g_Gra.Base && g_Gra.Corre) {
        ULONG n = min(TROZO, g_Gra.Tam - g_Gra.Off);
        RtlCopyMemory(g_Gra.Base + g_Gra.Off, D, n);
        if (n < TROZO) RtlCopyMemory(g_Gra.Base, D + n, TROZO - n);
        CliAvanza(&g_Gra, Ahora());
    }
    KeReleaseSpinLock(&g_CliCerrojo, q);
}
static VOID Finge(CLIENTE *C, BOOLEAN DeVerdad)         /* al ritmo del reloj, para que los programas no se queden esperando */
{
    KIRQL q; const LONGLONG diez = g_Frec / 100, t = Ahora();
    KeAcquireSpinLock(&g_CliCerrojo, &q);
    if (C->Base && C->Corre && !DeVerdad) {
        if (t - C->T > g_Frec) C->T = t - diez;
        while (t - C->T >= diez) {
            if (C == &g_Gra) { ULONG n = min(TROZO, C->Tam - C->Off); RtlZeroMemory(C->Base + C->Off, n); if (n < TROZO) RtlZeroMemory(C->Base, TROZO - n); }
            CliAvanza(C, C->T + diez);
        }
    }
    KeReleaseSpinLock(&g_CliCerrojo, q);
}
static VOID ClienteFinge(VOID) { Finge(&g_Cli, g_Va); Finge(&g_Gra, g_MicVa); }         /* sin altavoces o sin microfono: arrancando, o algo va mal */
static BOOLEAN CliAbrirEn(CLIENTE *C, PUCHAR Base, ULONG Tam, ULONG Cada, T500DSP_AVISO *Aviso, PVOID Ctx)
{
    KIRQL q; BOOLEAN ok = FALSE;
    if (!Base || !Ctx || Tam < 2 * TROZO || Tam % 4 || (Cada && (!Aviso || Cada < TROZO))) return FALSE;
    KeAcquireSpinLock(&g_CliCerrojo, &q);
    if (!C->Base) {
        RtlZeroMemory(C, sizeof(*C));
        C->Base = Base; C->Tam = Tam; C->Cada = C->Falta = Cada; C->Aviso = Aviso; C->Ctx = Ctx; C->T = Ahora();
        ok = TRUE;
    }
    KeReleaseSpinLock(&g_CliCerrojo, q);
    return ok;
}
static VOID CliCerrarEn(CLIENTE *C, PVOID Ctx)
{
    KIRQL q;
    KeAcquireSpinLock(&g_CliCerrojo, &q);
    if (C->Ctx == Ctx) RtlZeroMemory(C, sizeof(*C));
    KeReleaseSpinLock(&g_CliCerrojo, q);
}
static VOID CliMarchaEn(CLIENTE *C, PVOID Ctx, BOOLEAN Si)
{
    KIRQL q;
    KeAcquireSpinLock(&g_CliCerrojo, &q);
    if (C->Ctx == Ctx) { C->Corre = Si; C->T = Ahora() - (C->Leido ? g_Frec / 100 : 0); }       /* al seguir, desde donde se quedo */
    KeReleaseSpinLock(&g_CliCerrojo, q);
    KeSetEvent(&g_Algo, 0, FALSE);
}
static VOID CliAlPrincipioEn(CLIENTE *C, PVOID Ctx)
{
    KIRQL q;
    KeAcquireSpinLock(&g_CliCerrojo, &q);
    if (C->Ctx == Ctx) { C->Off = 0; C->Leido = 0; C->Falta = C->Cada; }
    KeReleaseSpinLock(&g_CliCerrojo, q);
}
static ULONG64 CliPosicionEn(CLIENTE *C, PVOID Ctx)     /* entre trozo y trozo, por el reloj: nunca va hacia atras, ni pasa de lo que hay */
{
    KIRQL q; ULONG64 p = 0;
    KeAcquireSpinLock(&g_CliCerrojo, &q);
    if (C->Ctx == Ctx) {
        p = C->Leido;
        if (C != &g_Gra && C->Corre && p) {     /* lo grabado se ensena de trozo en trozo: todo lo que se dice que hay, esta */
            const LONGLONG n = (Ahora() - C->T) * 48000 / g_Frec * 4; p -= TROZO; p += n < 0 ? 0 : min((ULONG64)n, TROZO); }
    }
    KeReleaseSpinLock(&g_CliCerrojo, q);
    return p;
}
#define LADO(N, C) \
    static BOOLEAN N##Abrir(PUCHAR B, ULONG T, ULONG K, T500DSP_AVISO *A, PVOID X) { return CliAbrirEn(&C, B, T, K, A, X); } \
    static VOID N##Cerrar(PVOID X) { CliCerrarEn(&C, X); } \
    static VOID N##Marcha(PVOID X, BOOLEAN S) { CliMarchaEn(&C, X, S); } \
    static VOID N##AlPrincipio(PVOID X) { CliAlPrincipioEn(&C, X); } \
    static ULONG64 N##Posicion(PVOID X) { return CliPosicionEn(&C, X); }
LADO(Cli, g_Cli)
LADO(Gra, g_Gra)

static BOOLEAN FlujoMandar(ULONG I)     /* el trozo I; no se espera a nada */
{
    ULONG p[8] = { g_SonFis + I * TROZO, FLUJO_SID & 15, g_SonMapa, TROZO, I, 0, 0, 0 };
    ClienteLee(g_Son + I * TROZO);
    Dsb();
    return AprManda(SVC_ASM, 0x10DAB, SESION, SESION, FICHA_TROZO | I, p, sizeof(p));
}

static BOOLEAN FlujoAbrir(VOID)
{
    PHYSICAL_ADDRESS alto, cero; ULONG p[16];
    if (!g_Son) {                       /* una vez, y se queda */
        cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
        g_Son = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(SON_TAM, cero, alto, cero, MmWriteCombined);
        if (!g_Son) { Log("ASM: sin memoria"); return FALSE; }
        g_SonFis = (ULONG)MmGetPhysicalAddress(g_Son).QuadPart;
        RtlZeroMemory(g_Son, SON_TAM);
        Dsb();
    }
    if (!g_SonMapa) {
        p[0] = 3 | (1 << 16); p[1] = 0; p[2] = g_SonFis; p[3] = FLUJO_SID & 15; p[4] = SON_TAM;
        if (!AprPide(SVC_ASM, 0x10D92, 0, p, 20, "ensenar la memoria")) return FALSE;
        Log("ASM: memoria %08X: %08X (%08X %08X)", g_SonFis, g_Res.Orden, g_Res.D[0], g_Res.D[1]);
        if (g_Res.Orden != 0x10D93) return FALSE;
        g_SonMapa = g_Res.D[0];
    }
    p[0] = 0; p[1] = 16 << 16; p[2] = 0x10C68; p[3] = 0x13222;         /* a la matriz, 16 bits, sin efectos, PCM v5 */
    if (!AprHaz(SVC_ASM, 0x10DB3, SESION, p, 16, "abrir el flujo")) {   /* la forma de Samsung, y si no, la de Linux: PCM v2 */
        g_PcmV2 = TRUE; p[3] = 0x10DA5;
        if (!AprHaz(SVC_ASM, 0x10DB3, SESION, p, 16, "abrir el flujo, v2")) return FALSE;
    }
    g_FlujoSi = TRUE;
    p[0] = 0 | (1 << 16); p[1] = PRI_MI2S_RX | 0xFFFF0000; p[2] = 0x10312; p[3] = 2 | (16 << 16); p[4] = 48000; p[5] = 1 | (2 << 8); p[6] = 0;     /* reproducir, sin efectos, izquierda y derecha */
    if (!AprPide(SVC_ADM, 0x10326, PRI_MI2S_RX, p, 28, "abrir la ruta")) return FALSE;
    if (!g_Callado) Log("ADM: ruta: %08X (%08X %08X)", g_Res.Orden, g_Res.D[0], g_Res.D[1]);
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
    g_Gastados = 0; g_MalGastados = 0; g_Dados = 0; g_Sig = 0; g_Huecos = 0; g_Desde = KeQueryPerformanceCounter(NULL).QuadPart; g_Suena = TRUE;
    return TRUE;
}

/* Reponer los trozos gastados.  Hay que llamarla cada menos de 150 ms */
static BOOLEAN FlujoAtender(VOID)
{
    if (!RxTodo() || (Smp2pEstado() & B_FATAL)) return FALSE;
    if (!g_Suena) return TRUE;
    if (g_Dados && g_Dados == g_Gastados) { LARGE_INTEGER f, t = KeQueryPerformanceCounter(&f); g_HuecoMs = (ULONG)((t.QuadPart - g_Desde) * 1000 / f.QuadPart); g_Huecos++; }
    while (g_Dados - g_Gastados < T500DSP_COLA) { if (!FlujoMandar(g_Sig)) return FALSE; g_Sig = (g_Sig + 1) % TROZOS; g_Dados++; }
    return TRUE;
}

static BOOLEAN FlujoEspera(ULONG Ms)    /* esperar sin que se corte el sonido */
{
    LARGE_INTEGER f, t0 = KeQueryPerformanceCounter(&f);
    do { if (!FlujoAtender()) return FALSE; Entretanto(); Espera(1); } while ((ULONG)((KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart) < Ms);
    return TRUE;
}

static BOOLEAN FlujoComprobar(ULONG Ms) /* que se gaste a su ritmo: 48 muestras por milisegundo */
{
    LONG antes; ULONG hechos, ms; LARGE_INTEGER f, t0;
    if (!FlujoEspera(300)) return FALSE;
    antes = g_Gastados; t0 = KeQueryPerformanceCounter(&f);
    if (!FlujoEspera(Ms)) return FALSE;
    ms = (ULONG)((KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart); hechos = (ULONG)(g_Gastados - antes);
    Log("ASM: %u trozos gastados en %u ms (lo justo serian %u), %u con error, %u cortes", hechos, ms, ms * 48 / (TROZO / 4), g_MalGastados, g_Huecos);
    return hechos * 10 > ms * 48 / (TROZO / 4) * 8 && hechos * 10 < ms * 48 / (TROZO / 4) * 12 && !g_MalGastados;
}

static VOID FlujoCerrar(VOID)
{
    g_Suena = FALSE;
    if (g_FlujoSi && AprHaz(SVC_ASM, 0x10BCD, SESION, NULL, 0, "cerrar el flujo")) g_FlujoSi = FALSE;
    if (g_CoppSi) { AprHaz2(SVC_ADM, 0x10327, PRI_MI2S_RX, g_Copp, NULL, 0, "cerrar la ruta"); g_CoppSi = FALSE; }
}
