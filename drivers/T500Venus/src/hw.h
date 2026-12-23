/*
 * hw.h - T500Venus: encender y apagar Venus.  Lo incluye venus.c.
 *
 * Venus tiene su propio procesador.  TrustZone comprueba su firmware y lo arranca (PAS id 9); llega a la RAM por el SMMU de
 * las aplicaciones (flujos 0x860 y 0x880) y se maneja con colas de mensajes en RAM (HFI).  No depende del ADSP.
 * Referencias (Linux): drivers/firmware/qcom/qcom_scm*.c, drivers/media/platform/qcom/venus, gcc-sm6115.c, drivers/iommu/arm/arm-smmu.
 */
#pragma once
#define ETIQ          'suV5'
#define PAS_VENUS     9
#define FW_FIS        0x51400000ull     /* pil_video_region del DT; reservada en el mapa de memoria de la UEFI */
#define FW_TAM        0x500000u
#define VENUS_FIS     0x05A00000ull

/* ---------------- TrustZone (SCM de Qualcomm) ---------------- */
#define SCM_STD_SIP64  0x42000000u      /* llamada estandar, 64 bits, propietario SIP */
#define SCM_FN(s, c)   ((((ULONG)(s) & 0xFF) << 8) | ((c) & 0xFF))
#define SVC_PIL   0x02
#define SVC_MP    0x0C

/* Devuelve x0 (0 = bien, negativo = error); Info = cuantos argumentos son y de que tipo; *Res = primer resultado. */
static LONG Scm4(ULONG Fn, ULONG Info, ULONG64 A, ULONG64 B, ULONG64 C, ULONG64 D, ULONG64 *Res)
{
    ULONG64 r[8] = { 0 };
    ULONG vueltas = 0;
    r[0] = SCM_STD_SIP64 | Fn;
    r[1] = Info; r[2] = A; r[3] = B; r[4] = C; r[5] = D;
    for (;;) {
        T500Smc(r);
        if ((LONG)r[0] != 1) break;     /* 1 = interrumpida: hay que repetirla con x0 = 1 y el x6 devuelto */
        if (++vueltas > 100000) { Log("TZ: demasiadas interrupciones"); return -99; }
        r[0] = 1; r[1] = Info; r[2] = A; r[3] = B; r[4] = C; r[5] = D; r[7] = 0;
    }
    if (Res) *Res = r[1];
    return (LONG)r[0];
}

static LONG Scm(ULONG Fn, ULONG Info, ULONG64 A, ULONG64 B, ULONG64 C, ULONG64 *Res) { return Scm4(Fn, Info, A, B, C, 0, Res); }
static LONG Scm1(ULONG Fn, ULONG64 Arg, ULONG64 *Res) { return Scm(Fn, 1, Arg, 0, 0, Res); }

/* ---------------- firmware ---------------- */
static PUCHAR Leer(PCWSTR Nombre, ULONG *Tam)
{
    WCHAR ruta[80]; UNICODE_STRING us; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h;
    FILE_STANDARD_INFORMATION fi; PUCHAR b = NULL;
    *Tam = 0;
    if (!NT_SUCCESS(RtlStringCbPrintfW(ruta, sizeof(ruta), L"\\SystemRoot\\T500Venus\\%ws", Nombre))) return NULL;
    RtlInitUnicodeString(&us, ruta);
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, GENERIC_READ | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN,
                                 FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) { Log("FW: no encuentro %ws", Nombre); return NULL; }
    if (NT_SUCCESS(ZwQueryInformationFile(h, &io, &fi, sizeof(fi), FileStandardInformation)) && fi.EndOfFile.QuadPart > 0 && fi.EndOfFile.QuadPart <= FW_TAM) {
        ULONG n = (ULONG)fi.EndOfFile.QuadPart;
        b = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, n, ETIQ);
        if (b && (!NT_SUCCESS(ZwReadFile(h, NULL, NULL, NULL, &io, b, n, NULL, NULL)) || io.Information != n)) { ExFreePoolWithTag(b, ETIQ); b = NULL; }
        if (b) *Tam = n;
    }
    ZwClose(h);
    if (!b) Log("FW: no puedo leer %ws", Nombre);
    return b;
}

typedef struct { ULONG Tipo, Off, Vir, Fis, TamF, TamM, Flags, Alin; } PHDR;

/* Copia los segmentos a la zona reservada.  Comprueba que cada uno cabe. */
static BOOLEAN CargarSegmentos(const PHDR *ph, ULONG n, ULONG base)
{
    PHYSICAL_ADDRESS pa; PUCHAR m; BOOLEAN ok = TRUE; ULONG total = 0;
    pa.QuadPart = FW_FIS;
    m = (PUCHAR)MmMapIoSpaceEx(pa, FW_TAM, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (!m) { Log("FW: no se puede mapear la zona de Venus"); return FALSE; }
    RtlZeroMemory(m, FW_TAM);
    for (ULONG i = 0; i < n && ok; i++) {
        WCHAR nom[16]; PUCHAR d; ULONG t, off;
        if (ph[i].Tipo != 1 || ((ph[i].Flags >> 24) & 7) == 2 || !ph[i].TamM) continue;
        off = ph[i].Fis - base;
        if (off >= FW_TAM || ph[i].TamM > FW_TAM - off || ph[i].TamF > ph[i].TamM) { Log("FW: el segmento %u no cabe", i); ok = FALSE; break; }
        if (!ph[i].TamF) continue;
        RtlStringCbPrintfW(nom, sizeof(nom), L"venus.b%02u", i);
        d = Leer(nom, &t);
        if (!d) { ok = FALSE; break; }
        if (t != ph[i].TamF) { Log("FW: venus.b%02u mide %u y deberia medir %u", i, t, ph[i].TamF); ok = FALSE; }
        else { RtlCopyMemory(m + off, d, t); total += t; }
        ExFreePoolWithTag(d, ETIQ);
    }
    KeMemoryBarrier();
    MmUnmapIoSpace(m, FW_TAM);
    if (ok) LogD("FW: %u bytes copiados a %08X", total, (ULONG)FW_FIS);
    return ok;
}

/* ---------------- alimentacion y relojes ---------------- */
#define G(o) ((volatile ULONG *)(Gcc + (o)))
static BOOLEAN EsperaBit31(PUCHAR Gcc, ULONG Off, BOOLEAN Puesto)
{
    for (ULONG i = 0; i < 2000; i++) {
        if (((READ_REGISTER_ULONG(G(Off)) >> 31) != 0) == (Puesto != FALSE)) return TRUE;
        KeStallExecutionProcessor(5);
    }
    return FALSE;
}

static const struct { ULONG Hab, Bit, Est; PCSTR Que; } g_Rel[] = {
    { 0x5808C, 0, 0x5808C, "venus_ctl" }, { 0x6E004, 0, 0x6E004, "venus_ctl_axi" },
    { 0x17004, 0, 0x17004, "video_ahb" }, { 0x79004, 28, 0x17068, "throttle_core" },
};

static VOID Apagar(PUCHAR Gcc)
{
    for (int i = ARRAYSIZE(g_Rel) - 1; i >= 0; i--) WRITE_REGISTER_ULONG(G(g_Rel[i].Hab), READ_REGISTER_ULONG(G(g_Rel[i].Hab)) & ~(1u << g_Rel[i].Bit));
    WRITE_REGISTER_ULONG(G(0x5807C), READ_REGISTER_ULONG(G(0x5807C)) | 1);
    LogD("GCC: Venus apagado %s", EsperaBit31(Gcc, 0x5807C, FALSE) ? "bien" : "(el GDSC no lo confirma)");
}

static BOOLEAN Encender(PUCHAR Gcc)
{
    WRITE_REGISTER_ULONG(G(0x5807C), READ_REGISTER_ULONG(G(0x5807C)) & ~1u);
    if (!EsperaBit31(Gcc, 0x5807C, TRUE)) { Log("GCC: el GDSC de Venus no enciende (%08X)", READ_REGISTER_ULONG(G(0x5807C))); return FALSE; }
    for (ULONG i = 0; i < ARRAYSIZE(g_Rel); i++) {
        WRITE_REGISTER_ULONG(G(g_Rel[i].Hab), READ_REGISTER_ULONG(G(g_Rel[i].Hab)) | (1u << g_Rel[i].Bit));
        /* bit 1 = modo automatico: el reloj solo late cuando se usa y el bit 31 no dice nada (clk-branch.c, clk_branch_wait) */
        if (READ_REGISTER_ULONG(G(g_Rel[i].Est)) & 2) { KeStallExecutionProcessor(10); continue; }
        if (!EsperaBit31(Gcc, g_Rel[i].Est, FALSE)) { Log("GCC: el reloj %s no arranca (%08X)", g_Rel[i].Que, READ_REGISTER_ULONG(G(g_Rel[i].Est))); return FALSE; }
    }
    LogD("GCC: Venus encendido a 19,2 MHz: ctl %08X, axi %08X, ahb %08X, throttle %08X, xo %08X", READ_REGISTER_ULONG(G(0x5808C)),
        READ_REGISTER_ULONG(G(0x6E004)), READ_REGISTER_ULONG(G(0x17004)), READ_REGISTER_ULONG(G(0x17068)), READ_REGISTER_ULONG(G(0x17024)));
    return TRUE;
}

/* ---------------- SMMU ---------------- */
#define SMMU_FIS   0x0C600000ull
#define SMMU_TAM   0x80000u
#define SMR(n)     (0x800 + 4 * (n))
#define S2CR(n)    (0xC00 + 4 * (n))
#define CBAR(n)    (0x1000 + 4 * (n))
#define CB(n)      (0x40000 + 0x1000 * (n))      /* ID1: 64 paginas de 4 KB globales antes de los contextos */
#define R32(b, o)     READ_REGISTER_ULONG((volatile ULONG *)((b) + (o)))
#define W32(b, o, v)  WRITE_REGISTER_ULONG((volatile ULONG *)((b) + (o)), (v))

#define CBA2R(n)   (0x1800 + 4 * (n))
#define Dsb()      __dsb(_ARM64_BARRIER_SY)

/* ---------------- memoria para Venus ----------------
 * Venus quiere trozos seguidos de hasta 9 MB y Windows casi nunca los tiene.  Se le dan paginas sueltas y el SMMU se las
 * presenta seguidas: Venus ve direcciones de 0x70800000 a 0xDFFFFFFF (la zona no protegida de su firmware) que se traducen con
 * estas tablas (AArch64, paginas de 4 KB, 32 bits: nivel 1 de 4 entradas -> nivel 2 -> nivel 3).  Sin cache: Venus no la ve. */
#define SLOT       0x200000u            /* se reparte de 2 en 2 MB: una entrada del nivel 2 */
#define SLOT_INI   (0x70800000u / SLOT)
#define SLOT_FIN   (0xE0000000u / SLOT)
typedef struct { PMDL Mdl; PUCHAR Va; ULONG Iova, Tam; } MEM;

static ULONG64 *g_L1, *g_L2[4], *g_L3[SLOT_FIN];
static BOOLEAN g_Slot[SLOT_FIN];
static ULONG g_Bloques[3];              /* cuantas entradas de 4 KB, 64 KB y 2 MB */

static ULONG64 *TablaNueva(VOID)
{
    PHYSICAL_ADDRESS bajo, alto, cero; ULONG64 *t;
    cero.QuadPart = bajo.QuadPart = 0; alto.QuadPart = 0xFFFFFFFFFll;
    t = (ULONG64 *)MmAllocateContiguousMemorySpecifyCache(PAGE_SIZE, bajo, alto, cero, MmWriteCombined);
    if (t) RtlZeroMemory(t, PAGE_SIZE);
    return t;
}
static VOID TablaFuera(ULONG64 **t) { if (*t) MmFreeContiguousMemorySpecifyCache(*t, PAGE_SIZE, MmWriteCombined); *t = NULL; }
static ULONG64 FisDe(PVOID P) { return (ULONG64)MmGetPhysicalAddress(P).QuadPart; }

static VOID TablasQuitar(VOID)
{
    for (ULONG i = 0; i < SLOT_FIN; i++) TablaFuera(&g_L3[i]);
    for (ULONG i = 0; i < 4; i++) TablaFuera(&g_L2[i]);
    TablaFuera(&g_L1);
    RtlZeroMemory(g_Slot, sizeof(g_Slot));
}

static BOOLEAN TablasPoner(VOID)
{
    RtlZeroMemory(g_Bloques, sizeof(g_Bloques));
    if ((g_L1 = TablaNueva()) == NULL) return FALSE;
    for (ULONG i = 1; i < 4; i++) {
        if ((g_L2[i] = TablaNueva()) == NULL) return FALSE;
        g_L1[i] = FisDe(g_L2[i]) | 3;
    }
    return TRUE;
}

static VOID Olvidar(VOID);              /* que el SMMU olvide traducciones viejas */

static VOID MemQuitar(MEM *m)
{
    if (m->Iova) {
        ULONG s = m->Iova / SLOT, n = (m->Tam + SLOT - 1) / SLOT;
        for (ULONG i = s; i < s + n; i++) { g_L2[i >> 9][i & 511] = 0; g_Slot[i] = FALSE; }
        Olvidar();
    }
    if (m->Va) MmUnmapLockedPages(m->Va, m->Mdl);
    if (m->Mdl) { MmFreePagesFromMdl(m->Mdl); ExFreePool(m->Mdl); }
    RtlZeroMemory(m, sizeof(*m));
}

static BOOLEAN MemNueva(MEM *m, ULONG Tam, BOOLEAN Cache)
{
    PHYSICAL_ADDRESS bajo, alto, salto; MEMORY_CACHING_TYPE c = Cache ? MmCached : MmWriteCombined; const PFN_NUMBER *f; ULONG n, s, k;
    const ULONG64 pte = 0x443;          /* valida, AF, lectura y escritura, atributo 0 (sin cache) */
    RtlZeroMemory(m, sizeof(*m));
    Tam = (Tam + 0xFFFF) & ~0xFFFFu;
    bajo.QuadPart = 0; alto.QuadPart = 0xFFFFFFFFFll; salto.QuadPart = 0x10000;
    /* de 64 en 64 KB va mas rapido; si no se puede, pagina a pagina */
    m->Mdl = MmAllocatePagesForMdlEx(bajo, alto, salto, Tam, c, MM_ALLOCATE_FULLY_REQUIRED | MM_ALLOCATE_REQUIRE_CONTIGUOUS_CHUNKS);
    if (!m->Mdl) { salto.QuadPart = 0; m->Mdl = MmAllocatePagesForMdlEx(bajo, alto, salto, Tam, c, MM_ALLOCATE_FULLY_REQUIRED); }
    if (!m->Mdl || MmGetMdlByteCount(m->Mdl) < Tam) goto mal;
    m->Va = (PUCHAR)MmMapLockedPagesSpecifyCache(m->Mdl, KernelMode, c, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute);
    if (!m->Va) goto mal;
    T500Limpiar(m->Va, Tam);            /* los ceros que ha puesto Windows, a la RAM: que no caigan luego encima del video */
    n = (Tam + SLOT - 1) / SLOT;
    for (s = SLOT_INI, k = 0; s + n <= SLOT_FIN; s++) {
        for (k = 0; k < n && !g_Slot[s + k]; k++) ;
        if (k == n) break;
        s += k;
    }
    if (s + n > SLOT_FIN) goto mal;
    f = MmGetMdlPfnArray(m->Mdl);
    for (k = 0; k < n; k++) {
        ULONG p0 = k * 512, np = min(512u, Tam / PAGE_SIZE - p0), i; ULONG64 *t;
        const PFN_NUMBER *q = f + p0;
        for (i = 1; i < np && q[i] == q[0] + i; i++) ;
        if (i == 512 && !(q[0] & 511)) { g_L2[(s + k) >> 9][(s + k) & 511] = ((ULONG64)q[0] << 12) | (pte & ~2ull); g_Bloques[2]++; continue; }
        if (!g_L3[s + k] && !(g_L3[s + k] = TablaNueva())) { for (i = 0; i < k; i++) g_L2[(s + i) >> 9][(s + i) & 511] = 0; Olvidar(); goto mal; }
        t = g_L3[s + k];
        for (ULONG g = 0; g < 512; g += 16) {
            ULONG64 junto = 1ull << 52; /* las 16 seguidas y alineadas: el SMMU las puede guardar como una de 64 KB */
            if (g + 16 > np || (q[g] & 15)) junto = 0;
            for (i = 1; junto && i < 16; i++) if (q[g + i] != q[g] + i) junto = 0;
            for (i = g; i < g + 16; i++) t[i] = i < np ? ((ULONG64)q[i] << 12) | pte | junto : 0;
            g_Bloques[junto ? 1 : 0] += g < np;
        }
        Dsb();
        g_L2[(s + k) >> 9][(s + k) & 511] = FisDe(t) | 3;
    }
    Dsb();
    for (k = 0; k < n; k++) g_Slot[s + k] = TRUE;
    m->Iova = s * SLOT; m->Tam = Tam;
    return TRUE;
mal:
    Log("no hay %u KB de RAM libres para Venus", Tam >> 10);
    MemQuitar(m);
    return FALSE;
}

static PUCHAR g_Smmu;
static ULONG g_Cb, g_Ent[2], g_NEnt, g_S2Antes[2], g_SctlrAntes, g_CbarAntes, g_Cba2Antes;
static BOOLEAN g_CbNuestro;

static VOID Olvidar(VOID)
{
    Dsb();
    if (!g_Smmu || !g_CbNuestro) return;
    W32(g_Smmu, CB(g_Cb) + 0x618, 0);           /* TLBIALL de este contexto */
    W32(g_Smmu, CB(g_Cb) + 0x7F0, 0);           /* TLBSYNC */
    for (ULONG i = 0; i < 10000; i++) {
        if (!(R32(g_Smmu, CB(g_Cb) + 0x7F4) & 1)) return;
        KeStallExecutionProcessor(1);
    }
    Log("SMMU: no acaba de olvidar las traducciones");
}

static VOID CerrarSmmu(VOID)
{
    if (!g_Smmu) return;
    for (ULONG i = 0; i < g_NEnt; i++) { W32(g_Smmu, SMR(g_Ent[i]), 0); W32(g_Smmu, S2CR(g_Ent[i]), g_S2Antes[i]); }
    if (g_NEnt) LogD("SMMU: entradas de Venus quitadas");
    g_NEnt = 0;
    if (g_CbNuestro) {
        W32(g_Smmu, CB(g_Cb), g_SctlrAntes & ~1u); Olvidar();
        W32(g_Smmu, CBAR(g_Cb), g_CbarAntes); W32(g_Smmu, CBA2R(g_Cb), g_Cba2Antes);
        g_CbNuestro = FALSE;
    }
    MmUnmapIoSpace(g_Smmu, SMMU_TAM);
    g_Smmu = NULL;
}

static BOOLEAN AbrirSmmu(VOID)
{
    static const ULONG flujo[2] = { 0x860, 0x880 };
    PHYSICAL_ADDRESS pa; ULONG id0, id1, id2, n, ncb, libre[2], nl = 0; ULONG64 usados = 0, encendidos = 0;
    pa.QuadPart = SMMU_FIS;
    g_Smmu = (PUCHAR)MmMapIoSpaceEx(pa, SMMU_TAM, PAGE_READWRITE | PAGE_NOCACHE);
    if (!g_Smmu) { Log("SMMU: no se puede mapear"); return FALSE; }
    id0 = R32(g_Smmu, 0x20); id1 = R32(g_Smmu, 0x24); id2 = R32(g_Smmu, 0x28);
    n = id0 & 0xFF; ncb = id1 & 0xFF;
    /* el tamano medido: 2^(5+1) paginas de 4 KB; si no es ese, los contextos estarian en otro sitio */
    if (n > 128 || ncb < 8 || ncb > 64 || (id1 >> 31) || ((id1 >> 28) & 7) != 5 || !(id2 & (1u << 12))) { Log("SMMU: distinto del esperado (%08X %08X)", id0, id1); goto mal; }
    for (ULONG i = 0; i < n; i++) {
        ULONG smr = R32(g_Smmu, SMR(i)), s2 = R32(g_Smmu, S2CR(i));
        if (!(smr & 0x80000000)) continue;
        if (((s2 >> 16) & 3) == 0 && (s2 & 0xFF) < 64) usados |= 1ull << (s2 & 0xFF);
        for (ULONG f = 0; f < 2; f++) if (((flujo[f] ^ smr) & 0x7FFF & ~(smr >> 16)) == 0) { Log("SMMU: el flujo %03X ya tiene entrada (%u)", flujo[f], i); goto mal; }
    }
    for (ULONG i = n; i-- > 0 && nl < 2; ) if (!(R32(g_Smmu, SMR(i)) & 0x80000000)) libre[nl++] = i;
    if (nl < 2) { Log("SMMU: sin entradas libres"); goto mal; }
    /* Libre = ninguna entrada apunta a el y tiene la traduccion apagada (SCTLR bit 0).  Los demas bits de SCTLR no
     * valen para saberlo: tras un reset no son cero (medido en el contexto 47).  Se empieza por el ultimo, como Linux. */
    g_Cb = ncb;
    for (ULONG i = ncb; i-- > 0; ) {
        ULONG c = R32(g_Smmu, CB(i));
        if (c & 1) encendidos |= 1ull << i;
        else if (g_Cb == ncb && !((usados >> i) & 1)) g_Cb = i;
    }
    LogD("SMMU: contextos con entrada %08X%08X, con traduccion %08X%08X, ultimo: SCTLR=%08X CBAR=%08X", (ULONG)(usados >> 32), (ULONG)usados,
        (ULONG)(encendidos >> 32), (ULONG)encendidos, R32(g_Smmu, CB(ncb - 1)), R32(g_Smmu, CBAR(ncb - 1)));
    if (g_Cb == ncb) { Log("SMMU: ningun contexto libre"); goto mal; }
    g_SctlrAntes = R32(g_Smmu, CB(g_Cb)); g_CbarAntes = R32(g_Smmu, CBAR(g_Cb)); g_CbNuestro = TRUE;
    g_Cba2Antes = R32(g_Smmu, CBA2R(g_Cb));
    {
        ULONG c = CB(g_Cb); ULONG64 t = FisDe(g_L1) | ((ULONG64)g_Cb << 48);     /* ASID = numero de contexto */
        W32(g_Smmu, c, 0);
        W32(g_Smmu, CBA2R(g_Cb), 1);                        /* tablas AArch64 */
        W32(g_Smmu, CBAR(g_Cb), (1u << 16) | 0xF300);       /* etapa 1 traducida, etapa 2 directa */
        W32(g_Smmu, c + 4, R32(g_Smmu, c + 4) & ~2u);       /* sin adelantar lecturas (fallo del MMU-500, como Linux) */
        W32(g_Smmu, c + 0x10, (7u << 15) | (1u << 4) | min(((id2 >> 4) & 15), 1u));     /* TCR2: RAM hasta 36 bits */
        W32(g_Smmu, c + 0x30, (1u << 23) | (2u << 12) | 32);        /* TCR: 32 bits, 4 KB, tablas sin cache, solo TTBR0 */
        W32(g_Smmu, c + 0x20, (ULONG)t); W32(g_Smmu, c + 0x24, (ULONG)(t >> 32));
        W32(g_Smmu, c + 0x28, 0); W32(g_Smmu, c + 0x2C, 0);
        W32(g_Smmu, c + 0x38, 0xF404FF44); W32(g_Smmu, c + 0x3C, 0);
        W32(g_Smmu, c + 0x58, 0xFFFFFFFF);                  /* borrar fallos viejos */
        Olvidar();
        W32(g_Smmu, c, (1u << 12) | (1u << 5) | 7);         /* encender la traduccion */
        Dsb();
        Log("SMMU: contexto %u: SCTLR %08X, CBAR %08X, CBA2R %08X, TCR %08X %08X, TTBR0 %08X%08X, ID2 %08X", g_Cb, R32(g_Smmu, c), R32(g_Smmu, CBAR(g_Cb)),
            R32(g_Smmu, CBA2R(g_Cb)), R32(g_Smmu, c + 0x30), R32(g_Smmu, c + 0x10), R32(g_Smmu, c + 0x24), R32(g_Smmu, c + 0x20), id2);
        if (!(R32(g_Smmu, c) & 1) || !(R32(g_Smmu, CBA2R(g_Cb)) & 1) || R32(g_Smmu, c + 0x20) != (ULONG)t) { Log("SMMU: no deja traducir"); goto mal; }
    }
    for (ULONG i = 0; i < 2; i++) {
        ULONG e = libre[i];
        g_S2Antes[i] = R32(g_Smmu, S2CR(e)); g_Ent[i] = e; g_NEnt = i + 1;
        W32(g_Smmu, S2CR(e), g_Cb);
        W32(g_Smmu, SMR(e), 0x80000000 | flujo[i]);
        LogD("SMMU: [%u] SMR=%08X S2CR=%08X", e, R32(g_Smmu, SMR(e)), R32(g_Smmu, S2CR(e)));
        if (R32(g_Smmu, SMR(e)) != (0x80000000 | flujo[i]) || (R32(g_Smmu, S2CR(e)) & 0x300FF) != g_Cb) { Log("SMMU: no deja escribir la entrada"); goto mal; }
    }
    LogD("SMMU: Venus pasa por el contexto %u (CBAR=%08X)", g_Cb, R32(g_Smmu, CBAR(g_Cb)));
    return TRUE;
mal:
    CerrarSmmu();
    return FALSE;
}

/* ---------------- colas HFI (hfi_venus.c) ---------------- */
#define COLA_TAM      (1024u * 50 * 16)
#define TABLA_TAM     (24u + 56 * 3)
#define ZONA_TAM      0x300000u         /* SHARED_QSIZE: colas + SFR + QDSS, a 1 MB */
#define ORD 0
#define MSJ 1
#define DEP 2
typedef struct { volatile ULONG Estado, Dir, Tipo, Tam, TamPkt, Perdidos, RxWm, TxWm, RxReq, TxReq, RxIrq, TxIrq, Lee, Escribe; } QHDR;
C_ASSERT(sizeof(QHDR) == 56);

static VOID SoltarBufs(VOID);
static MEM g_Cola;
static PUCHAR g_Zona, g_V, g_Gcc;   /* g_V: registros de Venus desde +0xA0000 */
static ULONG g_ZonaFis;
static ULONG g_Pkt[3072];
#define SFR_OFF   (ZONA_TAM - 0x2000)
#define V_CS(o)   (o)                   /* CPU */
#define V_WR(o)   (0x10000 + (o))       /* envoltorio */
#define V_TZ(o)   (0x20000 + (o))

static QHDR *Qh(ULONG q) { return (QHDR *)(g_Zona + 24 + 56 * q); }
static volatile ULONG *Qd(ULONG q) { return (volatile ULONG *)(g_Zona + TABLA_TAM + COLA_TAM * q); }

static VOID LiberarColas(VOID)
{
    SoltarBufs();
    if (g_V) { MmUnmapIoSpace(g_V, 0x21000); g_V = NULL; }
    MemQuitar(&g_Cola);
    g_Zona = NULL;
    TablasQuitar();
}

static BOOLEAN PrepararColas(VOID)
{
    volatile ULONG *t;
    if (!TablasPoner() || !MemNueva(&g_Cola, ZONA_TAM, FALSE)) return FALSE;
    g_ZonaFis = g_Cola.Iova;
    g_Zona = g_Cola.Va;
    RtlZeroMemory(g_Zona, ZONA_TAM);
    t = (volatile ULONG *)g_Zona;
    t[0] = 0; t[1] = TABLA_TAM; t[2] = 24; t[3] = 56; t[4] = 3; t[5] = 3;
    for (ULONG q = 0; q < 3; q++) {
        QHDR *h = Qh(q);
        h->Estado = 1; h->Dir = g_ZonaFis + TABLA_TAM + COLA_TAM * q; h->Tipo = 0x01010000 | q; h->Tam = COLA_TAM / 4;
        h->RxWm = 1; h->TxWm = 1; h->RxReq = q == DEP ? 0 : 1;
    }
    *(volatile ULONG *)(g_Zona + SFR_OFF) = 0x1000;
    Dsb();
    LogD("HFI: colas en %08X", g_ZonaFis);
    return TRUE;
}

static BOOLEAN Mandar(const ULONG *P)
{
    QHDR *h = Qh(ORD); volatile ULONG *d = Qd(ORD);
    ULONG n = P[0] / 4, tam = COLA_TAM / 4, w = h->Escribe, l = h->Lee, hueco;
    if (w >= tam || l >= tam) { Log("HFI: indices rotos"); return FALSE; }
    hueco = w >= l ? tam - (w - l) : l - w;
    if (hueco <= n) { Log("HFI: cola de ordenes llena"); return FALSE; }
    h->TxReq = 0;
    for (ULONG i = 0; i < n; i++) d[(w + i) % tam] = P[i];
    Dsb();
    h->Escribe = (w + n) % tam;
    Qh(MSJ)->RxReq = 1;
    Dsb();
    if (h->RxReq) W32(g_V, V_CS(0x150), 1);     /* aviso al procesador de Venus */
    return TRUE;
}

/* Saca un paquete de la cola q a g_Pkt.  Devuelve cuantas palabras tiene; 0 = no hay. */
static ULONG Sacar(ULONG q)
{
    QHDR *h = Qh(q); volatile ULONG *d = Qd(q);
    ULONG tam = COLA_TAM / 4, w, l = h->Lee, n;
    w = h->Escribe;
    Dsb();
    if (w >= tam || l >= tam || w == l) { if (q == MSJ) { h->RxReq = 1; Dsb(); } return 0; }
    n = d[l] / 4;
    if (n < 2 || n > ARRAYSIZE(g_Pkt)) { Log("HFI: paquete raro (%08X) en la cola %u", d[l], q); h->Lee = w; Dsb(); return 0; }
    for (ULONG i = 0; i < n; i++) g_Pkt[i] = d[(l + i) % tam];
    Dsb();
    h->Lee = (l + n) % tam;
    Dsb();
    if (h->TxReq) W32(g_V, V_CS(0x150), 1);
    return n;
}

/* Nucleo de video: lo enciende el driver y se queda encendido (no se le da al firmware el control de su alimentacion). */
static ULONG g_GdscAntes; static BOOLEAN g_Nucleo;
static const ULONG g_RelN[2] = { 0x580A4, 0x6E008 };
static VOID ApagarNucleo(PUCHAR Gcc)
{
    if (!g_Nucleo) return;
    for (ULONG i = 0; i < 2; i++) WRITE_REGISTER_ULONG(G(g_RelN[i]), READ_REGISTER_ULONG(G(g_RelN[i])) & ~1u);
    WRITE_REGISTER_ULONG(G(0x58098), READ_REGISTER_ULONG(G(0x58098)) | 1);
    LogD("GCC: nucleo de video apagado %s", EsperaBit31(Gcc, 0x58098, FALSE) ? "bien" : "(no lo confirma)");
    WRITE_REGISTER_ULONG(G(0x58098), g_GdscAntes | 1);
    g_Nucleo = FALSE;
}

static BOOLEAN EncenderNucleo(PUCHAR Gcc)
{
    g_GdscAntes = READ_REGISTER_ULONG(G(0x58098)) & 0x7FFFFFFF;
    g_Nucleo = TRUE;
    WRITE_REGISTER_ULONG(G(0x58098), g_GdscAntes & ~3u);        /* bit 0: apagar; bit 1: que mande el hardware */
    if (!EsperaBit31(Gcc, 0x58098, TRUE)) { Log("GCC: el nucleo de video no enciende (%08X)", READ_REGISTER_ULONG(G(0x58098))); return FALSE; }
    for (ULONG i = 0; i < 2; i++) {
        WRITE_REGISTER_ULONG(G(g_RelN[i]), READ_REGISTER_ULONG(G(g_RelN[i])) | 1);
        if (READ_REGISTER_ULONG(G(g_RelN[i])) & 2) { KeStallExecutionProcessor(10); continue; }
        if (!EsperaBit31(Gcc, g_RelN[i], FALSE)) { Log("GCC: el reloj %05X no arranca (%08X)", g_RelN[i], READ_REGISTER_ULONG(G(g_RelN[i]))); return FALSE; }
    }
    LogD("GCC: nucleo de video encendido: gdsc %08X -> %08X, sys %08X, axi %08X, control %08X %08X", g_GdscAntes, READ_REGISTER_ULONG(G(0x58098)),
        READ_REGISTER_ULONG(G(0x580A4)), READ_REGISTER_ULONG(G(0x6E008)), R32(g_V, V_WR(0x90)), R32(g_V, V_WR(0x94)));
    return TRUE;
}

/* ---------------- velocidad: GPLL11 (solo lo usa Venus) y su RCG ---------------- */
#define PLL(o) G(0xB000 + (o))
static BOOLEAN g_Rapido;

static BOOLEAN RcgPon(PUCHAR Gcc, ULONG Cfg)
{
    WRITE_REGISTER_ULONG(G(0x58064), Cfg);
    WRITE_REGISTER_ULONG(G(0x58060), READ_REGISTER_ULONG(G(0x58060)) | 1);
    for (ULONG i = 0; i < 500; i++) { if (!(READ_REGISTER_ULONG(G(0x58060)) & 1)) return TRUE; KeStallExecutionProcessor(1); }
    return FALSE;
}

static VOID PllQuitar(PUCHAR Gcc)
{
    ULONG m = READ_REGISTER_ULONG(PLL(0));
    if (m & (1u << 20)) WRITE_REGISTER_ULONG(G(0x79000), READ_REGISTER_ULONG(G(0x79000)) & ~(1u << 11));
    else {
        WRITE_REGISTER_ULONG(PLL(0), m & ~1u); KeStallExecutionProcessor(5);
        WRITE_REGISTER_ULONG(PLL(0), m & ~7u);
    }
}

static VOID Despacio(PUCHAR Gcc)
{
    if (!g_Rapido) return;
    g_Rapido = FALSE;
    if (RcgPon(Gcc, 0)) { PllQuitar(Gcc); LogD("GCC: Venus otra vez a 19,2 MHz"); }
    else Log("GCC: el reloj de Venus no vuelve a 19,2 MHz (%08X)", READ_REGISTER_ULONG(G(0x58060)));
}

static BOOLEAN Deprisa(PUCHAR Gcc, ULONG Mhz)
{
    /* divisor en medios: valor = 2 * divisor - 1.  600/4,5 = 133; 600/2,5 = 240; 600/2 = 300 */
    ULONG div = Mhz == 133 ? 8 : Mhz == 240 ? 4 : Mhz == 300 ? 3 : 0, m, i;
    if (!Mhz) return TRUE;
    if (!div) { Log("GCC: %u MHz no esta en la tabla", Mhz); return FALSE; }
    m = READ_REGISTER_ULONG(PLL(0));
    LogD("GCC: GPLL11 antes: modo %08X, L %X, alfa %X:%X, user %08X, config %08X; rcg %08X %08X", m, READ_REGISTER_ULONG(PLL(4)), READ_REGISTER_ULONG(PLL(0xC)),
        READ_REGISTER_ULONG(PLL(8)), READ_REGISTER_ULONG(PLL(0x18)), READ_REGISTER_ULONG(PLL(0x20)), READ_REGISTER_ULONG(G(0x58060)), READ_REGISTER_ULONG(G(0x58064)));
    if ((READ_REGISTER_ULONG(G(0x58064)) >> 8) & 7) { Log("GCC: Venus ya usa ese PLL; no se toca"); return FALSE; }
    PllQuitar(Gcc);
    KeStallExecutionProcessor(20);
    if (READ_REGISTER_ULONG(PLL(0)) & 0x40000000) { Log("GCC: GPLL11 sigue en marcha: lo usa otro"); return FALSE; }
    WRITE_REGISTER_ULONG(PLL(4), 0x1F);                 /* 19,2 * 31,25 = 600 MHz (gpll11_config) */
    WRITE_REGISTER_ULONG(PLL(8), 0);
    WRITE_REGISTER_ULONG(PLL(0x20), 0x4001055B);
    WRITE_REGISTER_ULONG(PLL(0xC), 0x40);
    WRITE_REGISTER_ULONG(PLL(0x18), (READ_REGISTER_ULONG(PLL(0x18)) & ~((3u << 20) | (0xFu << 8))) | (2u << 20) | (1u << 24) | 1);
    WRITE_REGISTER_ULONG(PLL(0x14), READ_REGISTER_ULONG(PLL(0x14)) & ~1u);
    m = READ_REGISTER_ULONG(PLL(0));
    if (m & (1u << 20)) {                               /* lo enciende el hardware por votos */
        WRITE_REGISTER_ULONG(G(0x79000), READ_REGISTER_ULONG(G(0x79000)) | (1u << 11));
        for (i = 0; i < 1500 && !(READ_REGISTER_ULONG(PLL(0)) & 0x40000000); i++) KeStallExecutionProcessor(1);
    } else {
        WRITE_REGISTER_ULONG(PLL(0), m | 2); KeStallExecutionProcessor(10);
        WRITE_REGISTER_ULONG(PLL(0), m | 6);
        for (i = 0; i < 1500 && !(READ_REGISTER_ULONG(PLL(0)) & 0x80000000); i++) KeStallExecutionProcessor(1);
        if (i < 1500) WRITE_REGISTER_ULONG(PLL(0), m | 7);
    }
    if (i >= 1500) { Log("GCC: GPLL11 no engancha (%08X)", READ_REGISTER_ULONG(PLL(0))); PllQuitar(Gcc); return FALSE; }
    KeStallExecutionProcessor(50);
    g_Rapido = TRUE;
    if (!RcgPon(Gcc, (1u << 8) | div)) { Log("GCC: el reloj de Venus no cambia (%08X)", READ_REGISTER_ULONG(G(0x58060))); return FALSE; }
    LogD("GCC: Venus a %u MHz (modo %08X, rcg %08X)", Mhz, READ_REGISTER_ULONG(PLL(0)), READ_REGISTER_ULONG(G(0x58064)));
    return TRUE;
}

/* Copia texto del firmware sin caracteres raros. */
static VOID LogTexto(PCSTR Que, const UCHAR *T, ULONG N)
{
    CHAR b[161]; ULONG k = 0;
    for (ULONG i = 0; i < N && k < sizeof(b) - 1; i++) {
        if (T[i] >= 32 && T[i] < 127) b[k++] = (CHAR)T[i];
        else if (k && b[k - 1] != ' ') b[k++] = ' ';
    }
    b[k] = 0;
    Log("%s: %s", Que, b);
}

static VOID FallosSmmu(VOID)
{
    ULONG g, c;
    if (!g_Smmu) return;
    g = R32(g_Smmu, 0x48); c = R32(g_Smmu, CB(g_Cb) + 0x58) & 0xC00001FE;      /* los bits 9 y 10 solo dicen el tipo de tablas */
    if (g || c) Log("SMMU: fallos globales %08X (flujo %08X), contexto %08X en %08X", g, R32(g_Smmu, 0x54), c, R32(g_Smmu, CB(g_Cb) + 0x60));
}

/* Bus multimedia (mmnrt) por el que Venus llega a la RAM: lo lleva el RPM y se pide a T500Rpm.  A 19,2 MHz, 1080p va a
 * 19 imagenes por segundo; a 100 MHz, a 57. */
static VOID Bus(ULONG Khz)
{
    NTSTATUS st = RpmRecurso(0x69786D6D /* mmxi */, 0, 0x007A484B /* KHz */, Khz);
    if (!NT_SUCCESS(st)) Log("RPM: bus de Venus a %u kHz: %s (%08X); el video ira lento", Khz, st == STATUS_DEVICE_NOT_READY ? "T500Rpm no esta" : "rechazado", st);
}

/* Lee mensajes hasta que llega el tipo Espero o pasan Ms milisegundos. */
static BOOLEAN Esperar(ULONG Espero, ULONG Ms)
{
    ULONG n;
    for (ULONG t = 0; t <= Ms; t += 2) {
        while ((n = Sacar(MSJ)) != 0) {
            if (g_Pkt[1] == Espero) return TRUE;
            if (g_Pkt[1] == 0x21001) Log("HFI: aviso del firmware %08X %08X %08X", n > 3 ? g_Pkt[3] : 0, n > 4 ? g_Pkt[4] : 0, n > 5 ? g_Pkt[5] : 0);
        }
        while (Sacar(DEP)) ;
        W32(g_V, V_CS(0x1C), 1);        /* quitar el aviso de Venus (no se usa la interrupcion) */
        Espera(2);
    }
    return FALSE;
}

/* ---------------- encender y apagar ---------------- */
static struct { PUCHAR Meta; ULONG TamMeta; BOOLEAN Si, Rel, Pas, Habla, Roto; } g_On;

static VOID VenusApagar(VOID)
{
    static const ULONG dormir[] = { 8, 0x10002 };
    ULONG64 res = 0; LONG e;
    if (g_On.Habla) {
        if (Mandar(dormir)) Esperar(0x20002, 300);
        if (*(volatile UCHAR *)(g_Zona + SFR_OFF + 4)) {
            for (ULONG i = 0; i < 64; i++) g_Pkt[i] = ((volatile ULONG *)(g_Zona + SFR_OFF + 4))[i];
            LogTexto("HFI: ultimas palabras del firmware", (const UCHAR *)g_Pkt, 256);
        }
    }
    FallosSmmu();
    if (g_On.Pas) {
        e = Scm1(SCM_FN(SVC_PIL, 6), PAS_VENUS, &res);
        if (e != 0 || res != 0) {       /* puede seguir usando su memoria: se queda reservada y con paso hasta reiniciar */
            Log("TZ: Venus no se para (%d, %d): no se vuelve a usar hasta reiniciar", e, (LONG)res);
            g_On.Roto = TRUE; g_On.Si = FALSE;
            return;
        }
    }
    CerrarSmmu();
    if (g_On.Rel) { Despacio(g_Gcc); ApagarNucleo(g_Gcc); Apagar(g_Gcc); }
    LiberarColas();
    if (g_Gcc) { MmUnmapIoSpace(g_Gcc, 0x80000); g_Gcc = NULL; }
    if (g_On.Meta) MmFreeContiguousMemorySpecifyCache(g_On.Meta, ROUND_TO_PAGES(g_On.TamMeta), MmWriteCombined);
    if (g_On.Habla) Bus(19200);
    RtlZeroMemory(&g_On, sizeof(g_On));
    LogD("Venus apagado");
}

static BOOLEAN CargarFw(VOID)
{
    ULONG t, n, base = 0xFFFFFFFF, lcab, lhash = 0; PUCHAR mdt; const PHDR *ph; BOOLEAN ok = FALSE;
    PHYSICAL_ADDRESS alto, cero; ULONG64 res = 0; LONG e;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    mdt = Leer(L"venus.mdt", &t);
    if (!mdt) return FALSE;
    n = t >= 52 ? *(USHORT *)(mdt + 44) : 0;
    ph = (const PHDR *)(mdt + 52);
    if (t < 52 || *(ULONG *)mdt != 0x464C457F || mdt[4] != 1 || *(ULONG *)(mdt + 28) != 52 || n < 3 || 52 + n * sizeof(PHDR) > t) { Log("FW: venus.mdt no vale"); goto fin; }
    lcab = ph[0].TamF;
    for (ULONG i = 1; i < n; i++) {
        if (((ph[i].Flags >> 24) & 7) == 2) { lhash = ph[i].TamF; continue; }
        if (ph[i].Tipo == 1 && ph[i].TamM && ph[i].Fis < base) base = ph[i].Fis;
    }
    if (!lhash || lcab > t || lhash > t || lcab + lhash != t) { Log("FW: cabeceras de venus.mdt no esperadas (%u + %u, %u)", lcab, lhash, t); goto fin; }
    g_On.TamMeta = t;
    g_On.Meta = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(ROUND_TO_PAGES(t), cero, alto, cero, MmWriteCombined);
    if (!g_On.Meta) goto fin;
    RtlCopyMemory(g_On.Meta, mdt, t);
    KeMemoryBarrier();
    e = Scm(SCM_FN(SVC_PIL, 1), 0x82, PAS_VENUS, (ULONG64)MmGetPhysicalAddress(g_On.Meta).QuadPart, 0, &res);   /* 2 arg.: valor, memoria */
    if (e != 0 || res != 0) { Log("TZ: firma del firmware rechazada (%d, %d)", e, (LONG)res); goto fin; }
    g_On.Pas = TRUE;
    e = Scm(SCM_FN(SVC_PIL, 2), 3, PAS_VENUS, FW_FIS, FW_TAM, &res);
    if (e != 0 || res != 0) { Log("TZ: preparar memoria: %d, %d", e, (LONG)res); goto fin; }
    if (!CargarSegmentos(ph, n, base)) goto fin;
    e = Scm1(SCM_FN(SVC_PIL, 5), PAS_VENUS, &res);
    ok = e == 0 && res == 0;
    if (!ok) Log("TZ: el firmware no arranca (%d, %d)", e, (LONG)res);
fin:
    ExFreePoolWithTag(mdt, ETIQ);
    return ok;
}

static BOOLEAN VenusEncender(VOID)
{
    static const ULONG init[] = { 12, 0x10001, 1 }, depura[] = { 24, 0x10005, 1, 1, 0x1C, 1 };
    PHYSICAL_ADDRESS pa; ULONG64 res = 0; ULONG st = 0; LONG e;
    if (g_On.Si) return TRUE;
    if (g_On.Roto) return FALSE;
    pa.QuadPart = 0x01400000;
    g_Gcc = (PUCHAR)MmMapIoSpaceEx(pa, 0x80000, PAGE_READWRITE | PAGE_NOCACHE);
    pa.QuadPart = VENUS_FIS + 0xA0000;
    g_V = (PUCHAR)MmMapIoSpaceEx(pa, 0x21000, PAGE_READWRITE | PAGE_NOCACHE);
    if (!g_Gcc || !g_V || !PrepararColas()) goto mal;
    g_On.Rel = TRUE;
    if (!Encender(g_Gcc) || !CargarFw()) goto mal;
    Espera(20);
    e = Scm4(SCM_FN(SVC_MP, 8), 4, 0, 0x70800000, 0x1000000, 0x24800000, &res);     /* zonas de memoria de video */
    if (e != 0 || res != 0) { Log("TZ: zonas de memoria: %d, %d", e, (LONG)res); goto mal; }
    if (!AbrirSmmu()) goto mal;
    W32(g_V, V_CS(0x20), 1);            /* VCICMD_ARP_OFF, solo AR50_LITE */
    W32(g_V, V_CS(0x64), g_ZonaFis);
    W32(g_V, V_CS(0x68), ZONA_TAM);
    W32(g_V, V_CS(0x54), g_ZonaFis);
    W32(g_V, V_CS(0x50), 1);
    W32(g_V, V_CS(0x5C), g_ZonaFis + SFR_OFF);
    W32(g_V, V_WR(0x10), 8);
    W32(g_V, V_CS(0x48), 1);            /* VIDC_CTRL_INIT */
    for (ULONG ms = 0; ms < 2000 && !st; ms += 2) { st = R32(g_V, V_CS(0x4C)); if (!st) Espera(2); }
    if (!st || (st & 0xFE)) { Log("HFI: Venus no contesta (estado %08X, CPU %08X)", st, R32(g_V, V_TZ(0x10))); goto mal; }
    W32(g_V, V_CS(0x148), 1);           /* H2XSOFTINTEN */
    g_On.Habla = TRUE;
    if (!Mandar(init) || !Mandar(depura) || !Esperar(0x20001, 2000) || g_Pkt[2]) { Log("HFI: SYS_INIT no va bien"); goto mal; }
    if (!EncenderNucleo(g_Gcc) || !Deprisa(g_Gcc, 133)) goto mal;
    Bus(100000);
    g_On.Si = TRUE;
    LogD("Venus encendido");
    return TRUE;
mal:
    VenusApagar();
    return FALSE;
}
