/*
 * pantalla.h - T500Venus: el video en su capa de la pantalla.  Lo incluye venus.c.
 *
 * Los programas hablan solo con este driver (common/t500video.h); el que maneja la pantalla es T500Display y se le llama por el objeto
 * \Callback\T500Video.  Aqui se decide de quien es la pantalla y se vuelve al escritorio si el programa se cierra o se cuelga.
 * Orden de los cerrojos: primero g_CerrojoPant, luego g_Cerrojo.
 */
#pragma once
static PCALLBACK_OBJECT g_Pant;
static WDFWAITLOCK g_CerrojoPant;
static WDFTIMER g_RelojPant;
static WDFFILEOBJECT g_DuenyoPant;
static ULONGLONG g_UltPant;             /* cuando dio senales de vida el programa */

static NTSTATUS PantPedir(VIDEO_PEDIDO *P, ULONG Que)
{
    P->Tam = sizeof(*P); P->Que = Que; P->St = STATUS_NOT_FOUND;        /* lo que queda si T500Display no esta */
    if (g_Pant) ExNotifyCallback(g_Pant, T500VIDEO_MAGIA, P);
    return P->St;
}

/* F = NULL: sea de quien sea */
static VOID PantSoltar(WDFFILEOBJECT F)
{
    WdfWaitLockAcquire(g_CerrojoPant, NULL);
    if (g_DuenyoPant && (!F || F == g_DuenyoPant)) {
        VIDEO_PEDIDO p = { 0 };
        PantPedir(&p, PED_QUITAR);
        g_DuenyoPant = NULL;
    }
    WdfWaitLockRelease(g_CerrojoPant);
}

static VOID EvtRelojPant(WDFTIMER T)
{
    BOOLEAN colgado, sigue;
    UNREFERENCED_PARAMETER(T);
    WdfWaitLockAcquire(g_CerrojoPant, NULL);
    colgado = g_DuenyoPant && KeQueryInterruptTime() - g_UltPant > 2 * 10000000ull;
    WdfWaitLockRelease(g_CerrojoPant);
    if (colgado) { Log("el programa que ensenaba el video no contesta: vuelve el escritorio"); PantSoltar(NULL); }
    WdfWaitLockAcquire(g_CerrojoPant, NULL);
    sigue = g_DuenyoPant != NULL && !g_Dormido;
    if (sigue) WdfTimerStart(g_RelojPant, WDF_REL_TIMEOUT_IN_MS(500));
    WdfWaitLockRelease(g_CerrojoPant);
}

/* La primera de la lista de Venus, sin copiarla: T500Display recibe sus paginas. */
static NTSTATUS PantVenus(WDFFILEOBJECT F, VIDEO_PEDIDO *P)
{
    NTSTATUS st = STATUS_INVALID_PARAMETER;
    WdfWaitLockAcquire(g_Cerrojo, NULL);
    if (!Suya(F) || g_S.SuMemoria) st = STATUS_INVALID_DEVICE_STATE;
    else if (g_S.Lee != g_S.Pone && g_S.Lista[g_S.Lee % N_LISTA] == P->M.Indice) {
        const BUF *b = &g_B[P->M.Indice];
        P->M.Ancho = g_S.VisAn; P->M.Alto = g_S.VisAl; P->M.Paso = ALINEA(g_S.An, 128);
        P->Pfn = MmGetMdlPfnArray(b->M.Mdl); P->Paginas = b->M.Tam >> PAGE_SHIFT; P->Desde = 0; P->Uv = P->M.Paso * g_S.Al; P->Va = b->Va; P->Limpiar = FALSE;
        st = PantPedir(P, PED_MOSTRAR);
        if (NT_SUCCESS(st)) {
            VENUS_IMAGEN i = { 0 };
            i.Indice = P->M.Indice;
            Imagen(&i, NULL, 0);                    /* ya esta girada en otro sitio: se le devuelve a Venus */
        }
    }
    WdfWaitLockRelease(g_Cerrojo);
    return st;
}

static VOID PantOrden(WDFREQUEST R, WDFFILEOBJECT F, ULONG Code, PVOID E, size_t TE, PVOID S, size_t TS)
{
    VIDEO_PEDIDO p = { 0 };
    NTSTATUS st = STATUS_INVALID_PARAMETER;
    ULONG_PTR hecho = 0;
    const BOOLEAN pone = Code == IOCTL_VIDEO_MOSTRAR || Code == IOCTL_VIDEO_SITIO;
    WdfWaitLockAcquire(g_CerrojoPant, NULL);
    if (g_DuenyoPant == F) g_UltPant = KeQueryInterruptTime();
    if (pone) {
        if (TE < sizeof(p.M)) goto fin;
        RtlCopyMemory(&p.M, E, sizeof(p.M));
        if (p.M.Version != T500VIDEO_VERSION) goto fin;
        if (!F || g_Dormido) { st = STATUS_DEVICE_NOT_READY; goto fin; }
        if (g_DuenyoPant && g_DuenyoPant != F) { st = STATUS_DEVICE_BUSY; goto fin; }
    }
    switch (Code) {
    case IOCTL_VIDEO_MOSTRAR:
        if (p.M.Flags & VID_VENUS) st = PantVenus(F, &p);
        else {
            PMDL m;
            if (!S || p.M.Paso < 16 || p.M.Paso > 8192 || p.M.Alto < 16 || p.M.Alto > 1920 || TS < (size_t)p.M.Paso * p.M.Alto * 3 / 2) break;
            if (!NT_SUCCESS(st = WdfRequestRetrieveOutputWdmMdl(R, &m))) break;
            p.Desde = MmGetMdlByteOffset(m); p.Pfn = MmGetMdlPfnArray(m); p.Paginas = (ULONG)ADDRESS_AND_SIZE_TO_SPAN_PAGES(MmGetMdlVirtualAddress(m), MmGetMdlByteCount(m));
            p.Uv = p.M.Paso * p.M.Alto; p.Va = S; p.Limpiar = TRUE;
            st = PantPedir(&p, PED_MOSTRAR);
        }
        if (NT_SUCCESS(st) && !g_DuenyoPant) {
            g_DuenyoPant = F; g_UltPant = KeQueryInterruptTime();
            WdfTimerStart(g_RelojPant, WDF_REL_TIMEOUT_IN_MS(500));
        }
        break;
    case IOCTL_VIDEO_SITIO: st = g_DuenyoPant == F ? PantPedir(&p, PED_SITIO) : STATUS_INVALID_DEVICE_STATE; break;
    case IOCTL_VIDEO_QUITAR:
        st = STATUS_SUCCESS;
        if (g_DuenyoPant == F) { st = PantPedir(&p, PED_QUITAR); g_DuenyoPant = NULL; }
        break;
    case IOCTL_VIDEO_ROTADOR:
        if (TE < sizeof(ULONG)) break;
        p.Modo = *(ULONG *)E;
        st = PantPedir(&p, PED_ROTADOR);
        break;
    case IOCTL_VIDEO_ESTADO:
        if (TS < sizeof(p.E)) break;
        st = PantPedir(&p, PED_ESTADO);
        if (NT_SUCCESS(st)) { RtlCopyMemory(S, &p.E, sizeof(p.E)); hecho = sizeof(p.E); }
        break;
    }
fin:
    WdfWaitLockRelease(g_CerrojoPant);
    WdfRequestCompleteWithInformation(R, st, hecho);
}

/* Para saber que Windows se apaga hace falta un dispositivo de control (el de T500Display lo maneja dxgkrnl y no avisa). */
static WDFDEVICE g_Control;
static VOID EvtApagado(WDFDEVICE D) { VIDEO_PEDIDO p = { 0 }; UNREFERENCED_PARAMETER(D); PantPedir(&p, PED_APAGAR); }

static VOID ControlPoner(WDFDEVICE Dev)
{
    DECLARE_CONST_UNICODE_STRING(sddl, L"D:P(A;;GA;;;SY)");
    PWDFDEVICE_INIT i = WdfControlDeviceInitAllocate(WdfDeviceGetDriver(Dev), &sddl);
    if (!i) return;
    WdfControlDeviceInitSetShutdownNotification(i, EvtApagado, WdfDeviceShutdown);
    if (!NT_SUCCESS(WdfDeviceCreate(&i, WDF_NO_OBJECT_ATTRIBUTES, &g_Control))) { WdfDeviceInitFree(i); g_Control = NULL; return; }
    WdfControlFinishInitializing(g_Control);
}
/* Al irse el dispositivo; si no, el driver no se puede descargar */
static VOID EvtAdios(WDFOBJECT D) { UNREFERENCED_PARAMETER(D); if (g_Control) { WdfObjectDelete(g_Control); g_Control = NULL; } }

static NTSTATUS PantPreparar(WDFDEVICE Dev)
{
    UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\Callback\\T500Video");
    OBJECT_ATTRIBUTES oa; WDF_OBJECT_ATTRIBUTES at; WDF_TIMER_CONFIG tc; NTSTATUS st;
    if (!g_Pant) {
        InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_PERMANENT, NULL, NULL);
        if (!NT_SUCCESS(ExCreateCallback(&g_Pant, &oa, TRUE, TRUE))) g_Pant = NULL;
    }
    WDF_OBJECT_ATTRIBUTES_INIT(&at);
    at.ParentObject = Dev;
    st = WdfWaitLockCreate(&at, &g_CerrojoPant);
    if (!NT_SUCCESS(st)) return st;
    WDF_TIMER_CONFIG_INIT(&tc, EvtRelojPant);
    tc.AutomaticSerialization = FALSE;
    WDF_OBJECT_ATTRIBUTES_INIT(&at);
    at.ParentObject = Dev;
    at.ExecutionLevel = WdfExecutionLevelPassive;
    ControlPoner(Dev);
    return WdfTimerCreate(&tc, &at, &g_RelojPant);
}
