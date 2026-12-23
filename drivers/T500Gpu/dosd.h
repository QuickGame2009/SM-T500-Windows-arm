/*
 * dosd.h - T500Gpu: el motor 2D de la GPU (rellenar, copiar, estirar y girar imagenes).  Lo incluye orden.h.
 * No necesita programas de sombreado.  Referencia (Mesa): fd6_blitter.cc, tu_clear_blit.cc, freedreno_devices.py, a6xx.xml.
 * Las imagenes, como la pantalla de la tablet: 2000x1200, 32 bits (B, G, R, A).
 */
#pragma once
#define ANCHO   2000u
#define ALTO    1200u
#define VA_A    (VA + 0x00200000)       /* imagen de partida */
#define VA_B    (VA + 0x00C00000)       /* resultado */
#define GRANDE  (ANCHO * ALTO * 4)
#define FMT8888 0x30u
#define TICS(i) (*(volatile ULONG64 *)(g_T[5].Va + 0x100 + (i) * 8))

typedef struct { ULONG Va, Pitch, W, H; } IMG;

static VOID Reg(ULONG R, ULONG N) { Pon(0x40000000 | N | (Impar(N) << 7) | (R << 8) | (Impar(R) << 27)); }
static VOID Reg1(ULONG R, ULONG V) { Reg(R, 1); Pon(V); }
static VOID Suceso(ULONG Ev, BOOLEAN Nota) { Orden(0x46, Nota ? 4u : 1u); Pon(Ev); if (Nota) { Pon(VA_NOTAS + 0x40); Pon(0); Pon(1); } }
static VOID Quieta(VOID) { Orden(0x26, 0); }
static VOID Hora(ULONG I) { Quieta(); Orden(0x3E, 3); Pon(0x980 | (2u << 18) | (1u << 30)); Pon(VA_NOTAS + 0x100 + I * 8); Pon(0); }     /* contador de 19,2 MHz */

static VOID Preparar2D(VOID)
{
    Quieta();
    Reg1(0x8E04, 0x04100000); Reg1(0x8E01, 1); Reg1(0xE12, 0x10000000);
    Reg1(0x8E07, (2u << 23) | 1);               /* su cache de color, en la memoria interna: 8 KB tras los 8 KB de profundidad */
    Suceso(0x1D, TRUE); Suceso(0x19, FALSE); Suceso(0x1C, TRUE); Suceso(0x18, FALSE); Suceso(0x31, FALSE);
    Quieta();
}
static VOID Acabar2D(VOID) { Suceso(0x1D, TRUE); Suceso(0x04, TRUE); Quieta(); }        /* sacar a la RAM lo que quede en sus caches */

/* O = NULL: rellenar con Color (0xAARRGGBB).  Giro: 0 nada, 1 = 90, 2 = 180, 3 = 270 */
static VOID Pintar(const IMG *D, ULONG X, ULONG Y, ULONG W, ULONG H, const IMG *O, ULONG Giro, BOOLEAN Suave, ULONG Color)
{
    const ULONG c = Giro | (O ? 0 : 1u << 7) | (FMT8888 << 8) | (0xFu << 20);
    if (O) {
        Reg(0x8401, 4); Pon(0); Pon((O->W - 1) << 8); Pon(0); Pon((O->H - 1) << 8);
        Reg(0xB4C0, 5); Pon(FMT8888 | (1u << 10) | (Suave ? 1u << 16 : 0) | (1u << 20) | (1u << 22)); Pon(O->W | (O->H << 15)); Pon(O->Va); Pon(0); Pon((O->Pitch >> 6) << 9);
    } else { Reg(0x8C2C, 4); Pon((Color >> 16) & 0xFF); Pon((Color >> 8) & 0xFF); Pon(Color & 0xFF); Pon(Color >> 24); }
    Reg(0x8405, 2); Pon(X | (Y << 16)); Pon((X + W - 1) | ((Y + H - 1) << 16));
    Reg1(0x8C00, c); Reg1(0x8400, c);
    Reg1(0xACC0, (FMT8888 << 3) | (0xFu << 12));
    Reg1(0x8C01, 0);
    Reg(0x8C17, 4); Pon(FMT8888 | (1u << 10)); Pon(D->Va); Pon(0); Pon(D->Pitch >> 6);
    Suceso(0x3F, FALSE);
    Orden(0x2C, 1); Pon(3);                     /* CP_BLIT */
}

static ULONG Dibujo(ULONG X, ULONG Y) { return 0xFF000000 | ((X & 0xFF) << 16) | ((Y & 0xFF) << 8) | ((X >> 8) << 4) | (Y >> 8); }     /* cada punto, distinto */

/* Compara el resultado con lo esperado, saltando puntos (leer esta memoria es lento) */
static BOOLEAN Comprobar(PCSTR Que, ULONG W, ULONG H, ULONG Giro, ULONG Fijo)
{
    const volatile ULONG *b = (const volatile ULONG *)g_T[7].Va;
    ULONG mal = 0, vistos = 0, xm = 0, ym = 0, vm = 0, em = 0;
    for (ULONG y = 0; y < H; y = (y + 7 < H || y == H - 1) ? y + 7 : H - 1)
        for (ULONG x = y % 11; x < W; x = (x + 11 < W || x == W - 1) ? x + 11 : W - 1) {
            const ULONG v = b[y * W + x];
            const ULONG e = Giro == 1 ? Dibujo(y, W - 1 - x) : Giro == 2 ? Dibujo(W - 1 - x, H - 1 - y) : Giro == 3 ? Dibujo(H - 1 - y, x) : Giro == 4 ? Fijo : Dibujo(x, y);
            vistos++;
            if (v != e) { if (!mal++) { xm = x; ym = y; vm = v; em = e; } }
        }
    if (mal) Log("  %s: MAL, %u de %u puntos; el primero, (%u, %u): %08X en vez de %08X", Que, mal, vistos, xm, ym, vm, em);
    else Log("  %s: todos los puntos bien (%u mirados)", Que, vistos);
    return !mal;
}
static VOID Borrar(VOID) { RtlFillMemory(g_T[7].Va, GRANDE, 0x5A); __dsb(_ARM64_BARRIER_SY); }
static VOID Tiempo(PCSTR Que, ULONG I)
{
    const ULONG us = (ULONG)((TICS(I + 1) - TICS(I)) * 10 / 192);
    Log("    %s: %u,%03u ms (%u millones de puntos por segundo)", Que, us / 1000, us % 1000, us ? ANCHO * ALTO / us : 0);
}

static BOOLEAN Tres(PCSTR Reloj)
{
    const IMG a = { VA_A, ANCHO * 4, ANCHO, ALTO }, b = { VA_B, ANCHO * 4, ANCHO, ALTO }, v = { VA_B, ALTO * 4, ALTO, ANCHO };
    BOOLEAN bien;
    Log("  %s, imagenes de %ux%u:", Reloj, ANCHO, ALTO);
    Borrar();
    Preparar2D(); Hora(0); Pintar(&b, 0, 0, ANCHO, ALTO, NULL, 0, FALSE, 0xFF1166CC); Acabar2D(); Hora(1);
    if (!Ejecutar("rellenar")) return FALSE;
    bien = Comprobar("rellenar", ANCHO, ALTO, 4, 0xFF1166CC); Tiempo("rellenar", 0);
    Borrar();
    Preparar2D(); Hora(2); Pintar(&b, 0, 0, ANCHO, ALTO, &a, 0, FALSE, 0); Acabar2D(); Hora(3);
    if (!Ejecutar("copiar")) return FALSE;
    bien &= Comprobar("copiar", ANCHO, ALTO, 0, 0); Tiempo("copiar", 2);
    Borrar();
    Preparar2D(); Hora(4); Pintar(&v, 0, 0, ALTO, ANCHO, &a, 1, FALSE, 0); Acabar2D(); Hora(5);
    if (!Ejecutar("girar")) return FALSE;
    bien &= Comprobar("girar 90 grados", ALTO, ANCHO, 1, 0) || Comprobar("girar hacia el otro lado", ALTO, ANCHO, 3, 0); Tiempo("girar", 4);
    return bien;
}

/* Un dibujo hecho por la GPU, para verlo: rectangulos, y el mismo dibujo encogido y girado encima.  512x320, en C:\Windows\T500Gpu\dibujo.bmp */
static BOOLEAN Foto(VOID)
{
    static const ULONG col[] = { 0xFFE53935, 0xFFFB8C00, 0xFFFDD835, 0xFF43A047, 0xFF1E88E5, 0xFF8E24AA };
    const IMG a = { VA_A, ANCHO * 4, ANCHO, ALTO }, f = { VA_B, 512 * 4, 512, 320 };
    UCHAR cab[54] = { 'B', 'M' };
    DECLARE_CONST_UNICODE_STRING(us, L"\\SystemRoot\\T500Gpu\\dibujo.bmp");
    OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; PUCHAR copia; NTSTATUS st;
    Preparar2D();
    Pintar(&a, 0, 0, ANCHO, ALTO, NULL, 0, FALSE, 0xFF202030);
    for (ULONG i = 0; i < ARRAYSIZE(col); i++) Pintar(&a, 100 + i * 300, 120 + i * 80, 280, 560, NULL, 0, FALSE, col[i]);
    Acabar2D(); Suceso(0x31, FALSE); Quieta();
    Pintar(&f, 0, 0, 512, 320, &a, 0, TRUE, 0);
    Quieta();
    Pintar(&f, 400, 10, 100, 160, &a, 1, TRUE, 0);
    Pintar(&f, 10, 220, 150, 90, &a, 2, TRUE, 0);
    Acabar2D();
    if (!Ejecutar("dibujo")) return FALSE;
    *(ULONG UNALIGNED *)(cab + 2) = 54 + 512 * 320 * 4; *(ULONG UNALIGNED *)(cab + 10) = 54; *(ULONG UNALIGNED *)(cab + 14) = 40;
    *(ULONG UNALIGNED *)(cab + 18) = 512; *(LONG UNALIGNED *)(cab + 22) = -320; cab[26] = 1; cab[28] = 32;
    copia = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, 512 * 320 * 4, ETIQ);
    if (!copia) return FALSE;
    RtlCopyMemory(copia, g_T[7].Va, 512 * 320 * 4);
    InitializeObjectAttributes(&oa, (PUNICODE_STRING)&us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    st = ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, 0, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (NT_SUCCESS(st)) { st = ZwWriteFile(h, NULL, NULL, NULL, &io, cab, sizeof(cab), NULL, NULL); if (NT_SUCCESS(st)) st = ZwWriteFile(h, NULL, NULL, NULL, &io, copia, 512 * 320 * 4, NULL, NULL); ZwClose(h); }
    ExFreePoolWithTag(copia, ETIQ);
    if (!NT_SUCCESS(st)) Log("  no puedo guardar el dibujo (%08X)", st);
    return TRUE;
}

static BOOLEAN DosD(ULONG Hasta)
{
    volatile ULONG *a = (volatile ULONG *)g_T[6].Va;
    BOOLEAN bien;
    for (ULONG y = 0; y < ALTO; y++) for (ULONG x = 0; x < ANCHO; x++) a[y * ANCHO + x] = Dibujo(x, y);
    Paso(71, "motor 2D a 19,2 MHz");
    bien = Tres("a 19,2 MHz");
    if (bien) Log("LA GPU RELLENA, COPIA Y GIRA IMAGENES");
    if (!bien || Hasta < 8) return bien;
    Paso(81, "nucleo a 200 MHz");               /* GPLL0 / 3: menos que su velocidad mas baja (320), no hace falta mas tension */
    if (!Rcg(0x101C, (5u << 8) | 5)) return FALSE;
    g_Rapido = TRUE;
    Log("  reloj del nucleo: %08X %08X", R32(g_Cc, 0x101C), R32(g_Cc, 0x1020));
    Paso(82, "motor 2D a 200 MHz");
    if (!Tres("a 200 MHz")) return FALSE;
    Paso(83, "un dibujo para verlo");
    return Foto();
}
