/*
 * sesion.h - T500Venus: las sesiones de descodificar.  Lo incluye venus.c; todo se llama con g_Cerrojo cogido.
 * Casi todo trata de una sola, la que diga g_A (g_S y g_B son las suyas); los mensajes del firmware dicen de cual son.
 *
 * Sigue los pasos de vdec.c y helpers.c de Linux (HFI 4xx, AR50_LITE): sesion -> propiedades -> memoria de trabajo ->
 * cargar -> empezar -> se le da el video -> avisa del tamano real -> se le dan las imagenes de salida -> las devuelve llenas.
 * Dos juegos de imagenes: OUTPUT (referencias, comprimidas en UBWC, solo para Venus) y OUTPUT2 (NV12 lineal, para el programa).
 */
#pragma once
#define SES            (g_A->Id)        /* identificador de la sesion: vale cualquiera */
#define ALINEA(v, a)   (((v) + (a) - 1) & ~((ULONG)(a) - 1))
#define B_LIBRE 0                       /* memoria sin usar, guardada para la proxima sesion */
#define B_IN   1
#define B_DPB  2                        /* OUTPUT */
#define B_OPB  3                        /* OUTPUT2 */
#define F_EOS        0x1
#define F_CORRUPTO   0x8
#define F_SOLOLEER   0x200
#define F_DESCARTADO 0x20000000
#define MAX_BUF 128
#define N_LISTA 32

/* Fuera: la tiene Venus.  Uso: esperando a que el programa la recoja.  Ref: Venus aun la mira, no se puede reescribir. */
typedef struct { MEM M; PUCHAR Va; ULONG Fis, Tam, Tipo; BOOLEAN Fuera, Uso, Ref, Cache, Cogida; ULONG64 Ts; PVOID Gpu; } BUF;      /* Gpu: es de T500Gpu, a la que hay que devolverla */

typedef struct { ULONG Tipo, Tam, Region, Min, MinHost, Actual, Seguido, Alin; } REQ;           /* hfi_buffer_requirements, orden de 4xx */
static REQ g_Req[24];
static ULONG g_NReq;

typedef struct {
    BOOLEAN Abierta, Empezada, Config, Muerta, Parando, Cambio, Fin;
    BOOLEAN SuMemoria, Caida;           /* Caida: Venus se ha apagado con ella abierta */
    ULONG Pide;                         /* cuantas imagenes tiene que poner el programa */
    ULONG Codec, Ancho, Alto, MinDpb;   /* lo que dice el firmware */
    ULONG An, Al;                       /* con el que se ha configurado la salida */
    ULONG VisAn, VisAl;                 /* lo que se ve */
    ULONG NEnt, Dados, Salidos, Raros;
    ULONG Lista[N_LISTA], Lee, Pone;    /* imagenes listas, en orden */
    LONGLONG T0;
    ULONG Ult;                          /* al abrir un VP9: el ajuste que se acaba de mandar */
} ESTADO;
typedef struct {
    ULONG Id, NB, MbAntes;              /* MbAntes: tamano del video anterior: si cambia, lo guardado no sirve */
    WDFFILEOBJECT Duenyo;
    ESTADO S;
    BUF B[MAX_BUF];
} SESION;
static SESION g_Ses[VENUS_SESIONES] = { { 0x54353030 }, { 0x54353031 }, { 0x54353032 }, { 0x54353033 } };
static SESION *g_A = &g_Ses[0];         /* la que se esta atendiendo */
#define g_S  (g_A->S)
#define g_B  (g_A->B)
#define g_NB (g_A->NB)

/* El firmware no admite en VP9 algun ajuste que si admite en H.264 y HEVC.  Al abrir se mandan de uno en uno, se apunta cual rechaza y no se repite. */
static ULONG g_NoVale[8], g_NNoVale;
static BOOLEAN Atender(ULONG Espero, ULONG Ms, PCSTR Que);

/* ---------------- memoria de T500Gpu ---------------- */
static PFILE_OBJECT g_Gpu; static PDEVICE_OBJECT g_GpuDev;
static NTSTATUS GpuPide(ULONG Cod, PVOID E, ULONG Te, PVOID S, ULONG Ts)
{
    KEVENT ev; IO_STATUS_BLOCK io; PIRP irp; NTSTATUS st;
    if (!g_Gpu) {
        UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\Device\\T500Gpu");
        st = IoGetDeviceObjectPointer(&n, FILE_READ_DATA | FILE_WRITE_DATA, &g_Gpu, &g_GpuDev);
        if (!NT_SUCCESS(st)) { g_Gpu = NULL; return st; }
    }
    KeInitializeEvent(&ev, NotificationEvent, FALSE);
    irp = IoBuildDeviceIoControlRequest(Cod, g_GpuDev, E, Te, S, Ts, FALSE, &ev, &io);
    if (!irp) return STATUS_INSUFFICIENT_RESOURCES;
    IoGetNextIrpStackLocation(irp)->FileObject = g_Gpu;
    st = IoCallDriver(g_GpuDev, irp);
    if (st == STATUS_PENDING) { KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL); st = io.Status; }
    return st;
}
static VOID GpuFuera(VOID) { if (g_Gpu) { ObDereferenceObject(g_Gpu); g_Gpu = NULL; } }

static VOID SoltarBuf(BUF *b)
{
    T500GPU_K k = { 0 };
    k.Mem = b->Gpu;
    MemQuitar(&b->M);
    if (k.Mem) GpuPide(IOCTL_T500GPU_K_SUELTA, &k, sizeof(k), NULL, 0);
    RtlZeroMemory(b, sizeof(*b));
}
static VOID SoltarSuyos(VOID) { while (g_NB) SoltarBuf(&g_B[--g_NB]); }
static VOID SoltarBufs(VOID)            /* los de todas: solo con Venus parado */
{
    SESION *a = g_A;
    for (g_A = g_Ses; g_A < g_Ses + VENUS_SESIONES; g_A++) { SoltarSuyos(); if (g_S.Abierta) g_S.Muerta = g_S.Caida = TRUE; }
    g_A = a;
    GpuFuera();
}

/* Solo con la sesion bien cerrada: Venus ya no usa nada de esto. */
static VOID GuardarBufs(VOID)
{
    for (ULONG i = 0; i < g_NB; i++) {
        if (g_B[i].Gpu) SoltarBuf(&g_B[i]);
        g_B[i].Tipo = B_LIBRE; g_B[i].Fuera = g_B[i].Uso = g_B[i].Ref = g_B[i].Cogida = FALSE;
    }
}

/* Devuelve el numero de memoria, o -1.  Las imagenes de salida van con cache (sin ella, leerlas es lentisimo). */
static LONG NuevoBuf(ULONG Tipo, ULONG Tam, ULONG Alin)
{
    BUF *b; ULONG i, n; BOOLEAN cache = Tipo == B_OPB;
    if (!Tam || Tam > 0x4000000 || Alin > SLOT) { Log("DEC: memoria de tipo %u, %u bytes, alineada a %X: no vale", Tipo, Tam, Alin); return -1; }
    for (i = 0; i < g_NB; i++) {
        b = &g_B[i];
        if (b->Tipo == B_LIBRE && b->Va && b->Cache == cache && b->M.Tam >= Tam && b->M.Tam / 2 <= Tam) {
            b->Tam = Tam; b->Tipo = Tipo;
            if (!cache && Tipo > B_OPB) RtlZeroMemory(b->Va, Tam);
            return (LONG)i;
        }
    }
    for (n = 0; n < g_NB && g_B[n].Va; n++) ;
    if (n >= MAX_BUF) { Log("DEC: demasiadas memorias"); return -1; }
    b = &g_B[n];
    RtlZeroMemory(b, sizeof(*b));
    if (!MemNueva(&b->M, Tam, cache)) return -1;
    b->Va = b->M.Va; b->Fis = b->M.Iova; b->Tam = Tam; b->Tipo = Tipo; b->Cache = cache;
    if (n == g_NB) g_NB++;
    return (LONG)n;
}

/* ---------------- lo que se le manda ---------------- */
static BOOLEAN Orden(ULONG Tipo) { ULONG p[3] = { 12, Tipo, SES }; return Mandar(p); }

static BOOLEAN Prop(ULONG Id, ULONG N, ULONG A, ULONG B, ULONG C)
{
    ULONG p[8] = { 20 + 4 * N, 0x11001, SES, 1, Id, A, B, C };
    if (g_S.Codec == VENUS_VP9 && !g_S.Empezada) {
        BOOLEAN ok;
        for (ULONG i = 0; i < g_NNoVale; i++) if (g_NoVale[i] == Id) return TRUE;
        g_S.Ult = Id;
        ok = Mandar(p);
        for (ULONG i = 0; i < 3 && ok; i++) { Espera(1); Atender(0, 0, ""); }
        g_S.Ult = 0;
        return ok;
    }
    return Mandar(p);
}

static BOOLEAN DarEntrada(ULONG I, ULONG Lleno, ULONG Flags, ULONG64 Ts)
{
    ULONG p[15] = { 60, 0x211004, SES, (ULONG)(Ts >> 32), (ULONG)Ts, Flags, 0, 0, 0, g_B[I].Tam, Lleno, I, g_B[I].Fis, 0, 0 };
    Dsb();
    g_B[I].Fuera = TRUE;
    return Mandar(p);
}

static BOOLEAN DarSalida(ULONG I)
{
    ULONG p[11] = { 44, 0x211005, SES, g_B[I].Tipo == B_OPB ? 1u : 0u, 0, g_B[I].Tam, 0, I, g_B[I].Fis, 0, 0 };
    if (g_B[I].Fuera || g_B[I].Uso || g_B[I].Ref || g_S.Parando || g_S.Fin) return TRUE;
    g_B[I].Fuera = TRUE;
    return Mandar(p);
}

/* ---------------- lo que contesta ---------------- */
static VOID Cambio(ULONG N)
{
    /* propiedades seguidas: identificador + datos (event_seq_changed) */
    ULONG i = 6;
    for (ULONG k = 0; k < g_Pkt[5] && i < N; k++) {
        ULONG id = g_Pkt[i++], t;
        const ULONG *d = &g_Pkt[i];
        switch (id) {
        case 0x1001:    t = 3; break;   /* tamano */
        case 0x1005:    t = 2; break;   /* perfil y nivel */
        case 0x1003007: t = 2; break;   /* bits por muestra */
        case 0x1003009: t = 1; break;   /* progresivo */
        case 0x100300A: t = 1; break;   /* espacio de color */
        case 0x1204004: t = 1; break;   /* entropia */
        case 0x202001:  t = 8; break;   /* memoria necesaria */
        case 0x0700000E: t = 7; break;  /* recorte */
        case 0x120300E: t = 5; break;   /* cuantas referencias */
        default: Log("DEC: propiedad desconocida %08X", id); return;
        }
        if (i + t > N) return;
        if (id == 0x1001) { g_S.Ancho = d[1]; g_S.Alto = d[2]; }
        if (id == 0x120300E) g_S.MinDpb = d[4];
        if (id == 0x202001) g_S.MinDpb = d[3];
        i += t;
    }
    if (g_S.Codec == VENUS_VP9 && g_S.MinDpb < 11) g_S.MinDpb = 11;     /* el firmware pide de menos (vdec.c de Linux) */
}

static VOID Mensaje1(ULONG n)
{
    ULONG i;
    switch (g_Pkt[1]) {
    case 0x21001:                       /* aviso */
        if (n < 6) return;
        if (g_Pkt[3] == 1) { Log("DEC: ERROR DEL FIRMWARE %08X %08X", g_Pkt[4], g_Pkt[5]); g_S.Muerta = TRUE; }
        else if (g_Pkt[3] == 2) {
            ULONG e = g_Pkt[4];
            BOOLEAN leve = e == 0x1008 || e == 0x1010 || e == 0x1012 || e == 0x1013;
            if (e == 0x1007 && g_S.Codec == VENUS_VP9 && !g_S.Empezada) {
                Log("DEC: el firmware no admite el ajuste %X en VP9 (%08X %08X): se sigue sin el", g_S.Ult, g_Pkt[5], n > 6 ? g_Pkt[6] : 0);
                if (g_S.Ult && g_NNoVale < ARRAYSIZE(g_NoVale)) g_NoVale[g_NNoVale++] = g_S.Ult;
                leve = TRUE;
            }
            if (!leve) { Log("DEC: error de la sesion %08X %08X", e, g_Pkt[5]); g_S.Muerta = TRUE; }
        } else if (g_Pkt[3] == 0x1000003) {
            Cambio(n);
            LogD("DEC: Venus dice que el video es %ux%u y necesita %u referencias (%08X)", g_S.Ancho, g_S.Alto, g_S.MinDpb, g_Pkt[4]);
            g_S.Cambio = TRUE;
        } else if (g_Pkt[3] == 0x1000006 && n > 8) {    /* ya no usa esa imagen como referencia */
            i = g_Pkt[8];
            if (i < g_NB && (g_B[i].Tipo == B_OPB || g_B[i].Tipo == B_DPB)) { g_B[i].Ref = FALSE; DarSalida(i); }
        } else LogD("DEC: aviso %08X %08X %08X", g_Pkt[3], g_Pkt[4], g_Pkt[5]);
        return;
    case 0x221007:                      /* entrada leida */
        if (n < 8) return;
        i = g_Pkt[6];
        if (i < g_NB && g_B[i].Tipo == B_IN) g_B[i].Fuera = FALSE;
        if (g_Pkt[3] && g_Pkt[3] != 0x1001001 && g_S.Raros++ < 5) Log("DEC: entrada %u: error %08X", i, g_Pkt[3]);
        return;
    case 0x221008: {                    /* imagen terminada */
        ULONG fl, err, lleno; BUF *b;
        if (n < 24) return;
        err = g_Pkt[5]; fl = g_Pkt[8]; lleno = g_Pkt[13]; i = g_Pkt[21];
        if (i >= g_NB || (g_B[i].Tipo != B_OPB && g_B[i].Tipo != B_DPB)) { if (g_S.Raros++ < 5) Log("DEC: imagen desconocida %08X", i); return; }
        b = &g_B[i];
        b->Fuera = FALSE; b->Ref = (fl & F_SOLOLEER) != 0;
        if (b->Tipo == B_OPB) {
            if ((err || (fl & (F_CORRUPTO | F_DESCARTADO))) && g_S.Raros++ < 5) Log("DEC: imagen %u: error %08X, flags %08X", g_S.Salidos, err, fl);
            if (lleno && !g_S.Parando && !(fl & F_DESCARTADO) && g_S.Pone - g_S.Lee < N_LISTA) {
                b->Uso = TRUE; b->Ts = ((ULONG64)g_Pkt[6] << 32) | g_Pkt[7];
                g_S.Lista[g_S.Pone++ % N_LISTA] = i; g_S.Salidos++;
            }
            if (fl & F_EOS) g_S.Fin = TRUE;
        }
        DarSalida(i);
        return;
    }
    case 0x221009:                      /* propiedad pedida */
        if (n > 5 && g_Pkt[4] == 0x202001) {
            g_NReq = min((n - 5) / 8, ARRAYSIZE(g_Req));
            RtlCopyMemory(g_Req, &g_Pkt[5], g_NReq * sizeof(REQ));
        }
        return;
    }
}

/* cada mensaje, a su sesion.  Devuelve si es de la que se esta atendiendo */
static BOOLEAN Mensaje(ULONG n)
{
    SESION *a = g_A, *s = g_Ses;
    while (s < g_Ses + VENUS_SESIONES && (n < 3 || s->Id != g_Pkt[2])) s++;
    if (s == g_Ses + VENUS_SESIONES) {
        if (g_Pkt[1] == 0x21001 && n > 5 && g_Pkt[3] == 1) {            /* se ha roto Venus entero */
            Log("DEC: ERROR DEL FIRMWARE %08X %08X", g_Pkt[4], g_Pkt[5]);
            for (s = g_Ses; s < g_Ses + VENUS_SESIONES; s++) if (s->S.Abierta) s->S.Muerta = TRUE;
        }
        return TRUE;
    }
    g_A = s;
    if (g_S.Abierta) Mensaje1(n);
    g_A = a;
    return s == a;
}

/* Atiende los mensajes hasta que llega el tipo Espero (0 = una sola vuelta).  FALSE si no llega o viene con error. */
static BOOLEAN Atender(ULONG Espero, ULONG Ms, PCSTR Que)
{
    LARGE_INTEGER f, t0 = KeQueryPerformanceCounter(&f); ULONG n; static ULONG dep;
    for (;;) {
        W32(g_V, V_CS(0x1C), 1);
        while ((n = Sacar(MSJ)) != 0) {
            BOOLEAN mio = Mensaje(n);
            if (Espero && mio && g_Pkt[1] == Espero) {     /* Mensaje no toca g_Pkt */
                /* el error va en la palabra 3, menos en las respuestas con propiedades */
                if (Espero != 0x221009 && n > 3 && g_Pkt[3]) { Log("DEC: %s: error %08X", Que, g_Pkt[3]); return FALSE; }
                return TRUE;
            }
        }
        while ((n = Sacar(DEP)) != 0) if (g_Detalle && g_Pkt[1] == 0x20004 && n > 6 && dep++ < 60) LogTexto("FW dice", (const UCHAR *)&g_Pkt[6], (n - 6) * 4);
        if (!Espero) return !g_S.Muerta;
        if (g_S.Muerta && !g_S.Parando) { Log("DEC: %s: la sesion se ha roto", Que); return FALSE; }
        if ((KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart) * 1000 / f.QuadPart > Ms) { Log("DEC: %s: NO CONTESTA", Que); return FALSE; }
        Espera(1);
    }
}

static REQ *Pedir(ULONG Tipo)
{
    ULONG p[5] = { 20, 0x211009, SES, 1, 0x202001 };
    g_NReq = 0;
    if (!Mandar(p) || !Atender(0x221009, 2000, "memoria necesaria")) return NULL;
    for (ULONG i = 0; i < g_NReq; i++) if (g_Req[i].Tipo == Tipo) return &g_Req[i];
    return NULL;
}

/* Memoria de trabajo: 6, 7, 8 = temporal; 4, 5 = fija */
static BOOLEAN Interna(BOOLEAN Fija)
{
    ULONG kb = 0;
    if (!Pedir(6) && !g_NReq) return FALSE;
    for (ULONG t = Fija ? 4 : 6; t <= 8; t++) {
        REQ r = { 0 };
        for (ULONG i = 0; i < g_NReq; i++) if (g_Req[i].Tipo == t) r = g_Req[i];
        if (!r.Tam) continue;
        for (ULONG k = 0; k < r.Actual && k < 8; k++) {
            LONG nb = NuevoBuf(t, r.Tam, r.Alin); BUF *b;
            if (nb < 0) return FALSE;
            b = &g_B[nb];
            {
                ULONG p[9] = { 36, 0x11002, SES, t, r.Tam, 0, r.Tam, 1, b->Fis };
                if (!Mandar(p)) return FALSE;
            }
            b->Fuera = TRUE; kb += r.Tam >> 10;
        }
    }
    LogD("DEC: memoria de trabajo: %u KB", kb);
    return TRUE;
}

static VOID QuitarInterna(BOOLEAN Fija)
{
    for (ULONG i = 0; i < g_NB; i++) {
        BUF *b = &g_B[i];
        ULONG p[9] = { 36, 0x21100B, SES, b->Tipo, b->Tam, 0, 1, 1, b->Fis };
        if (!b->Fuera || b->Tipo < (Fija ? 4u : 6u) || b->Tipo > 8) continue;
        b->Fuera = FALSE;               /* la RAM se devuelve al final, con Venus parado */
        if (!Mandar(p) || !Atender(0x22100C, 1000, "quitar memoria")) return;
    }
}

/* La imagen de salida que falta la acaba de dar el programa (o no hacia falta): a trabajar */
static BOOLEAN Seguir(VOID)
{
    g_S.Pide = 0;
    if (!Orden(0x21100D)) return FALSE;         /* continuar */
    for (ULONG i = 0; i < g_NB; i++) if ((g_B[i].Tipo == B_DPB || g_B[i].Tipo == B_OPB) && !DarSalida(i)) return FALSE;
    return TRUE;
}

static ULONG TamNv12(ULONG w, ULONG h) { return ALINEA(ALINEA(w, 128) * (ALINEA(h, 32) + ALINEA((h + 1) / 2, 16)), 4096); }
static ULONG TamUbwc(ULONG w, ULONG h)
{
    ULONG s = ALINEA(w, 128);
    return ALINEA(ALINEA(ALINEA((w + 31) / 32, 64) * ALINEA((h + 7) / 8, 16), 4096) + ALINEA(s * ALINEA(h, 32), 4096) +
                  ALINEA(ALINEA((w / 2 + 15) / 16, 64) * ALINEA((h / 2 + 7) / 8, 16), 4096) + ALINEA(s * ALINEA(h / 2, 32), 4096) + max(16384u, s * 48), 4096);
}

/* vdec_output_conf + venus_helper_set_num_bufs */
static BOOLEAN ConfSalida(ULONG w, ULONG h, ULONG Entradas)
{
    REQ *r; ULONG mb = (ALINEA(w, 16) / 16) * (ALINEA(h, 16) / 16);
    g_S.An = w; g_S.Al = h;
    if (!Prop(0x1015, 1, mb <= 3600 ? 1 : 2, 0, 0)) return FALSE;               /* modo de trabajo */
    Prop(0x1003, 2, B_OPB, 0x02, 0);                                            /* NV12 */
    Prop(0x1003001, 2, B_DPB, 0, 0); Prop(0x1003001, 2, B_OPB, 1, 0);           /* dos salidas */
    Prop(0x1003, 2, B_DPB, 0x8002, 0);                                          /* NV12 UBWC */
    Prop(0x1001, 3, B_OPB, w, h);
    r = Pedir(B_DPB);
    if (r && r->Tam > TamUbwc(w, h)) { Log("DEC: las referencias piden %u y yo doy %u", r->Tam, TamUbwc(w, h)); return FALSE; }
    for (ULONG i = 0; i < g_NReq; i++)
        if (g_Req[i].Tipo == B_OPB && g_Req[i].Tam > TamNv12(w, h)) { Log("DEC: la salida pide %u y yo doy %u", g_Req[i].Tam, TamNv12(w, h)); return FALSE; }
    Prop(0x20100C, 2, B_OPB, TamNv12(w, h), 0); Prop(0x20100C, 2, B_DPB, TamUbwc(w, h), 0);
    Prop(0x201001, 3, B_IN, Entradas, Entradas); Prop(0x201001, 3, B_DPB, 32, 32); Prop(0x201001, 3, B_OPB, 32, 32);
    return Atender(0, 0, "") && !g_S.Muerta;
}

/* ---------------- abrir, usar y cerrar ---------------- */
/* Venus ha dicho el tamano de verdad: preparar la salida. */
static BOOLEAN PrepararSalida(VOID)
{
    ULONG nd, no, h = ALINEA(g_S.Alto, 32); REQ *r;
    g_S.Cambio = FALSE;
    if (g_S.Config) {
        /* las cabeceras nuevas las trata el programa abriendo otra sesion; aqui solo vale que siga igual */
        if (g_S.Ancho == g_S.An && h == g_S.Al) return Orden(0x21100D);
        Log("DEC: cambio de tamano a mitad: %ux%u", g_S.Ancho, g_S.Alto);
        return FALSE;
    }
    if (g_S.Ancho < g_S.VisAn || g_S.Alto < g_S.VisAl || g_S.Ancho > 1920 || h > 1920) { Log("DEC: tamano inesperado: %ux%u para %ux%u", g_S.Ancho, g_S.Alto, g_S.VisAn, g_S.VisAl); return FALSE; }
    g_S.Config = TRUE;
    if (!ConfSalida(g_S.Ancho, h, g_S.NEnt)) return FALSE;
    QuitarInterna(FALSE);
    if (!Interna(FALSE)) return FALSE;
    r = Pedir(B_DPB);
    nd = max(r ? r->Min : 0, g_S.MinDpb); nd = min(max(nd, 4u), 20u);
    r = Pedir(B_OPB);
    no = max(r ? r->Min : 0, g_S.MinDpb) + 4; no = min(max(no, 6u), 22u);       /* 4 mas: las que tiene el programa */
    for (ULONG i = 0; i < nd; i++) if (NuevoBuf(B_DPB, TamUbwc(g_S.An, h), 0) < 0) return FALSE;
    if (g_S.SuMemoria) { g_S.Pide = no; return TRUE; }                          /* sigue en Memoria() */
    for (ULONG i = 0; i < no; i++) if (NuevoBuf(B_OPB, TamNv12(g_S.An, h), 0) < 0) return FALSE;
    LogD("DEC: %u referencias de %u KB y %u imagenes de %u KB", nd, TamUbwc(g_S.An, h) >> 10, no, TamNv12(g_S.An, h) >> 10);
    return Seguir();
}

/* Las imagenes de salida, del programa: son de T500Gpu, que las sujeta hasta que se le devuelven */
static NTSTATUS Memoria(VENUS_MEMORIA *P)
{
    const ULONG tam = TamNv12(g_S.An, g_S.Al);
    NTSTATUS st = STATUS_SUCCESS;
    if (!g_S.Pide || g_S.Muerta) return STATUS_INVALID_DEVICE_STATE;
    if (P->N < g_S.Pide || P->N > VENUS_MAX_MEMORIA) return STATUS_INVALID_PARAMETER;
    for (ULONG i = 0; i < P->N && NT_SUCCESS(st); i++) {
        T500GPU_K k = { 0 }; ULONG n, nombre = P->Nombre[i]; BUF *b;
        st = GpuPide(IOCTL_T500GPU_K_ABRE, &nombre, sizeof(nombre), &k, sizeof(k));
        if (!NT_SUCCESS(st)) break;
        for (n = 0; n < g_NB && g_B[n].Va; n++) ;
        if (k.Cache || k.Tam < tam || n >= MAX_BUF) { GpuPide(IOCTL_T500GPU_K_SUELTA, &k, sizeof(k), NULL, 0); st = STATUS_INVALID_PARAMETER; break; }
        b = &g_B[n];
        RtlZeroMemory(b, sizeof(*b));
        b->M.Mdl = (PMDL)k.Mdl; b->M.Ajena = TRUE; b->Gpu = k.Mem;
        if (!MemPoner(&b->M, k.Tam)) { SoltarBuf(b); st = STATUS_INSUFFICIENT_RESOURCES; break; }
        b->Va = (PUCHAR)k.Mem;          /* solo para que cuente como ocupada: nadie la lee desde aqui */
        b->Fis = b->M.Iova; b->Tam = tam; b->Tipo = B_OPB;
        if (n == g_NB) g_NB++;
        P->Nombre[i] = n;
    }
    if (!NT_SUCCESS(st)) { Log("DEC: no vale la memoria del programa (%08X)", st); g_S.Muerta = TRUE; return st; }
    Log("sesion %X: %u imagenes de %u KB en la memoria de la GPU", SES & 15, P->N, tam >> 10);
    if (!Seguir()) { g_S.Muerta = TRUE; return STATUS_DEVICE_HARDWARE_ERROR; }
    return st;
}

/* Atiende lo que haya.  FALSE = la sesion ya no vale. */
static BOOLEAN Bombear(VOID)
{
    if (g_S.Muerta) return FALSE;
    if (!Atender(0, 0, "") || (g_S.Cambio && !PrepararSalida())) g_S.Muerta = TRUE;
    return !g_S.Muerta;
}

static ULONG Ms(LONGLONG Desde)
{
    LARGE_INTEGER f, t = KeQueryPerformanceCounter(&f);
    return (ULONG)((t.QuadPart - Desde) * 1000 / f.QuadPart);
}

static VOID CerrarSesion(VOID)
{
    BOOLEAN bien = !g_S.Muerta;
    ULONG ms;
    if (!g_S.Abierta) return;
    if (g_S.Caida) { Log("sesion %X: Venus se habia apagado", SES & 15); RtlZeroMemory(&g_S, sizeof(g_S)); return; }
    ms = Ms(g_S.T0);
    g_S.Parando = TRUE;
    if (bien && g_S.Empezada) {
        ULONG p[4] = { 16, 0x211008, SES, 0x1000004 };
        bien = Mandar(p) && Atender(0x221006, 2000, "vaciar") && Orden(0x211003) && Atender(0x221003, 2000, "parar sesion") &&
               Orden(0x21100C) && Atender(0x22100A, 2000, "descargar");
    }
    if (bien) { QuitarInterna(TRUE); bien = Orden(0x10008) && Atender(0x20007, 2000, "cerrar sesion"); }
    Log("sesion %X cerrada%s: %u paquetes, %u imagenes, %u ms; memoria: %u trozos de 4 KB, %u de 64 KB, %u de 2 MB", SES & 15, bien ? "" : " A LA FUERZA", g_S.Dados, g_S.Salidos, ms,
        g_Bloques[0] * 16, g_Bloques[1], g_Bloques[2]);
    FallosSmmu();
    if (bien) GuardarBufs();
    else VenusApagar();                 /* parado del todo ya no puede tocar la memoria; la proxima vez arranca de cero */
    RtlZeroMemory(&g_S, sizeof(g_S));
}

static NTSTATUS AbrirSesion(const VENUS_ABRIR *A)
{
    static const ULONG codec[] = { 0, 2, 0x2000, 0x4000 };
    ULONG mb = (ALINEA(A->Ancho, 16) / 16) * (ALINEA(A->Alto, 16) / 16), ne, tam, cod = A->Codec & 0xFF; REQ *r;
    if (cod < VENUS_H264 || cod > VENUS_VP9 || (A->Codec & ~(0xFFu | VENUS_EN_ORDEN | VENUS_SU_MEMORIA)) || A->Ancho < 128 || A->Alto < 128 || A->Ancho > 1920 || A->Alto > 1920 ||
        ((A->Ancho | A->Alto) & 1) || mb > 8160) return STATUS_NOT_SUPPORTED;
    if (!VenusEncender()) return STATUS_DEVICE_NOT_READY;
    if (mb != g_A->MbAntes) { SoltarSuyos(); g_A->MbAntes = mb; }
    RtlZeroMemory(&g_S, sizeof(g_S));
    g_S.VisAn = A->Ancho; g_S.VisAl = A->Alto; g_S.Codec = cod; g_S.SuMemoria = (A->Codec & VENUS_SU_MEMORIA) != 0; g_S.T0 = KeQueryPerformanceCounter(NULL).QuadPart;
    { ULONG p[5] = { 20, 0x10007, SES, 2, codec[cod] }; if (!Mandar(p)) return STATUS_DEVICE_NOT_READY; }     /* 2 = descodificar */
    g_S.Abierta = TRUE;
    if (!Atender(0x20006, 2000, "abrir sesion")) { g_S.Muerta = TRUE; goto mal; }
    Prop(0x1001, 3, B_IN, 128, 128);                    /* como Linux: se empieza con el minimo y el firmware dice el de verdad */
    Prop(0x2002, 1, 1, 0, 0);                           /* nucleo 1 */
    Prop(0x100300B, 1, 1, 0, 0);                        /* avisar siempre del tamano */
    Prop(0x1003002, 2, 0x808010, 0x20080040, 0);        /* color de relleno: negro */
    if (A->Codec & VENUS_EN_ORDEN) Prop(0x1203005, 1, 0x1000002, 0, 0);         /* cada imagen segun se descodifica */
    if (!ConfSalida(128, 128, 4) || !(r = Pedir(B_IN))) goto mal;
    ne = g_S.NEnt = min(max(r->Min, 4u), 8u);
    tam = max(r->Tam, max(512u * 1024, ALINEA(mb * 192, 4096)));        /* la mitad de la imagen sin comprimir */
    { ULONG al = r->Alin; for (ULONG i = 0; i < ne; i++) if (NuevoBuf(B_IN, tam, al) < 0) goto mal; }
    if (ne != 4) Prop(0x201001, 3, B_IN, ne, ne);
    if (!Interna(TRUE)) goto mal;
    if (!Orden(0x211001) || !Atender(0x221001, 2000, "cargar") || !Orden(0x211002) || !Atender(0x221002, 2000, "empezar")) { g_S.Muerta = TRUE; goto mal; }
    g_S.Empezada = TRUE;
    Log("sesion %X abierta: codec %X, %ux%u (%u ms)", SES & 15, A->Codec, A->Ancho, A->Alto, Ms(g_S.T0));
    return STATUS_SUCCESS;
mal:
    CerrarSesion();
    return STATUS_INSUFFICIENT_RESOURCES;
}

static LONG Hueco(ULONG *Cuantos)
{
    LONG l = -1;
    *Cuantos = 0;
    for (ULONG i = 0; i < g_NB; i++) if (g_B[i].Tipo == B_IN && !g_B[i].Fuera) { l = (LONG)i; (*Cuantos)++; }
    return l;
}

static NTSTATUS Datos(const VENUS_DATOS *D)
{
    ULONG n; LONG i;
    if (!Bombear()) return STATUS_DEVICE_HARDWARE_ERROR;
    i = Hueco(&n);
    if (i < 0) return STATUS_DEVICE_BUSY;
    if (D->Tam > g_B[i].Tam) return STATUS_BUFFER_OVERFLOW;
    RtlCopyMemory(g_B[i].Va, D + 1, D->Tam);
    if (!DarEntrada((ULONG)i, D->Tam, D->Flags & VENUS_FIN ? F_EOS : 0, D->Ts)) { g_S.Muerta = TRUE; return STATUS_DEVICE_HARDWARE_ERROR; }
    if (D->Tam) g_S.Dados++;
    return STATUS_SUCCESS;
}

static NTSTATUS Aviso(VENUS_AVISO *A)
{
    RtlZeroMemory(A, sizeof(*A));
    if (!Bombear()) return STATUS_DEVICE_HARDWARE_ERROR;
    Hueco(&A->Huecos);
    A->Ancho = g_S.VisAn; A->Alto = g_S.VisAl; A->Pendientes = g_S.Dados - min(g_S.Dados, g_S.Salidos);
    if (g_S.Lee != g_S.Pone) {
        A->Que = VENUS_LISTA; A->Indice = g_S.Lista[g_S.Lee % N_LISTA]; A->Ts = g_B[A->Indice].Ts;
    } else if (g_S.Pide) {
        A->Que = VENUS_PIDE; A->Indice = g_S.Pide; A->Ancho = ALINEA(g_S.An, 128); A->Alto = g_S.Al; A->Pendientes = TamNv12(g_S.An, g_S.Al);
    } else if (g_S.Fin) A->Que = VENUS_ACABADO;
    return STATUS_SUCCESS;
}

/* El programa se queda la primera de la lista... */
static NTSTATUS Coge(ULONG I)
{
    if (g_S.Lee == g_S.Pone || g_S.Lista[g_S.Lee % N_LISTA] != I) return STATUS_INVALID_PARAMETER;
    g_S.Lee++;
    g_B[I].Cogida = TRUE;
    return STATUS_SUCCESS;
}
/* ...y la devuelve */
static NTSTATUS Devuelve(ULONG I)
{
    if (I >= g_NB || !g_B[I].Cogida) return STATUS_INVALID_PARAMETER;
    g_B[I].Cogida = g_B[I].Uso = FALSE;
    if (!g_S.Muerta && !DarSalida(I)) g_S.Muerta = TRUE;
    return STATUS_SUCCESS;
}

/* Copia la primera de la lista (NV12, solo lo visible) y se la devuelve a Venus. */
static NTSTATUS Imagen(const VENUS_IMAGEN *P, PUCHAR Sal, SIZE_T TamSal)
{
    BUF *b; ULONG paso = ALINEA(g_S.An, 128), w = g_S.VisAn, h = g_S.VisAl; const UCHAR *y, *uv;
    if (g_S.Lee == g_S.Pone || g_S.Lista[g_S.Lee % N_LISTA] != P->Indice) return STATUS_INVALID_PARAMETER;
    if (g_S.SuMemoria) Sal = NULL;
    if (Sal && (P->Paso < w || P->Paso > 16384 || TamSal < (SIZE_T)P->Paso * h * 3 / 2)) return STATUS_BUFFER_TOO_SMALL;
    b = &g_B[P->Indice];
    if (Sal) {
        y = b->Va; uv = b->Va + paso * g_S.Al;
        T500Limpiar(b->Va, (SIZE_T)paso * h);
        T500Limpiar((PVOID)uv, (SIZE_T)paso * (h / 2));
        for (ULONG i = 0; i < h; i++) RtlCopyMemory(Sal + (SIZE_T)P->Paso * i, y + (SIZE_T)paso * i, w);
        Sal += (SIZE_T)P->Paso * h;
        for (ULONG i = 0; i < h / 2; i++) RtlCopyMemory(Sal + (SIZE_T)P->Paso * i, uv + (SIZE_T)paso * i, w);
    }
    g_S.Lee++;
    b->Uso = FALSE;
    if (!g_S.Muerta && !DarSalida(P->Indice)) g_S.Muerta = TRUE;
    return STATUS_SUCCESS;
}
