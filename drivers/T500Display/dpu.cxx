// dpu.cxx - controlador de pantalla (DPU 6.3) del SM-T500: dos imagenes, cambio en el refresco e interrupcion de refresco.
//
// La capa VIG0 lee la imagen de la UEFI (0x5C000000).  Aqui se usan dos imagenes propias: Windows pinta en la que no se ve,
// se apunta la capa a ella y CTL_FLUSH hace que el hardware cambie en el siguiente refresco.  Antes de pintar se espera a que
// el cambio anterior este hecho, asi que nunca se escribe en lo que se esta viendo.
// Las imagenes van en la zona del CDSP (0x51A00000, 30 MB): la UEFI la reserva, Windows no la toca y el CDSP no se arranca.
//
// Modo (HKLM\SOFTWARE\T500Display): 0 = como la muestra de Microsoft; 1 = dos imagenes; 2 = ademas avisa a Windows de cada refresco.
// 3 = como el 2, y a Windows se le dice que el panel es horizontal (2000x1200): Windows compone sin girar y se gira aqui al copiar.
// Referencia (Linux): drivers/gpu/drm/msm/disp/dpu1.  Todo el fichero es memoria no paginable.
#include "BDD.hxx"
#include <intrin.h>

#pragma code_seg()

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
static PCALLBACK_OBJECT g_Pinta;        // \Callback\T500Pinta: avisa al gobernador (T500Plataforma) de que Windows pinta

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
    g_Activo = TRUE;
    T5Log("DPU: dos imagenes en %08X y %08X; interrupciones antes %08X; modo %u", g_Fis[0], g_Fis[1], g_EnAntes, g_Modo);
}

VOID DpuCerrar(VOID)
{
    BOOLEAN vuelto = FALSE;
    if (!g_Activo) return;
    KeWaitForSingleObject(&g_Cerrojo, Executive, KernelMode, FALSE, NULL);
    EsperarCambio();
    for (ULONG i = 0; i < 3 && !vuelto; i++) { Pedir(g_Win); vuelto = EsperarCambio(); }
    g_Activo = FALSE; g_Avisar = FALSE;
    W32(g_B, INTR_EN, 0);
    W32(g_B, INTR_CLR, MAXULONG);
    W32(g_B, INTF_CUENTA, g_CuentaAntes);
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
    if (g_Pinta) { ObDereferenceObject(g_Pinta); g_Pinta = NULL; }
    if (vuelto) Soltar();
    else { g_B = NULL; g_Mdss = NULL; g_Img[0] = g_Img[1] = NULL; }         // la pantalla sigue leyendo de las nuestras: no se sueltan
}

// Pantallazo azul: volver a la imagen que conoce el resto del driver.  A cualquier nivel.
VOID DpuEmergencia(VOID)
{
    if (!g_B) return;
    W32(g_B, INTR_EN, 0);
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

// Rect en coordenadas de la imagen de origen.  90: columna = y, fila = Mh-1-x.  270: columna = Mw-1-y, fila = x.
// Mw x Mh: tamano del modo sin girar.  Sw x Sh: lo que mide el origen; nunca se lee fuera.
// Por bloques de 16 filas de origen: cada escritura son 64 bytes seguidos, lo que agrupa la memoria de destino.
static VOID Copiar(PUCHAR Dst, const UCHAR* Src, LONG Paso, const RECT* R, ULONG Giro, LONG Sw, LONG Sh, LONG Mw, LONG Mh)
{
    LONG x0 = max(R->left, 0), y0 = max(R->top, 0), x1 = min(R->right, Sw), y1 = min(R->bottom, Sh);
    if (x0 >= x1 || y0 >= y1) return;
    if (Giro == D3DKMDT_VPPR_ROTATE90 || Giro == D3DKMDT_VPPR_ROTATE270) {
        for (LONG y = y0; y < y1; ) {
            LONG yf = min((y & ~15) + 16, y1), n = yf - y;
            if (Giro == D3DKMDT_VPPR_ROTATE270) {
                const UCHAR* s = Src + (LONG64)(yf - 1) * Paso;
                PUCHAR d = Dst + (LONG64)x0 * g_Paso + (LONG64)(Mw - yf) * 4;
                for (LONG x = x0; x < x1; x++, d += g_Paso)
                    for (LONG k = 0; k < n; k++) ((ULONG*)d)[k] = *(const ULONG*)(s - (LONG64)k * Paso + (LONG64)x * 4);
            } else {
                const UCHAR* s = Src + (LONG64)y * Paso;
                PUCHAR d = Dst + (LONG64)(Mh - 1 - x0) * g_Paso + (LONG64)y * 4;
                for (LONG x = x0; x < x1; x++, d -= g_Paso)
                    for (LONG k = 0; k < n; k++) ((ULONG*)d)[k] = *(const ULONG*)(s + (LONG64)k * Paso + (LONG64)x * 4);
            }
            y = yf;
        }
    } else if (Giro == D3DKMDT_VPPR_ROTATE180) {
        for (LONG y = y0; y < y1; y++) {
            const ULONG* s = (const ULONG*)(Src + (LONG64)y * Paso);
            ULONG* d = (ULONG*)(Dst + (LONG64)(Mh - 1 - y) * g_Paso);
            for (LONG x = x1 - 1; x >= x0; x--) d[Mw - 1 - x] = s[x];
        }
    } else {
        for (LONG y = y0; y < y1; y++) RtlCopyMemory(Dst + (LONG64)y * g_Paso + (LONG64)x0 * 4, Src + (LONG64)y * Paso + (LONG64)x0 * 4, (SIZE_T)(x1 - x0) * 4);
    }
}

#pragma optimize("", on)

// Cuanto pide Windows en cada imagen: para saber si repinta solo lo que cambia o la pantalla entera.
static VOID Contar(const RECT* R, ULONG N)
{
    g_Rects += N;
    for (ULONG i = 0; i < N; i++) if (R[i].right > R[i].left && R[i].bottom > R[i].top) g_Pix += (ULONG64)(R[i].right - R[i].left) * (R[i].bottom - R[i].top);
}

static ULONG64 Area(const RECT& R) { return (R.right > R.left && R.bottom > R.top) ? (ULONG64)(R.right - R.left) * (R.bottom - R.top) : 0; }

// Junta los trozos que se pisan: al mover una ventana, lo de antes y lo de ahora son casi la misma zona y se copiaba dos veces.
// Dos trozos pasan a ser el rectangulo que los contiene si asi no se copian mas puntos.  Nunca deja nada fuera.
static ULONG Juntar(RECT* R, ULONG N)
{
    for (ULONG i = 0; i < N; ) if (Area(R[i])) i++; else R[i] = R[--N];
    for (ULONG i = 0; i < N; i++)
        for (ULONG j = i + 1; j < N; ) {
            RECT u = { min(R[i].left, R[j].left), min(R[i].top, R[j].top), max(R[i].right, R[j].right), max(R[i].bottom, R[j].bottom) };
            if (Area(u) <= Area(R[i]) + Area(R[j])) { R[i] = u; R[j] = R[--N]; j = i + 1; }
            else j++;
        }
    return N;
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
    ULONG centro = (g_Alto - mh) / 2 * g_Paso + (g_Ancho - mw) / 2 * 4;     // un modo menor va en el centro
    PUCHAR dst;
    const UCHAR* src = (const UCHAR*)P->pSource;
    RECT todo = { 0, 0, sw, sh };

    if (!P->NumMoves && !P->NumDirtyRects && !Entera) return STATUS_SUCCESS;
    if (!src || P->Pitch < sw * 4) { T5Log("DPU: origen raro: paso %d para %dx%d, giro %u", P->Pitch, sw, sh, Giro); return STATUS_SUCCESS; }
    KeWaitForSingleObject(&g_Cerrojo, Executive, KernelMode, FALSE, NULL);
    if (!g_Activo) { KeReleaseMutex(&g_Cerrojo, FALSE); return STATUS_SUCCESS; }
    if (!g_T0) g_T0 = KeQueryInterruptTime();
    if (Entera) g_Todo = 2;
    Fase(0);
    t = KeQueryPerformanceCounter(NULL);
    EsperarCambio();
    g_EsperaUs += Us(t);
    o = g_Ult ^ 1;
    dst = g_Img[o] + centro;
    t = KeQueryPerformanceCounter(NULL);
    // A la imagen que no se ve le falta lo que cambio en la anterior: se copia eso y lo de ahora, todo de la de Windows, que esta entera.
    __try {
        if (g_Todo && ((ULONG)mw != g_Ancho || (ULONG)mh != g_Alto)) RtlZeroMemory(g_Img[o], g_Tam);
        if (g_Todo) Copiar(dst, src, P->Pitch, &todo, Giro, sw, sh, mw, mh);
        else {
            ULONG n = 0;
            if (P->NumMoves + P->NumDirtyRects > MAX_RECT) g_Junta[n++] = todo;
            else {
                for (ULONG i = 0; i < g_NumAnt; i++) g_Junta[n++] = g_Ant[i];
                for (ULONG i = 0; i < P->NumMoves; i++) g_Junta[n++] = P->pMoves[i].DestRect;
                for (ULONG i = 0; i < P->NumDirtyRects; i++) g_Junta[n++] = P->pDirtyRect[i];
                n = Juntar(g_Junta, n);
            }
            for (ULONG i = 0; i < n; i++) Copiar(dst, src, P->Pitch, &g_Junta[i], Giro, sw, sh, mw, mh);
        }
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
        Cambiar(o);
        Fase(1);
        FaseApuntar();
        if (g_Pinta) ExNotifyCallback(g_Pinta, NULL, NULL);
        if (g_Marca) { g_Marca = FALSE; T5Log("Windows vuelve a pintar"); }
    } else T5Log("DPU: fallo al leer la imagen de Windows: %08X", st);
    KeReleaseMutex(&g_Cerrojo, FALSE);
    // Un fallo no se le devuelve a Windows: el 23-dic, tras uno, la pantalla no volvio ni al recuperar el modo.  La siguiente se copia entera.
    return STATUS_SUCCESS;
}
