/* completa.h - la mitad de la pantalla de la tarjeta entera.  Lo incluye T500Dibujo.c con T500_COMPLETA.
 *
 * Windows (dwm) compone el escritorio con la GPU en una imagen y pide que se vea (SetVidPnSourceAddress).  Un hilo espera a que la GPU acabe,
 * la gira con el rotador a la imagen de la DPU que no se ve y pide el cambio.  A Windows se le dice que ya se ve en el refresco siguiente a EMPEZAR con ella,
 * no al acabar: la anterior ya esta girada y puede volver a pintar en ella mientras.  Antes iba todo en fila y no cabia en un refresco.
 * Los modos, el panel, el brillo y la energia los sigue llevando lo que ya habia (bdd_*.cxx, dpu.cxx).
 */
#pragma once
#pragma warning(disable: 4055 4152 4054)
enum { B_ANADE, B_QUITA, B_ARRANCA, B_PARA, B_REINICIA, B_IO, B_INTERRUPCION, B_DPC, B_HIJOS, B_HIJO, B_DESCR, B_ENERGIA, B_PUNTERO, B_PUNTEROF, B_VALE, B_RECOMIENDA, B_ENUMERA, B_VISIBLE, B_PONE, B_GIRO, B_MODOS, B_SABE, B_SUELTA, B_AZUL, B_AZULP, B_LINEA, B_BRILLO };
PVOID BddFuncion(ULONG n);              /* bdd_ddi.cxx */
BOOLEAN BddEnsena(PMDL Mdl, PVOID Va, LONG Paso, ULONG An, ULONG Al);
VOID DpuDireccion(ULONG64 Dir);         /* dpu.cxx: la direccion que se le dice a Windows cuando se este viendo lo ultimo que se ha pintado */
VOID DpuAvisarC(BOOLEAN Si);
VOID DpuRgba(BOOLEAN Si);

static struct { DATOS *volatile Nueva; DATOS *Ahora; ULONG64 Dir; KMUTEX Llave; KEVENT Hay; PETHREAD Hilo; volatile BOOLEAN Fin; volatile LONG Altas, YaN; LONG Vistas, Mal; ULONG64 Us; } g_Pan;

static VOID Ensenala(DATOS *d)          /* con la llave */
{
    VISTA v = { 0 };
    LARGE_INTEGER f, a = KeQueryPerformanceCounter(&f), b;
    BOOLEAN ok;
    DpuDireccion(d->Dir);
    if (d->Nombre || d->Clase == 1) GpuAcaba(d->Trabajo);
    b = KeQueryPerformanceCounter(NULL);
    ok = Ve(&v, d, d->Dir);
    DpuRgba(d->Dxgi == 27 || d->Dxgi == 28 || d->Dxgi == 29);
    if (ok) ok = BddEnsena(d->Nombre ? d->K.Mdl : v.Mdl, v.Va, (LONG)d->Paso, d->Ancho, d->Alto);
    NoVe(&v);
    if (ok) g_Pan.Vistas++; else g_Pan.Mal++;
    DpuRgba(FALSE);
    static LONG gpu;
    if (d->Nombre || (d->Clase == 1 && d->Trabajo)) {            /* cada 200 imagenes seguidas de la GPU: a cuantas por segundo y donde se va el tiempo */
        static LONG n; static LONG64 t0, esp, gir; static ULONG64 us0; static LONG64 antes; static ULONG directas;
        const LONG64 c = KeQueryPerformanceCounter(NULL).QuadPart;
        gpu++;
        if (!n || a.QuadPart - antes > f.QuadPart / 5) { T500GPU_CUENTA k = { 0 }; KPide(IOCTL_T500GPU_K_ULTIMO, NULL, 0, &k, sizeof(k)); us0 = k.Us; n = 0; t0 = a.QuadPart; esp = gir = 0; directas = 0; }
        n++; if (!d->DeDwm) directas++; antes = c; esp += b.QuadPart - a.QuadPart; gir += c - b.QuadPart;
        if (n == 200) {
            T500GPU_CUENTA k = { 0 }; const LONG64 us = max((c - t0) * 1000000 / f.QuadPart, 1);
            KPide(IOCTL_T500GPU_K_ULTIMO, NULL, 0, &k, sizeof(k));
            DI("fluidez: %u imagenes por segundo; cada una: esperar a la GPU %u us, girar %u us; la GPU trabaja %u us por imagen (%u%%), a %u MHz; directas %u de 200; %d cambios al momento desde que se encendio", (ULONG)(199000000ll / us), (ULONG)(esp * 1000000 / f.QuadPart / 200), (ULONG)(gir * 1000000 / f.QuadPart / 200), (ULONG)((k.Us - us0) / 200), (ULONG)((k.Us - us0) * 100 / us), k.MHz, directas, g_Pan.YaN);
            n = 0;
        }
    }
    if (g_Pan.Vistas + g_Pan.Mal <= 4 || (d->Nombre && gpu <= 20) || (ok && g_Pan.Vistas % 6000 == 0) || (!ok && g_Pan.Mal < 20)) {
        const LARGE_INTEGER c = KeQueryPerformanceCounter(NULL);
        DI("pantalla: %s %ux%u, formato %u, nombre %08X, en %llX: esperar a la GPU %u us, girar %u us; %d bien, %d mal, %d cambios", ok ? "imagen" : "NO SE PUEDE VER", d->Ancho, d->Alto, d->Dxgi, d->Nombre, d->Dir,
           (ULONG)((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart), (ULONG)((c.QuadPart - b.QuadPart) * 1000000 / f.QuadPart), g_Pan.Vistas, g_Pan.Mal, g_Pan.Altas);
    }
}
static VOID HiloPantalla(PVOID c)
{
    UNREFERENCED_PARAMETER(c);
    KeSetPriorityThread(KeGetCurrentThread(), LOW_REALTIME_PRIORITY + 2);
    while (!g_Pan.Fin) {
        LARGE_INTEGER t;
        NTSTATUS s;
        DATOS *d;
        t.QuadPart = -1000000;          /* 100 ms: en la imagen que Windows pinta con la CPU no avisa de los cambios */
        s = KeWaitForSingleObject(&g_Pan.Hay, Executive, KernelMode, FALSE, g_Pan.Ahora && !g_Pan.Ahora->Nombre ? &t : NULL);
        if (g_Pan.Fin) break;
        KeWaitForSingleObject(&g_Pan.Llave, Executive, KernelMode, FALSE, NULL);
        d = InterlockedExchangePointer((PVOID volatile *)&g_Pan.Nueva, NULL);
        if (d) g_Pan.Ahora = d;
        if (g_Pan.Ahora) Ensenala(g_Pan.Ahora);
        KeReleaseMutex(&g_Pan.Llave, FALSE);
    }
    PsTerminateSystemThread(STATUS_SUCCESS);
}
static VOID PantallaCambia(DATOS *d) { if (d == g_Pan.Ahora) KeSetEvent(&g_Pan.Hay, 0, FALSE); }
static VOID PantallaOlvida(DATOS *d)
{
    if (!g_Pan.Hilo) return;
    KeWaitForSingleObject(&g_Pan.Llave, Executive, KernelMode, FALSE, NULL);
    InterlockedCompareExchangePointer((PVOID volatile *)&g_Pan.Nueva, NULL, d);
    if (g_Pan.Ahora == d) g_Pan.Ahora = NULL;
    KeReleaseMutex(&g_Pan.Llave, FALSE);
}

static volatile BOOLEAN g_DeJuego;
static BOOLEAN SuPantalla(VOID) { return g_DeJuego; }       /* sin la llave: el hilo la tiene cogida mientras espera a la GPU */
/* a cualquier nivel, tambien desde una interrupcion */
static NTSTATUS APIENTRY PDireccion(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_SETVIDPNSOURCEADDRESS p)
{
    DATOS *d = p->hAllocation;
    UNREFERENCED_PARAMETER(a);
    if (!d) return STATUS_SUCCESS;
    d->Dir = (ULONG64)p->PrimaryAddress.QuadPart;
    g_DeJuego = (BOOLEAN)(d->Libre[0] == 1 || d->Clase == 1);
    if (KeGetCurrentIrql() == PASSIVE_LEVEL) DI("ensenar %ux%u, avisos %X, en %u:%llX", d->Ancho, d->Alto, p->Flags.Value, p->PrimarySegment, d->Dir);
    if (p->Flags.FlipImmediate) InterlockedIncrement(&g_Pan.YaN);
    InterlockedExchangePointer((PVOID volatile *)&g_Pan.Nueva, d);
    if (KeGetCurrentIrql() <= DISPATCH_LEVEL) KeSetEvent(&g_Pan.Hay, IO_VIDEO_INCREMENT, FALSE);
    if (KeGetCurrentIrql() > PASSIVE_LEVEL) InterlockedIncrement(&g_Pan.Altas);
    if (KeGetCurrentIrql() > DISPATCH_LEVEL) g_T.K.DxgkCbQueueDpc(g_T.K.DeviceHandle);
    return STATUS_SUCCESS;
}
static VOID APIENTRY PDpc(IN_CONST_PVOID c)
{
    if (g_Pan.Nueva) KeSetEvent(&g_Pan.Hay, IO_VIDEO_INCREMENT, FALSE);
    ((PDXGKDDI_DPC_ROUTINE)BddFuncion(B_DPC))(c);
}
static VOID PantallaPara(VOID)
{
    if (!g_Pan.Hilo) return;
    g_Pan.Fin = TRUE;
    KeSetEvent(&g_Pan.Hay, 0, FALSE);
    KeWaitForSingleObject(g_Pan.Hilo, Executive, KernelMode, FALSE, NULL);
    ObDereferenceObject(g_Pan.Hilo);
    g_Pan.Hilo = NULL; g_Pan.Nueva = g_Pan.Ahora = NULL;
    DI("pantalla parada: %d imagenes, %d que no; %d cambios pedidos por Windows sin pasar por el modo", g_Pan.Vistas, g_Pan.Mal, g_Pan.Altas);
}
static NTSTATUS APIENTRY PArranca(IN_CONST_PVOID c, IN_PDXGK_START_INFO i, IN_PDXGKRNL_INTERFACE k, OUT_PULONG f, OUT_PULONG h)
{
    ULONG cero1, cero2;
    HANDLE hl = NULL;
    NTSTATUS s = ((PDXGKDDI_START_DEVICE)BddFuncion(B_ARRANCA))(c, i, k, f, h);
    DI("la pantalla: %08X", s);
    if (!NT_SUCCESS(s)) return s;
    KeInitializeMutex(&g_Pan.Llave, 0);
    KeInitializeEvent(&g_Pan.Hay, SynchronizationEvent, FALSE);
    g_Pan.Fin = FALSE; g_Pan.Vistas = g_Pan.Mal = 0;
    KeInitializeEvent(&g_T.Hay, SynchronizationEvent, FALSE);
    KeInitializeSpinLock(&g_T.Candado);
    s = Arranca(c, i, k, &cero1, &cero2);
    if (NT_SUCCESS(s)) s = PsCreateSystemThread(&hl, THREAD_ALL_ACCESS, NULL, NULL, NULL, HiloPantalla, NULL);
    if (NT_SUCCESS(s)) { ObReferenceObjectByHandle(hl, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)&g_Pan.Hilo, NULL); ZwClose(hl); }
    if (!NT_SUCCESS(s)) { DI("no arranca: %08X", s); Para(c); ((PDXGKDDI_STOP_DEVICE)BddFuncion(B_PARA))(c); }
    return s;
}
static NTSTATUS APIENTRY PPara(IN_CONST_PVOID c) { DpuAvisarC(FALSE); PantallaPara(); Para(c); return ((PDXGKDDI_STOP_DEVICE)BddFuncion(B_PARA))(c); }
static NTSTATUS APIENTRY PSuelta(IN_CONST_PVOID c, D3DDDI_VIDEO_PRESENT_TARGET_ID t, PDXGK_DISPLAY_INFORMATION i)
{
    DpuAvisarC(FALSE); PantallaPara(); Para(c);
    return ((PDXGKDDI_STOP_DEVICE_AND_RELEASE_POST_DISPLAY_OWNERSHIP)BddFuncion(B_SUELTA))(c, t, i);
}
static NTSTATUS APIENTRY PControl(IN_CONST_HANDLE a, IN_CONST_DXGK_INTERRUPT_TYPE t, BOOLEAN si) { UNREFERENCED_PARAMETER(a); if (t == DXGK_INTERRUPT_CRTC_VSYNC) DpuAvisarC(si); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY PPaleta(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_SETPALETTE p) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(p); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY PCaptura(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_STOPCAPTURE p) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(p); return STATUS_SUCCESS; }
static NTSTATUS APIENTRY PTopologia(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_RECOMMENDVIDPNTOPOLOGY_CONST p) { UNREFERENCED_PARAMETER(a); UNREFERENCED_PARAMETER(p); return STATUS_GRAPHICS_NO_RECOMMENDED_VIDPN_TOPOLOGY; }

/* los pasos de Windows para poner un modo, con su resultado */
static NTSTATUS APIENTRY PVale(IN_CONST_HANDLE a, INOUT_PDXGKARG_ISSUPPORTEDVIDPN p) { const NTSTATUS s = ((PDXGKDDI_ISSUPPORTEDVIDPN)BddFuncion(B_VALE))(a, p); DI("modo: vale? %08X, %u", s, p->IsVidPnSupported); return s; }
static NTSTATUS APIENTRY PEnumera(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_ENUMVIDPNCOFUNCMODALITY_CONST p) { const NTSTATUS s = ((PDXGKDDI_ENUMVIDPNCOFUNCMODALITY)BddFuncion(B_ENUMERA))(a, p); if (!NT_SUCCESS(s)) DI("modo: enumerar %08X", s); return s; }
static NTSTATUS APIENTRY PPone(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_COMMITVIDPN_CONST p) { const NTSTATUS s = ((PDXGKDDI_COMMITVIDPN)BddFuncion(B_PONE))(a, p); DI("modo: poner %08X, avisos %X, imagen %p", s, *(const UINT *)&p->Flags, p->hPrimaryAllocation); return s; }
static NTSTATUS APIENTRY PVisible(IN_CONST_HANDLE a, IN_CONST_PDXGKARG_SETVIDPNSOURCEVISIBILITY p) { const NTSTATUS s = ((PDXGKDDI_SETVIDPNSOURCEVISIBILITY)BddFuncion(B_VISIBLE))(a, p); DI("modo: visible %u: %08X", p->Visible, s); return s; }

static VOID PonPantalla(DRIVER_INITIALIZATION_DATA *d)
{
    d->DxgkDdiAddDevice = (PDXGKDDI_ADD_DEVICE)BddFuncion(B_ANADE);
    d->DxgkDdiRemoveDevice = (PDXGKDDI_REMOVE_DEVICE)BddFuncion(B_QUITA);
    d->DxgkDdiStartDevice = PArranca;
    d->DxgkDdiStopDevice = PPara;
    d->DxgkDdiStopDeviceAndReleasePostDisplayOwnership = PSuelta;
    d->DxgkDdiResetDevice = (PDXGKDDI_RESET_DEVICE)BddFuncion(B_REINICIA);
    d->DxgkDdiDispatchIoRequest = (PDXGKDDI_DISPATCH_IO_REQUEST)BddFuncion(B_IO);
    d->DxgkDdiInterruptRoutine = (PDXGKDDI_INTERRUPT_ROUTINE)BddFuncion(B_INTERRUPCION);
    d->DxgkDdiDpcRoutine = PDpc;
    d->DxgkDdiQueryChildRelations = (PDXGKDDI_QUERY_CHILD_RELATIONS)BddFuncion(B_HIJOS);
    d->DxgkDdiQueryChildStatus = (PDXGKDDI_QUERY_CHILD_STATUS)BddFuncion(B_HIJO);
    d->DxgkDdiQueryDeviceDescriptor = (PDXGKDDI_QUERY_DEVICE_DESCRIPTOR)BddFuncion(B_DESCR);
    d->DxgkDdiSetPowerState = (PDXGKDDI_SET_POWER_STATE)BddFuncion(B_ENERGIA);
    d->DxgkDdiSetPalette = PPaleta;
    d->DxgkDdiSetPointerPosition = (PDXGKDDI_SETPOINTERPOSITION)BddFuncion(B_PUNTERO);
    d->DxgkDdiSetPointerShape = (PDXGKDDI_SETPOINTERSHAPE)BddFuncion(B_PUNTEROF);
    d->DxgkDdiIsSupportedVidPn = PVale;
    d->DxgkDdiRecommendFunctionalVidPn = (PDXGKDDI_RECOMMENDFUNCTIONALVIDPN)BddFuncion(B_RECOMIENDA);
    d->DxgkDdiEnumVidPnCofuncModality = PEnumera;
    d->DxgkDdiSetVidPnSourceAddress = PDireccion;
    d->DxgkDdiSetVidPnSourceVisibility = PVisible;
    d->DxgkDdiCommitVidPn = PPone;
    d->DxgkDdiUpdateActiveVidPnPresentPath = (PDXGKDDI_UPDATEACTIVEVIDPNPRESENTPATH)BddFuncion(B_GIRO);
    d->DxgkDdiRecommendMonitorModes = (PDXGKDDI_RECOMMENDMONITORMODES)BddFuncion(B_MODOS);
    d->DxgkDdiRecommendVidPnTopology = PTopologia;
    d->DxgkDdiGetScanLine = (PDXGKDDI_GETSCANLINE)BddFuncion(B_LINEA);
    d->DxgkDdiQueryInterface = (PDXGKDDI_QUERY_INTERFACE)BddFuncion(B_BRILLO);
    d->DxgkDdiStopCapture = PCaptura;
    d->DxgkDdiControlInterrupt = PControl;
    d->DxgkDdiQueryVidPnHWCapability = (PDXGKDDI_QUERYVIDPNHWCAPABILITY)BddFuncion(B_SABE);
    d->DxgkDdiSystemDisplayEnable = (PDXGKDDI_SYSTEM_DISPLAY_ENABLE)BddFuncion(B_AZUL);
    d->DxgkDdiSystemDisplayWrite = (PDXGKDDI_SYSTEM_DISPLAY_WRITE)BddFuncion(B_AZULP);
}
