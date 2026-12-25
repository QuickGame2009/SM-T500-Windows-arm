/*
 * sesion.h - T500Venus: una sesion de descodificar.  Lo incluye venus.c; todo se llama con g_Cerrojo cogido.
 *
 * Sigue los pasos de vdec.c y helpers.c de Linux (HFI 4xx, AR50_LITE): sesion -> propiedades -> memoria de trabajo ->
 * cargar -> empezar -> se le da el video -> avisa del tamano real -> se le dan las imagenes de salida -> las devuelve llenas.
 * Dos juegos de imagenes: OUTPUT (referencias, comprimidas en UBWC, solo para Venus) y OUTPUT2 (NV12 lineal, para el programa).
 */
#pragma once
#define SES            0x54353030u      /* identificador de la sesion: vale cualquiera */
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
typedef struct { MEM M; PUCHAR Va; ULONG Fis, Tam, Tipo; BOOLEAN Fuera, Uso, Ref, Cache; ULONG64 Ts; } BUF;
static BUF g_B[MAX_BUF];
static ULONG g_NB;

typedef struct { ULONG Tipo, Tam, Region, Min, MinHost, Actual, Seguido, Alin; } REQ;           /* hfi_buffer_requirements, orden de 4xx */
static REQ g_Req[24];
static ULONG g_NReq;

static struct {
    BOOLEAN Abierta, Empezada, Config, Muerta, Parando, Cambio, Fin;
    ULONG Codec, Ancho, Alto, MinDpb;   /* lo que dice el firmware */
    ULONG An, Al;                       /* con el que se ha configurado la salida */
    ULONG VisAn, VisAl;                 /* lo que se ve */
    ULONG NEnt, Dados, Salidos, Raros;
    ULONG Lista[N_LISTA], Lee, Pone;    /* imagenes listas, en orden */
    LONGLONG T0;
    ULONG Ult;                          /* al abrir un VP9: el ajuste que se acaba de mandar */
} g_S;

/* El firmware no admite en VP9 algun ajuste que si admite en H.264 y HEVC.  Al abrir se mandan de uno en uno, se apunta cual rechaza y no se repite. */
static ULONG g_NoVale[8], g_NNoVale;
static BOOLEAN Atender(ULONG Espero, ULONG Ms, PCSTR Que);

static VOID SoltarBuf(BUF *b) { MemQuitar(&b->M); RtlZeroMemory(b, sizeof(*b)); }
static VOID SoltarBufs(VOID) { while (g_NB) SoltarBuf(&g_B[--g_NB]); }

/* Solo con la sesion bien cerrada: Venus ya no usa nada de esto. */
static ULONG g_MbAntes;                 /* tamano del video anterior: si cambia, lo guardado no sirve */
static VOID GuardarBufs(VOID) { for (ULONG i = 0; i < g_NB; i++) { g_B[i].Tipo = B_LIBRE; g_B[i].Fuera = g_B[i].Uso = g_B[i].Ref = FALSE; } }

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

static VOID Mensaje(ULONG n)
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

/* Atiende los mensajes hasta que llega el tipo Espero (0 = una sola vuelta).  FALSE si no llega o viene con error. */
static BOOLEAN Atender(ULONG Espero, ULONG Ms, PCSTR Que)
{
    LARGE_INTEGER f, t0 = KeQueryPerformanceCounter(&f); ULONG n; static ULONG dep;
    for (;;) {
        W32(g_V, V_CS(0x1C), 1);
        while ((n = Sacar(MSJ)) != 0) {
            Mensaje(n);
            if (Espero && g_Pkt[1] == Espero) {     /* Mensaje no toca g_Pkt */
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
    ULONG nd, no, h = ALINEA(g_S.Alto, 32), sal[48], n = 0; REQ *r; LONG b;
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
    for (ULONG i = 0; i < nd; i++) { if ((b = NuevoBuf(B_DPB, TamUbwc(g_S.An, h), 0)) < 0) return FALSE; sal[n++] = (ULONG)b; }
    for (ULONG i = 0; i < no; i++) { if ((b = NuevoBuf(B_OPB, TamNv12(g_S.An, h), 0)) < 0) return FALSE; sal[n++] = (ULONG)b; }
    LogD("DEC: %u referencias de %u KB y %u imagenes de %u KB", nd, TamUbwc(g_S.An, h) >> 10, no, TamNv12(g_S.An, h) >> 10);
    if (!Orden(0x21100D)) return FALSE;         /* continuar */
    for (ULONG i = 0; i < n; i++) if (!DarSalida(sal[i])) return FALSE;
    return TRUE;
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
    ms = Ms(g_S.T0);
    g_S.Parando = TRUE;
    if (bien && g_S.Empezada) {
        ULONG p[4] = { 16, 0x211008, SES, 0x1000004 };
        bien = Mandar(p) && Atender(0x221006, 2000, "vaciar") && Orden(0x211003) && Atender(0x221003, 2000, "parar sesion") &&
               Orden(0x21100C) && Atender(0x22100A, 2000, "descargar");
    }
    if (bien) { QuitarInterna(TRUE); bien = Orden(0x10008) && Atender(0x20007, 2000, "cerrar sesion"); }
    Log("sesion cerrada%s: %u paquetes, %u imagenes, %u ms; memoria: %u trozos de 4 KB, %u de 64 KB, %u de 2 MB", bien ? "" : " A LA FUERZA", g_S.Dados, g_S.Salidos, ms,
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
    if (cod < VENUS_H264 || cod > VENUS_VP9 || (A->Codec & ~(0xFFu | VENUS_EN_ORDEN)) || A->Ancho < 128 || A->Alto < 128 || A->Ancho > 1920 || A->Alto > 1920 ||
        ((A->Ancho | A->Alto) & 1) || mb > 8160) return STATUS_NOT_SUPPORTED;
    if (!VenusEncender()) return STATUS_DEVICE_NOT_READY;
    if (mb != g_MbAntes) { SoltarBufs(); g_MbAntes = mb; }
    RtlZeroMemory(&g_S, sizeof(g_S));
    g_S.VisAn = A->Ancho; g_S.VisAl = A->Alto; g_S.Codec = cod; g_S.T0 = KeQueryPerformanceCounter(NULL).QuadPart;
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
    Log("sesion abierta: codec %X, %ux%u (%u ms)", A->Codec, A->Ancho, A->Alto, Ms(g_S.T0));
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
    } else if (g_S.Fin) A->Que = VENUS_ACABADO;
    return STATUS_SUCCESS;
}

/* Copia la primera de la lista (NV12, solo lo visible) y se la devuelve a Venus. */
static NTSTATUS Imagen(const VENUS_IMAGEN *P, PUCHAR Sal, SIZE_T TamSal)
{
    BUF *b; ULONG paso = ALINEA(g_S.An, 128), w = g_S.VisAn, h = g_S.VisAl; const UCHAR *y, *uv;
    if (g_S.Lee == g_S.Pone || g_S.Lista[g_S.Lee % N_LISTA] != P->Indice) return STATUS_INVALID_PARAMETER;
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
