/*
 * orden.h - T500Gpu: que la GPU ejecute ordenes.  Lo incluye T500Gpu.c.
 *
 * La GPU tiene un procesador de ordenes (CP) cuyo microcodigo (SQE) lee de la RAM; las ordenes van en un anillo, tambien en RAM, y se
 * le avisa escribiendo hasta donde hay (CP_RB_WPTR).  Ve la memoria a traves de su propio SMMU: aqui, tres trozos en 0x20000000.
 * Arranca en modo seguro; para salir hace falta a610_zap, que TrustZone comprueba (PAS 13) y deja en su memoria reservada.
 * Referencias (Linux): a6xx_gpu.c (hw_init, a6xx_cp_init, a6xx_zap_shader_init), adreno_gpu.c, a6xx_catalog.c, adreno_pm4.xml.
 */
#pragma once
#include "../common/t500scm.h"
#define T500RPM_CON_RECURSOS
#define T500RPM_SIN_LDO
#include "../common/t500rpm.h"

#define ETIQ      'uGT5'
#define ZAP_FIS   0x55615000ull         /* gpu_region del DTB de la tablet; reservada en el mapa de memoria de la UEFI */
#define ZAP_TAM   0x2000u
#define ZAP_PAS   13
#define VA        0x20000000u
#define VA_SQE    (VA + 0x00000)
#define VA_ANILLO (VA + 0x40000)
#define VA_NOTAS  (VA + 0x80000)
#define ANILLO    0x8000u
#define G(r)      ((r) * 4)
#define GR(r)     R32(g_Gpu, G(r))
#define GW(r, v)  W32(g_Gpu, G(r), v)
#define GW64(r, v) do { GW(r, (ULONG)((ULONG64)(v) & 0xFFFFFFFF)); GW((r) + 1, (ULONG)((ULONG64)(v) >> 32)); } while (0)
#define SR(o)     R32(g_Smmu, o)
#define SW(o, v)  W32(g_Smmu, o, v)
#define CTX(o)    (0x8000 + (o))        /* contexto 0: 8 paginas globales antes (ID1 = 20000005; el DTB dice 0xA8000 desde la GPU) */

typedef struct { PUCHAR Va; ULONG Tam; PMDL Mdl; } TROZO;       /* Mdl: hecho de paginas sueltas */
static TROZO g_T[10];                   /* tablas L1, L2 y L3 (una por cada 2 MB); microcodigo, anillo, notas y dos imagenes; tablas L3 y memoria de la escena 3D */
#define N_L3 12u
static ULONG g_Wptr;
static BOOLEAN g_Marcha, g_SmmuPuesto, g_Rapido;

static PUCHAR Leer(PCWSTR Nombre, ULONG *Tam)
{
    WCHAR ruta[80]; UNICODE_STRING us; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h; FILE_STANDARD_INFORMATION fi; PUCHAR b = NULL;
    *Tam = 0;
    RtlStringCbPrintfW(ruta, sizeof(ruta), L"\\SystemRoot\\T500Gpu\\%ws", Nombre);
    RtlInitUnicodeString(&us, ruta);
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) { Log("  no encuentro %ws", Nombre); return NULL; }
    if (NT_SUCCESS(ZwQueryInformationFile(h, &io, &fi, sizeof(fi), FileStandardInformation)) && fi.EndOfFile.QuadPart > 0 && fi.EndOfFile.QuadPart <= 0x2000000) {
        const ULONG n = (ULONG)fi.EndOfFile.QuadPart;
        b = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, n, ETIQ);
        if (b && (!NT_SUCCESS(ZwReadFile(h, NULL, NULL, NULL, &io, b, n, NULL, NULL)) || io.Information != n)) { ExFreePoolWithTag(b, ETIQ); b = NULL; }
        if (b) *Tam = n;
    }
    ZwClose(h);
    if (!b) Log("  no puedo leer %ws", Nombre);
    return b;
}

static BOOLEAN Trozo(ULONG I, ULONG Tam)
{
    PHYSICAL_ADDRESS cero, alto;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFFFll;
    Tam = (ULONG)ROUND_TO_PAGES(Tam);
    g_T[I].Va = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(Tam, cero, alto, cero, MmWriteCombined);
    if (!g_T[I].Va) { Log("  sin memoria (%u KB)", Tam >> 10); return FALSE; }
    g_T[I].Tam = Tam;
    RtlZeroMemory(g_T[I].Va, Tam);
    return TRUE;
}
/* Para lo grande: paginas sueltas, que el SMMU de la GPU ve seguidas (9 MB seguidos no los hay siempre) */
static BOOLEAN TrozoSuelto(ULONG I, ULONG Tam)
{
    PHYSICAL_ADDRESS cero, alto; PMDL m;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFFFll;
    Tam = (ULONG)ROUND_TO_PAGES(Tam);
    m = MmAllocatePagesForMdlEx(cero, alto, cero, Tam, MmWriteCombined, MM_ALLOCATE_FULLY_REQUIRED);
    if (!m) { Log("  sin memoria (%u KB, paginas sueltas)", Tam >> 10); return FALSE; }
    g_T[I].Va = (PUCHAR)MmMapLockedPagesSpecifyCache(m, KernelMode, MmWriteCombined, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute);
    if (!g_T[I].Va) { Log("  no puedo mapear %u KB", Tam >> 10); MmFreePagesFromMdl(m); ExFreePool(m); return FALSE; }
    g_T[I].Mdl = m; g_T[I].Tam = Tam;
    return TRUE;
}
static ULONG64 Fis(PVOID P) { return (ULONG64)MmGetPhysicalAddress(P).QuadPart; }

static VOID SoltarTrozo(ULONG I)
{
    if (g_T[I].Mdl) { MmUnmapLockedPages(g_T[I].Va, g_T[I].Mdl); MmFreePagesFromMdl(g_T[I].Mdl); ExFreePool(g_T[I].Mdl); }
    else if (g_T[I].Va) MmFreeContiguousMemorySpecifyCache(g_T[I].Va, g_T[I].Tam, MmWriteCombined);
    g_T[I].Va = NULL; g_T[I].Mdl = NULL;
}
/* Con la GPU ya sin corriente */
static VOID OrdenesSoltar(VOID)
{
    for (ULONG i = 0; i < ARRAYSIZE(g_T); i++) SoltarTrozo(i);
    g_Marcha = g_SmmuPuesto = FALSE; g_Wptr = 0;
}

static VOID Mapear(ULONG Dir, const TROZO *T)
{
    ULONG64 *l3 = (ULONG64 *)g_T[2].Va;
    for (ULONG i = 0; i < T->Tam; i += PAGE_SIZE) l3[(Dir - VA + i) >> 12] = Fis(T->Va + i) | 0x443;      /* pagina, leer y escribir, sin cache */
}

static BOOLEAN SmmuPoner(VOID)
{
    const ULONG64 t = Fis(g_T[0].Va);
    ((ULONG64 *)g_T[0].Va)[VA >> 30] = Fis(g_T[1].Va) | 3;
    ((ULONG64 *)g_T[0].Va)[1] = Fis(g_T[1].Va + PAGE_SIZE) | 3;     /* 0x40000000: la escena 3D */
    for (ULONG i = 0; i < N_L3; i++) ((ULONG64 *)g_T[1].Va)[((VA >> 21) & 511) + i] = Fis(g_T[2].Va + i * PAGE_SIZE) | 3;
    KeMemoryBarrier();
    __dsb(_ARM64_BARRIER_SY);
    Log("  SMMU antes: entradas %08X %08X %08X %08X, van a %08X %08X %08X %08X; contexto %08X, CBAR %08X", SR(0x800), SR(0x804), SR(0x808), SR(0x80C), SR(0xC00), SR(0xC04), SR(0xC08), SR(0xC0C), SR(CTX(0)), SR(0x1000));
    g_SmmuPuesto = TRUE;
    SW(CTX(0), 0);
    SW(0x1800, 1);                                          /* tablas AArch64 */
    SW(0x1000, (1u << 16) | 0xF300);                        /* solo etapa 1 */
    SW(CTX(4), SR(CTX(4)) & ~2u);
    SW(CTX(0x10), (7u << 15) | (1u << 4) | 1);              /* 36 bits */
    SW(CTX(0x30), (1u << 23) | (2u << 12) | 32);            /* 32 bits, 4 KB, tablas sin cache, solo TTBR0 */
    SW(CTX(0x20), (ULONG)t); SW(CTX(0x24), (ULONG)(t >> 32)); SW(CTX(0x28), 0); SW(CTX(0x2C), 0);
    SW(CTX(0x38), 0xF404FF44); SW(CTX(0x3C), 0);
    SW(CTX(0x58), 0xFFFFFFFF);
    __dsb(_ARM64_BARRIER_SY);
    SW(CTX(0x618), 0); SW(CTX(0x7F0), 0);
    for (ULONG i = 0; i < 1000 && (SR(CTX(0x7F4)) & 1); i++) KeStallExecutionProcessor(1);
    SW(CTX(0), (1u << 12) | (1u << 8) | (1u << 5) | 7);
    SW(0xC00, 0);                                           /* flujos 0 y 1 -> contexto 0 */
    SW(0x800, 0x80000000 | (1u << 16));
    __dsb(_ARM64_BARRIER_SY);
    Log("  SMMU ahora: entrada %08X -> %08X, contexto %08X, CBAR %08X %08X, TTBR0 %08X%08X, TCR %08X", SR(0x800), SR(0xC00), SR(CTX(0)), SR(0x1000), SR(0x1800), SR(CTX(0x24)), SR(CTX(0x20)), SR(CTX(0x30)));
    if (!(SR(CTX(0)) & 1) || SR(CTX(0x20)) != (ULONG)t || SR(0x800) != (0x80000000 | (1u << 16))) { Log("  el SMMU de la GPU no se deja configurar"); return FALSE; }
    return TRUE;
}

/* ---------------- anillo de ordenes ---------------- */
static ULONG Impar(ULONG V) { V ^= V >> 16; V ^= V >> 8; V ^= V >> 4; return (~0x6996u >> (V & 15)) & 1; }
static VOID Pon(ULONG V) { ((volatile ULONG *)g_T[4].Va)[g_Wptr] = V; g_Wptr = (g_Wptr + 1) % (ANILLO / 4); }
static VOID Orden(ULONG Op, ULONG N) { Pon(0x70000000 | N | (Impar(N) << 15) | ((Op & 0x7F) << 16) | (Impar(Op) << 23)); }

static BOOLEAN Ejecutar(PCSTR Que)
{
    ULONG st = 0, rp = 0, in = 0, ms;
    __dsb(_ARM64_BARRIER_SY);
    GW(0x807, g_Wptr);                  /* CP_RB_WPTR */
    for (ms = 0; ms < 500; ms++) {
        rp = GR(0x806); st = GR(0x210); in = GR(0x201);
        if (rp == g_Wptr && !(st & ~1u)) break;
        Espera(2);
    }
    if (rp == g_Wptr && !(st & ~1u)) { Log("  %s: hecho (leido %u de %u, estado %08X, avisos %08X)", Que, rp, g_Wptr, st, in); return TRUE; }
    Log("  %s: NO ACABA: leido %u de %u, estado %08X %08X, avisos %08X, CP %08X, fallo %08X, protegido %08X", Que, rp, g_Wptr, st, GR(0x213), in, GR(0x823), GR(0x821), GR(0x824));
    Log("  SMMU: contexto %08X en %08X%08X (%08X), global %08X (%08X %08X)", SR(CTX(0x58)), SR(CTX(0x64)), SR(CTX(0x60)), SR(CTX(0x68)), SR(0x48), SR(0x50), SR(0x54));
    return FALSE;
}

/* Solo para los programas: relojes que se paran solos (a612_hwcg) y registros que sus ordenes no pueden tocar (a630_protect), entre ellos el SMMU */
static const struct { USHORT R; ULONG V; } g_Hwcg[] = {
    { 0x0B0, 0x22222222 }, { 0x0B4, 0x02222220 }, { 0x0B8, 0x00000081 }, { 0x0BC, 0x0000F3CF }, { 0x0C0, 0x22222222 }, { 0x0C4, 0x22222222 }, { 0x0C8,
    0x22222222 }, { 0x0CC, 0x00022222 }, { 0x0D0, 0x11111111 }, { 0x0D4, 0x11111111 }, { 0x0D8, 0x11111111 }, { 0x0DC, 0x00011111 }, { 0x0E0,
    0x77777777 }, { 0x0E4, 0x77777777 }, { 0x0E8, 0x77777777 }, { 0x0EC, 0x00077777 }, { 0x0F0, 0x22222222 }, { 0x0F4, 0x01202222 }, { 0x0F8,
    0x00002220 }, { 0x100, 0x00040F00 }, { 0x104, 0x05522022 }, { 0x105, 0x00005555 }, { 0x106, 0x00000011 }, { 0x107, 0x00445044 }, { 0x108,
    0x04222222 }, { 0x111, 0x00002222 }, { 0x114, 0x02222222 }, { 0x117, 0x00000002 }, { 0x11B, 0x00002222 }, { 0x109, 0x00004000 }, { 0x112,
    0x00002222 }, { 0x115, 0x00000200 }, { 0x11C, 0x00000000 }, { 0x10A, 0x00000000 }, { 0x113, 0x00000000 }, { 0x116, 0x04104004 }, { 0x11D,
    0x00000000 }, { 0x10B, 0x22222222 }, { 0x110, 0x00000004 }, { 0x10F, 0x00000002 }, { 0x533, 0x00000182 }, { 0x044, 0x00000000 }, { 0x042,
    0x00000000 }, { 0x118, 0x00000222 }, { 0x119, 0x00000111 }, { 0x11A, 0x00000555 }
};
static const ULONG g_Protegidos[32] = {
    0x13FC0000, 0x00140501, 0x0BD0050B, 0x8000050E, 0x80000510, 0x80000534, 0x82080800, 0x802008A0, 0x809008AB, 0x02B808DE, 0x81340900, 0x89C8098D,
    0x80040E00, 0x80300E03, 0x830C3C00, 0x7FFC3CC4, 0x873C8630, 0x80008E00, 0x80008E08, 0x807C8E50, 0x876C9624, 0x80049E70, 0x861C9E78, 0x873CA630,
    0x8000AE02, 0x8CBCAE50, 0x8000B604, 0x8004BE02, 0xDF7CBE20, 0xAFFCF000, 0x7FFCFC00, 0x80011C00
};

/* Lo que Linux pone antes de arrancar el CP y hace falta para esto */
static VOID Preparar(VOID)
{
    static const USHORT modo64[] = { 0x842, 0xC01, 0x8601, 0x8E05, 0x9E01, 0xBE05, 0xA601, 0x9601, 0xE00, 0xAE01, 0xB601 };
    GW(0x3C45, 0); (VOID)GR(0x3C45); GW(0x16, 0); (VOID)GR(0x16);       /* bus sin parar */
    GW(0xF803, 0); GW64(0xF800, 0); GW(0xF802, 0);                      /* sin zona de confianza */
    for (ULONG i = 0; i < ARRAYSIZE(modo64); i++) GW(modo64[i], 1);
    GW(0xF810, 1);
    if (g_Servicio) {
        for (ULONG i = 0; i < ARRAYSIZE(g_Hwcg); i++) GW(g_Hwcg[i].R, g_Hwcg[i].V);
        GW(0x84F, 0xB);                                                 /* CP_PROTECT_CNTL */
        for (ULONG i = 0; i < 32; i++) GW(0x850 + i, g_Protegidos[i]);
    }
    GW(0xAE, g_Servicio ? 0xAAA8AA82 : 0);                              /* en las pruebas, relojes siempre andando */
    for (ULONG i = 0; i < 4; i++) GW(0x3C03 + i, 0x00071620);
    GW(0x11, 3);
    GW64(0xE05, 0x1FFFFFFFFF000ull + 0xFC0); GW64(0xE09, 0x1FFFFFFFFF000ull); GW64(0xE07, 0x1FFFFFFFFF000ull);
    GW64(0xE0B, 0x100000); GW64(0xE0D, 0x100000 + 0x21000 - 1);         /* memoria interna: 132 KB */
    GW(0xE18, 0x804); GW(0xE17, 4);
    GW(0x8C2, 0x00800060); GW(0x8C1, 0x40201B16); GW(0x8C3, 48); GW(0x90E, 47);
    GW(0x9E00, 0x00080000);
    GW(0x8E08, 0xB); GW(0xB604, 0xB); GW(0xAE02, 0xB); GW(0xE01, 0xA00000);      /* imagenes comprimidas: UBWC 1.0, bit 14 */
    GW(0x98D, 1); GW(0x500, 1);
    GW(0x1F, (1u << 30) | 0x3FFFF);
    GW(0xE19, (1u << 7) | 1);
    GW(0x37, 0xFFFFFFFF); GW(0x38, 0);                                  /* sin interrupciones: se mira */
}

/* ---------------- a610_zap ---------------- */
/* Una vez que TrustZone se queda con esa memoria no se puede volver a tocar hasta reiniciar: se apunta en una clave que se borra sola al apagar */
#define ZAP_MARCA L"\\Registry\\Machine\\HARDWARE\\T500Zap"
typedef struct { ULONG Tipo, Off, Vir, Fis, TamF, TamM, Flags, Alin; } PHDR;
static BOOLEAN Zap(VOID)
{
    ULONG t = 0, tb = 0, n, base; PUCHAR mdt, b = NULL, m = NULL, meta = NULL; const PHDR *ph; BOOLEAN ok = FALSE; ULONG64 res = 0; LONG e;
    PHYSICAL_ADDRESS cero, alto, pa;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF; pa.QuadPart = ZAP_FIS;
    if (NT_SUCCESS(RtlCheckRegistryKey(RTL_REGISTRY_ABSOLUTE, ZAP_MARCA))) {        /* ya cargado: basta con avisar (adreno_gpu.c) */
        e = Scm(SCM_FN(1, 0x0A), 2, 0, ZAP_PAS, 0, &res);
        Log("  a610_zap ya estaba cargado: %s (%d, %d)", !e && !res ? "se vuelve a poner" : "TrustZone no quiere volver a ponerlo; hay que reiniciar", e, (LONG)res);
        return !e && !res;
    }
    mdt = Leer(L"a610_zap.mdt", &t);
    if (!mdt) return FALSE;
    n = t >= 52 ? *(USHORT *)(mdt + 44) : 0;
    ph = (const PHDR *)(mdt + 52);
    if (t < 52 || *(ULONG *)mdt != 0x464C457F || n != 3 || 52 + n * sizeof(PHDR) > t || ph[2].Tipo != 1 || ph[2].TamM > ZAP_TAM || ph[2].TamF > ph[2].TamM) { Log("  a610_zap.mdt no es como se esperaba"); goto fin; }
    base = ph[2].Fis;
    b = Leer(L"a610_zap.b02", &tb);
    if (!b || tb != ph[2].TamF) { Log("  a610_zap.b02 mide %u y deberia medir %u", tb, ph[2].TamF); goto fin; }
    meta = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(ROUND_TO_PAGES(t), cero, alto, cero, MmWriteCombined);
    if (!meta) goto fin;
    RtlCopyMemory(meta, mdt, t);
    __dsb(_ARM64_BARRIER_SY);
    e = Scm(SCM_FN(SVC_PIL, 1), 0x82, ZAP_PAS, Fis(meta), 0, &res);
    if (e || res) { Log("  TrustZone rechaza la cabecera (%d, %d)", e, (LONG)res); goto fin; }
    if (!NT_SUCCESS(RtlCreateRegistryKey(RTL_REGISTRY_ABSOLUTE, ZAP_MARCA))) { Log("  no puedo apuntar la carga"); goto fin; }
    e = Scm(SCM_FN(SVC_PIL, 2), 3, ZAP_PAS, ZAP_FIS, PAGE_SIZE, &res);
    if (e || res) { Log("  TrustZone: memoria: %d, %d", e, (LONG)res); goto fin; }
    m = (PUCHAR)MmMapIoSpaceEx(pa, ZAP_TAM, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (!m) goto fin;
    RtlZeroMemory(m, PAGE_SIZE);
    RtlCopyMemory(m, b, tb);
    __dsb(_ARM64_BARRIER_SY);
    MmUnmapIoSpace(m, ZAP_TAM);
    e = Scm1(SCM_FN(SVC_PIL, 5), ZAP_PAS, &res);
    ok = !e && !res;
    Log("  a610_zap (base %X): TrustZone %s (%d, %d)", base, ok ? "lo acepta" : "LO RECHAZA", e, (LONG)res);
fin:
    if (meta) MmFreeContiguousMemorySpecifyCache(meta, ROUND_TO_PAGES(t), MmWriteCombined);
    if (b) ExFreePoolWithTag(b, ETIQ);
    ExFreePoolWithTag(mdt, ETIQ);
    return ok;
}

/* ---------------- piezas para componer ordenes ---------------- */
#define TICS(i) (*(volatile ULONG64 *)(g_T[5].Va + 0x100 + (i) * 8))
static VOID Reg(ULONG R, ULONG N) { Pon(0x40000000 | N | (Impar(N) << 7) | (R << 8) | (Impar(R) << 27)); }
static VOID Reg1(ULONG R, ULONG V) { Reg(R, 1); Pon(V); }
static VOID Suceso(ULONG Ev, BOOLEAN Nota) { Orden(0x46, Nota ? 4u : 1u); Pon(Ev); if (Nota) { Pon(VA_NOTAS + 0x40); Pon(0); Pon(1); } }
static VOID Quieta(VOID) { Orden(0x26, 0); }
static VOID Hora(ULONG I) { Quieta(); Orden(0x3E, 3); Pon(0x980 | (2u << 18) | (1u << 30)); Pon(VA_NOTAS + 0x100 + I * 8); Pon(0); }     /* contador de 19,2 MHz */

#include "tresd.h"
#include "dosd.h"
#include "velocidad.h"
static BOOLEAN TablasServicio(VOID);

static BOOLEAN Ordenes(ULONG Hasta)
{
    ULONG t; PUCHAR f; volatile ULONG *notas; BOOLEAN bien;
    Paso(51, "memoria para la GPU");
    if (g_T[0].Va) { g_Wptr = 0; RtlZeroMemory(g_T[4].Va, ANILLO); goto listo; }       /* ya se encendio antes: la RAM sigue puesta */
    f = Leer(L"a630_sqe.fw", &t);
    if (!f) return FALSE;
    bien = t > 64 && t < 0x20000 && !(t & 3) && Trozo(0, PAGE_SIZE) && Trozo(1, 4 * PAGE_SIZE) && Trozo(2, N_L3 * PAGE_SIZE) && Trozo(3, t) && Trozo(4, ANILLO) && Trozo(5, PAGE_SIZE);
    if (bien && Hasta >= 7) bien = TrozoSuelto(6, GRANDE) && TrozoSuelto(7, GRANDE);
    if (bien) { RtlCopyMemory(g_T[3].Va, f + 4, t - 4); Log("  microcodigo SQE: %u bytes, version %03X", t, ((ULONG *)f)[1] & 0xFFF); }     /* la primera palabra no se carga */
    ExFreePoolWithTag(f, ETIQ);
    if (!bien) { OrdenesSoltar(); return FALSE; }
    Mapear(VA_SQE, &g_T[3]); Mapear(VA_ANILLO, &g_T[4]); Mapear(VA_NOTAS, &g_T[5]);
    if (Hasta >= 7) { Mapear(VA_A, &g_T[6]); Mapear(VA_B, &g_T[7]); }
listo:
    if (g_Servicio) TablasServicio();
    Paso(52, "SMMU de la GPU");
    if (!g_Smmu || !SmmuPoner()) return FALSE;
    Paso(53, "preparar la GPU");
    Preparar();
    GW64(0x830, (ULONG64)VA_SQE);
    GW64(0x800, (ULONG64)VA_ANILLO);
    GW(0x802, 12 | (2u << 8) | (1u << 27));     /* 32 KB, sin copiar por donde va */
    Paso(54, "arrancar su procesador de ordenes");
    g_Marcha = TRUE;
    GW(0x808, 1);                               /* CP_SQE_CNTL */
    Orden(0x48, 8);                             /* CP_ME_INIT */
    Pon(0x2F); Pon(3); Pon(0x20000000); Pon(0); Pon(0); Pon(0); Pon(0); Pon(0);
    if (!Ejecutar("CP_ME_INIT")) return FALSE;
    if (Hasta < 6) return TRUE;

    Paso(61, "a610_zap");
    if (!Zap()) return FALSE;
    Paso(62, "salir del modo seguro");
    Orden(0x66, 1); Pon(0);                     /* CP_SET_SECURE_MODE */
    if (!Ejecutar("CP_SET_SECURE_MODE")) return FALSE;
    Paso(63, "que la GPU escriba en la RAM");
    notas = (volatile ULONG *)g_T[5].Va;
    notas[0] = notas[1] = 0;
    GW(0x883, 0x61006100);
    Orden(0x3D, 4); Pon(VA_NOTAS); Pon(0); Pon(0xAD5E0610); Pon(0);     /* CP_MEM_WRITE: un valor fijo... */
    Orden(0x3E, 3); Pon(0x883); Pon(VA_NOTAS + 8); Pon(0);              /* ...y CP_REG_TO_MEM: lo que tenga un registro suyo */
    Orden(0x26, 0);                             /* CP_WAIT_FOR_IDLE */
    if (!Ejecutar("escribir en la RAM")) return FALSE;
    Espera(5);
    Log("  en la RAM hay %08X y %08X", notas[0], notas[2]);
    bien = notas[0] == 0xAD5E0610 && notas[2] == 0x61006100;
    Log(bien ? "LA GPU EJECUTA ORDENES: ha escrito en la RAM lo que se le ha pedido" : "la GPU no ha escrito lo que se le ha pedido");
    if (!bien || Hasta < 7) return bien;
    if (!DosD(Hasta)) return FALSE;
    return Hasta < 10 || Velocidades();
}

/* Antes de cortarle la corriente: que no se quede nada a medias en el bus (a6xx_bus_clear_pending_transactions) */
static VOID OrdenesParar(VOID)
{
    if (g_Marcha && g_Gpu) {
        ULONG i;
        GW(0x16, 1);
        for (i = 0; i < 200 && !(GR(0x17) & 1); i++) KeStallExecutionProcessor(10);
        GW(0x3C45, 1);
        for (i = 0; i < 200 && !(GR(0x3C46) & 1); i++) KeStallExecutionProcessor(10);
        GW(0x3C45, 2);
        for (i = 0; i < 200 && !(GR(0x3C46) & 2); i++) KeStallExecutionProcessor(10);
        Log("  bus parado: %08X %08X", GR(0x17), GR(0x3C46));
        GW(0x3C45, 0);
    }
    VelocidadQuita();
    if (g_SmmuPuesto && g_Smmu) { SW(0x800, 0); SW(CTX(0), 0); }
}
