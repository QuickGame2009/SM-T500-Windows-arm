/*
 * deco.h - fase 4 de T500Venus: descodificar C:\Windows\T500Venus\prueba.t5v y comparar cada fotograma con ffmpeg.
 * Lo incluye venus.c (usa sus colas, Log, Leer...).  Sigue los pasos de vdec.c y helpers.c de Linux (HFI 4xx, AR50_LITE):
 *   sesion -> propiedades -> memoria de trabajo -> cargar -> empezar -> se le da el video -> avisa del tamano real ->
 *   se le dan las imagenes de salida -> las devuelve llenas.
 * Dos juegos de imagenes: OUTPUT (referencias, comprimidas en UBWC, solo para Venus) y OUTPUT2 (NV12 lineal, para nosotros).
 *
 * prueba.t5v: 'T5V1', ancho, alto, paquetes, fotogramas, tamanos[], crc32[] (NV12 visible, en orden de salida), datos.
 */
#pragma once
#define SES            0x54353030u      /* identificador de la sesion: vale cualquiera */
#define ALINEA(v, a)   (((v) + (a) - 1) & ~((ULONG)(a) - 1))
#define B_IN   1
#define B_DPB  2                        /* OUTPUT */
#define B_OPB  3                        /* OUTPUT2 */
#define F_EOS        0x1
#define F_CORRUPTO   0x8
#define F_SOLOLEER   0x200
#define F_DESCARTADO 0x20000000
#define MAX_BUF 128

typedef struct { PUCHAR Base, Va; SIZE_T TamR; ULONG Fis, Tam, Tipo; BOOLEAN Fuera; } BUF;      /* Fuera: lo tiene Venus */
static BUF g_B[MAX_BUF];
static ULONG g_NB;

typedef struct { ULONG Tipo, Tam, Region, Min, MinHost, Actual, Seguido, Alin; } REQ;           /* hfi_buffer_requirements, orden de 4xx */
static REQ g_Req[24];
static ULONG g_NReq;

static struct {
    BOOLEAN Muerta, Parando, Cambio, Fin, Comprobar;
    ULONG Ancho, Alto, MinDpb;          /* tamano que dice el firmware */
    ULONG An, Al;                       /* con el que se ha configurado la salida */
    ULONG VisAn, VisAl;                 /* lo que se ve */
    ULONG Salidos, Iguales, Malos, NCrc;
    const ULONG *Crc;
    ULONG Tabla[256];
    PUCHAR Foto; ULONG CualFoto;
    LONGLONG T0, T1;
} g_S;

static VOID LiberarBufs(VOID)
{
    while (g_NB) { g_NB--; MmFreeContiguousMemorySpecifyCache(g_B[g_NB].Base, g_B[g_NB].TamR, MmWriteCombined); }
    if (g_S.Foto) { ExFreePoolWithTag(g_S.Foto, ETIQ); g_S.Foto = NULL; }
}

static BUF *NuevoBuf(ULONG Tipo, ULONG Tam, ULONG Alin)
{
    PHYSICAL_ADDRESS bajo, alto, cero; BUF *b; ULONG f;
    if (g_NB >= MAX_BUF || !Tam || Tam > 0x4000000) { Log("DEC: memoria de tipo %u, %u bytes: no vale", Tipo, Tam); return NULL; }
    if (Alin < 0x10000) Alin = 0x10000;
    if (Alin > 0x100000 || (Alin & (Alin - 1))) Alin = 0x100000;
    b = &g_B[g_NB];
    RtlZeroMemory(b, sizeof(*b));
    cero.QuadPart = 0; bajo.QuadPart = 0x70800000; alto.QuadPart = 0xDFFFFFFF;
    b->TamR = ROUND_TO_PAGES((SIZE_T)Tam + Alin);
    b->Base = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(b->TamR, bajo, alto, cero, MmWriteCombined);
    if (!b->Base) { Log("DEC: no hay %u KB seguidos de RAM", (ULONG)(b->TamR >> 10)); return NULL; }
    f = (ULONG)MmGetPhysicalAddress(b->Base).QuadPart;
    b->Fis = ALINEA(f, Alin); b->Va = b->Base + (b->Fis - f); b->Tam = Tam; b->Tipo = Tipo;
    RtlZeroMemory(b->Va, Tam);
    g_NB++;
    return b;
}

/* ---------------- lo que se le manda ---------------- */
static BOOLEAN Orden(ULONG Tipo) { ULONG p[3] = { 12, Tipo, SES }; return Mandar(p); }

static BOOLEAN Prop(ULONG Id, ULONG N, ULONG A, ULONG B, ULONG C)
{
    ULONG p[8] = { 20 + 4 * N, 0x11001, SES, 1, Id, A, B, C };
    return Mandar(p);
}

static BOOLEAN DarEntrada(ULONG I, ULONG Lleno, ULONG Flags, ULONG Ts)
{
    ULONG p[15] = { 60, 0x211004, SES, 0, Ts, Flags, 0, 0, 0, g_B[I].Tam, Lleno, I, g_B[I].Fis, 0, 0 };
    Dsb();
    g_B[I].Fuera = TRUE;
    return Mandar(p);
}

static BOOLEAN DarSalida(ULONG I)
{
    ULONG p[11] = { 44, 0x211005, SES, g_B[I].Tipo == B_OPB ? 1u : 0u, 0, g_B[I].Tam, 0, I, g_B[I].Fis, 0, 0 };
    g_B[I].Fuera = TRUE;
    return Mandar(p);
}

/* ---------------- un fotograma terminado ---------------- */
static VOID Fotograma(const BUF *b)
{
    ULONG paso = ALINEA(g_S.An, 128), crc = 0xFFFFFFFF, n = g_S.Salidos++;
    const UCHAR *y = b->Va, *uv = b->Va + paso * ALINEA(g_S.Al, 32);
    static UCHAR fila[1920];
    BOOLEAN igual;
    for (ULONG i = 0; i < g_S.VisAl * 3 / 2; i++) {
        const UCHAR *o = i < g_S.VisAl ? y + paso * i : uv + paso * (i - g_S.VisAl);
        RtlCopyMemory(fila, o, g_S.VisAn);
        for (ULONG j = 0; j < g_S.VisAn; j++) crc = g_S.Tabla[(crc ^ fila[j]) & 0xFF] ^ (crc >> 8);
        if (n == g_S.CualFoto && g_S.Foto) RtlCopyMemory(g_S.Foto + g_S.VisAn * i, fila, g_S.VisAn);
    }
    crc = ~crc;
    igual = n < g_S.NCrc && crc == g_S.Crc[n];
    if (igual) g_S.Iguales++;
    if (!igual && g_S.Malos++ < 4) Log("DEC: el fotograma %u no es igual que el de ffmpeg (%08X)", n, crc);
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
        if (id == 0x0700000E) Log("DEC: recorte %u,%u %ux%u", d[3], d[4], d[5], d[6]);
        i += t;
    }
}

static VOID Mensaje(ULONG n)
{
    ULONG tipo = g_Pkt[1], i;
    switch (tipo) {
    case 0x21001:                       /* aviso */
        if (n < 6) return;
        if (g_Pkt[3] == 1) { Log("DEC: ERROR DEL FIRMWARE %08X %08X", g_Pkt[4], g_Pkt[5]); g_S.Muerta = TRUE; }
        else if (g_Pkt[3] == 2) {
            ULONG e = g_Pkt[4];
            BOOLEAN leve = e == 0x1008 || e == 0x1010 || e == 0x1012 || e == 0x1013;
            Log("DEC: error de la sesion %08X %08X%s", e, g_Pkt[5], leve ? " (leve)" : "");
            if (!leve) g_S.Muerta = TRUE;
        } else if (g_Pkt[3] == 0x1000003) {
            Cambio(n);
            Log("DEC: Venus dice que el video es %ux%u y necesita %u referencias (%08X)", g_S.Ancho, g_S.Alto, g_S.MinDpb, g_Pkt[4]);
            g_S.Cambio = TRUE;
        } else if (g_Pkt[3] == 0x1000006 && n > 8) {    /* ya no usa esa imagen como referencia */
            i = g_Pkt[8];
            if (i < g_NB && g_B[i].Tipo == B_OPB && !g_B[i].Fuera && !g_S.Parando && !g_S.Fin) DarSalida(i);
        } else Log("DEC: aviso %08X %08X %08X", g_Pkt[3], g_Pkt[4], g_Pkt[5]);
        return;
    case 0x221007:                      /* entrada leida */
        if (n < 8) return;
        i = g_Pkt[6];
        if (i < g_NB && g_B[i].Tipo == B_IN) g_B[i].Fuera = FALSE;
        if (g_Pkt[3] && g_Pkt[3] != 0x1001001) Log("DEC: entrada %u: error %08X", i, g_Pkt[3]);
        return;
    case 0x221008: {                    /* imagen terminada */
        ULONG fl, err, lleno;
        if (n < 24) return;
        err = g_Pkt[5]; fl = g_Pkt[8]; lleno = g_Pkt[13]; i = g_Pkt[21];
        if (i >= g_NB || (g_B[i].Tipo != B_OPB && g_B[i].Tipo != B_DPB)) { Log("DEC: imagen desconocida %08X", i); return; }
        g_B[i].Fuera = FALSE;
        if (g_B[i].Tipo == B_OPB) {
            if (g_S.Salidos == 0 && lleno) Log("DEC: PRIMERA IMAGEN: %ux%u en %u,%u, %u bytes, flags %08X, error %08X", g_Pkt[15], g_Pkt[16], g_Pkt[17], g_Pkt[18], lleno, fl, err);
            if (lleno && !g_S.Parando) {
                if (err || (fl & (F_CORRUPTO | F_DESCARTADO))) Log("DEC: imagen %u: error %08X, flags %08X", g_S.Salidos, err, fl);
                if (g_S.Comprobar) Fotograma(&g_B[i]); else g_S.Salidos++;
            }
            if (fl & F_EOS) { g_S.Fin = TRUE; g_S.T1 = KeQueryPerformanceCounter(NULL).QuadPart; }
        }
        if (!g_S.Parando && !g_S.Fin && !(fl & F_SOLOLEER)) DarSalida(i);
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
        while ((n = Sacar(DEP)) != 0) if (g_Pkt[1] == 0x20004 && n > 6 && dep++ < 60) LogTexto("FW dice", (const UCHAR *)&g_Pkt[6], (n - 6) * 4);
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
            BUF *b = NuevoBuf(t, r.Tam, r.Alin);
            if (!b) return FALSE;
            {
                ULONG p[9] = { 36, 0x11002, SES, t, r.Tam, 0, r.Tam, 1, b->Fis };
                if (!Mandar(p)) return FALSE;
            }
            b->Fuera = TRUE; kb += r.Tam >> 10;
        }
    }
    Log("DEC: memoria de trabajo: %u KB", kb);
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

/* ---------------- guardar una imagen para verla ---------------- */
static UCHAR Lim(int v) { return (UCHAR)(v < 0 ? 0 : v > 255 ? 255 : v); }
static VOID GuardarBmp(VOID)
{
    ULONG w = g_S.VisAn, h = g_S.VisAl, fila = ALINEA(w * 3, 4), tam = 54 + fila * h; PUCHAR b; HANDLE a; IO_STATUS_BLOCK io;
    UNICODE_STRING us = RTL_CONSTANT_STRING(L"\\SystemRoot\\T500Venus\\fotograma.bmp"); OBJECT_ATTRIBUTES oa;
    if (!g_S.Foto || g_S.Salidos <= g_S.CualFoto) return;
    b = (PUCHAR)ExAllocatePool2(POOL_FLAG_PAGED, tam, ETIQ);
    if (!b) return;
    b[0] = 'B'; b[1] = 'M'; *(ULONG UNALIGNED *)(b + 2) = tam; b[10] = 54; b[14] = 40; *(ULONG UNALIGNED *)(b + 18) = w; *(ULONG UNALIGNED *)(b + 22) = h; b[26] = 1; b[28] = 24;
    for (ULONG y = 0; y < h; y++) {
        const UCHAR *Y = g_S.Foto + w * y, *C = g_S.Foto + w * (h + y / 2); PUCHAR o = b + 54 + fila * (h - 1 - y);
        for (ULONG x = 0; x < w; x++) {
            int c = 298 * ((int)Y[x] - 16) + 128, u = (int)C[x & ~1u] - 128, v = (int)C[x | 1] - 128;
            *o++ = Lim((c + 516 * u) >> 8); *o++ = Lim((c - 100 * u - 208 * v) >> 8); *o++ = Lim((c + 409 * v) >> 8);
        }
    }
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (NT_SUCCESS(ZwCreateFile(&a, GENERIC_WRITE | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, 0, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) {
        ZwWriteFile(a, NULL, NULL, NULL, &io, b, tam, NULL, NULL);
        ZwClose(a);
    }
    ExFreePoolWithTag(b, ETIQ);
}

/* ---------------- la prueba ---------------- */
/* Comprobar = FALSE: solo mide la velocidad (leer las imagenes para compararlas tarda mas que descodificarlas).
 * Devuelve TRUE si la sesion se ha cerrado bien: entonces Venus ya no usa la memoria y se puede soltar. */
static BOOLEAN Descodificar(BOOLEAN Comprobar)
{
    BOOLEAN bien = TRUE;
    PUCHAR f; ULONG t, np, nf, ent[8], ne = 0, sig = 0, primeraSal; const ULONG *c, *tam; const UCHAR *dat; ULONG64 resto, suma = 0; ULONG mayor = 0;
    BOOLEAN sesion = FALSE, empezada = FALSE, eos = FALSE, config = FALSE; REQ *r; LARGE_INTEGER fr = { 0 }, t0 = { 0 }; LONGLONG ult = 0; ULONG ultN = 0;
    RtlZeroMemory(&g_S, sizeof(g_S));
    g_S.Comprobar = Comprobar;
    f = Leer(L"prueba.t5v", &t);
    if (!f) return TRUE;
    c = (const ULONG *)f;
    if (t < 20 || c[0] != 0x31563554 || c[1] < 128 || c[1] > 1920 || (c[1] & 1) || c[2] < 128 || c[2] > 1088 || (c[2] & 1) || !c[3] || c[3] > 2000 || !c[4] || c[4] > 2000 || t < 20 + 4 * (c[3] + c[4])) { Log("DEC: prueba.t5v no vale"); goto fuera; }
    np = c[3]; nf = c[4]; tam = c + 5; g_S.Crc = tam + np; g_S.NCrc = nf; dat = (const UCHAR *)(g_S.Crc + nf);
    resto = t - (ULONG64)(dat - f);
    for (ULONG i = 0; i < np; i++) { suma += tam[i]; mayor = max(mayor, tam[i]); }
    if (suma != resto || mayor > 0x400000) { Log("DEC: prueba.t5v esta cortado"); goto fuera; }
    g_S.VisAn = c[1]; g_S.VisAl = c[2]; g_S.CualFoto = nf / 2;
    if (Comprobar) g_S.Foto = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, g_S.VisAn * g_S.VisAl * 3 / 2, ETIQ);
    for (ULONG i = 0; i < 256; i++) { ULONG v = i; for (int k = 0; k < 8; k++) v = (v >> 1) ^ (0xEDB88320 & (0 - (v & 1))); g_S.Tabla[i] = v; }
    Log("DEC: ---- video H.264 %ux%u, %u fotogramas: %s ----", g_S.VisAn, g_S.VisAl, nf, Comprobar ? "comparar con ffmpeg" : "medir la velocidad");

    /* sesion: tipo 2 = descodificar, codec 2 = H.264 */
    { ULONG p[5] = { 20, 0x10007, SES, 2, 2 }; if (!Paso(40) || !Mandar(p)) goto fuera; }
    sesion = TRUE;
    if (!Atender(0x20006, 2000, "abrir sesion")) goto cerrar;
    Prop(0x1001, 3, B_IN, 128, 128);                    /* como Linux: se empieza con el minimo y el firmware dice el de verdad */
    Prop(0x2002, 1, 1, 0, 0);                           /* nucleo 1 */
    Prop(0x100300B, 1, 1, 0, 0);                        /* avisar siempre del tamano */
    Prop(0x1003002, 2, 0x808010, 0x20080040, 0);        /* color de relleno: negro */
    if (!ConfSalida(128, 128, 4)) goto cerrar;
    r = Pedir(B_IN);
    if (!r) { Log("DEC: no dice cuanta memoria de entrada quiere"); goto cerrar; }
    ne = min(max(r->Min, 4u), ARRAYSIZE(ent));
    Log("DEC: entrada: %u de %u KB", ne, r->Tam >> 10);
    { ULONG tb = max(r->Tam, ALINEA(mayor + 256, 4096)), al = r->Alin; for (ULONG i = 0; i < ne; i++) { ent[i] = g_NB; if (!NuevoBuf(B_IN, tb, al)) goto cerrar; } }
    if (ne != 4) Prop(0x201001, 3, B_IN, ne, ne);
    if (!Paso(41) || !Interna(TRUE)) goto cerrar;
    if (!Orden(0x211001) || !Atender(0x221001, 2000, "cargar")) goto cerrar;
    if (!Paso(42) || !Orden(0x211002) || !Atender(0x221002, 2000, "empezar")) goto cerrar;
    empezada = TRUE;
    Log("DEC: sesion en marcha");
    t0 = KeQueryPerformanceCounter(&fr); g_S.T0 = ult = t0.QuadPart;

    while (!g_S.Fin) {
        for (ULONG i = 0; i < ne && !eos; i++) {
            ULONG b = ent[i];
            if (g_B[b].Fuera) continue;
            if (sig < np) {
                RtlCopyMemory(g_B[b].Va, dat, tam[sig]);
                if (!DarEntrada(b, tam[sig], 0, sig * 33333)) goto cerrar;
                dat += tam[sig]; sig++;
            } else { eos = TRUE; if (!DarEntrada(b, 0, F_EOS, 0)) goto cerrar; }
        }
        if (!Atender(0, 0, "")) goto cerrar;
        if (g_S.Cambio) {
            ULONG nd, no, h = ALINEA(g_S.Alto, 32);
            g_S.Cambio = FALSE;
            if (config) { Log("DEC: otro cambio de tamano: esta prueba no lo admite"); goto cerrar; }
            if (g_S.Ancho < g_S.VisAn || g_S.Alto < g_S.VisAl || g_S.Ancho > 1920 || h > 1920) { Log("DEC: tamano inesperado"); goto cerrar; }
            config = TRUE;
            if (!Paso(43) || !ConfSalida(g_S.Ancho, h, ne)) goto cerrar;
            QuitarInterna(FALSE);
            if (!Interna(FALSE)) goto cerrar;
            r = Pedir(B_DPB);
            nd = max(r ? r->Min : 0, g_S.MinDpb); nd = min(max(nd, 4u), 20u);
            r = Pedir(B_OPB);
            no = max(r ? r->Min : 0, g_S.MinDpb) + 2; no = min(max(no, 4u), 20u);
            primeraSal = g_NB;
            for (ULONG i = 0; i < nd; i++) if (!NuevoBuf(B_DPB, TamUbwc(g_S.An, h), 0)) goto cerrar;
            for (ULONG i = 0; i < no; i++) if (!NuevoBuf(B_OPB, TamNv12(g_S.An, h), 0)) goto cerrar;
            Log("DEC: %u referencias de %u KB y %u imagenes de %u KB", nd, TamUbwc(g_S.An, h) >> 10, no, TamNv12(g_S.An, h) >> 10);
            if (!Orden(0x21100D)) goto cerrar;          /* continuar */
            for (ULONG i = primeraSal; i < primeraSal + nd + no; i++) if (!DarSalida(i)) goto cerrar;
        }
        if (g_S.Salidos + sig != ultN) { ultN = g_S.Salidos + sig; ult = KeQueryPerformanceCounter(NULL).QuadPart; }
        if ((KeQueryPerformanceCounter(NULL).QuadPart - ult) / fr.QuadPart >= 3) { Log("DEC: SE HA PARADO: 3 s sin avanzar (%u paquetes dados)", sig); break; }
        Espera(1);
    }
cerrar:
    g_S.Parando = TRUE;
    if (empezada) {
        ULONG ms = (ULONG)(((g_S.Fin ? g_S.T1 : KeQueryPerformanceCounter(NULL).QuadPart) - g_S.T0) * 1000 / fr.QuadPart);
        if (!Comprobar) Log("DEC: VELOCIDAD: %u fotogramas de %u en %u ms = %u por segundo", g_S.Salidos, nf, ms, ms ? g_S.Salidos * 1000 / ms : 0);
        else Log("DEC: %u fotogramas de %u; iguales que ffmpeg: %u", g_S.Salidos, nf, g_S.Iguales);
        if (Comprobar && g_S.Iguales == nf && g_S.Salidos == nf) Log("DEC: VENUS DESCODIFICA H.264 PERFECTO");
        GuardarBmp();
    }
    if (sesion && Paso(44)) {
        bien = !g_S.Muerta;
        if (bien && empezada) {
            ULONG p[4] = { 16, 0x211008, SES, 0x1000004 };
            bien = Mandar(p) && Atender(0x221006, 2000, "vaciar") && Orden(0x211003) && Atender(0x221003, 2000, "parar sesion") &&
                   Orden(0x21100C) && Atender(0x22100A, 2000, "descargar");
        }
        if (bien) { QuitarInterna(TRUE); bien = Orden(0x10008) && Atender(0x20007, 2000, "cerrar sesion"); }
        if (!bien) { Orden(0x210001); Atender(0x220004, 2000, "abortar"); }
        else Log("DEC: sesion cerrada bien");
    }
    else if (sesion) bien = FALSE;
fuera:
    ExFreePoolWithTag(f, ETIQ);
    return bien;
}
