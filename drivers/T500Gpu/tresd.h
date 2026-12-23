/*
 * tresd.h - T500Gpu: la parte 3D.  Lo incluye orden.h.
 * Ejecuta escenas .t5g: las ordenes, programas de sombreado y datos que prepara Mesa (freedreno) en un PC para una A610, tal cual
 * (herramientas en apps/prueba-gpu/escena).  Cabecera de 64 palabras y luego, por cada pagina que no es todo ceros, su numero y sus 4096 bytes.
 */
#pragma once
#define ESC_BASE 0x40000000u
#define ESC_MAX  (64u << 20)
typedef struct { ULONG Magia, Base, Tam, Ordenes; struct { ULONG Va, Tam; } Ib[16]; ULONG Img, W, H, Pitch, Paginas, Resto[23]; } ESCENA;
C_ASSERT(sizeof(ESCENA) == 256);

static BOOLEAN Bmp(PCWSTR Nombre, const volatile ULONG *P, ULONG W, ULONG H, ULONG Pitch, BOOLEAN Rgba)      /* Rgba: como lo deja OpenGL, de abajo arriba */
{
    WCHAR ruta[80]; UNICODE_STRING us; UCHAR cab[54] = { 'B', 'M' };
    OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; NTSTATUS st; ULONG n = W * H * 4;
    ULONG *c = (ULONG *)ExAllocatePool2(POOL_FLAG_NON_PAGED, n, ETIQ);
    if (!c) return FALSE;
    for (ULONG y = 0; y < H; y++) for (ULONG x = 0; x < W; x++) { const ULONG v = P[y * (Pitch / 4) + x]; c[y * W + x] = Rgba ? (v & 0xFF00FF00) | ((v & 0xFF) << 16) | ((v >> 16) & 0xFF) : v; }
    RtlStringCbPrintfW(ruta, sizeof(ruta), L"\\SystemRoot\\T500Gpu\\%ws", Nombre);
    RtlInitUnicodeString(&us, ruta);
    *(ULONG UNALIGNED *)(cab + 2) = 54 + n; *(ULONG UNALIGNED *)(cab + 10) = 54; *(ULONG UNALIGNED *)(cab + 14) = 40;
    *(ULONG UNALIGNED *)(cab + 18) = W; *(LONG UNALIGNED *)(cab + 22) = Rgba ? (LONG)H : -(LONG)H; cab[26] = 1; cab[28] = 32;
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    st = ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, 0, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (NT_SUCCESS(st)) { st = ZwWriteFile(h, NULL, NULL, NULL, &io, cab, sizeof(cab), NULL, NULL); if (NT_SUCCESS(st)) st = ZwWriteFile(h, NULL, NULL, NULL, &io, c, n, NULL, NULL); ZwClose(h); }
    ExFreePoolWithTag(c, ETIQ);
    if (!NT_SUCCESS(st)) Log("  no puedo guardar %ws (%08X)", Nombre, st);
    return NT_SUCCESS(st);
}

static VOID SueltaEscena(VOID) { SoltarTrozo(9); SoltarTrozo(8); }

static BOOLEAN Escena(PCWSTR Archivo, PCWSTR Foto)
{
    ULONG t = 0, us, pintados = 0; PUCHAR f = Leer(Archivo, &t); const ESCENA *e = (const ESCENA *)f; const ULONG *p; const volatile ULONG *img; ULONG64 *l3; BOOLEAN bien = FALSE;
    if (!f) return FALSE;
    if (t < sizeof(*e) || e->Magia != 0x31473554 || e->Base != ESC_BASE || !e->Tam || e->Tam > ESC_MAX || (e->Tam & 0xFFF) || !e->Ordenes || e->Ordenes > 16 || !e->W || e->W > 4096 || !e->H || e->H > 4096 || (e->Pitch & 63) || e->Pitch < e->W * 4
        || e->Pitch > 0x10000 || (ULONG64)e->Img + (ULONG64)e->Pitch * e->H > e->Tam || e->Paginas > (ESC_MAX >> 12) || t != sizeof(*e) + e->Paginas * 4100) { Log("  %ws no vale", Archivo); goto fin; }
    if (!Trozo(8, ((e->Tam + 0x1FFFFF) >> 21) * PAGE_SIZE) || !TrozoSuelto(9, e->Tam)) goto fin;
    RtlZeroMemory(g_T[9].Va, g_T[9].Tam);
    p = (const ULONG *)(e + 1);
    for (ULONG i = 0; i < e->Paginas; i++, p += 1025) { if (p[0] >= (e->Tam >> 12)) { Log("  %ws no vale (pagina)", Archivo); goto fin; } RtlCopyMemory(g_T[9].Va + ((SIZE_T)p[0] << 12), p + 1, PAGE_SIZE); }
    l3 = (ULONG64 *)g_T[8].Va;
    for (ULONG i = 0; i < e->Tam; i += PAGE_SIZE) l3[i >> 12] = Fis(g_T[9].Va + i) | 0x443;
    for (ULONG i = 0; i < 512; i++) ((ULONG64 *)(g_T[1].Va + PAGE_SIZE))[i] = i * PAGE_SIZE < g_T[8].Tam ? Fis(g_T[8].Va + i * PAGE_SIZE) | 3 : 0;
    __dsb(_ARM64_BARRIER_SY);
    SW(CTX(0x618), 0); SW(CTX(0x7F0), 0);           /* olvidar las traducciones de la escena anterior */
    for (ULONG i = 0; i < 1000 && (SR(CTX(0x7F4)) & 1); i++) KeStallExecutionProcessor(1);

    Hora(0);
    Suceso(0x18, FALSE); Suceso(0x19, FALSE); Suceso(0x31, FALSE); Quieta();
    for (ULONG i = 0; i < e->Ordenes; i++) { Orden(0x3F, 3); Pon(e->Ib[i].Va); Pon(0); Pon(e->Ib[i].Tam / 4); }      /* CP_INDIRECT_BUFFER */
    Suceso(0x1D, TRUE); Suceso(0x1C, TRUE); Suceso(0x04, TRUE);
    Hora(1);
    if (!Ejecutar("escena")) {
        Log("  iba por: IB1 %08X, faltan %X; IB2 %08X, faltan %X", GR(0x928), GR(0x92A), GR(0x92B), GR(0x92D));
        goto fin;
    }
    us = (ULONG)((TICS(1) - TICS(0)) * 10 / 192);
    img = (const volatile ULONG *)(g_T[9].Va + e->Img);
    for (ULONG y = 0; y < e->H; y += 4) for (ULONG x = 0; x < e->W; x += 4) pintados += img[y * (e->Pitch / 4) + x] != img[0];
    Log("  %ws: %u,%03u ms; esquina %08X, centro %08X, %u%% distinto del fondo", Archivo, us / 1000, us % 1000, img[0], img[(e->H / 2) * (e->Pitch / 4) + e->W / 2], pintados * 1600 / (e->W * e->H));
    Bmp(Foto, img, e->W, e->H, e->Pitch, TRUE);
    bien = pintados != 0;
    if (!bien) Log("  la imagen esta vacia");
fin:
    if (bien) SueltaEscena();           /* si no ha acabado, la GPU aun podria usar esa memoria: se suelta al final, ya sin corriente */
    ExFreePoolWithTag(f, ETIQ);
    return bien;
}

static BOOLEAN TresD(VOID)
{
    Paso(91, "un triangulo");
    if (!Escena(L"triangulo.t5g", L"triangulo.bmp")) return FALSE;
    Log("LA GPU DIBUJA EN 3D");
    Paso(92, "tres cubos con textura, luz y profundidad");
    return Escena(L"cubo.t5g", L"cubo.bmp");
}
