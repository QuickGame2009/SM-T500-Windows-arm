// dpu.cxx - controlador de pantalla (DPU 6.3) del SM-T500: dos imagenes, cambio en el refresco e interrupcion de refresco.
//
// La capa VIG0 lee la imagen de la UEFI (0x5C000000).  Aqui se usan dos imagenes propias: Windows pinta en la que no se ve,
// se apunta la capa a ella y CTL_FLUSH hace que el hardware cambie en el siguiente refresco.  Antes de pintar se espera a que
// el cambio anterior este hecho, asi que nunca se escribe en lo que se esta viendo.
// Las imagenes van en la zona del CDSP (0x51A00000, 30 MB): la UEFI la reserva, Windows no la toca y el CDSP no se arranca.
//
// Modo (HKLM\SOFTWARE\T500Display, 3 si no esta): 0 = como la muestra de Microsoft; 1 = dos imagenes; 2 = ademas avisa a Windows de cada refresco.
// 3 = como el 2, y a Windows se le dice que el panel es horizontal (2000x1200): Windows compone sin girar y se gira aqui al copiar.
// Con una ventana normal dwm gasta la mitad que en el 2 (39 ms de procesador por imagen en vez de 83).  HimaxSpiTouch cambia los ejes solo.
// Referencia (Linux): drivers/gpu/drm/msm/disp/dpu1.  Todo el fichero es memoria no paginable.
#include "BDD.hxx"
#include <intrin.h>
#include <arm64_neon.h>

#pragma code_seg()

// De ntifs.h, que choca con las cabeceras de la muestra
extern "C" {
NTKERNELAPI VOID KeStackAttachProcess(_Inout_ PVOID Proceso, _Out_ PVOID Estado);
NTKERNELAPI VOID KeUnstackDetachProcess(_In_ PVOID Estado);
}

#define R32(b, o)     READ_REGISTER_ULONG((volatile ULONG*)((b) + (o)))
#define W32(b, o, v)  WRITE_REGISTER_ULONG((volatile ULONG*)((b) + (o)), (v))

// desde 0x05E01000
#define INTR_EN    0x10
#define INTR_ST    0x14
#define INTR_CLR   0x18
#define VSYNC1     (1u << 27)           // refresco de INTF1, el panel
#define CTL_FLUSH  0x1018
#define VIG        0x4000
#define VIG_DIR    (VIG + 0x14)
#define VIG_AHORA  (VIG + 0xA4)         // la que se esta leyendo de verdad

// Escalador de la capa (QSEED3 lite 3.0) y extension de bordes; como dpu_hw_setup_scaler3 y dpu_hw_sspp_setup_pe_config de Linux
#define VIG_SRC    (VIG + 0x00)
#define VIG_OPM    (VIG + 0x38)
#define ESC        (VIG + 0xA00)

#define INTF_CUENTA 0x6A8A8             // contador de fotogramas y lineas de INTF1: 3 = encendido
#define INTF_LINEA  0x6A8B0

#define ZONA_IMG   0x51A00000
#define ENTRE_IMG  0xA00000
#define MAX_RECT   64

BOOLEAN g_Horizontal;
ULONG g_Modo, g_TiemposPanel, g_TiemposMonitor;

static PUCHAR   g_Mdss, g_Img[2];
static volatile PUCHAR g_B;
static ULONG    g_Fis[2], g_Win, g_Pedida, g_EnAntes, g_CuentaAntes, g_Ancho, g_Alto, g_Paso, g_Tam, g_Ult;
static BOOLEAN  g_Marca, g_Activo, g_SinIrq, g_Hecho;
static KMUTEX   g_Cerrojo;
static KEVENT   g_Refresco;
static const DXGKRNL_INTERFACE* g_Dxgk;
static volatile LONG g_Vs, g_Avisos, g_Ajenas;
static volatile BOOLEAN g_Avisar;
static RECT     g_Ant[MAX_RECT], g_Junta[2 * MAX_RECT];
static ULONG    g_NumAnt, g_Todo;
// cuentas
static ULONG    g_Cambios, g_Tarde, g_Hist[5], g_VsAnt, g_N[5], g_Peor[5];
static ULONG64  g_EsperaUs, g_CopiaUs[5];
static ULONG64  g_Pix, g_Rects;
static volatile LONG64 g_VsT;           // cuando fue el ultimo refresco
static ULONG    g_Fase[2][18], g_FaseN; // en que ms del refresco empieza y acaba de pintar Windows (17 = mas de un refresco)
static LONGLONG g_T0;
#define AYUDANTES  3
#define MAX_TIRAS  256
static struct { PUCHAR Dst; const UCHAR* Src; LONG Paso, Sw, Sh, Mw, Mh, Nitidez; ULONG Giro, N; volatile LONG Sig, Mal; PEPROCESS Proc; } g_Tr;
static RECT     g_Tira[MAX_TIRAS];
static ULONG    g_Nitidez = 5, g_NitidezEsc;      // Nitidez: 0-15 al copiar; 101-103 = 0 y realce del propio escalador (pruebas)
static ULONGLONG g_NitidezT;
static KEVENT   g_Ve[AYUDANTES], g_Listo[AYUDANTES];
static PVOID    g_Hilo[AYUDANTES];
static ULONG    g_NumHilos, g_Forma, g_Reparto;    // cuantos ayudantes hay; forma de copiar y cuantos se usan (Calibrar)
static VOID HilosPoner(VOID);
static VOID Calibrar(VOID);
static VOID HilosParar(VOID);
static volatile BOOLEAN g_FinHilos;
static PCALLBACK_OBJECT g_Pinta;        // \Callback\T500Pinta: avisa al gobernador (T500Plataforma) y al tactil de que Windows pinta: 1 = panel vertical, 2 = horizontal nativo

static ULONG Us(LARGE_INTEGER A)
{
    LARGE_INTEGER f, b = KeQueryPerformanceCounter(&f);
    return (ULONG)((b.QuadPart - A.QuadPart) * 1000000 / f.QuadPart);
}

static PUCHAR Mapa(ULONG Fis, ULONG Tam, ULONG Prot)
{
    PHYSICAL_ADDRESS pa;
    pa.QuadPart = Fis;
    return (PUCHAR)MmMapIoSpaceEx(pa, Tam, PAGE_READWRITE | Prot);
}

VOID DpuMarcar(VOID) { g_Marca = TRUE; }
BOOLEAN DpuActiva(VOID) { return g_Activo; }

// Giro que hay que hacer de verdad en el panel, segun el que pide Windows
ULONG DpuGiro(_In_ ULONG Giro)
{
    if (Giro < D3DKMDT_VPPR_IDENTITY || Giro > D3DKMDT_VPPR_ROTATE270) Giro = D3DKMDT_VPPR_IDENTITY;
    return g_Horizontal ? (Giro - 1 + 3) % 4 + 1 : Giro;
}

// Cambia los tamanos entre los del panel (1200x2000) y los que ve Windows (2000x1200).  La memoria ocupa lo mismo.
VOID DpuTumbar(_Inout_ DXGK_DISPLAY_INFORMATION* I)
{
    UINT a = I->Width;
    if (!g_Horizontal) return;
    I->Width = I->Height; I->Height = a; I->Pitch = I->Width * 4;
}

// Lo que cambia Escala, para dejarlo luego como estaba.
static const USHORT g_RegEsc[] = {
    0x00, 0x38, 0x100, 0x104, 0x108, 0x110, 0x114, 0x118, 0x120, 0x124, 0x128,
    0xA10, 0xA14, 0xA18, 0xA1C, 0xA20, 0xA24, 0xA28, 0xA2C, 0xA30, 0xA34, 0xA38, 0xA3C, 0xA40, 0xA44, 0xA48, 0xA60, 0xA90, 0xA94, 0xA98, 0xA9C, 0xA04 };
static ULONG g_AntesEsc[ARRAYSIZE(g_RegEsc)], g_EscAncho, g_EscAlto;

// La capa lee W x H puntos y los amplia a toda la pantalla.  No se nota hasta el siguiente CTL_FLUSH, junto con la direccion.
static VOID Escala(ULONG W, ULONG H)
{
    PUCHAR b = g_B;
    const ULONG realce = g_Nitidez > 100 ? g_Nitidez - 100 : 0;
    if (!b || (W == g_EscAncho && H == g_EscAlto && realce == g_NitidezEsc)) return;
    if (W == g_Ancho && H == g_Alto) for (ULONG i = 0; i < ARRAYSIZE(g_RegEsc); i++) W32(b, VIG + g_RegEsc[i], g_AntesEsc[i]);
    else {
        const ULONG px = (ULONG)(((ULONG64)W << 21) / g_Ancho), py = (ULONG)(((ULONG64)H << 21) / g_Alto), t = (H << 16) | W;
        W32(b, VIG_SRC, t);
        W32(b, VIG_OPM, R32(b, VIG_OPM) | (1u << 31));                  // los bordes, los de aqui
        for (ULONG c = 0; c < 3; c++) { W32(b, VIG + 0x100 + c * 0x10, 0); W32(b, VIG + 0x104 + c * 0x10, 0); W32(b, VIG + 0x108 + c * 0x10, t); }
        W32(b, ESC + 0x60, 0);
        for (ULONG r = 0x90; r <= 0x9C; r += 4) W32(b, ESC + r, 0);     // fase inicial
        W32(b, ESC + 0x10, px); W32(b, ESC + 0x14, py); W32(b, ESC + 0x18, px); W32(b, ESC + 0x1C, py);
        W32(b, ESC + 0x20, 0x02040204);                                 // precarga: 4 puntos y 2 lineas
        W32(b, ESC + 0x40, t); W32(b, ESC + 0x44, t); W32(b, ESC + 0x48, (g_Alto << 16) | g_Ancho);
        if (realce) {                   // detail enhancer: los valores son una suposicion, sin documentar (curva recta y = x)
            const ULONG uno = 1u << 7, fuerza = realce == 1 ? 32 : realce == 2 ? 96 : 224;
            W32(b, ESC + 0x24, fuerza << 16);                       // solo al contenido, no al ruido
            W32(b, ESC + 0x28, (4u << 9) | (7u << 13) | (7u << 16));
            W32(b, ESC + 0x2C, 1023u << 16);
            W32(b, ESC + 0x30, 1023u << 16);
            W32(b, ESC + 0x34, 0);
            W32(b, ESC + 0x38, uno | (uno << 10) | (uno << 20));
            W32(b, ESC + 0x3C, 0);
        }
        W32(b, ESC + 0x04, 1 | (realce ? 1u << 8 : 0) | (3u << 16) | (1u << 10) | (1u << 14) | (1u << 29) | (1u << 31));    // encendido, bilineal, con alfa, 8 bits
    }
    g_EscAncho = W; g_EscAlto = H; g_NitidezEsc = realce;
    T5Log("DPU: la capa lee %ux%u para una pantalla de %ux%u", W, H, g_Ancho, g_Alto);
}

static BOOLEAN Cogida(VOID) { return R32(g_B, VIG_AHORA) == g_Pedida; }

static VOID Pedir(ULONG Fis)
{
    __dsb(_ARM64_BARRIER_SY);           // que lo pintado haya llegado a la RAM
    g_Pedida = Fis;
    W32(g_B, VIG_DIR, Fis);
    __dsb(_ARM64_BARRIER_SY);
    W32(g_B, CTL_FLUSH, 1);             // solo VIG0
}

// Espera a que la pantalla este usando la ultima pedida.  Como mucho unos 80 ms.
static BOOLEAN EsperarCambio(VOID)
{
    LARGE_INTEGER t;
    LONG v = g_Vs;
    if (Cogida()) return TRUE;
    if (!g_SinIrq) {
        for (ULONG i = 0; i < 4; i++) {
            KeClearEvent(&g_Refresco);
            if (Cogida()) return TRUE;
            t.QuadPart = -200000;       // 20 ms
            KeWaitForSingleObject(&g_Refresco, Executive, KernelMode, FALSE, &t);
            for (ULONG j = 0; j < 10; j++) { if (Cogida()) return TRUE; KeStallExecutionProcessor(20); }
        }
        if (g_Vs == v) { g_SinIrq = TRUE; T5Log("DPU: no llegan interrupciones de refresco; se espera mirando"); }
    }
    for (ULONG i = 0; i < 800; i++) { if (Cogida()) return TRUE; KeStallExecutionProcessor(50); }
    g_Tarde++;
    return FALSE;
}

static BOOLEAN HayRelojes(VOID)
{
    PUCHAR d = Mapa(0x05F00000, 0x4000, PAGE_NOCACHE);      // DISPCC: siempre contesta
    ULONG g, a, m;
    if (!d) return FALSE;
    g = R32(d, 0x3000); a = R32(d, 0x2044); m = R32(d, 0x2008);
    MmUnmapIoSpace(d, 0x4000);
    if (!(g >> 31) || !(a & 1) || !(m & 1)) { T5Log("DPU: sin alimentacion o reloj (%08X %08X %08X)", g, a, m); return FALSE; }
    return TRUE;
}

static VOID Soltar(VOID)
{
    LARGE_INTEGER t;
    g_B = NULL;
    t.QuadPart = -500000; KeDelayExecutionThread(KernelMode, FALSE, &t);     // por si una interrupcion estaba a medias
    for (ULONG i = 0; i < 2; i++) if (g_Img[i]) { MmUnmapIoSpace(g_Img[i], g_Tam); g_Img[i] = NULL; }
    if (g_Mdss) { MmUnmapIoSpace(g_Mdss, 0x72000); g_Mdss = NULL; }
}

VOID DpuAbrir(_In_ const DXGKRNL_INTERFACE* Dxgk, _In_ const DXGK_DISPLAY_INFORMATION* Info)
{
    PUCHAR b;
    if (g_Activo) return;
    g_Horizontal = FALSE;
    if (!g_Modo) return;
    if (!g_Hecho) { KeInitializeMutex(&g_Cerrojo, 0); KeInitializeEvent(&g_Refresco, SynchronizationEvent, FALSE); g_Hecho = TRUE; }
    g_Dxgk = Dxgk; g_Win = Info->PhysicAddress.LowPart; g_Ancho = Info->Width; g_Alto = Info->Height; g_Paso = Info->Pitch; g_Tam = g_Paso * g_Alto;
    g_Vs = g_Avisos = g_Ajenas = 0; g_NumAnt = 0; g_Todo = 2; g_Ult = 1; g_SinIrq = FALSE;
    g_Cambios = g_Tarde = g_VsAnt = 0; g_EsperaUs = 0; g_T0 = 0;
    RtlZeroMemory(g_Hist, sizeof(g_Hist)); RtlZeroMemory(g_N, sizeof(g_N)); RtlZeroMemory(g_Peor, sizeof(g_Peor)); RtlZeroMemory(g_CopiaUs, sizeof(g_CopiaUs)); g_Pix = g_Rects = 0;
    if (g_Tam > ENTRE_IMG || !HayRelojes()) return;
    g_Mdss = Mapa(0x05E00000, 0x72000, PAGE_NOCACHE);
    if (!g_Mdss) return;
    b = g_Mdss + 0x1000;
    if (R32(b, VIG) != ((g_Alto << 16) | g_Ancho) || (R32(b, VIG + 0x24) & 0xFFFF) != g_Paso || R32(b, VIG + 0x30) != 0x000237FF || R32(b, VIG_AHORA) != g_Win) {
        T5Log("DPU: la capa no esta como se esperaba (%08X, %08X, %08X, %08X): sin doble imagen", R32(b, VIG), R32(b, VIG + 0x24), R32(b, VIG + 0x30), R32(b, VIG_AHORA));
        Soltar(); return;
    }
    for (ULONG i = 0; i < 2; i++) {
        g_Fis[i] = ZONA_IMG + i * ENTRE_IMG;
        g_Img[i] = Mapa(g_Fis[i], g_Tam, PAGE_WRITECOMBINE);
        if (!g_Img[i]) { T5Log("DPU: no se puede mapear %08X", g_Fis[i]); Soltar(); return; }
        RtlZeroMemory(g_Img[i], g_Tam);
    }
    g_Pedida = g_Win;
    for (ULONG i = 0; i < ARRAYSIZE(g_RegEsc); i++) g_AntesEsc[i] = R32(b, VIG + g_RegEsc[i]);
    g_EscAncho = g_Ancho; g_EscAlto = g_Alto;
    T5Log("DPU: escalador %08X, modo %08X; capa %08X, bordes %08X %08X %08X", R32(b, ESC), R32(b, ESC + 4), R32(b, VIG_OPM), R32(b, VIG + 0x100), R32(b, VIG + 0x104), R32(b, VIG + 0x108));
    g_EnAntes = R32(b, INTR_EN);
    g_CuentaAntes = R32(b, INTF_CUENTA);
    W32(b, INTF_CUENTA, 3);
    W32(b, INTR_EN, 0);
    W32(b, INTR_CLR, MAXULONG);
    g_B = b;
    __dsb(_ARM64_BARRIER_SY);
    W32(b, INTR_EN, VSYNC1);
    if (!g_Pinta) {
        UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\Callback\\T500Pinta");
        OBJECT_ATTRIBUTES oa;
        InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_PERMANENT, NULL, NULL);
        if (!NT_SUCCESS(ExCreateCallback(&g_Pinta, &oa, TRUE, TRUE))) g_Pinta = NULL;
    }
    g_Horizontal = g_Modo == 3;
    HilosPoner();
    Calibrar();
    g_Activo = TRUE;
    T5Log("DPU: dos imagenes en %08X y %08X; interrupciones antes %08X; modo %u", g_Fis[0], g_Fis[1], g_EnAntes, g_Modo);
}

VOID DpuCerrar(VOID)
{
    BOOLEAN vuelto = FALSE;
    if (!g_Activo) return;
    KeWaitForSingleObject(&g_Cerrojo, Executive, KernelMode, FALSE, NULL);
    EsperarCambio();
    Escala(g_Ancho, g_Alto);
    for (ULONG i = 0; i < 3 && !vuelto; i++) { Pedir(g_Win); vuelto = EsperarCambio(); }
    g_Activo = FALSE; g_Avisar = FALSE;
    W32(g_B, INTR_EN, 0);
    W32(g_B, INTR_CLR, MAXULONG);
    W32(g_B, INTF_CUENTA, g_CuentaAntes);
    HilosParar();
    KeReleaseMutex(&g_Cerrojo, FALSE);
    T5Log("DPU: vuelta a la imagen de Windows: %s", vuelto ? "bien" : "NO");
    if (g_T0) {
        ULONG ms = (ULONG)((KeQueryInterruptTime() - g_T0) / 10000);
        T5Log("DPU: %u cambios en %u ms; %u refrescos por interrupcion, %u avisados a Windows, %u ajenas; cambios perdidos %u", g_Cambios, ms, g_Vs, g_Avisos, g_Ajenas, g_Tarde);
        T5Log("DPU: refrescos entre cambios: 1: %u, 2: %u, 3: %u, 4 o mas: %u, mismo: %u; espera media %u us", g_Hist[1], g_Hist[2], g_Hist[3], g_Hist[4], g_Hist[0],
              g_Cambios ? (ULONG)(g_EsperaUs / g_Cambios) : 0);
        if (g_Cambios) T5Log("DPU: Windows cambia de media %u miles de puntos por imagen (la pantalla son %u), en %u.%u trozos",
              (ULONG)(g_Pix / 1000 / g_Cambios), g_Ancho * g_Alto / 1000, (ULONG)(g_Rects / g_Cambios), (ULONG)(g_Rects * 10 / g_Cambios % 10));
        for (ULONG r = 0; r < 5; r++) if (g_N[r]) T5Log("DPU: giro %u: %u veces, copiar %u us de media, %u la peor", r, g_N[r], (ULONG)(g_CopiaUs[r] / g_N[r]), g_Peor[r]);
    }
    if (g_Pinta) { ExNotifyCallback(g_Pinta, (PVOID)1, NULL); ObDereferenceObject(g_Pinta); g_Pinta = NULL; }
    if (vuelto) Soltar();
    else { g_B = NULL; g_Mdss = NULL; g_Img[0] = g_Img[1] = NULL; }         // la pantalla sigue leyendo de las nuestras: no se sueltan
}

// Pantallazo azul: volver a la imagen que conoce el resto del driver.  A cualquier nivel.
VOID DpuEmergencia(VOID)
{
    if (!g_B) return;
    W32(g_B, INTR_EN, 0);
    Escala(g_Ancho, g_Alto);
    Pedir(g_Win);
    g_Activo = FALSE;
}

BOOLEAN DpuInterrupcion(VOID)
{
    PUCHAR b = g_B;
    ULONG s;
    if (!b) return FALSE;
    s = R32(b, INTR_ST) & R32(b, INTR_EN);
    if (!s) { g_Ajenas++; return FALSE; }
    W32(b, INTR_CLR, s);
    (VOID)R32(b, INTR_ST);              // que el borrado llegue antes de salir
    if (s & VSYNC1) {
        InterlockedIncrement(&g_Vs);
        g_VsT = KeQueryPerformanceCounter(NULL).QuadPart;
        if (g_Avisar) {
            DXGKARGCB_NOTIFY_INTERRUPT_DATA d = {};
            d.InterruptType = DXGK_INTERRUPT_DISPLAYONLY_VSYNC;
            d.DisplayOnlyVsync.VidPnTargetId = 0;
            g_Avisos++;
            g_Dxgk->DxgkCbNotifyInterrupt(g_Dxgk->DeviceHandle, &d);
        }
        g_Dxgk->DxgkCbQueueDpc(g_Dxgk->DeviceHandle);
    }
    return TRUE;
}

VOID DpuLinea(_Inout_ DXGKARG_GETSCANLINE* P)
{
    PUCHAR b = g_B;
    ULONG l = b ? R32(b, INTF_LINEA) & 0xFFFF : 0;
    P->InVerticalBlank = l >= g_Alto;
    P->ScanLine = l >= g_Alto ? MAXULONG : l;
}

VOID DpuDpc(VOID) { if (g_Hecho) KeSetEvent(&g_Refresco, IO_VIDEO_INCREMENT, FALSE); }

VOID DpuAvisar(_In_ BOOLEAN Si)
{
    static LONG n;
    g_Avisar = Si;
    if (n < 2) { n++; T5Log("Windows %s avisos de refresco", Si ? "pide" : "deja de pedir"); }
}

// Se compila en Debug: aqui si hace falta que el compilador optimice.
#pragma optimize("gt", on)

#include "copia.h"

// Reparto de la copia entre el hilo de Windows y tres ayudantes en los nucleos rapidos.  dwm no empieza la imagen siguiente hasta
// que acaba la copia, y si pasa de medio refresco (8,3 ms) pierde uno entero: cada milisegundo cuenta (medido el 23-dic con ETW).
static VOID Trabajar(VOID)
{
    ULONG i;
    while ((i = (ULONG)InterlockedIncrement(&g_Tr.Sig) - 1) < g_Tr.N)
        if (g_Tr.Nitidez) CopiarN(g_Tr.Dst, g_Paso, g_Tr.Src, g_Tr.Paso, &g_Tira[i], g_Tr.Giro == D3DKMDT_VPPR_ROTATE270, g_Tr.Sw, g_Tr.Sh, g_Tr.Mw, g_Tr.Mh, g_Tr.Nitidez);
        else Copiar(g_Forma, g_Tr.Dst, g_Paso, g_Tr.Src, g_Tr.Paso, &g_Tira[i], g_Tr.Giro, g_Tr.Sw, g_Tr.Sh, g_Tr.Mw, g_Tr.Mh);
    __dsb(_ARM64_BARRIER_SY);           // que lo escrito por este nucleo haya llegado a la RAM
}

#pragma optimize("", on)

// Cuanto pide Windows en cada imagen: para saber si repinta solo lo que cambia o la pantalla entera.
static VOID Contar(const RECT* R, ULONG N)
{
    g_Rects += N;
    for (ULONG i = 0; i < N; i++) if (R[i].right > R[i].left && R[i].bottom > R[i].top) g_Pix += (ULONG64)(R[i].right - R[i].left) * (R[i].bottom - R[i].top);
}

static KSTART_ROUTINE Ayudante;
static VOID Ayudante(PVOID Ctx)
{
    ULONG n = (ULONG)(ULONG_PTR)Ctx;
    GROUP_AFFINITY a = {}, v;
    a.Mask = 0xF0;
    KeSetSystemGroupAffinityThread(&a, &v);
    KeSetPriorityThread(KeGetCurrentThread(), LOW_REALTIME_PRIORITY + 2);
    for (;;) {
        KeWaitForSingleObject(&g_Ve[n], Executive, KernelMode, FALSE, NULL);
        if (g_FinHilos) break;
        ULONG64 e[16];                  // KAPC_STATE, con sitio de sobra
        BOOLEAN otro = g_Tr.Proc != PsGetCurrentProcess();
        if (otro) KeStackAttachProcess(g_Tr.Proc, e);
        __try { Trabajar(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_Tr.Mal = (LONG)GetExceptionCode(); }
        if (otro) KeUnstackDetachProcess(e);
        KeSetEvent(&g_Listo[n], IO_NO_INCREMENT, FALSE);
    }
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static VOID HilosParar(VOID)
{
    g_FinHilos = TRUE;
    for (ULONG i = 0; i < g_NumHilos; i++) {
        KeSetEvent(&g_Ve[i], IO_NO_INCREMENT, FALSE);
        KeWaitForSingleObject(g_Hilo[i], Executive, KernelMode, FALSE, NULL);
        ObDereferenceObject(g_Hilo[i]);
    }
    g_NumHilos = 0;
}

static VOID HilosPoner(VOID)
{
    ULONG n = AYUDANTES;
    g_FinHilos = FALSE;
    for (g_NumHilos = 0; g_NumHilos < n; g_NumHilos++) {
        HANDLE h;
        OBJECT_ATTRIBUTES oa;
        NTSTATUS st;
        KeInitializeEvent(&g_Ve[g_NumHilos], SynchronizationEvent, FALSE);
        KeInitializeEvent(&g_Listo[g_NumHilos], SynchronizationEvent, FALSE);
        InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
        if (!NT_SUCCESS(PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, Ayudante, (PVOID)(ULONG_PTR)g_NumHilos))) break;
        st = ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, &g_Hilo[g_NumHilos], NULL);
        if (!NT_SUCCESS(st)) {          // sin su objeto no se le puede esperar luego: que acabe ya
            g_FinHilos = TRUE;
            KeSetEvent(&g_Ve[g_NumHilos], IO_NO_INCREMENT, FALSE);
            LARGE_INTEGER un;
            un.QuadPart = -500000;      // 50 ms
            KeDelayExecutionThread(KernelMode, FALSE, &un);
            ZwClose(h);
            HilosParar();
            return;
        }
        ZwClose(h);
    }
}

// Con g_Cerrojo cogido.  Si un ayudante no puede leer la imagen de Windows, lo hace todo este hilo y ya no se vuelve a repartir.
static NTSTATUS CopiarTodo(ULONG64 Puntos)
{
    NTSTATUS st = STATUS_SUCCESS;
    PVOID ev[AYUDANTES];
    ULONG h = Puntos >= 60000 ? min(g_Reparto, g_NumHilos) : 0;
    g_Tr.Sig = 0; g_Tr.Mal = 0; g_Tr.Proc = PsGetCurrentProcess();
    KeMemoryBarrier();
    for (ULONG i = 0; i < h; i++) { ev[i] = &g_Listo[i]; KeSetEvent(&g_Ve[i], IO_NO_INCREMENT, FALSE); }
    __try { Trabajar(); } __except (EXCEPTION_EXECUTE_HANDLER) { st = GetExceptionCode(); }
    if (h) KeWaitForMultipleObjects(h, ev, WaitAll, Executive, KernelMode, FALSE, NULL, NULL);
    if (g_Tr.Mal && NT_SUCCESS(st)) {
        T5Log("DPU: un ayudante no puede leer la imagen de Windows (%08X): se copia con un solo hilo", g_Tr.Mal);
        HilosParar();
        g_Tr.Sig = 0;
        __try { Trabajar(); } __except (EXCEPTION_EXECUTE_HANDLER) { st = GetExceptionCode(); }
    }
    return st;
}

// Que forma de copiar y cuantos nucleos van mejor no se puede saber sin medirlo: el 23-dic, repartir entre cuatro tardo el doble que uno solo.
// Se prueba al abrir, girando una zona como la de una ventana hacia una imagen que aun no se ve.
static VOID Calibrar(VOID)
{
    const LONG w = 1024, h = 832, paso = 2000 * 4;
    PUCHAR s = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, (SIZE_T)paso * h, 'pC5T');
    ULONG us[3][3], mejor = MAXULONG, fijaF = T5Prueba(L"Forma", 99), fijaH = T5Prueba(L"Hilos", 99);
    RECT z = { 0, 0, w, h };
    static const ULONG hilos[3] = { 0, 1, 3 };
    g_Forma = 0; g_Reparto = 0; g_Tr.Nitidez = 0;
    if (!s) { T5Log("DPU: sin memoria para medir la copia: un nucleo"); return; }
    g_Tr.Dst = g_Img[0]; g_Tr.Src = s; g_Tr.Paso = paso; g_Tr.Giro = D3DKMDT_VPPR_ROTATE270; g_Tr.Sw = 2000; g_Tr.Sh = h; g_Tr.Mw = 1200; g_Tr.Mh = 2000;
    g_Tr.N = Tiras(&z, 1, g_Tira, MAX_TIRAS, 2000, h, 0);
    if (g_Ancho == 1200 && g_Alto == 2000) {
        ULONG bf = 0, bh = 0;
        for (ULONG f = 0; f < 3; f++)
            for (ULONG k = 0; k < 3; k++) {
                g_Forma = f; g_Reparto = hilos[k]; us[f][k] = MAXULONG;
                for (ULONG i = 0; i < 4; i++) {
                    RtlFillMemory(s, (SIZE_T)paso * h, (UCHAR)i);       // como si dwm lo acabara de pintar
                    LARGE_INTEGER t = KeQueryPerformanceCounter(NULL);
                    CopiarTodo((ULONG64)w * h);
                    ULONG u = Us(t);
                    if (u < us[f][k]) us[f][k] = u;
                }
                if (us[f][k] < mejor) { mejor = us[f][k]; bf = f; bh = hilos[k]; }
            }
        g_Forma = fijaF < 3 ? fijaF : bf; g_Reparto = fijaH <= AYUDANTES ? fijaH : bh;
        T5Log("DPU: copiar %dx%d girando con 1, 2 y 4 nucleos (us): punto a punto %u %u %u; NEON 16 %u %u %u; NEON 64 %u %u %u -> forma %u, %u ayudantes",
              w, h, us[0][0], us[0][1], us[0][2], us[1][0], us[1][1], us[1][2], us[2][0], us[2][1], us[2][2], g_Forma, g_Reparto);
    }
    ExFreePoolWithTag(s, 'pC5T');
    for (ULONG i = 0; i < 2; i++) RtlZeroMemory(g_Img[i], g_Tam);
}

static VOID Cambiar(ULONG o)
{
    ULONG v = (ULONG)g_Vs, d = v - g_VsAnt;
    Pedir(g_Fis[o]);
    g_Ult = o;
    if (g_Cambios++) g_Hist[min(d, 4u)]++;
    g_VsAnt = v;
}

static VOID Fase(ULONG Cual)
{
    LARGE_INTEGER v;
    v.QuadPart = g_VsT;
    if (v.QuadPart) g_Fase[Cual][min(Us(v) / 1000, 17u)]++;
}

// Cada 300 imagenes, a que altura del refresco llegan: "empieza" desde el refresco que Windows esta atendiendo.
static VOID FaseApuntar(VOID)
{
    if (++g_FaseN < 300) return;
    if (!T5Prueba(L"Medir", 0)) { RtlZeroMemory(g_Fase, sizeof(g_Fase)); g_FaseN = 0; return; }
    for (ULONG c = 0; c < 2; c++) {
        const ULONG* f = g_Fase[c];
        T5Log("DPU: 300 imagenes, %s en el ms 0..17: %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u", c ? "acaba  " : "empieza",
              f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11], f[12], f[13], f[14], f[15], f[16], f[17]);
    }
    RtlZeroMemory(g_Fase, sizeof(g_Fase));
    g_FaseN = 0;
}

VOID DpuNegro(VOID)
{
    if (!g_Activo) return;
    KeWaitForSingleObject(&g_Cerrojo, Executive, KernelMode, FALSE, NULL);
    if (g_Activo) {
        ULONG o = g_Ult ^ 1;
        EsperarCambio();
        RtlZeroMemory(g_Img[o], g_Tam);
        Cambiar(o);
        g_Todo = 2;
    }
    KeReleaseMutex(&g_Cerrojo, FALSE);
}

NTSTATUS DpuPintar(_In_ CONST DXGKARG_PRESENT_DISPLAYONLY* P, _In_ ULONG Giro, _In_ BOOLEAN Entera, _In_ ULONG ModoAncho, _In_ ULONG ModoAlto)
{
    NTSTATUS st = STATUS_SUCCESS;
    LARGE_INTEGER t;
    ULONG o, us, r;
    Giro = DpuGiro(Giro);
    if (g_Horizontal) { ULONG a = ModoAncho; ModoAncho = ModoAlto; ModoAlto = a; }
    r = Giro;
    BOOLEAN lado = Giro == D3DKMDT_VPPR_ROTATE90 || Giro == D3DKMDT_VPPR_ROTATE270;
    LONG mw = min(ModoAncho, g_Ancho), mh = min(ModoAlto, g_Alto), sw = lado ? mh : mw, sh = lado ? mw : mh;
    PUCHAR dst;
    const UCHAR* src = (const UCHAR*)P->pSource;
    RECT todo = { 0, 0, sw, sh };

    if (!P->NumMoves && !P->NumDirtyRects && !Entera) return STATUS_SUCCESS;
    if (!src || P->Pitch < sw * 4) { T5Log("DPU: origen raro: paso %d para %dx%d, giro %u", P->Pitch, sw, sh, Giro); return STATUS_SUCCESS; }
    KeWaitForSingleObject(&g_Cerrojo, Executive, KernelMode, FALSE, NULL);
    if (!g_Activo) { KeReleaseMutex(&g_Cerrojo, FALSE); return STATUS_SUCCESS; }
    if (!g_T0) g_T0 = KeQueryInterruptTime();
    if (Entera) g_Todo = 2;
    if (KeQueryInterruptTime() - g_NitidezT > 5000000) {        // cada medio segundo como mucho, por si se cambia en el registro
        ULONG v = T5Prueba(L"Nitidez", 5);
        g_NitidezT = KeQueryInterruptTime();
        if (v != g_Nitidez) { g_Nitidez = v; g_Todo = 2; T5Log("nitidez %u", v); }
    }
    Fase(0);
    t = KeQueryPerformanceCounter(NULL);
    EsperarCambio();
    g_EsperaUs += Us(t);
    o = g_Ult ^ 1;
    dst = g_Img[o];                     // un modo menor va en la esquina: el escalador lo amplia
    t = KeQueryPerformanceCounter(NULL);
    // A la imagen que no se ve le falta lo que cambio en la anterior: se copia eso y lo de ahora, todo de la de Windows, que esta entera.
    __try {
        ULONG n = 0;
        ULONG64 puntos = 0;
        if (g_Todo || P->NumMoves + P->NumDirtyRects > MAX_RECT) g_Junta[n++] = todo;
        else {
            for (ULONG i = 0; i < g_NumAnt; i++) g_Junta[n++] = g_Ant[i];
            for (ULONG i = 0; i < P->NumMoves; i++) g_Junta[n++] = P->pMoves[i].DestRect;
            for (ULONG i = 0; i < P->NumDirtyRects; i++) g_Junta[n++] = P->pDirtyRect[i];
            n = Juntar(g_Junta, n);
        }
        for (ULONG i = 0; i < n; i++) puntos += Area(g_Junta[i]);
        g_Tr.Nitidez = lado && ((ULONG)mw != g_Ancho || (ULONG)mh != g_Alto) && g_Nitidez <= 15 ? (LONG)g_Nitidez : 0;
        g_Tr.Dst = dst; g_Tr.Src = src; g_Tr.Paso = P->Pitch; g_Tr.Giro = Giro; g_Tr.Sw = sw; g_Tr.Sh = sh; g_Tr.Mw = mw; g_Tr.Mh = mh;
        g_Tr.N = Tiras(g_Junta, n, g_Tira, MAX_TIRAS, sw, sh, g_Tr.Nitidez ? 1 : 0);
        st = CopiarTodo(puntos);
        if (!NT_SUCCESS(st)) g_Todo = 3;        // la siguiente, entera
        if (P->NumMoves + P->NumDirtyRects > MAX_RECT) { g_Ant[0] = todo; g_NumAnt = 1; }
        else {
            g_NumAnt = 0;
            for (ULONG i = 0; i < P->NumMoves; i++) g_Ant[g_NumAnt++] = P->pMoves[i].DestRect;
            for (ULONG i = 0; i < P->NumDirtyRects; i++) g_Ant[g_NumAnt++] = P->pDirtyRect[i];
        }
        if (g_Todo) g_Todo--;
        Contar(P->pDirtyRect, P->NumDirtyRects);
        for (ULONG i = 0; i < P->NumMoves; i++) Contar(&P->pMoves[i].DestRect, 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        st = GetExceptionCode();
        g_Todo = 2;
    }
    if (NT_SUCCESS(st)) {
        us = Us(t);
        g_N[r]++; g_CopiaUs[r] += us; if (us > g_Peor[r]) g_Peor[r] = us;
        Escala(mw, mh);
        Cambiar(o);
        Fase(1);
        FaseApuntar();
        if (g_Pinta) ExNotifyCallback(g_Pinta, (PVOID)(ULONG_PTR)(g_Horizontal ? 2 : 1), NULL);
        if (g_Marca) { g_Marca = FALSE; T5Log("Windows vuelve a pintar"); }
    } else T5Log("DPU: fallo al leer la imagen de Windows: %08X", st);
    KeReleaseMutex(&g_Cerrojo, FALSE);
    // Un fallo no se le devuelve a Windows: el 23-dic, tras uno, la pantalla no volvio ni al recuperar el modo.  La siguiente se copia entera.
    return STATUS_SUCCESS;
}
