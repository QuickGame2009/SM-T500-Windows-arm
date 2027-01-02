// video.h - el video en la capa VIG0, debajo del escritorio, que pasa a DMA0 con un hueco transparente.  Lo incluye dpu.cxx.
//
//   VIDEO_NADA     VIG0: escritorio (como siempre)
//   VIDEO_SOLO     VIG0: video.  El escritorio se sigue copiando, pero no se ve
//   VIDEO_VENTANA  VIG0: video; DMA0, encima: escritorio en ARGB, transparente donde el programa pinta el color clave
//
// VIG0 lee NV12, la pasa a RGB y la amplia.  DMA0 no amplia: con un modo menor que el panel, el escritorio lo amplia la CPU.
// Todo cambio de capas va en un solo CTL_FLUSH, para que la pantalla no ensene nada a medias.
// La imagen de video se gira (rotador, o la CPU) a la zona reservada, porque la DPU solo lee RAM seguida; hay tres y se turnan.

#define DMA         0x24000
#define LM          0x44000
#define CTL_CAPAS   0x1000
#define FL_VIG0     0x00001
#define FL_LM0      0x00040
#define FL_DMA0     0x00800
#define FL_CTL      0x20000
#define FL_TODO     (FL_VIG0 | FL_LM0 | FL_DMA0 | FL_CTL)
#define SIN_DATOS   (1u << 26)          // a INTF1 le ha faltado imagen

#define ZONA_VID    0x52E00000
#define ENTRE_VID   0x300000
#define N_VID       3

static struct {
    ULONG Estado, Quiere;
    ULONG Buf;                          // la ultima pedida
    PUCHAR Va[N_VID];
    ULONG W, H, Paso;                   // de la imagen ya girada
    ULONG Giro;                         // del escritorio cuando se giro
    VIDEO_MOSTRAR M;
    BOOLEAN Hay, Oculto;
    ULONG N, Us, Peor, Total;
    volatile LONG Cortes;
    PCALLBACK_OBJECT Cb;
    PVOID Reg;
} g_Vid;
static KEVENT g_RefrescoVid;

static BOOLEAN g_Alfa;                  // las imagenes del escritorio son ARGB del tamano del panel, con el hueco
static ULONG   g_EscGiro = 1, g_ModAn, g_ModAl;     // giro y modo (como lo ve el panel) de la ultima imagen de Windows
static ULONG   g_Opm;                   // VIG+0x38 de la UEFI: invierte a lo ancho y a lo alto, porque el panel va montado al reves

// Todo lo que se toca fuera de Escala, para dejarlo como estaba
static const ULONG g_RegVid[] = {
    VIG + 0x00, VIG + 0x08, VIG + 0x0C, VIG + 0x10, VIG + 0x18, VIG + 0x1C, VIG + 0x20, VIG + 0x24, VIG + 0x28, VIG + 0x30, VIG + 0x34, VIG + 0x38, VIG + 0x1A00,
    LM + 0x00, LM + 0x08, LM + 0x10, LM + 0x20, LM + 0x24, LM + 0x38, LM + 0x3C, CTL_CAPAS, CTL_CAPAS + 0x40, CTL_CAPAS + 0x70, CTL_CAPAS + 0xA0 };
static ULONG g_AntesVid[ARRAYSIZE(g_RegVid)];

static ULONG FisVid(ULONG I) { return ZONA_VID + I * ENTRE_VID; }
static VOID Aplicar(ULONG Q) { __dsb(_ARM64_BARRIER_SY); W32(g_B, CTL_FLUSH, Q | (R32(g_B, CTL_FLUSH) & FL_TODO)); }

static VOID VidGuardar(VOID)
{
    PUCHAR b = g_B;
    for (ULONG i = 0; i < ARRAYSIZE(g_RegVid); i++) g_AntesVid[i] = R32(b, g_RegVid[i]);
    g_Opm = R32(b, VIG_OPM);
    T5Log("VID: capas %08X %08X %08X %08X, mezclador %08X, mezcla %08X %08X, VIG0 %08X %08X %08X", R32(b, CTL_CAPAS), R32(b, CTL_CAPAS + 0x40), R32(b, CTL_CAPAS + 0x70), R32(b, CTL_CAPAS + 0xA0),
          R32(b, LM), R32(b, LM + 0x20), R32(b, LM + 0x24), g_Opm, R32(b, VIG + 0x34), R32(b, VIG + 0x48));
    T5Log("VID: prioridades de VIG0 %08X %08X %08X %08X %08X %08X", R32(b, VIG + 0x60), R32(b, VIG + 0x64), R32(b, VIG + 0x6C), R32(b, VIG + 0x74), R32(b, VIG + 0x78), R32(b, VIG + 0x134));
}

// VIG0 vuelve a ser el escritorio: la imagen Fis, de An x Al.  Falta aplicarlo.
static VOID VigEscritorio(ULONG Fis, ULONG An, ULONG Al)
{
    PUCHAR b = g_B;
    for (ULONG i = 0; i < ARRAYSIZE(g_RegVid); i++) W32(b, g_RegVid[i], g_AntesVid[i]);
    for (ULONG i = 0; i < ARRAYSIZE(g_RegEsc); i++) W32(b, VIG + g_RegEsc[i], g_AntesEsc[i]);
    g_EscAncho = g_Ancho; g_EscAlto = g_Alto;
    Escala(An, Al);
    W32(b, VIG_DIR, Fis);
}

// VIG0 ensena la ultima imagen de video en su sitio.  FALSE: no cae en la pantalla.  Falta aplicarlo.
static BOOLEAN VigVideo(VOID)
{
    PUCHAR b = g_B;
    CAPA c;
    ULONG col[17];
    const ZONA z = { g_Vid.M.X, g_Vid.M.Y, g_Vid.M.An, g_Vid.M.Al };
    const LONG ea = DeLado(g_Vid.Giro) ? g_ModAl : g_ModAn, el = DeLado(g_Vid.Giro) ? g_ModAn : g_ModAl;
    const ULONG f = FisVid(g_Vid.Buf);
    if (!Colocar(&c, z, g_Vid.Giro, ea, el, g_Ancho, g_Alto, g_Vid.W, g_Vid.H, (g_Opm >> 13) & 3)) return FALSE;
    const ULONG t = (c.Sh << 16) | c.Sw, tc = ((c.Sh / 2) << 16) | (c.Sw / 2);
    const ULONG px = (ULONG)(((ULONG64)c.Sw << 21) / c.Dw), py = (ULONG)(((ULONG64)c.Sh << 21) / c.Dh);
    W32(b, VIG + 0x00, t); W32(b, VIG + 0x08, (c.Sy << 16) | c.Sx); W32(b, VIG + 0x0C, (c.Dh << 16) | c.Dw); W32(b, VIG + 0x10, (c.Dy << 16) | c.Dx);
    W32(b, VIG + 0x14, f); W32(b, VIG + 0x18, f + g_Vid.Paso * g_Vid.H); W32(b, VIG + 0x1C, 0); W32(b, VIG + 0x20, 0);
    W32(b, VIG + 0x24, g_Vid.Paso | (g_Vid.Paso << 16)); W32(b, VIG + 0x28, 0);
    W32(b, VIG + 0x30, F_NV12); W32(b, VIG + 0x34, U_NV12); W32(b, VIG_OPM, (g_Opm & 0x6000) | 0x80000000);
    for (ULONG i = 0; i < 3; i++) { W32(b, VIG + 0x100 + i * 0x10, 0); W32(b, VIG + 0x104 + i * 0x10, 0); W32(b, VIG + 0x108 + i * 0x10, i == 1 ? tc : t); }
    W32(b, ESC + 0x60, 0);
    for (ULONG r = 0x90; r <= 0x9C; r += 4) W32(b, ESC + r, 0);
    W32(b, ESC + 0x10, px); W32(b, ESC + 0x14, py); W32(b, ESC + 0x18, px / 2); W32(b, ESC + 0x1C, py / 2);
    W32(b, ESC + 0x20, 0x02040204);
    W32(b, ESC + 0x40, t); W32(b, ESC + 0x44, tc); W32(b, ESC + 0x48, (c.Dh << 16) | c.Dw);
    W32(b, ESC + 0x04, 1 | (1u << 12) | (1u << 14) | (3u << 16) | (3u << 24) | (1u << 31));     // encendido, YUV, 8 bits, bilineal
    Colores(col, (g_Vid.M.Flags & VID_BT601) != 0, (g_Vid.M.Flags & VID_COMPLETO) != 0);
    for (ULONG i = 0; i < 17; i++) W32(b, VIG + 0x1A04 + 4 * i, col[i]);
    W32(b, VIG + 0x1A00, 3);
    g_EscAncho = g_EscAlto = 0;         // Escala ya no sabe como esta
    return TRUE;
}

// DMA0 ensena el escritorio.  Prioridades en el bus, las mismas que la UEFI le puso a VIG0.
static VOID DmaEscritorio(ULONG Fis)
{
    static const USHORT copia[] = { 0x44, 0x48, 0x60, 0x64, 0x68, 0x6C, 0x74, 0x78, 0x134 };
    PUCHAR b = g_B;
    const ULONG t = (g_Alto << 16) | g_Ancho;
    for (ULONG i = 0; i < ARRAYSIZE(copia); i++) W32(b, DMA + copia[i], R32(b, VIG + copia[i]));
    W32(b, DMA + 0x34, g_AntesVid[10]);       // el orden de los colores de la UEFI
    W32(b, DMA + 0x00, t); W32(b, DMA + 0x08, 0); W32(b, DMA + 0x0C, t); W32(b, DMA + 0x10, 0);
    W32(b, DMA + 0x14, Fis); W32(b, DMA + 0x18, 0); W32(b, DMA + 0x1C, 0); W32(b, DMA + 0x20, 0);
    W32(b, DMA + 0x24, g_Paso); W32(b, DMA + 0x28, 0);
    W32(b, DMA + 0x30, F_ARGB); W32(b, DMA + 0x38, (g_Opm & 0x6000) | 0x80000000);
    for (ULONG i = 0; i < 3; i++) { W32(b, DMA + 0x100 + i * 0x10, 0); W32(b, DMA + 0x104 + i * 0x10, 0); W32(b, DMA + 0x108 + i * 0x10, t); }
    if (g_Rot.Sid) W32(g_Rot.Sid, 0x10, R32(g_Rot.Sid, 0));
    if (g_Rot.Vbif) {                   // bus: lo de VIG0 (0) tambien para DMA0 (1)
        PUCHAR v = g_Rot.Vbif;
        for (ULONG r = 0x550; r <= 0x590; r += 0x40) for (ULONG n = 0; n < 8; n++) { const ULONG o = r + n * 8, a = R32(v, o); W32(v, o, (a & ~0x70u) | ((a & 7) << 4)); }
        const ULONG l = R32(v, 0x0B0);
        W32(v, 0x0B0, (l & ~0xFF00u) | ((l & 0xFF) << 8));
    }
}

// Que capas se mezclan: borde negro, VIG0 en el nivel 1 y DMA0 en el 2, con su transparencia (los colores ya van multiplicados).
static VOID Capas(ULONG Estado, BOOLEAN Video)
{
    PUCHAR b = g_B;
    W32(b, LM + 0x08, 0); W32(b, LM + 0x10, 0);
    W32(b, LM + 0x20, 0x100); W32(b, LM + 0x24, 0x00FF0000);
    W32(b, LM + 0x38, 0x600); W32(b, LM + 0x3C, 0x00FF0000);
    W32(b, LM + 0x00, (g_AntesVid[13] & 0xC0000000) | 6);
    W32(b, CTL_CAPAS, (1u << 24) | (Video ? 2u : 0) | (Estado == VIDEO_VENTANA ? 3u << 18 : 0));
    W32(b, CTL_CAPAS + 0x40, 0); W32(b, CTL_CAPAS + 0x70, 0); W32(b, CTL_CAPAS + 0xA0, 0);
}

// Pasa a Estado (SOLO o VENTANA) o, si ya lo esta, cambia solo el video.  Con g_Cerrojo cogido.
static VOID VidPoner(ULONG Estado, ULONG FisEsc)
{
    const BOOLEAN hay = VigVideo(), nuevo = Estado != g_Vid.Estado || g_Vid.Oculto != !hay;
    if (Estado == VIDEO_VENTANA && g_Vid.Estado != VIDEO_VENTANA) DmaEscritorio(FisEsc);
    if (nuevo) {
        if (g_Vid.Estado == VIDEO_NADA) {
            W32(g_B, INTR_CLR, SIN_DATOS);
            W32(g_B, INTR_EN, VSYNC1 | SIN_DATOS);
        }
        Capas(Estado, hay);
        g_Vid.Estado = Estado; g_Vid.Oculto = !hay;
        Aplicar(FL_TODO);
    } else Aplicar(FL_VIG0);
}

// Lo que haya que ensenar, segun lo pedido y lo que este listo.  Con g_Cerrojo cogido.
static VOID VidDecidir(VOID)
{
    if (!g_Vid.Hay || g_Vid.Quiere == VIDEO_NADA) return;
    if (g_Vid.Quiere == VIDEO_SOLO) VidPoner(VIDEO_SOLO, 0);
    else if (g_Vid.Estado == VIDEO_VENTANA || g_Alfa) VidPoner(VIDEO_VENTANA, g_Fis[g_Ult]);
    else if (g_Vid.Estado == VIDEO_SOLO) VidPoner(VIDEO_SOLO, 0);
    // si no, el escritorio aun no tiene hueco: lo pone DpuPintar en cuanto Windows pinte
}

// A cualquier nivel: solo registros.
static VOID VidSoltarCapas(ULONG Fis, ULONG An, ULONG Al)
{
    W32(g_B, INTR_EN, VSYNC1);
    VigEscritorio(Fis, An, Al);
    g_Vid.Estado = g_Vid.Quiere = VIDEO_NADA; g_Vid.Hay = FALSE;
    g_Pedida = Fis;
    Aplicar(FL_TODO);
}

static VOID VidQuitar(VOID)
{
    KeWaitForSingleObject(&g_Cerrojo, Executive, KernelMode, FALSE, NULL);
    if (g_Vid.Estado != VIDEO_NADA && g_B) {
        const BOOLEAN todo = g_Alfa || !g_ModAn;
        VidSoltarCapas(g_Fis[g_Ult], todo ? g_Ancho : g_ModAn, todo ? g_Alto : g_ModAl);
        const BOOLEAN bien = EsperarCambio();
        T5Log("VID: %u imagenes; girar %u us de media, %u la peor; %d veces sin datos; vuelta al escritorio %s", g_Vid.N, g_Vid.N ? g_Vid.Total / g_Vid.N : 0, g_Vid.Peor, g_Vid.Cortes, bien ? "bien" : "NO");
    }
    g_Vid.Quiere = VIDEO_NADA; g_Vid.Hay = FALSE;
    KeReleaseMutex(&g_Cerrojo, FALSE);
}

#define ALIN(v, a) (((v) + (a) - 1) & ~((ULONG)(a) - 1))

static NTSTATUS VidMostrar(VIDEO_PEDIDO* P)
{
    const VIDEO_MOSTRAR* m = &P->M;
    const ULONG w = m->Ancho, h = m->Alto, esc = g_EscGiro, s = P->Desde;
    const ULONG giro = (esc - 1 + 4 - ((m->Flags >> 8) & 3)) % 4 + 1;       // el del escritorio mas el que pida el programa
    const BOOLEAN lado = DeLado(giro);
    const ULONG gw = lado ? h : w, gh = lado ? w : h, paso = ALIN(gw, 64);
    ULONG i;
    LARGE_INTEGER t;
    BOOLEAN hecho = FALSE;
    if (!g_ModAn) return STATUS_DEVICE_NOT_READY;       // Windows aun no ha pintado nada
    if (!(m->Flags & VID_SOLO) && !g_Med) return STATUS_INSUFFICIENT_RESOURCES;
    if (w < 16 || h < 16 || w > 1920 || h > 1920 || ((w | h) & 1) || m->Paso < w || m->Paso > 8192 || paso * gh * 3 / 2 > ENTRE_VID) return STATUS_NOT_SUPPORTED;
    if (P->Uv < m->Paso * h || s + P->Uv + m->Paso * (h / 2 - 1) + w > P->Paginas * PAGE_SIZE || P->Paginas > 4096) return STATUS_INVALID_PARAMETER;
    // la siguiente de las tres; si la pantalla aun la esta ensenando (van llegando mas deprisa que los refrescos), esperar
    i = (g_Vid.Buf + 1) % N_VID;
    t = KeQueryPerformanceCounter(NULL);
    while (g_Vid.Estado != VIDEO_NADA && !g_Vid.Oculto && R32(g_B, VIG_AHORA) == FisVid(i) && Us(t) < 80000) {
        LARGE_INTEGER d;
        d.QuadPart = -200000;
        KeClearEvent(&g_RefrescoVid);
        if (R32(g_B, VIG_AHORA) != FisVid(i)) break;
        KeWaitForSingleObject(&g_RefrescoVid, Executive, KernelMode, FALSE, &d);
    }
    t = KeQueryPerformanceCounter(NULL);
    if (!(m->Flags & VID_CPU) && g_Rot.Listo && g_Rot.Nv12 && !((s | m->Paso) & 15)) {
        ROT r = {};
        if (P->Limpiar && P->Va) { T500Limpiar(P->Va, P->Uv + m->Paso * (h / 2)); __dsb(_ARM64_BARRIER_SY); }
        RotPaginas(0, P->Pfn, P->Paginas);
        r.Src = ROT_VENTANA(0) + s; r.SrcUv = r.Src + P->Uv; r.PasoS = m->Paso; r.SrcAn = w; r.SrcAl = h;
        r.Dst = FisVid(i); r.DstUv = r.Dst + paso * gh; r.PasoD = paso; r.DstAn = gw; r.DstAl = gh;
        r.Z.An = w; r.Z.Al = h; r.Giro = giro; r.Nv12 = TRUE;
        hecho = RotGirar(&r);
    }
    if (!hecho) {
        if (!P->Va) return STATUS_DEVICE_HARDWARE_ERROR;
        if (!P->Limpiar) T500Olvidar(P->Va, P->Uv + m->Paso * (h / 2));      // la ha escrito Venus, no la CPU
        __try {
            GirarPlano(g_Vid.Va[i], paso, P->Va, m->Paso, w, h, 1, giro);
            GirarPlano(g_Vid.Va[i] + paso * gh, paso, P->Va + P->Uv, m->Paso, w / 2, h / 2, 2, giro);
        } __except (EXCEPTION_EXECUTE_HANDLER) { return GetExceptionCode(); }
        __dsb(_ARM64_BARRIER_SY);
    }
    g_Vid.Us = Us(t); g_Vid.Total += g_Vid.Us; g_Vid.Peor = max(g_Vid.Peor, g_Vid.Us);
    KeWaitForSingleObject(&g_Cerrojo, Executive, KernelMode, FALSE, NULL);
    if (g_Vid.Quiere == VIDEO_NADA) T5Log("VID: video de %ux%u, giro %u, %s, en %d,%d %dx%d", w, h, giro, hecho ? "rotador" : "CPU", m->X, m->Y, m->An, m->Al);
    g_Vid.Buf = i; g_Vid.W = gw; g_Vid.H = gh; g_Vid.Paso = paso; g_Vid.Giro = esc; g_Vid.M = *m; g_Vid.Hay = TRUE;
    g_Vid.Quiere = m->Flags & VID_SOLO ? VIDEO_SOLO : VIDEO_VENTANA;
    if (g_Activo) VidDecidir();
    g_Vid.N++;
    KeReleaseMutex(&g_Cerrojo, FALSE);
    return STATUS_SUCCESS;
}

static NTSTATUS VidSitio(const VIDEO_MOSTRAR* M)
{
    KeWaitForSingleObject(&g_Cerrojo, Executive, KernelMode, FALSE, NULL);
    const BOOLEAN hay = g_Vid.Hay;
    if (hay) {
        g_Vid.M = *M;
        g_Vid.Quiere = M->Flags & VID_SOLO ? VIDEO_SOLO : VIDEO_VENTANA;
        VidDecidir();
    }
    KeReleaseMutex(&g_Cerrojo, FALSE);
    return hay ? STATUS_SUCCESS : STATUS_INVALID_DEVICE_STATE;
}

static CALLBACK_FUNCTION VidLlamada;
static VOID VidLlamada(PVOID Ctx, PVOID A1, PVOID A2)
{
    VIDEO_PEDIDO* p = (VIDEO_PEDIDO*)A2;
    UNREFERENCED_PARAMETER(Ctx);
    if (A1 != T500VIDEO_MAGIA || !p || p->Tam != sizeof(*p)) return;
    if (!g_Activo || KeGetCurrentIrql() != PASSIVE_LEVEL) { p->St = STATUS_DEVICE_NOT_READY; return; }
    switch (p->Que) {
    case PED_MOSTRAR: p->St = VidMostrar(p); break;
    case PED_SITIO:   p->St = VidSitio(&p->M); break;
    case PED_QUITAR:  VidQuitar(); g_Vid.N = g_Vid.Total = g_Vid.Peor = 0; g_Vid.Cortes = 0; p->St = STATUS_SUCCESS; break;
    case PED_ROTADOR:
        if (p->Modo > 2 || (p->Modo && !g_Rot.Listo)) { p->St = STATUS_NOT_SUPPORTED; break; }
        KeWaitForSingleObject(&g_Cerrojo, Executive, KernelMode, FALSE, NULL);
        EscCuentas(p->Modo);
        KeReleaseMutex(&g_Cerrojo, FALSE);
        p->St = STATUS_SUCCESS;
        break;
    case PED_APAGAR:
        // sin esto, reiniciar antes de los 90 s de prueba parecia un cuelgue y el siguiente arranque iba sin el driver
        T5Log("Windows se apaga con normalidad");
        T5Paso(0);
        p->St = STATUS_SUCCESS;
        break;
    case PED_ESTADO: {
        VIDEO_ESTADO* e = &p->E;
        const BOOLEAN lado = DeLado(g_EscGiro);
        RtlZeroMemory(e, sizeof(*e));
        e->Version = T500VIDEO_VERSION; e->Lista = g_ModAn != 0;
        e->Rotador = g_Rot.Listo ? 1 | (g_Rot.Nv12 ? 2u : 0) | (g_Rot.SinIrq ? 0 : 4u) : 0;
        e->EscAncho = lado ? g_ModAl : g_ModAn; e->EscAlto = lado ? g_ModAn : g_ModAl; e->Giro = g_EscGiro;
        e->Estado = g_Vid.Estado; e->Quiere = g_Vid.Quiere;
        e->Imagenes = g_Vid.N; e->UsGiro = g_Vid.Us; e->UsGiroPeor = g_Vid.Peor; e->UsTotal = g_Vid.Total;
        e->Cortes = g_Vid.Cortes; e->Refrescos = g_Vs;
        e->ModoEsc = g_EscModo; e->EscN = g_Esc.N; e->EscUs = (ULONG)g_Esc.Us; e->EscPeor = g_Esc.Peor; e->EscMpix = (ULONG)(g_Esc.Pix / 1000000);
        e->RotFallos = g_Rot.Fallos; e->RotMhz = g_Rot.Mhz;
        p->St = STATUS_SUCCESS;
        break;
    }
    }
}

static VOID VidAbrir(VOID)
{
    UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\Callback\\T500Video");
    OBJECT_ATTRIBUTES oa;
    PCALLBACK_OBJECT cb = NULL;
    RtlZeroMemory(&g_Vid, sizeof(g_Vid));
    g_Alfa = FALSE; g_ModAn = g_ModAl = 0;
    KeInitializeEvent(&g_RefrescoVid, SynchronizationEvent, FALSE);
    VidGuardar();
    for (ULONG i = 0; i < N_VID; i++) {
        g_Vid.Va[i] = Mapa(FisVid(i), ENTRE_VID, PAGE_WRITECOMBINE);
        if (!g_Vid.Va[i]) { T5Log("VID: no se puede mapear %08X", FisVid(i)); return; }
    }
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_PERMANENT, NULL, NULL);
    if (!NT_SUCCESS(ExCreateCallback(&cb, &oa, TRUE, TRUE))) { T5Log("VID: no se puede crear el aviso"); return; }
    g_Vid.Cb = cb;
    g_Vid.Reg = ExRegisterCallback(cb, VidLlamada, NULL);
    if (!g_Vid.Reg) T5Log("VID: no se puede atender a T500Venus");
}

// Antes de coger g_Cerrojo: espera a que acabe lo que este a medias.
static VOID VidCerrar(VOID)
{
    if (g_Vid.Reg) { ExUnregisterCallback(g_Vid.Reg); g_Vid.Reg = NULL; }
    if (g_Vid.Cb) { ObDereferenceObject(g_Vid.Cb); g_Vid.Cb = NULL; }
    VidQuitar();
    for (ULONG i = 0; i < N_VID; i++) if (g_Vid.Va[i]) { MmUnmapIoSpace(g_Vid.Va[i], ENTRE_VID); g_Vid.Va[i] = NULL; }
}
