/* mueve.h - lo que T500Dibujo hace con la CPU: apuntar las paginas de la apertura y copiar entre imagenes (GDI y ventanas).  Lo incluye T500Dibujo.c. */
#pragma once
static ULONG *g_Pfn;                    /* pagina de la apertura -> pagina de la RAM; 0 = nada */
static FAST_MUTEX g_LlaveK;
static FAST_MUTEX g_LlaveP;             /* las paginas puestas y las imagenes que existen */
static LIST_ENTRY g_Vivas;
static HANDLE g_KH;                     /* \Device\T500Gpu, para el propio driver */
static PFILE_OBJECT g_KF;
static LONG g_VistoCopia;

static BOOLEAN Prepara(VOID)
{
    ExInitializeFastMutex(&g_LlaveK);
    ExInitializeFastMutex(&g_LlaveP);
    InitializeListHead(&g_Vivas);
    g_Pfn = Pide((SIZE_T)(APERTURA >> 12) * 4);
    return g_Pfn != NULL;
}
static NTSTATUS Pasa(PFILE_OBJECT f, ULONG Codigo, PVOID E, ULONG Ne, PVOID S, ULONG Ns, ULONG *Hechos)       /* una orden a T500Gpu */
{
    PDEVICE_OBJECT dev = IoGetRelatedDeviceObject(f); IO_STATUS_BLOCK io = { 0 }; KEVENT ev; PIRP irp; NTSTATUS s;
    KeInitializeEvent(&ev, NotificationEvent, FALSE);
    irp = IoBuildDeviceIoControlRequest(Codigo, dev, Ne ? E : NULL, Ne, Ns ? S : NULL, Ns, FALSE, &ev, &io);
    if (!irp) return STATUS_INSUFFICIENT_RESOURCES;
    IoGetNextIrpStackLocation(irp)->FileObject = f;
    s = IoCallDriver(dev, irp);
    if (s == STATUS_PENDING) { KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL); s = io.Status; }
    *Hechos = NT_SUCCESS(s) ? (ULONG)io.Information : 0;
    return s;
}
static BOOLEAN Viva(DATOS *d)
{
    BOOLEAN r = FALSE;
    ExAcquireFastMutex(&g_LlaveP);
    for (LIST_ENTRY *l = g_Vivas.Flink; l != &g_Vivas && !r; l = l->Flink) r = CONTAINING_RECORD(l, DATOS, L) == d;
    ExReleaseFastMutex(&g_LlaveP);
    return r;
}
static NTSTATUS KPide(ULONG Codigo, PVOID E, ULONG Ne, PVOID S, ULONG Ns)       /* una orden a T500Gpu desde el driver */
{
    IO_STATUS_BLOCK io = { 0 }; NTSTATUS s;
    ExAcquireFastMutex(&g_LlaveK);
    if (!g_KF) {
        UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\Device\\T500Gpu"); OBJECT_ATTRIBUTES oa;
        ExReleaseFastMutex(&g_LlaveK);
        InitializeObjectAttributes(&oa, &n, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
        {
            HANDLE h; PFILE_OBJECT f = NULL;
            s = ZwCreateFile(&h, GENERIC_READ | GENERIC_WRITE | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN, FILE_NON_DIRECTORY_FILE, NULL, 0);
            if (!NT_SUCCESS(s)) return s;
            s = ObReferenceObjectByHandle(h, 0, *IoFileObjectType, KernelMode, (PVOID *)&f, NULL);
            if (!NT_SUCCESS(s)) { ZwClose(h); return s; }
            ExAcquireFastMutex(&g_LlaveK);
            if (!g_KF) { g_KF = f; g_KH = h; h = NULL; }
            ExReleaseFastMutex(&g_LlaveK);
            if (h) { ObDereferenceObject(f); ZwClose(h); }
        }
    } else ExReleaseFastMutex(&g_LlaveK);
    {
        ULONG hechos;
        return Pasa(g_KF, Codigo, E, Ne, S, Ns, &hechos);
    }
}
static VOID KFuera(VOID)
{
    if (g_KF) { ObDereferenceObject(g_KF); ZwClose(g_KH); g_KF = NULL; }
    if (g_Pfn) { ExFreePoolWithTag(g_Pfn, TAG); g_Pfn = NULL; }
}
static VOID GpuAcaba(ULONG N) { T500GPU_ESPERA e = { N, 1000 }; KPide(IOCTL_T500GPU_ESPERA, &e, sizeof(e), NULL, 0); }       /* hasta ese trabajo; 0: todo lo mandado hasta ahora */
static ULONG GpuUltimo(VOID) { T500GPU_CUENTA c = { 0 }; KPide(IOCTL_T500GPU_K_ULTIMO, NULL, 0, &c, sizeof(c)); return c.Mandado; }

/* cuantas imagenes tiene Windows vivas: si no para de subir, alguien no las suelta */
static LONG g_ConN, g_SinN, g_ConNTotal, g_ConNMira;
static VOID CuentaVivas(DATOS *d, LONG n)
{
    static LONG dicho;
    const LONG v = InterlockedAdd(d->Nombre ? &g_ConN : &g_SinN, n);
    if (n > 0 && d->Nombre) InterlockedIncrement(&g_ConNTotal);
    if (d->Nombre && (v - dicho >= 50 || dicho - v >= 50)) { dicho = v; DI("VIVAS: %d imagenes de la GPU (%d miradas; creadas %d en total) y %d de Windows; la ultima, programa %u, %ux%u, clase %u", v, g_ConNMira, g_ConNTotal, g_SinN, HandleToULong(PsGetCurrentProcessId()), d->Ancho, d->Alto, d->Clase); }
}
/* sus paginas, puestas en el nucleo la primera vez que hacen falta */
static PUCHAR Mira(DATOS *d)
{
    if (d->Nombre && !d->Mirado) {
        NTSTATUS s = KPide(IOCTL_T500GPU_K_ABRE, &d->Nombre, sizeof(ULONG), &d->K, sizeof(d->K));      /* si el programa ya la ha soltado, no esta */
        if (NT_SUCCESS(s)) InterlockedIncrement(&g_ConNMira);
        d->Mirado = TRUE;
        if (NT_SUCCESS(s) && d->K.Tam >= d->Tam) d->Va = MmMapLockedPagesSpecifyCache(d->K.Mdl, KernelMode, d->K.Cache ? MmCached : MmWriteCombined, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute);
        if (!d->Va) DI("no puedo mirar la imagen %08X (%08X)", d->Nombre, s);
    }
    return d->Va;
}
#ifdef T500_COMPLETA
static VOID PantallaOlvida(DATOS *d);
#endif
static VOID MemFuera(PVOID h)
{
    DATOS *d = h;
    ExAcquireFastMutex(&g_LlaveP); RemoveEntryList(&d->L); ExReleaseFastMutex(&g_LlaveP);
#ifdef T500_COMPLETA
    PantallaOlvida(d);
#endif
    if (!d->Nombre) DIM("fuera la memoria estandar %u de %ux%u", d->Clase, d->Ancho, d->Alto);
    if (d->Va) MmUnmapLockedPages(d->Va, d->K.Mdl);
    if (d->K.Mem) { const NTSTATUS s = KPide(IOCTL_T500GPU_K_SUELTA, &d->K, sizeof(d->K), NULL, 0); InterlockedDecrement(&g_ConNMira); if (!NT_SUCCESS(s)) DI("no se ha soltado la imagen %08X: %08X", d->Nombre, s); }
    CuentaVivas(d, -1);
    ExFreePoolWithTag(d, TAG);
}

/* una imagen con la CPU: la de T500Gpu, o las paginas que Windows tenga puestas en la apertura */
typedef struct { PUCHAR Va; PMDL Mdl; } VISTA;
static BOOLEAN Ve(VISTA *v, DATOS *d, ULONG64 Dir)
{
    const ULONG p = (ULONG)(Dir >> 12), n = (d->Tam + PAGE_SIZE - 1) >> 12;
    v->Mdl = NULL; v->Va = NULL;
    if (d->Nombre) { v->Va = Mira(d); return v->Va != NULL; }
    if (p + n > (APERTURA >> 12)) return FALSE;
    for (ULONG i = 0; i < n; i++) if (!g_Pfn[p + i]) return FALSE;
    v->Mdl = Pide(MmSizeOfMdl(NULL, (SIZE_T)n << 12));
    if (!v->Mdl) return FALSE;
    MmInitializeMdl(v->Mdl, NULL, (SIZE_T)n << 12);
    v->Mdl->MdlFlags |= MDL_PAGES_LOCKED;
    for (ULONG i = 0; i < n; i++) MmGetMdlPfnArray(v->Mdl)[i] = g_Pfn[p + i];
    v->Va = MmMapLockedPagesSpecifyCache(v->Mdl, KernelMode, d->Cache ? MmCached : MmWriteCombined, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute);
    if (v->Va) return TRUE;
    ExFreePoolWithTag(v->Mdl, TAG); v->Mdl = NULL;
    return FALSE;
}
static VOID NoVe(VISTA *v) { if (v->Mdl) { MmUnmapLockedPages(v->Va, v->Mdl); ExFreePoolWithTag(v->Mdl, TAG); v->Mdl = NULL; } }

static BOOLEAN Rojo(const DATOS *d) { return d->Dxgi == 28 || d->Dxgi == 27 || d->Dxgi == 29; }       /* R8G8B8A8 */
static VOID Copia(const ORDEN *o)
{
    const RECT *l = (const RECT *)(o + 1);
    DATOS *de = o->De, *a = o->A;
    const LONG dw = o->RA.right - o->RA.left, dh = o->RA.bottom - o->RA.top, sw = o->RDe.right - o->RDe.left, sh = o->RDe.bottom - o->RDe.top;
    VISTA s = { 0 }, d = { 0 };
    BOOLEAN bien = a->Paso >= a->Ancho * 4 && (!de || de->Paso >= de->Ancho * 4) && Ve(&d, a, o->DirA) && (!de || Ve(&s, de, o->DirDe));
    if (InterlockedIncrement(&g_VistoCopia) <= 30) DI("%s %dx%d a %dx%d, %u trozos: %s", de ? "copiar" : "color", sw, sh, dw, dh, o->N, bien ? "bien" : "NO SE VEN SUS PAGINAS");
    if (bien && de && de->Nombre) GpuAcaba(o->Pag);
    if (bien && dw > 0 && dh > 0 && (!de || (sw > 0 && sh > 0))) for (ULONG i = 0; i < o->N; i++) {
        const LONG x0 = max(max(l[i].left, o->RA.left), 0), x1 = min(min(l[i].right, o->RA.right), (LONG)a->Ancho), y1 = min(min(l[i].bottom, o->RA.bottom), (LONG)a->Alto);
        for (LONG y = max(max(l[i].top, o->RA.top), 0); y < y1 && x1 > x0; y++) {
            ULONG *q = (ULONG *)(d.Va + (SIZE_T)y * a->Paso);
            if (!de) { for (LONG x = x0; x < x1; x++) q[x] = o->Color; continue; }
            {
                const LONG sy = o->RDe.top + (dh == sh ? y - o->RA.top : (LONG)((LONG64)(y - o->RA.top) * sh / dh));
                const ULONG *w;
                if (sy < 0 || sy >= (LONG)de->Alto) continue;
                w = (const ULONG *)(s.Va + (SIZE_T)sy * de->Paso);
                if (dw == sw && Rojo(de) == Rojo(a)) {
                    const LONG sx = o->RDe.left + x0 - o->RA.left, n = min(x1 - x0, (LONG)de->Ancho - sx);
                    if (sx >= 0 && n > 0) RtlCopyMemory(q + x0, w + sx, (SIZE_T)n * 4);
                } else for (LONG x = x0; x < x1; x++) {
                    const LONG sx = o->RDe.left + (LONG)((LONG64)(x - o->RA.left) * sw / dw);
                    ULONG c = sx >= 0 && sx < (LONG)de->Ancho ? w[sx] : 0;
                    if (Rojo(de) != Rojo(a)) c = (c & 0xFF00FF00) | ((c >> 16) & 0xFF) | ((c & 0xFF) << 16);
                    q[x] = c;
                }
            }
        }
    }
    __dsb(_ARM64_BARRIER_SY);
    NoVe(&s); NoVe(&d);
}
#ifdef T500_COMPLETA
static VOID PantallaCambia(DATOS *d);
#endif
static VOID Ejecuta(const UCHAR *Datos, UINT Tam)
{
    for (UINT x = 0; x + sizeof(ORDEN) <= Tam; ) {
        const ORDEN *o = (const ORDEN *)(Datos + x);
        if (o->Magia != MAGIA || o->Tam < sizeof(ORDEN) || x + o->Tam > Tam) break;
        switch (o->Tipo) {
        case O_PAGINAS: case O_FUERA: {
            const BOOLEAN pone = o->Tipo == O_PAGINAS;
            ExAcquireFastMutex(&g_LlaveP);
            for (ULONG i = 0; i < o->N && o->Pag + i < (APERTURA >> 12); i++) g_Pfn[o->Pag + i] = pone ? ((const ULONG *)(o + 1))[i] : 0;
            for (LIST_ENTRY *l = g_Vivas.Flink; o->A && l != &g_Vivas; l = l->Flink) {
                DATOS *d = CONTAINING_RECORD(l, DATOS, L);
                if (d != o->A) continue;
                if (!pone) d->Puesta = 0;
                else { if (!o->Color) { d->Pag = o->Pag; d->Puesta = 0; } d->Puesta += o->N; }
                break;
            }
            ExReleaseFastMutex(&g_LlaveP);
            break;
        }
        case O_COPIA: case O_COLOR:
            Copia(o);
#ifdef T500_COMPLETA
            PantallaCambia(o->A);
#endif
            break;
        }
        x += o->Tam;
    }
}
