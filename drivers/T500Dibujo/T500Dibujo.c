/* T500Dibujo - la Adreno 610 del SM-T500 como tarjeta grafica de Windows que solo dibuja (WDDM 1.3 "render only", sin pantalla).
 *
 * Es la primera fase del driver de pantalla completo: T500Display sigue llevando la pantalla.  Quien dibuja de verdad es la DLL de Direct3D
 * (Mesa, T500D3D.dll), que manda los trabajos a T500Gpu; este driver le da a Windows lo que pide para reconocer la tarjeta: memoria por
 * apertura, contextos y una cola que da por acabado cada paquete en orden.
 * Los pasos siguen el ejemplo render-only-sample de Microsoft (licencia MIT, graphics-driver-samples).
 */
#define DXGKDDI_INTERFACE_VERSION 0x4002        /* WDDM 1.3: que las estructuras tengan el tamano de esa version */
#include <ntddk.h>
#pragma warning(push)
#pragma warning(disable: 4115 4201 4214 4200)
#include <windef.h>
#include <winerror.h>
#include <wingdi.h>
#include <winddi.h>
#include <ntddvdeo.h>
#include <d3dkmddi.h>
#include <d3dkmthk.h>
#include <ntstrsafe.h>
#include <dispmprt.h>
#pragma warning(pop)
#pragma warning(disable: 4201)
#ifdef T500_COMPLETA                    /* dentro de T500Display (completa.c): la tarjeta entera, con la pantalla */
#define T500_LOG L"\\SystemRoot\\T500Completa.log"
#else
#define T500_LOG L"\\SystemRoot\\T500Dibujo.log"
#endif
#define T500_LOG_OPC FILE_WRITE_THROUGH
#include "../common/t500log.h"
#include "../common/t500gpu.h"
#include "../common/t500dibujo.h"

C_ASSERT(DXGKDDI_INTERFACE_VERSION == DXGKDDI_INTERFACE_VERSION_WDDM1_3);
#define TAG   'biDT'
#define MAGIA T500D_MAGIA
#define APERTURA (512ull << 20)
#define TROZO 4096                      /* paquete de ordenes */
#define COLA  128

#define PRIVADO  32768                  /* lo que acompana a un paquete de memoria: las paginas que se ponen */
#define PRIVADO_P 4096                  /* y a uno de presentar */
typedef struct { T500D_MEM; LIST_ENTRY L; ULONG Pag, Puesta;      /* Pag, Puesta: donde esta en la apertura y cuantas paginas tiene puestas */ T500GPU_K K; PUCHAR Va; BOOLEAN Mirado; ULONG64 Dir; volatile ULONG Trabajo; BOOLEAN DeDwm, Cache; } DATOS;      /* K, Va: sus paginas, si las tiene T500Gpu */
/* lo que se hace de verdad, en orden, cuando le toca al paquete */
enum { O_COPIA = 1, O_COLOR, O_PAGINAS, O_FUERA };
typedef struct {
    ULONG Magia, Tam, Tipo, N;          /* N: rectangulos o paginas, detras */
    DATOS *De, *A;
    ULONG64 DirDe, DirA;                /* en la apertura, si no son de T500Gpu */
    RECT RDe, RA;
    ULONG Color, Pag;
} ORDEN;
typedef T500D_INFO INFO;
typedef struct { UINT Valla; BOOLEAN Expulsar; const UCHAR *Datos; UINT Tam; } ENTRADA;
typedef struct {
    DXGKRNL_INTERFACE K;
    PDEVICE_OBJECT Pdo;
    PETHREAD Hilo;
    KEVENT Hay;
    KSPIN_LOCK Candado;
    ENTRADA Cola[COLA];
    ULONG Mete, Saca;
    BOOLEAN Fin, Marcha;
    UINT Ultima, Mandada;
    volatile LONG Lineas, Trabajos;
    DXGKARGCB_NOTIFY_INTERRUPT_DATA Aviso;
} TARJETA;
typedef struct { TARJETA *T; HANDLE Rt; } APARATO;

#ifdef T500_COMPLETA
static TARJETA g_T;
#define TJ(x) ((void)(x), &g_T)
#else
#define TJ(x) ((TARJETA *)(x))
#endif
static LONG g_Lineas;
#define DI(...) do { if (KeGetCurrentIrql() == PASSIVE_LEVEL && InterlockedIncrement(&g_Lineas) < 12000) Log(__VA_ARGS__); } while (0)
/* una por cada imagen de Windows: solo las primeras.  Cada linea abre y escribe el archivo, y al cambiar una ventana de tamano salian tres cada vez, en el hilo del programa */
static LONG g_LineasMem;
#define DIM(...) do { if (g_LineasMem < 90 && InterlockedIncrement(&g_LineasMem) <= 90) DI(__VA_ARGS__); } while (0)
static PVOID Pide(SIZE_T n) { PVOID p = ExAllocatePoolWithTag(NonPagedPoolNx, n, TAG); if (p) RtlZeroMemory(p, n); return p; }

#include "mueve.h"

/* ---- la cola: un hilo da por hechos los paquetes, en orden ---- */
static BOOLEAN Avisa(PVOID c)
{
    TARJETA *t = c;
    t->K.DxgkCbNotifyInterrupt(t->K.DeviceHandle, &t->Aviso);
    return t->K.DxgkCbQueueDpc(t->K.DeviceHandle);
}

static VOID Acaba(TARJETA *t, ENTRADA e)
{
    BOOLEAN b = FALSE;
    NTSTATUS s;
    RtlZeroMemory(&t->Aviso, sizeof(t->Aviso));
    if (e.Expulsar) {
        t->Aviso.InterruptType = DXGK_INTERRUPT_DMA_PREEMPTED;
        t->Aviso.DmaPreempted.PreemptionFenceId = e.Valla;
        t->Aviso.DmaPreempted.LastCompletedFenceId = t->Ultima;
    } else {
        t->Ultima = e.Valla;
        t->Aviso.InterruptType = DXGK_INTERRUPT_DMA_COMPLETED;
        t->Aviso.DmaCompleted.SubmissionFenceId = e.Valla;
    }
    s = t->K.DxgkCbSynchronizeExecution(t->K.DeviceHandle, Avisa, t, 0, &b);
    if (InterlockedIncrement(&t->Trabajos) <= 5) DI("acabado %u%s: %08X", e.Valla, e.Expulsar ? " (expulsar)" : "", s);
}

static VOID Hilo(PVOID c)
{
    TARJETA *t = c;
    KIRQL q;
    for (;;) {
        KeWaitForSingleObject(&t->Hay, Executive, KernelMode, FALSE, NULL);
        for (;;) {
            ENTRADA e = { 0 };
            BOOLEAN hay;
            KeAcquireSpinLock(&t->Candado, &q);
            hay = t->Saca != t->Mete;
            if (hay) e = t->Cola[t->Saca++ % COLA];
            KeReleaseSpinLock(&t->Candado, q);
            if (!hay) break;
            if (e.Tam) Ejecuta(e.Datos, e.Tam);
            Acaba(t, e);
        }
        if (t->Fin) break;
    }
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static NTSTATUS Mete(TARJETA *t, UINT Valla, BOOLEAN Expulsar, const VOID *Datos, UINT Tam)
{
    KIRQL q;
    BOOLEAN cabe;
    KeAcquireSpinLock(&t->Candado, &q);
    cabe = t->Mete - t->Saca < COLA;
    if (cabe) {
        t->Cola[t->Mete % COLA].Valla = Valla;
        t->Cola[t->Mete % COLA].Datos = Datos;
        t->Cola[t->Mete % COLA].Tam = Tam;
        t->Cola[t->Mete++ % COLA].Expulsar = Expulsar;
        if (!Expulsar) t->Mandada = Valla;
    }
    KeReleaseSpinLock(&t->Candado, q);
    KeSetEvent(&t->Hay, IO_NO_INCREMENT, FALSE);
    return cabe ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES;
}

/* ---- la tarjeta ---- */
static NTSTATUS APIENTRY Anade(IN_CONST_PDEVICE_OBJECT Pdo, OUT_PPVOID Ctx)
{
    TARJETA *t = Pide(sizeof(*t));
    if (!t) return STATUS_NO_MEMORY;
    t->Pdo = (PDEVICE_OBJECT)Pdo;
    KeInitializeEvent(&t->Hay, SynchronizationEvent, FALSE);
    KeInitializeSpinLock(&t->Candado);
    *Ctx = t;
    DI("tarjeta anadida");
    return STATUS_SUCCESS;
}

static NTSTATUS APIENTRY Quita(IN_CONST_PVOID Ctx) { DI("tarjeta quitada"); ExFreePoolWithTag((PVOID)Ctx, TAG); return STATUS_SUCCESS; }

static NTSTATUS APIENTRY Arranca(IN_CONST_PVOID Ctx, IN_PDXGK_START_INFO Ini, IN_PDXGKRNL_INTERFACE K, OUT_PULONG Fuentes, OUT_PULONG Hijos)
{
    TARJETA *t = TJ(Ctx);
    DXGK_DEVICE_INFO di;
    OBJECT_ATTRIBUTES oa;
    HANDLE h;
    NTSTATUS s;
    UNREFERENCED_PARAMETER(Ini);
    RtlCopyMemory(&t->K, K, min(sizeof(t->K), K->Size));
    *Fuentes = 0;
    *Hijos = 0;
    RtlZeroMemory(&di, sizeof(di));
    s = t->K.DxgkCbGetDeviceInformation(t->K.DeviceHandle, &di);
    DI("arrancar: interfaz %u bytes (aqui %u), informacion %08X", K->Size, (ULONG)sizeof(t->K), s);
    t->Fin = FALSE;
    t->Mete = t->Saca = 0;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    s = PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, Hilo, t);
    if (!NT_SUCCESS(s)) return s;
    s = ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)&t->Hilo, NULL);
    ZwClose(h);
    if (!NT_SUCCESS(s)) { t->Hilo = NULL; t->Fin = TRUE; KeSetEvent(&t->Hay, 0, FALSE); return s; }
    t->Marcha = TRUE;
    DI("en marcha");
    return STATUS_SUCCESS;
}

static NTSTATUS APIENTRY Para(IN_CONST_PVOID Ctx)
{
    TARJETA *t = TJ(Ctx);
    if (t->Hilo) {
        t->Fin = TRUE;
        KeSetEvent(&t->Hay, 0, FALSE);
        KeWaitForSingleObject(t->Hilo, Executive, KernelMode, FALSE, NULL);
        ObDereferenceObject(t->Hilo);
        t->Hilo = NULL;
    }
    t->Marcha = FALSE;
    DI("parada, %d paquetes", t->Trabajos);
    return STATUS_SUCCESS;
}

static VOID APIENTRY Descarga(VOID);
static NTSTATUS APIENTRY Io(IN_CONST_PVOID a, IN_ULONG b, IN_PVIDEO_REQUEST_PACKET c) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); UNREFERENCED_PARAMETER(c); return STATUS_NOT_SUPPORTED; }
static BOOLEAN APIENTRY Interrupcion(IN_CONST_PVOID a, IN_ULONG b) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); return FALSE; }
static VOID APIENTRY Dpc(IN_CONST_PVOID Ctx) { TARJETA *t = TJ(Ctx); t->K.DxgkCbNotifyDpc(t->K.DeviceHandle); }
static NTSTATUS APIENTRY HijosRel(IN_CONST_PVOID a, PDXGK_CHILD_DESCRIPTOR b, ULONG c) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); UNREFERENCED_PARAMETER(c); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY HijoEstado(IN_CONST_PVOID a, PDXGK_CHILD_STATUS b, BOOLEAN c) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); UNREFERENCED_PARAMETER(c); return STATUS_NOT_SUPPORTED; }
static NTSTATUS APIENTRY HijoDescr(IN_CONST_PVOID a, ULONG b, PDXGK_DEVICE_DESCRIPTOR c) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); UNREFERENCED_PARAMETER(c); return STATUS_NOT_SUPPORTED; }
static NTSTATUS APIENTRY Energia(IN_CONST_PVOID a, ULONG u, DEVICE_POWER_STATE e, POWER_ACTION p) { UNREFERENCED_PARAMETER(a); DI("energia: parte %X, D%u, accion %u", u, e - 1, p); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY EnergiaParte(IN_CONST_HANDLE a, UINT b, UINT c) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); UNREFERENCED_PARAMETER(c); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY Acpi(IN_CONST_PVOID a, DXGK_EVENT_TYPE b, ULONG c, PVOID d, PULONG e) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(d); UNREFERENCED_PARAMETER(e); return STATUS_SUCCESS; }
static VOID APIENTRY Reinicia(IN_CONST_PVOID a) { UNREFERENCED_PARAMETER(a); }
static NTSTATUS APIENTRY Interfaz(IN_CONST_PVOID a, IN_PQUERY_INTERFACE b) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); return STATUS_NOT_SUPPORTED; }
static VOID APIENTRY Etw(BOOLEAN a, ULONG b, UCHAR c) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); UNREFERENCED_PARAMETER(c); }

static NTSTATUS APIENTRY Pregunta(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_QUERYADAPTERINFO q)
{
    UNREFERENCED_PARAMETER(a);
    switch (q->Type) {
    case DXGKQAITYPE_UMDRIVERPRIVATE: {
        INFO i = { MAGIA, 1 };
        if (q->OutputDataSize < sizeof(i)) return STATUS_BUFFER_TOO_SMALL;
        RtlCopyMemory(q->pOutputData, &i, sizeof(i));
        return STATUS_SUCCESS;
    }
    case DXGKQAITYPE_DRIVERCAPS: {
        DXGK_DRIVERCAPS c;
        RtlZeroMemory(&c, sizeof(c));
        DI("capacidades: %u bytes (aqui %u)", q->OutputDataSize, (ULONG)sizeof(c));
        c.HighestAcceptableAddress.QuadPart = -1;
        c.PresentationCaps.SupportSoftwareDeviceBitmaps = TRUE;
        c.PresentationCaps.NoScreenToScreenBlt = TRUE;
        c.PresentationCaps.NoOverlapScreenBlt = TRUE;
        c.PresentationCaps.MaxTextureWidthShift = 3;
        c.PresentationCaps.MaxTextureHeightShift = 3;
        c.FlipCaps.FlipOnVSyncMmIo = TRUE;
        c.FlipCaps.FlipImmediateMmIo = TRUE;     /* sin la sincronizacion vertical (Portal): sin esto Windows no pide nunca el cambio.  Se ve en el siguiente refresco, como los demas */
        c.SchedulingCaps.MultiEngineAware = 1;
        c.SchedulingCaps.PreemptionAware = 1;
        c.MemoryManagementCaps.CrossAdapterResource = 1;
        c.MemoryManagementCaps.SectionBackedPrimary = 1;        /* la imagen de la pantalla, en paginas sueltas.  Visto en viogpu3d (virtio-win, BSD) */
        c.GpuEngineTopology.NbAsymetricProcessingNodes = 1;
        c.WDDMVersion = DXGKDDI_WDDMv1_3;
        c.PreemptionCaps.GraphicsPreemptionGranularity = D3DKMDT_GRAPHICS_PREEMPTION_DMA_BUFFER_BOUNDARY;
        c.PreemptionCaps.ComputePreemptionGranularity = D3DKMDT_COMPUTE_PREEMPTION_DMA_BUFFER_BOUNDARY;
        c.SupportNonVGA = TRUE;
        c.SupportSmoothRotation = TRUE;
        c.SupportPerEngineTDR = 1;
#ifdef T500_COMPLETA
        c.MaxQueuedFlipOnVSync = 1;
        c.SupportDirectFlip = TRUE;             /* un programa a pantalla completa: dwm ensena su imagen sin copiarla (la DLL dice cuales, Once.cpp) */
        c.SchedulingCaps.VSyncPowerSaveAware = 1;
#endif
        RtlZeroMemory(q->pOutputData, q->OutputDataSize);
        RtlCopyMemory(q->pOutputData, &c, min(sizeof(c), q->OutputDataSize));
        return STATUS_SUCCESS;
    }
    case DXGKQAITYPE_QUERYSEGMENT3: {
        DXGK_QUERYSEGMENTOUT3 *o = q->pOutputData;
        DXGK_SEGMENTDESCRIPTOR3 *d;
        if (q->OutputDataSize < sizeof(*o)) return STATUS_BUFFER_TOO_SMALL;
        d = o->pSegmentDescriptor;
        o->NbSegment = 1;
        DI("segmentos: %s", d ? "describir" : "cuantos");
        if (!d) return STATUS_SUCCESS;
        o->PagingBufferSegmentId = 0;                   /* paquetes en memoria normal, seguida */
        o->PagingBufferSize = TROZO;
        o->PagingBufferPrivateDataSize = PRIVADO;
        RtlZeroMemory(&d[0], sizeof(d[0]));
        d[0].Flags.Aperture = TRUE;
        d[0].Flags.CacheCoherent = TRUE;
        d[0].Flags.CpuVisible = FALSE;      /* seria a traves de CpuTranslatedAddress, que aqui no hay: la CPU va a las paginas */
#ifdef T500_COMPLETA
        d[0].Flags.DirectFlip = TRUE;
#endif
        d[0].BaseAddress.QuadPart = 0;
        d[0].Size = APERTURA;
        d[0].CommitLimit = APERTURA;
        return STATUS_SUCCESS;
    }
    case DXGKQAITYPE_NUMPOWERCOMPONENTS:
        if (q->OutputDataSize < sizeof(UINT)) return STATUS_BUFFER_TOO_SMALL;
        *(UINT *)q->pOutputData = 0;
        return STATUS_SUCCESS;
    case DXGKQAITYPE_HISTORYBUFFERPRECISION: {
        DXGKARG_HISTORYBUFFERPRECISION *h = q->pOutputData;
        for (UINT i = 0; i < q->OutputDataSize / sizeof(*h); i++) h[i].PrecisionBits = 64;
        return STATUS_SUCCESS;
    }
    default:
        DI("pregunta %u sin respuesta (%u bytes)", q->Type, q->OutputDataSize);
        return STATUS_NOT_SUPPORTED;
    }
}

static NTSTATUS APIENTRY Nodo(IN_CONST_HANDLE a, UINT n, OUT_PDXGKARG_GETNODEMETADATA m)
{
    UNREFERENCED_PARAMETER(a);
    if (n) return STATUS_INVALID_PARAMETER;
    RtlZeroMemory(m, sizeof(*m));
    m->EngineType = DXGK_ENGINE_TYPE_3D;
    RtlStringCbCopyW(m->FriendlyName, sizeof(m->FriendlyName), L"3D");
    return STATUS_SUCCESS;
}

/* ---- programas ---- */
static NTSTATUS APIENTRY Crea(IN_CONST_HANDLE Ad, INOUT_PDXGKARG_CREATEDEVICE c)
{
    APARATO *a = Pide(sizeof(*a));
    if (!a) return STATUS_NO_MEMORY;
    a->T = TJ(Ad);
    a->Rt = c->hDevice;
    c->hDevice = a;
    DI("programa %u: dispositivo (sistema %u, gdi %u)", HandleToULong(PsGetCurrentProcessId()), c->Flags.SystemDevice, c->Flags.GdiDevice);
    return STATUS_SUCCESS;
}
static NTSTATUS APIENTRY Destruye(IN_CONST_HANDLE a) { ExFreePoolWithTag((PVOID)a, TAG); return STATUS_SUCCESS; }

static NTSTATUS APIENTRY CreaCtx(IN_CONST_HANDLE Ap, INOUT_PDXGKARG_CREATECONTEXT c)
{
    APARATO *a = Pide(sizeof(*a));
    if (!a) return STATUS_NO_MEMORY;
    *a = *(APARATO *)Ap;
    c->ContextInfo.DmaBufferSegmentSet = 0;
    c->ContextInfo.DmaBufferSize = TROZO;
    c->ContextInfo.DmaBufferPrivateDataSize = PRIVADO_P;
    c->ContextInfo.AllocationListSize = c->Flags.GdiContext ? DXGK_ALLOCATION_LIST_SIZE_GDICONTEXT : 64;
    c->ContextInfo.PatchLocationListSize = c->Flags.GdiContext ? DXGK_ALLOCATION_LIST_SIZE_GDICONTEXT : 128;
    c->hContext = a;
    DI("programa %u: contexto (sistema %u, gdi %u, nodo %u)", HandleToULong(PsGetCurrentProcessId()), c->Flags.SystemContext, c->Flags.GdiContext, c->NodeOrdinal);
    return STATUS_SUCCESS;
}

/* ---- memoria ---- */
NTKERNELAPI PCSTR PsGetProcessImageFileName(PEPROCESS P);
static BOOLEAN EsDwm(VOID) { const PCSTR n = PsGetProcessImageFileName(PsGetCurrentProcess()); return n && !_stricmp(n, "dwm.exe"); }     /* la unica que cambia la imagen de la pantalla */
#ifdef T500_COMPLETA
static BOOLEAN SuPantalla(VOID);          /* completa.h: lo que se ve ahora es de un programa que se ha quedado con la pantalla */
#endif
/* Las ventanas que pinta Windows (GDI), con cache: leerlas sin ella es lentisimo, y al cambiar una ventana de tamano se copian enteras.  Parameters\GdiCache = 1
 * (0 si no esta: hace falta la DLL que las vacia).  Vale para las que se creen desde entonces */
#ifdef T500_COMPLETA
ULONG T5ParamC(PCWSTR Nombre, ULONG Defecto);
#endif
static BOOLEAN GdiConCache(VOID)
{
#ifdef T500_COMPLETA
    static BOOLEAN si; static ULONG64 cuando; const ULONG64 t = KeQueryInterruptTime();
    if (!cuando || t - cuando > 20000000) { const BOOLEAN v = T5ParamC(L"GdiCache", 0) != 0; if (v != si || !cuando) DI("ventanas de Windows con cache: %u", v); si = v; cuando = t; }
    return si;
#else
    return FALSE;
#endif
}
static NTSTATUS APIENTRY CreaMem(IN_CONST_HANDLE Ad, INOUT_PDXGKARG_CREATEALLOCATION c)
{
    UNREFERENCED_PARAMETER(Ad);
    for (UINT i = 0; i < c->NumAllocations; i++) {
        DXGK_ALLOCATIONINFO *n = &c->pAllocationInfo[i];
        DATOS *d;
        if (n->PrivateDriverDataSize < sizeof(T500D_MEM) || !n->pPrivateDriverData) { DI("memoria sin datos (%u bytes)", n->PrivateDriverDataSize); goto mal; }
        d = Pide(sizeof(*d));
        if (!d) goto mal;
        RtlCopyMemory(d, n->pPrivateDriverData, sizeof(T500D_MEM));
        if (d->Magia != MAGIA || !d->Tam || d->Tam > APERTURA / 2 || (ULONG64)d->Paso * d->Alto > d->Tam) { ExFreePoolWithTag(d, TAG); goto mal; }
        d->DeDwm = EsDwm();
        d->Cache = !d->Nombre && d->Clase >= 16 && GdiConCache();
        n->Alignment = 0;
        n->Size = d->Nombre ? PAGE_SIZE : (d->Tam + PAGE_SIZE - 1) & ~(SIZE_T)(PAGE_SIZE - 1);     /* las de T500Gpu ya tienen las suyas */
        n->PitchAlignedSize = 0;
        n->HintedBank.Value = 0;
        n->PreferredSegment.Value = 0;
        n->PreferredSegment.SegmentId0 = 1;
        n->SupportedReadSegmentSet = 1;
        n->SupportedWriteSegmentSet = 1;
        n->EvictionSegmentSet = 0;
        n->MaximumRenamingListLength = 0;
        n->Flags.Value = 0;
        n->Flags.CpuVisible = 1;
        n->Flags.Cached = d->Cache;         /* la GPU no ve la cache: la DLL la vacia antes de usarlas (t500_limpia) */
        n->pAllocationUsageHint = NULL;
        n->AllocationPriority = D3DDDI_ALLOCATIONPRIORITY_NORMAL;
        n->hAllocation = d;
        ExAcquireFastMutex(&g_LlaveP); InsertTailList(&g_Vivas, &d->L); ExReleaseFastMutex(&g_LlaveP);
        CuentaVivas(d, 1);
        DIM("programa %u: memoria de %u bytes, %ux%u, formato %u, nombre %08X", HandleToULong(PsGetCurrentProcessId()), d->Tam, d->Ancho, d->Alto, d->Dxgi, d->Nombre);
        continue;
mal:
        while (i--) MemFuera(c->pAllocationInfo[i].hAllocation);
        return STATUS_INVALID_PARAMETER;
    }
    return STATUS_SUCCESS;
}
static NTSTATUS APIENTRY SueltaMem(IN_CONST_HANDLE Ad, IN_CONST_PDXGKARG_DESTROYALLOCATION c)
{
    UNREFERENCED_PARAMETER(Ad);
    for (UINT i = 0; i < c->NumAllocations; i++) MemFuera(c->pAllocationList[i]);
    return STATUS_SUCCESS;
}
static NTSTATUS APIENTRY Describe(IN_CONST_HANDLE Ad, INOUT_PDXGKARG_DESCRIBEALLOCATION c)
{
    DATOS *d = c->hAllocation;
    UNREFERENCED_PARAMETER(Ad);
    c->Width = d->Ancho;
    c->Height = d->Alto;
    c->Format = (D3DDDIFORMAT)d->Formato;
    c->PrivateDriverFormatAttribute = 0;
    c->MultisampleMethod.NumSamples = 0;
    c->MultisampleMethod.NumQualityLevels = 0;
    c->RefreshRate.Numerator = 60;
    c->RefreshRate.Denominator = 1;
    return STATUS_SUCCESS;
}
static NTSTATUS APIENTRY Estandar(IN_CONST_HANDLE Ad, INOUT_PDXGKARG_GETSTANDARDALLOCATIONDRIVERDATA c)
{
    T500D_MEM d = { MAGIA };
    UNREFERENCED_PARAMETER(Ad);
    switch (c->StandardAllocationType) {
    case D3DKMDT_STANDARDALLOCATION_SHAREDPRIMARYSURFACE: d.Ancho = c->pCreateSharedPrimarySurfaceData->Width; d.Alto = c->pCreateSharedPrimarySurfaceData->Height; d.Formato = c->pCreateSharedPrimarySurfaceData->Format; break;
    case D3DKMDT_STANDARDALLOCATION_SHADOWSURFACE: d.Ancho = c->pCreateShadowSurfaceData->Width; d.Alto = c->pCreateShadowSurfaceData->Height; d.Formato = c->pCreateShadowSurfaceData->Format; break;
    case D3DKMDT_STANDARDALLOCATION_STAGINGSURFACE: d.Ancho = c->pCreateStagingSurfaceData->Width; d.Alto = c->pCreateStagingSurfaceData->Height; d.Formato = D3DDDIFMT_A8R8G8B8; break;
    case D3DKMDT_STANDARDALLOCATION_GDISURFACE: d.Ancho = c->pCreateGdiSurfaceData->Width; d.Alto = c->pCreateGdiSurfaceData->Height; d.Formato = c->pCreateGdiSurfaceData->Format; break;
    default: DI("memoria estandar %u: no", c->StandardAllocationType); return STATUS_NOT_SUPPORTED;
    }
    if (!d.Ancho || !d.Alto || d.Ancho > 8192 || d.Alto > 8192) return STATUS_INVALID_PARAMETER;
    d.Paso = (d.Ancho * 4 + 63) & ~63u;
    d.Tam = d.Paso * ((d.Alto + 3) & ~3u);      /* freedreno pide filas de 4 en 4: sin ellas no abre la imagen */
    d.Dxgi = d.Formato == D3DDDIFMT_A8R8G8B8 ? 87 : d.Formato == D3DDDIFMT_X8R8G8B8 ? 88 : d.Formato == D3DDDIFMT_A8B8G8R8 ? 28 : d.Formato == D3DDDIFMT_R5G6B5 ? 85 : 0;
    d.Clase = c->StandardAllocationType == D3DKMDT_STANDARDALLOCATION_GDISURFACE ? 16 + c->pCreateGdiSurfaceData->Type : c->StandardAllocationType;
    if (c->StandardAllocationType == D3DKMDT_STANDARDALLOCATION_SHADOWSURFACE) c->pCreateShadowSurfaceData->Pitch = d.Paso;
    if (c->StandardAllocationType == D3DKMDT_STANDARDALLOCATION_STAGINGSURFACE) c->pCreateStagingSurfaceData->Pitch = d.Paso;
    if (c->StandardAllocationType == D3DKMDT_STANDARDALLOCATION_GDISURFACE) c->pCreateGdiSurfaceData->Pitch = d.Paso;
    if (c->pAllocationPrivateDriverData) {
        if (c->AllocationPrivateDriverDataSize < sizeof(d)) return STATUS_BUFFER_TOO_SMALL;
        RtlCopyMemory(c->pAllocationPrivateDriverData, &d, sizeof(d));
        DIM("programa %u: memoria estandar %u: %ux%u, formato %u", HandleToULong(PsGetCurrentProcessId()), d.Clase, d.Ancho, d.Alto, d.Formato);
    } else c->AllocationPrivateDriverDataSize = sizeof(d);
    if (!c->pResourcePrivateDriverData) c->ResourcePrivateDriverDataSize = 0;
    return STATUS_SUCCESS;
}
static NTSTATUS APIENTRY AbreMem(IN_CONST_HANDLE Ap, IN_CONST_PDXGKARG_OPENALLOCATION c)
{
    APARATO *a = (APARATO *)Ap;
    for (UINT i = 0; i < c->NumAllocations; i++) {
        DXGKARGCB_GETHANDLEDATA g = { 0 };
        g.hObject = c->pOpenAllocation[i].hAllocation;
        g.Type = DXGK_HANDLE_ALLOCATION;
        c->pOpenAllocation[i].hDeviceSpecificAllocation = a->T->K.DxgkCbGetHandleData(&g);      /* los mismos datos para todos */
    }
    return STATUS_SUCCESS;
}
static NTSTATUS APIENTRY CierraMem(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_CLOSEALLOCATION b) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); return STATUS_SUCCESS; }

static NTSTATUS APIENTRY Pagina(IN_CONST_HANDLE a, IN_PDXGKARG_BUILDPAGINGBUFFER p)
{
    static LONG visto;
    const UINT cab = sizeof(ORDEN);
    ORDEN *o = p->pDmaBufferPrivateData;
    UNREFERENCED_PARAMETER(a);
    if (p->Operation != DXGK_OPERATION_MAP_APERTURE_SEGMENT && p->Operation != DXGK_OPERATION_UNMAP_APERTURE_SEGMENT) {
        if (InterlockedIncrement(&visto) < 40) DI("memoria: operacion %u", p->Operation);
        return STATUS_SUCCESS;
    }
    if (p->DmaSize < 16 || p->DmaBufferPrivateDataSize < cab + 64) return STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER;
    RtlZeroMemory(o, cab);
    o->Magia = MAGIA;
    if (p->Operation == DXGK_OPERATION_MAP_APERTURE_SEGMENT) {      /* las paginas se apuntan ya: su lista puede no durar */
        const PFN_NUMBER *pfn = MmGetMdlPfnArray(p->MapApertureSegment.pMdl) + p->MapApertureSegment.MdlOffset;
        const ULONG total = (ULONG)p->MapApertureSegment.NumberOfPages, desde = p->MultipassOffset;
        const ULONG caben = (p->DmaBufferPrivateDataSize - cab) / 4, n = min(total - desde, caben);
        ULONG *l = (ULONG *)(o + 1);
        for (ULONG i = 0; i < n; i++) l[i] = (ULONG)pfn[desde + i];
        o->Tipo = O_PAGINAS; o->A = p->MapApertureSegment.hAllocation; o->Color = desde; o->N = n; o->Pag = (ULONG)p->MapApertureSegment.OffsetInPages + desde;
        o->Tam = (cab + n * 4 + 15) & ~15u;
        p->MultipassOffset = desde + n;
    } else {
        o->Tipo = O_FUERA; o->A = p->UnmapApertureSegment.hAllocation; o->N = (ULONG)p->UnmapApertureSegment.NumberOfPages; o->Pag = (ULONG)p->UnmapApertureSegment.OffsetInPages;
        o->Tam = cab;
    }
    p->pDmaBufferPrivateData = (PUCHAR)o + min(o->Tam, p->DmaBufferPrivateDataSize);
    RtlZeroMemory(p->pDmaBuffer, 16);
    p->pDmaBuffer = (PUCHAR)p->pDmaBuffer + 16;
    return p->Operation == DXGK_OPERATION_MAP_APERTURE_SEGMENT && p->MultipassOffset < p->MapApertureSegment.NumberOfPages ? STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER : STATUS_SUCCESS;
}

/* ---- ordenes ---- */
static NTSTATUS Vacio(VOID **Dma, UINT Tam)
{
    if (Tam < 16) return STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER;
    RtlZeroMemory(*Dma, 16);
    *Dma = (PUCHAR)*Dma + 16;
    return STATUS_SUCCESS;
}
static NTSTATUS APIENTRY Dibuja(IN_CONST_HANDLE a, INOUT_PDXGKARG_RENDER r)
{
    UNREFERENCED_PARAMETER(a);
    if (r->PatchLocationListInSize > r->PatchLocationListOutSize) return STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER;
    __try { RtlCopyMemory(r->pPatchLocationListOut, r->pPatchLocationListIn, r->PatchLocationListInSize * sizeof(*r->pPatchLocationListIn)); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return STATUS_INVALID_PARAMETER; }
    r->pPatchLocationListOut += r->PatchLocationListInSize;
    return Vacio(&r->pDmaBuffer, r->DmaSize);
}
static NTSTATUS APIENTRY DibujaK(IN_CONST_HANDLE a, INOUT_PDXGKARG_RENDER r) { UNREFERENCED_PARAMETER(a); return Vacio(&r->pDmaBuffer, r->DmaSize); }
static NTSTATUS APIENTRY Ensena(IN_CONST_HANDLE a, INOUT_PDXGKARG_PRESENT p)
{
    static LONG visto;
    const UINT caben = p->DmaBufferPrivateDataSize > sizeof(ORDEN) + 16 ? (p->DmaBufferPrivateDataSize - (UINT)sizeof(ORDEN) - 16) / sizeof(RECT) : 0;
    const UINT desde = p->MultipassOffset, n = min(p->SubRectCnt - min(desde, p->SubRectCnt), caben);
    ORDEN *o = p->pDmaBufferPrivateData;
    const DXGK_ALLOCATIONLIST *l = p->pAllocationList;
    DATOS *de = l && !p->Flags.ColorFill ? l[DXGK_PRESENT_SOURCE_INDEX].hDeviceSpecificAllocation : NULL, *ad = l ? l[DXGK_PRESENT_DESTINATION_INDEX].hDeviceSpecificAllocation : NULL;
    UNREFERENCED_PARAMETER(a);
    if (InterlockedIncrement(&visto) < 60) DI("programa %u: presentar, avisos %X, %u trozos, de %ux%u (%08X) a %ux%u (%08X)", HandleToULong(PsGetCurrentProcessId()), p->Flags.Value, p->SubRectCnt, de ? de->Ancho : 0, de ? de->Alto : 0, de ? de->Nombre : 0, ad ? ad->Ancho : 0, ad ? ad->Alto : 0, ad ? ad->Nombre : 0);
    const BOOLEAN dwm = EsDwm(), redirigida = (BOOLEAN)((p->Flags.Value >> 13) & 1);
    static volatile LONG hayRedir;
    if (p->Flags.Flip && de && de->Nombre && (!dwm || de->DeDwm)) de->Trabajo = GpuUltimo();       /* esperar solo a lo de esta imagen (la DLL ya lo ha mandado todo).  La de un juego que ensena dwm ya lo tiene de cuando la presento */
    if (p->Flags.Flip && de && !de->Nombre && de->Clase == 1 && !dwm) de->Trabajo = GpuUltimo();
    if (p->Flags.Flip && dwm && de && !de->DeDwm) { static LONG veces; if (InterlockedIncrement(&veces) <= 5) DI("dwm ensena la imagen de otro programa: %ux%u, formato %u, avisos %X", de->Ancho, de->Alto, de->Dxgi, p->Flags.Value); }
    if (redirigida && !dwm) hayRedir = TRUE;
#ifdef T500_COMPLETA
    const BOOLEAN suya = de && (de->Libre[0] == 1 || de->Clase == 1) && !redirigida;        /* un juego de Direct3D 9 que se ha quedado con la pantalla: se turna entre la suya y la que da Windows (clase 1).  Aunque lo ultimo que se ve sea de dwm: tras cambiar de resolucion dwm cuela una suya, y Portal se quedaba en negro */
    if (suya && p->Flags.Flip && !dwm && !SuPantalla()) { static LONG veces; if (InterlockedIncrement(&veces) <= 20) DI("programa %u: recupera la pantalla, que tenia otra imagen de Windows, avisos %X, %ux%u", HandleToULong(PsGetCurrentProcessId()), p->Flags.Value, de->Ancho, de->Alto); }
#else
    const BOOLEAN suya = FALSE;
#endif
    if (p->Flags.Flip && !dwm && !redirigida && (hayRedir || suya)) {         /* Windows cambia la imagen el solo, sin dwm (independent flip): como las de dwm, sin paquete */
        static LONG veces;
        if (InterlockedIncrement(&veces) <= 5) DI("programa %u: cambia la pantalla el solo, avisos %X", HandleToULong(PsGetCurrentProcessId()), p->Flags.Value);
        return STATUS_SUCCESS;
    }
    if ((p->Flags.Value & (1u << 13)) || (p->Flags.Flip && !dwm)) {       /* una ventana cambia de imagen (Edge, juegos; el 13 es RedirectedFlip): la compone dwm, que se entera cuando acaba este paquete */
        static LONG redir;
        if (de && de->Nombre) de->Trabajo = GpuUltimo();
        if (InterlockedIncrement(&redir) < 20) DI("programa %u: ventana que cambia de imagen, avisos %X, %ux%u (%08X)", HandleToULong(PsGetCurrentProcessId()), p->Flags.Value, de ? de->Ancho : 0, de ? de->Alto : 0, de ? de->Nombre : 0);
        return Vacio(&p->pDmaBuffer, p->DmaSize);
    }
    if (p->Flags.Flip) return STATUS_SUCCESS;       /* sin paquete: lo pide luego con SetVidPnSourceAddress.  Con uno, Windows no lo pedia nunca (completa-6) */
    if (ad && (de || p->Flags.ColorFill) && caben) {
        D3DDDI_PATCHLOCATIONLIST *q = p->pPatchLocationListOut;
        if (p->PatchLocationListOutSize < 2) return STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER;
        RtlZeroMemory(o, sizeof(*o));
        o->Magia = MAGIA; o->Tipo = de ? O_COPIA : O_COLOR; o->De = de; o->A = ad; o->RDe = p->SrcRect; o->RA = p->DstRect; o->Color = p->Color;
        if (de && de->Nombre) o->Pag = GpuUltimo();
        if (de) o->DirDe = l[DXGK_PRESENT_SOURCE_INDEX].PhysicalAddress.QuadPart;
        o->DirA = l[DXGK_PRESENT_DESTINATION_INDEX].PhysicalAddress.QuadPart;
        __try { if (n) RtlCopyMemory(o + 1, p->pDstSubRects + desde, n * sizeof(RECT)); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return STATUS_INVALID_PARAMETER; }
        if (!p->SubRectCnt) { *(RECT *)(o + 1) = p->DstRect; o->N = 1; } else o->N = n;
        o->Tam = (ULONG)(sizeof(ORDEN) + o->N * sizeof(RECT) + 15) & ~15u;
        p->pDmaBufferPrivateData = (PUCHAR)o + o->Tam;
        RtlZeroMemory(q, 2 * sizeof(*q));           /* para que Windows las tenga puestas y nos diga donde (Parchea) */
        if (de) { q->AllocationIndex = DXGK_PRESENT_SOURCE_INDEX; q->DriverId = 1; q++; }
        q->AllocationIndex = DXGK_PRESENT_DESTINATION_INDEX; q->DriverId = 2; q++;
        p->pPatchLocationListOut = q;
        p->MultipassOffset = desde + n;
        if (p->SubRectCnt > desde + n) { (void)Vacio(&p->pDmaBuffer, p->DmaSize); return STATUS_GRAPHICS_INSUFFICIENT_DMA_BUFFER; }
    }
    return Vacio(&p->pDmaBuffer, p->DmaSize);
}
static NTSTATUS APIENTRY Parchea(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_PATCH p)
{
    PUCHAR d = p->pDmaBufferPrivateData;
    UNREFERENCED_PARAMETER(a);
    if (!d || !p->pPatchLocationList) return STATUS_SUCCESS;
    for (UINT i = 0; i < p->PatchLocationListSubmissionLength; i++) {
        const D3DDDI_PATCHLOCATIONLIST *q = &p->pPatchLocationList[p->PatchLocationListSubmissionStart + i];
        const ULONG64 dir = q->AllocationIndex < p->AllocationListSize ? (ULONG64)p->pAllocationList[q->AllocationIndex].PhysicalAddress.QuadPart : 0;
        for (UINT x = p->DmaBufferPrivateDataSubmissionStartOffset; x + sizeof(ORDEN) <= p->DmaBufferPrivateDataSubmissionEndOffset; ) {
            ORDEN *o = (ORDEN *)(d + x);
            if (o->Magia != MAGIA || o->Tam < sizeof(ORDEN)) break;
            if (o->Tipo == O_COPIA || o->Tipo == O_COLOR) { if (q->DriverId == 1) o->DirDe = dir; else if (q->DriverId == 2) o->DirA = dir; }
            x += o->Tam;
        }
    }
    return STATUS_SUCCESS;
}
static NTSTATUS APIENTRY Manda(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_SUBMITCOMMAND s) { return Mete(TJ(a), s->SubmissionFenceId, FALSE, s->pDmaBufferPrivateData ? (const UCHAR *)s->pDmaBufferPrivateData + s->DmaBufferPrivateDataSubmissionStartOffset : NULL,
    s->pDmaBufferPrivateData ? s->DmaBufferPrivateDataSubmissionEndOffset - s->DmaBufferPrivateDataSubmissionStartOffset : 0); }
static NTSTATUS APIENTRY Expulsa(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_PREEMPTCOMMAND p) { return Mete(TJ(a), p->PreemptionFenceId, TRUE, NULL, 0); }
static NTSTATUS APIENTRY Cancela(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_CANCELCOMMAND b) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY Valla(IN_CONST_HANDLE a, INOUT_PDXGKARG_QUERYCURRENTFENCE f) { f->CurrentFence = TJ(a)->Ultima; return STATUS_SUCCESS; }

/* ---- T500Gpu a traves de la tarjeta: un \\Device\\T500Gpu abierto por cada programa que lo pide ---- */
typedef struct { LIST_ENTRY L; HANDLE Pid, H; PFILE_OBJECT F; } PUERTA;
static LIST_ENTRY g_Puertas;
static FAST_MUTEX g_Llave;
static PUERTA *Busca(HANDLE Pid)        /* con la llave */
{
    for (LIST_ENTRY *l = g_Puertas.Flink; l != &g_Puertas; l = l->Flink) if (CONTAINING_RECORD(l, PUERTA, L)->Pid == Pid) return CONTAINING_RECORD(l, PUERTA, L);
    return NULL;
}
static VOID Cierra(PUERTA *p) { ObDereferenceObject(p->F); ZwClose(p->H); ExFreePoolWithTag(p, TAG); }
/* al acabar un programa, en su propio proceso: T500Gpu le quita la memoria que le quede */
static VOID AlAcabar(HANDLE Padre, HANDLE Pid, BOOLEAN Nace)
{
    PUERTA *p;
    UNREFERENCED_PARAMETER(Padre);
    if (Nace) return;
    ExAcquireFastMutex(&g_Llave);
    p = Busca(Pid);
    if (p) RemoveEntryList(&p->L);
    ExReleaseFastMutex(&g_Llave);
    if (p) Cierra(p);
}
static PFILE_OBJECT Puerta(VOID)        /* devuelve una referencia */
{
    const HANDLE pid = PsGetCurrentProcessId();
    UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\Device\\T500Gpu");
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    PUERTA *p, *otra;
    PFILE_OBJECT f = NULL;
    NTSTATUS s;
    ExAcquireFastMutex(&g_Llave);
    p = Busca(pid);
    if (p) { f = p->F; ObReferenceObject(f); }
    ExReleaseFastMutex(&g_Llave);
    if (f) return f;
    p = Pide(sizeof(*p));
    if (!p) return NULL;
    p->Pid = pid;
    InitializeObjectAttributes(&oa, &n, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    for (ULONG i = 0; ; i++) {          /* recien encendida, T500Gpu puede llegar despues que la pantalla */
        s = ZwCreateFile(&p->H, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN, FILE_NON_DIRECTORY_FILE, NULL, 0);
        if (NT_SUCCESS(s) || i >= 75 || pid == (HANDLE)4 || KeQueryInterruptTime() > 180ull * 10000000) { if (i) DI("programa %u: ha esperado a T500Gpu %u ms", HandleToULong(pid), i * 200); break; }
        Espera(200);
    }
    if (!NT_SUCCESS(s)) { DI("programa %u: no puedo abrir T500Gpu (%08X)", HandleToULong(pid), s); ExFreePoolWithTag(p, TAG); return NULL; }
    s = ObReferenceObjectByHandle(p->H, 0, *IoFileObjectType, KernelMode, (PVOID *)&p->F, NULL);
    if (!NT_SUCCESS(s)) { ZwClose(p->H); ExFreePoolWithTag(p, TAG); return NULL; }
    ExAcquireFastMutex(&g_Llave);
    otra = Busca(pid);                  /* otro hilo del mismo programa ha llegado antes */
    f = otra ? otra->F : p->F;
    ObReferenceObject(f);
    if (!otra) InsertTailList(&g_Puertas, &p->L);
    ExReleaseFastMutex(&g_Llave);
    if (otra) Cierra(p); else DI("programa %u: T500Gpu a traves de la tarjeta", HandleToULong(pid));
    return f;
}
/* una imagen de Windows (GDI), para la GPU: sus paginas, sujetas aqui, a T500Gpu.  En el proceso que la tiene abierta */
static NTSTATUS EnvuelveImagen(TARJETA *t, D3DKMT_HANDLE h, ULONG *Sale)
{
    DXGKARGCB_GETHANDLEDATA g = { 0 };
    T500GPU_K k = { 0 }; T500GPU_MEM m = { 0 };
    PFILE_OBJECT f; VISTA v = { 0 }; NTSTATUS s; DATOS *d; ULONG hechos;
    static LONG visto;
    g.hObject = h; g.Type = DXGK_HANDLE_ALLOCATION;
    d = t->K.DxgkCbGetHandleData(&g);
    if (!d || !Viva(d) || d->Nombre) return STATUS_INVALID_HANDLE;
    k.Tam = (d->Tam + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1); k.Cache = d->Cache;
    if (d->Puesta < k.Tam >> 12 || !Ve(&v, d, (ULONG64)d->Pag << 12)) return STATUS_DEVICE_NOT_READY;       /* aun no esta puesta */
    s = STATUS_INSUFFICIENT_RESOURCES;
    k.Mdl = IoAllocateMdl(v.Va, k.Tam, FALSE, FALSE, NULL);
    if (k.Mdl) {
        __try { MmProbeAndLockPages(k.Mdl, KernelMode, IoWriteAccess); s = STATUS_SUCCESS; }
        __except (EXCEPTION_EXECUTE_HANDLER) { s = GetExceptionCode(); IoFreeMdl(k.Mdl); k.Mdl = NULL; }
    }
    if (NT_SUCCESS(s)) {
        f = Puerta();
        s = f ? Pasa(f, IOCTL_T500GPU_K_ENVUELVE, &k, sizeof(k), &m, sizeof(m), &hechos) : STATUS_DEVICE_NOT_READY;
        if (!NT_SUCCESS(s)) { MmUnlockPages(k.Mdl); IoFreeMdl(k.Mdl); }
        else {
            s = Pasa(f, IOCTL_T500GPU_COMPARTE, &m.Id, sizeof(ULONG), &Sale[0], sizeof(ULONG), &hechos);
            Sale[1] = m.Id; Sale[2] = d->Cache;
        }
        if (f) ObDereferenceObject(f);
    }
    NoVe(&v);
    if (InterlockedIncrement(&visto) <= 40) DI("programa %u: imagen de Windows de %ux%u para la GPU: %08X, nombre %08X", HandleToULong(PsGetCurrentProcessId()), d->Ancho, d->Alto, s, Sale[0]);
    return s;
}
static NTSTATUS APIENTRY Escapa(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_ESCAPE e)
{
    T500D_ESCAPE *d = e->pPrivateDriverData;
    PFILE_OBJECT f;
    ULONG entra, sale;
    UNREFERENCED_PARAMETER(a);
    if (e->PrivateDriverDataSize < sizeof(*d) || !d || d->Magia != MAGIA) return STATUS_INVALID_PARAMETER;
    if (d->Codigo == T500D_DICE) {      /* un aviso de la DLL, al registro */
        const PCSTR n = PsGetProcessImageFileName(PsGetCurrentProcess());
        d->Datos[200] = 0;
        for (ULONG i = 0; d->Datos[i]; i++) if (d->Datos[i] < 32) d->Datos[i] = ' ';
        DI("%s (%u): %s", n ? n : "?", HandleToULong(PsGetCurrentProcessId()), (const char *)d->Datos);
        return STATUS_SUCCESS;
    }
    if (d->Codigo == T500D_ENVUELVE) {
        ULONG r[3] = { 0 };
        d->Estado = EnvuelveImagen(TJ(a), *(ULONG *)d->Datos, r);
        RtlCopyMemory(d->Datos, r, sizeof(r));
        d->Hechos = sizeof(r);
        return STATUS_SUCCESS;
    }
    entra = d->Entra; sale = d->Sale;
    if (entra > T500D_DATOS || sale > T500D_DATOS || d->Codigo < IOCTL_T500GPU_INFO || d->Codigo > IOCTL_T500GPU_ENVUELVE || (d->Codigo & 3)) return STATUS_INVALID_PARAMETER;
    f = Puerta();
    if (!f) return STATUS_DEVICE_NOT_READY;
    {
        ULONG hechos = 0;
        d->Estado = Pasa(f, d->Codigo, d->Datos, entra, d->Datos, sale, &hechos);
        d->Hechos = hechos;
    }
    ObDereferenceObject(f);
    return STATUS_SUCCESS;
}
static VOID Vacia(TARJETA *t) { KIRQL q; KeAcquireSpinLock(&t->Candado, &q); t->Saca = t->Mete; t->Ultima = t->Mandada; KeReleaseSpinLock(&t->Candado, q); }
static NTSTATUS APIENTRY TdrReset(IN_CONST_HANDLE a) { DI("Windows reinicia la tarjeta (TDR)"); Vacia(TJ(a)); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY TdrSigue(IN_CONST_HANDLE a) { UNREFERENCED_PARAMETER(a); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY TdrInfo(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_COLLECTDBGINFO b) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY MotorEstado(IN_CONST_HANDLE a, INOUT_PDXGKARG_QUERYENGINESTATUS e) { UNREFERENCED_PARAMETER(a); e->EngineStatus.Value = 0; e->EngineStatus.Responsive = 1; return STATUS_SUCCESS; }
static NTSTATUS APIENTRY MotorReset(IN_CONST_HANDLE a, INOUT_PDXGKARG_RESETENGINE r) { TARJETA *t = TJ(a); DI("Windows reinicia el motor"); Vacia(t); r->LastAbortedFenceId = t->Mandada; return STATUS_SUCCESS; }
static NTSTATUS APIENTRY MotorGrupo(IN_CONST_HANDLE a, INOUT_DXGKARG_QUERYDEPENDENTENGINEGROUP g) { UNREFERENCED_PARAMETER(a); g->DependentNodeOrdinalMask = 1ull << g->NodeOrdinal; return STATUS_SUCCESS; }
static NTSTATUS APIENTRY CtrlInt(IN_CONST_HANDLE a, IN_CONST_DXGK_INTERRUPT_TYPE b, BOOLEAN c) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); UNREFERENCED_PARAMETER(c); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY EnergiaPide(IN_CONST_HANDLE a, LPCGUID b, PVOID c, SIZE_T d, PVOID e, SIZE_T f, PSIZE_T g) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(b); UNREFERENCED_PARAMETER(c); UNREFERENCED_PARAMETER(d); UNREFERENCED_PARAMETER(e); UNREFERENCED_PARAMETER(f); UNREFERENCED_PARAMETER(g); return STATUS_NOT_SUPPORTED; }

static BOOLEAN g_Avisado;
#ifdef T500_COMPLETA
#include "../T500Display/completa.h"
#endif
static VOID APIENTRY Descarga(VOID)
{
    if (g_Avisado) PsSetCreateProcessNotifyRoutine(AlAcabar, TRUE);
    while (!IsListEmpty(&g_Puertas)) Cierra(CONTAINING_RECORD(RemoveHeadList(&g_Puertas), PUERTA, L));
    KFuera();
    DI("---- T500Dibujo descargado ----");
}

#ifdef T500_COMPLETA
NTSTATUS CompletaEntrada(PDRIVER_OBJECT Drv, PUNICODE_STRING Clave)
#else
DRIVER_INITIALIZE DriverEntry;
NTSTATUS DriverEntry(PDRIVER_OBJECT Drv, PUNICODE_STRING Clave)
#endif
{
    DRIVER_INITIALIZATION_DATA d;
    ULONG s = (ULONG)(KeQueryInterruptTime() / 10000000);
    NTSTATUS st;
#ifndef T500_COMPLETA
    ExInitializeDriverRuntime(DrvRtPoolNxOptIn);
#endif
    Log("---- T500Dibujo, a los %u s de encender ----", s);
    /* de momento solo se carga a mano: si algo va mal, al reiniciar Windows arranca sin el */
#ifndef T500_COMPLETA
    if (s < 120) { Log("no se carga al encender"); return STATUS_DEVICE_NOT_READY; }
#endif
    if (!Prepara()) { Log("sin memoria"); return STATUS_INSUFFICIENT_RESOURCES; }
    InitializeListHead(&g_Puertas);
    ExInitializeFastMutex(&g_Llave);
    st = PsSetCreateProcessNotifyRoutine(AlAcabar, FALSE);
    if (!NT_SUCCESS(st)) { Log("sin avisos de programas: %08X", st); return st; }
    g_Avisado = TRUE;
    RtlZeroMemory(&d, sizeof(d));
    d.Version = DXGKDDI_INTERFACE_VERSION;
    d.DxgkDdiAddDevice = Anade;
    d.DxgkDdiStartDevice = Arranca;
    d.DxgkDdiStopDevice = Para;
    d.DxgkDdiRemoveDevice = Quita;
    d.DxgkDdiDispatchIoRequest = Io;
    d.DxgkDdiInterruptRoutine = Interrupcion;
    d.DxgkDdiDpcRoutine = Dpc;
    d.DxgkDdiQueryChildRelations = HijosRel;
    d.DxgkDdiQueryChildStatus = HijoEstado;
    d.DxgkDdiQueryDeviceDescriptor = HijoDescr;
    d.DxgkDdiSetPowerState = Energia;
    d.DxgkDdiNotifyAcpiEvent = Acpi;
    d.DxgkDdiResetDevice = Reinicia;
    d.DxgkDdiUnload = Descarga;
    d.DxgkDdiQueryInterface = Interfaz;
    d.DxgkDdiControlEtwLogging = Etw;
    d.DxgkDdiQueryAdapterInfo = Pregunta;
    d.DxgkDdiCreateDevice = Crea;
    d.DxgkDdiCreateAllocation = CreaMem;
    d.DxgkDdiDestroyAllocation = SueltaMem;
    d.DxgkDdiDescribeAllocation = Describe;
    d.DxgkDdiGetStandardAllocationDriverData = Estandar;
    d.DxgkDdiPatch = Parchea;
    d.DxgkDdiSubmitCommand = Manda;
    d.DxgkDdiPreemptCommand = Expulsa;
    d.DxgkDdiBuildPagingBuffer = Pagina;
    d.DxgkDdiResetFromTimeout = TdrReset;
    d.DxgkDdiRestartFromTimeout = TdrSigue;
    d.DxgkDdiEscape = Escapa;
    d.DxgkDdiCollectDbgInfo = TdrInfo;
    d.DxgkDdiQueryCurrentFence = Valla;
    d.DxgkDdiControlInterrupt = CtrlInt;
    d.DxgkDdiDestroyDevice = Destruye;
    d.DxgkDdiOpenAllocation = AbreMem;
    d.DxgkDdiCloseAllocation = CierraMem;
    d.DxgkDdiRender = Dibuja;
    d.DxgkDdiPresent = Ensena;
    d.DxgkDdiCreateContext = CreaCtx;
    d.DxgkDdiDestroyContext = Destruye;
    d.DxgkDdiRenderKm = DibujaK;
    d.DxgkDdiQueryDependentEngineGroup = MotorGrupo;
    d.DxgkDdiQueryEngineStatus = MotorEstado;
    d.DxgkDdiResetEngine = MotorReset;
    d.DxgkDdiCancelCommand = Cancela;
    d.DxgkDdiSetPowerComponentFState = EnergiaParte;
    d.DxgkDdiPowerRuntimeControlRequest = EnergiaPide;
    d.DxgkDdiGetNodeMetadata = Nodo;
#ifdef T500_COMPLETA
    PonPantalla(&d);
#endif
    st = DxgkInitialize(Drv, Clave, &d);
    Log("registro en dxgkrnl (version %X): %08X", (ULONG)d.Version, st);
    if (!NT_SUCCESS(st)) PsSetCreateProcessNotifyRoutine(AlAcabar, TRUE);
    return st;
}
