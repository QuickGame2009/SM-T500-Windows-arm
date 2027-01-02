/*
 * servicio.h - T500Gpu para los programas: memoria, trabajos y esperas (drivers/common/t500gpu.h).  Lo incluye T500Gpu.c.
 *
 * La GPU se enciende con el primer trabajo, baja a 19,2 MHz tras 100 ms sin nada que hacer y se apaga a los 10 s.  Al arrancar Windows no se
 * toca.  Un hilo vigila: si un trabajo no avanza en 3 s, se apaga la GPU y se dan por acabados los pendientes.  Se mira si ha acabado
 * leyendo la RAM, sin interrupcion.  Limitacion de esta version: todos los programas comparten las tablas de memoria de la GPU.
 */
#pragma once
#include "../common/t500gpu.h"
#define VA_INI   0x40000000u
#define VA_PAGS  ((0x100000000ull - VA_INI) >> 12)
#define MAX_BO   65536u
#define MAX_MEM  (1200u << 20)         /* el escritorio (dwm), sin tope: si se le niega memoria se cierra (C00001AD) */
#define VEL_ALTA (g_Cuelgues ? 3u : 4u)     /* g_Vel: 900 MHz; si se ha parado alguna vez, 745 */
#define APAGA_MS 10000u

typedef struct MEM { PMDL Mdl; ULONG Va, Tam, Nombre, Refs; BOOLEAN Cache, Ajena; struct MEM *Sig; ULONG Vista; ULONG64 Muere; } MEM;                 /* la memoria */
typedef struct { MEM *M; PVOID User; PEPROCESS Proc; WDFFILEOBJECT Dueno; ULONG Hasta; BOOLEAN Suelta; } BO;     /* cada programa que la tiene */
VOID T500Limpiar(PVOID P, SIZE_T N);     /* T500Venus/src/smc.asm: escribe la cache en la RAM y se olvida de ella */
static VOID T500Olvidar(PVOID P, SIZE_T N) { T500Limpiar(P, N); __dsb(_ARM64_BARRIER_SY); }
static BO **g_Bo;                       /* por numero; el 0 no se usa */
static ULONG g_BoPista = 1, g_Mem;
static MEM *g_ConNombre;                /* las compartidas: siguen aqui aunque el programa que la hizo ya la haya soltado, mientras Windows tenga su imagen */
static RTL_BITMAP g_Mapa;               /* direcciones de la GPU, por paginas */
static ULONG g_MapaPista;
static ULONG64 *g_L3[VA_PAGS / 512];
static ULONG g_Mandado, g_Cuelgues;
static ULONG64 g_UltimoMs, g_AvanceMs;  /* ultimo trabajo mandado; ultima vez que avanzo */
static ULONG g_AvanceN;
static BOOLEAN g_Encendida, g_Lenta, g_Alta, g_Mide, g_Elegidos;
static LONG g_Abiertos;
static WDFWAITLOCK g_Candado;
static KEVENT g_HayTrabajo;
static volatile LONG g_Fin;
static PVOID g_Hilo;

static ULONG64 Ahora(VOID) { return KeQueryInterruptTime() / 10000; }
/* cuanto trabaja la GPU: cada trabajo apunta su principio y su final (reloj de 19,2 MHz) */
#define RELOJES 64u
#define RELOJ(n) (0x400u + ((n) % RELOJES) * 16)
static ULONG g_Contado; static ULONG64 g_Ocupada, g_FinAntes;
/* cuanto se lleva cada programa */
#include "../common/t500gpu_programas.h"
NTKERNELAPI PCSTR PsGetProcessImageFileName(PEPROCESS P);
static T500GPU_PROGRAMA g_Prog[T500GPU_N_PROGRAMAS]; static ULONG g_ProgUlt[T500GPU_N_PROGRAMAS]; static UCHAR g_De[RELOJES];
static UCHAR Quien(ULONG N)             /* con el candado, en el programa que manda el trabajo N */
{
    const ULONG pid = HandleToULong(PsGetCurrentProcessId()); ULONG i, v = 0;
    for (i = 0; i < T500GPU_N_PROGRAMAS && g_Prog[i].Pid != pid; i++) if (!g_Prog[i].Pid || (g_Prog[v].Pid && N - g_ProgUlt[i] > N - g_ProgUlt[v])) v = i;
    if (i == T500GPU_N_PROGRAMAS) {
        const PCSTR n = PsGetProcessImageFileName(PsGetCurrentProcess());
        i = v; RtlZeroMemory(&g_Prog[i], sizeof(g_Prog[i])); g_Prog[i].Pid = pid;
        for (ULONG k = 0; n && k < 15 && n[k]; k++) g_Prog[i].Nombre[k] = n[k];
    }
    g_ProgUlt[i] = N; g_Prog[i].Trabajos++;
    return (UCHAR)i;
}
static PUCHAR g_Tsens; static ULONG64 g_CalorMs, g_SubeMs;
static ULONG Hecho(VOID) { return g_T[5].Va ? *(volatile ULONG *)(g_T[5].Va + 0x200) : g_Mandado; }
static BOOLEAN Acabado(ULONG N) { return (LONG)(Hecho() - N) >= 0; }
static VOID Contar(VOID)                /* con el candado */
{
    const ULONG h = Hecho();
    if (!g_T[5].Va || !g_Encendida) { g_Contado = h; return; }
    if (h - g_Contado > RELOJES - 8) g_Contado = h - (RELOJES - 8);
    while (g_Contado != h) {
        const volatile ULONG64 *r = (const volatile ULONG64 *)(g_T[5].Va + RELOJ(++g_Contado));
        ULONG64 a = r[0]; const ULONG64 b = r[1];
        if (a < g_FinAntes) a = g_FinAntes;
        if (b > a && b - a < 19200000ull * 4) { g_Ocupada += b - a; g_Prog[g_De[g_Contado % RELOJES]].Us += b - a; }
        g_FinAntes = b;
    }
}

/* ---------------- memoria ---------------- */
static BOOLEAN TablasServicio(VOID)
{
    ULONG64 *l1 = (ULONG64 *)g_T[0].Va;
    for (ULONG g = 1; g < 4; g++) l1[g] = Fis(g_T[1].Va + g * PAGE_SIZE) | 3;
    for (ULONG i = 0; i < ARRAYSIZE(g_L3); i++) if (g_L3[i]) ((ULONG64 *)(g_T[1].Va + PAGE_SIZE))[i] = Fis(g_L3[i]) | 3;
    __dsb(_ARM64_BARRIER_SY);
    return TRUE;
}
static VOID OlvidaTraducciones(VOID)
{
    if (!g_Encendida) return;
    __dsb(_ARM64_BARRIER_SY);
    SW(CTX(0x618), 0); SW(CTX(0x7F0), 0);
    for (ULONG i = 0; i < 1000 && (SR(CTX(0x7F4)) & 1); i++) KeStallExecutionProcessor(1);
}
static BOOLEAN PonerEnGpu(MEM *B)
{
    const PFN_NUMBER *pfn = MmGetMdlPfnArray(B->Mdl);
    const ULONG n = B->Tam >> 12;
    PHYSICAL_ADDRESS cero, alto;
    ULONG p;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFFFll;
    p = RtlFindClearBitsAndSet(&g_Mapa, n + 1, g_MapaPista);       /* una pagina de mas, sin poner: si la GPU se pasa, falla en vez de estropear otra cosa */
    if (p == MAXULONG) return FALSE;
    g_MapaPista = p + n + 1 < VA_PAGS ? p + n + 1 : 0;
    for (ULONG i = p >> 9; i <= (p + n - 1) >> 9; i++) {
        if (g_L3[i]) continue;
        g_L3[i] = (ULONG64 *)MmAllocateContiguousMemorySpecifyCache(PAGE_SIZE, cero, alto, cero, MmWriteCombined);
        if (!g_L3[i]) { RtlClearBits(&g_Mapa, p, n + 1); return FALSE; }
        RtlZeroMemory(g_L3[i], PAGE_SIZE);
        if (g_T[1].Va) ((ULONG64 *)(g_T[1].Va + PAGE_SIZE))[i] = Fis(g_L3[i]) | 3;
    }
    for (ULONG i = 0; i < n; i++) g_L3[(p + i) >> 9][(p + i) & 511] = ((ULONG64)pfn[i] << 12) | 0x443;
    __dsb(_ARM64_BARRIER_SY);
    B->Va = VA_INI + (p << 12);
    return TRUE;
}
#define AGUANTA_MS 500                  /* una imagen compartida, tras soltarla el ultimo: al cambiar de tamano, el programa la tira justo cuando dwm la va a abrir */
static ULONG g_Muriendo;
static VOID Libera(MEM *m)
{
    if (m->Nombre) for (MEM **q = &g_ConNombre; *q; q = &(*q)->Sig) if (*q == m) { *q = m->Sig; break; }
    if (m->Va) {
        const ULONG p = (m->Va - VA_INI) >> 12, n = m->Tam >> 12;
        for (ULONG i = 0; i < n; i++) g_L3[(p + i) >> 9][(p + i) & 511] = 0;
        OlvidaTraducciones();
        RtlClearBits(&g_Mapa, p, n + 1);
        g_Mem -= m->Tam;
    }
    if (m->Ajena) { MmUnlockPages(m->Mdl); IoFreeMdl(m->Mdl); } else { MmFreePagesFromMdl(m->Mdl); ExFreePool(m->Mdl); }
    ExFreePoolWithTag(m, ETIQ);
}
static VOID SueltaMem(MEM *m)           /* la ultima vez, la libera; las que tienen nombre, un poco despues.  Con el candado */
{
    if (--m->Refs) return;
    if (!m->Nombre || m->Ajena || g_Fin) { Libera(m); return; }
    m->Muere = Ahora() + AGUANTA_MS; g_Muriendo++;
    KeSetEvent(&g_HayTrabajo, 0, FALSE);
}
static VOID Entierra(BOOLEAN Ya)        /* con el candado */
{
    MEM *m = g_ConNombre;
    if (!g_Muriendo) return;
    while (m) { MEM *sig = m->Sig; if (!m->Refs && (Ya || Ahora() >= m->Muere)) { g_Muriendo--; Libera(m); } m = sig; }
}
static MEM *PorNombre(ULONG N) { if (N) for (MEM *m = g_ConNombre; m; m = m->Sig) if (m->Nombre == N) return m; return NULL; }     /* con el candado */
static VOID Otra(MEM *m) { if (!m->Refs++) g_Muriendo--; }      /* uno mas la tiene, aunque estuviera a punto de irse */
/* Con el candado y la GPU acabada con ella */
static VOID Destruir(ULONG Id)
{
    BO *b = g_Bo[Id];
    g_Bo[Id] = NULL;
    if (Id < g_BoPista) g_BoPista = Id;
    SueltaMem(b->M);
    ExFreePoolWithTag(b, ETIQ);
}
static VOID Soltar(ULONG Id)            /* con el candado */
{
    BO *b = g_Bo[Id];
    if (b->User) {
        KAPC_STATE a;
        KeStackAttachProcess(b->Proc, &a);
        MmUnmapLockedPages(b->User, b->M->Mdl);
        KeUnstackDetachProcess(&a);
        b->User = NULL;
    }
    if (b->Proc) { ObDereferenceObject(b->Proc); b->Proc = NULL; }
    b->Suelta = TRUE; b->Dueno = NULL; b->Hasta = g_Mandado;
    if (Acabado(b->Hasta)) Destruir(Id);
}
static VOID Limpiar(VOID) { for (ULONG i = 1; i < MAX_BO; i++) if (g_Bo[i] && g_Bo[i]->Suelta && Acabado(g_Bo[i]->Hasta)) Destruir(i); Entierra(FALSE); }      /* con el candado */

/* Con el candado: pone la memoria en el proceso que llama y le da un numero */
static NTSTATUS Entregar(MEM *M, WDFFILEOBJECT F, T500GPU_MEM *S)
{
    ULONG id = 0; BO *b;
    for (ULONG i = g_BoPista; i < MAX_BO; i++) if (!g_Bo[i]) { id = i; break; }
    if (!id) for (ULONG i = 1; i < MAX_BO; i++) if (!g_Bo[i]) { id = i; break; }
    b = id ? (BO *)ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*b), ETIQ) : NULL;
    if (!b) return STATUS_INSUFFICIENT_RESOURCES;
    __try { b->User = MmMapLockedPagesSpecifyCache(M->Mdl, UserMode, M->Cache ? MmCached : MmWriteCombined, NULL, FALSE, NormalPagePriority | MdlMappingNoExecute); }
    __except (EXCEPTION_EXECUTE_HANDLER) { b->User = NULL; }
    if (!b->User) { ExFreePoolWithTag(b, ETIQ); return STATUS_INSUFFICIENT_RESOURCES; }
    b->M = M; Otra(M);
    b->Dueno = F;
    b->Proc = PsGetCurrentProcess(); ObReferenceObject(b->Proc);
    g_Bo[id] = b; g_BoPista = id + 1;
    S->Dir = (ULONG64)(ULONG_PTR)b->User; S->Tam = M->Tam; S->Marcas = M->Cache ? T500GPU_CON_CACHE : 0; S->Id = id; S->Va = M->Va;
    return STATUS_SUCCESS;
}
/* quien tiene la memoria de la GPU, al registro.  Con el candado */
static ULONG g_NuevaN, g_VaciaN; static ULONG64 g_NuevaT, g_NuevaPeor, g_VaciaT, g_VaciaB;
static VOID CuentaMem(PCSTR Motivo)
{
    static struct { PEPROCESS P; ULONG Tam, N; } q[24]; static ULONG vuelta;
    ULONG n = 0, una = 0, sueltas = 0, ajenas = 0, cuantas = 0; LARGE_INTEGER f;
    KeQueryPerformanceCounter(&f);
    RtlZeroMemory(q, sizeof(q)); vuelta++;
    for (ULONG i = 1; i < MAX_BO; i++) {
        const BO *b = g_Bo[i]; ULONG k;
        if (!b) continue;
        cuantas++;
        if (b->M->Vista != vuelta) { b->M->Vista = vuelta; una += b->M->Tam; if (b->M->Ajena) ajenas += b->M->Tam; }
        if (!b->Proc) { sueltas += b->M->Tam; continue; }
        for (k = 0; k < n && q[k].P != b->Proc; k++) ;
        if (k == n) { if (n == ARRAYSIZE(q)) continue; q[n++].P = b->Proc; }
        q[k].Tam += b->M->Tam; q[k].N++;
    }
    Log("MEMORIA (%s): %u MB en %u trozos; de Windows %u, soltadas esperando a la GPU %u, solo sujetas %u MB; %u peticiones, %u us cada una, la peor %u", Motivo, g_Mem >> 20, cuantas, ajenas >> 20, sueltas >> 20, (g_Mem - una) >> 20,
        g_NuevaN, g_NuevaN ? (ULONG)(g_NuevaT * 1000000 / f.QuadPart / g_NuevaN) : 0, (ULONG)(g_NuevaPeor * 1000000 / f.QuadPart));
    g_NuevaN = 0; g_NuevaT = g_NuevaPeor = 0;
    for (ULONG v = 0; v < 10; v++) {
        ULONG m = 0; PCSTR s;
        for (ULONG k = 1; k < n; k++) if (q[k].Tam > q[m].Tam) m = k;
        if (!n || !q[m].Tam) break;
        s = PsGetProcessImageFileName(q[m].P);
        Log("  %s (%u): %u MB en %u trozos", s ? s : "?", HandleToULong(PsGetProcessId(q[m].P)), q[m].Tam >> 20, q[m].N);
        q[m].Tam = 0;
    }
}
static BOOLEAN EsDwm(VOID) { const PCSTR n = PsGetProcessImageFileName(PsGetCurrentProcess()); return n && !strcmp(n, "dwm.exe"); }
static NTSTATUS Nueva(WDFFILEOBJECT F, T500GPU_MEM *S)      /* en el proceso del programa */
{
    PHYSICAL_ADDRESS cero, alto; MEM *m; NTSTATUS st = STATUS_INSUFFICIENT_RESOURCES;
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFFFll;
    if (!S->Tam || (S->Tam & 0xFFF) || S->Tam > (256u << 20) || (S->Marcas & ~T500GPU_CON_CACHE)) return STATUS_INVALID_PARAMETER;
    m = (MEM *)ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*m), ETIQ);
    if (!m) return st;
    PCSTR falla = "Windows no da paginas"; static ULONG64 avisado; const ULONG64 t0 = KeQueryPerformanceCounter(NULL).QuadPart;
    m->Tam = S->Tam; m->Cache = S->Marcas != 0; m->Refs = 1;
    if (m->Tam >= 0x100000) {           /* las grandes, en trozos seguidos de 64 KB si se puede: Venus va mas rapido asi (T500Venus, Memoria) */
        PHYSICAL_ADDRESS salto;
        salto.QuadPart = 0x10000; m->Tam = (m->Tam + 0xFFFF) & ~0xFFFFu;
        m->Mdl = MmAllocatePagesForMdlEx(cero, alto, salto, m->Tam, m->Cache ? MmCached : MmWriteCombined, MM_ALLOCATE_FULLY_REQUIRED | MM_ALLOCATE_REQUIRE_CONTIGUOUS_CHUNKS | MM_ALLOCATE_NO_WAIT);
    }
    if (!m->Mdl) m->Mdl = MmAllocatePagesForMdlEx(cero, alto, cero, m->Tam, m->Cache ? MmCached : MmWriteCombined, MM_ALLOCATE_FULLY_REQUIRED);        /* llega a ceros */
    WdfWaitLockAcquire(g_Candado, NULL);
    if (!m->Mdl || g_Mem + m->Tam > MAX_MEM) Entierra(TRUE);
    if (!m->Mdl) { ExFreePoolWithTag(m, ETIQ); m = NULL; }
    else if (g_Mem + m->Tam > MAX_MEM && !EsDwm()) falla = "se llega al tope";
    else if (!PonerEnGpu(m)) falla = "no hay direcciones de la GPU";
    else {
        g_Mem += m->Tam;
        falla = "no cabe en el programa";
        st = Entregar(m, F, S);
        if (NT_SUCCESS(st) && m->Cache) { __try { T500Olvidar((PVOID)(ULONG_PTR)S->Dir, m->Tam); } __except (EXCEPTION_EXECUTE_HANDLER) { } }     /* los ceros, a la RAM ya: que no caigan luego encima de lo que escriba la GPU */
    }
    if (m) SueltaMem(m);
    {
        const ULONG64 t = KeQueryPerformanceCounter(NULL).QuadPart - t0;
        g_NuevaN++; g_NuevaT += t; if (t > g_NuevaPeor) g_NuevaPeor = t;
    }
    if (!NT_SUCCESS(st)) {
        Limpiar();
        if (Ahora() - avisado > 2000) { avisado = Ahora(); Log("%s (%u) pide %u KB y no se puede: %s", PsGetProcessImageFileName(PsGetCurrentProcess()), HandleToULong(PsGetCurrentProcessId()), S->Tam >> 10, falla); CuentaMem("ha fallado"); }
    }
    WdfWaitLockRelease(g_Candado);
    return st;
}
static NTSTATUS Envuelve(WDFFILEOBJECT F, T500GPU_MEM *S)      /* en el proceso del programa: su memoria, tambien para la GPU */
{
    MEM *m; NTSTATUS st = STATUS_INSUFFICIENT_RESOURCES;
    if (!S->Dir || !S->Tam || ((S->Dir | S->Tam) & 0xFFF) || S->Tam > (256u << 20) || (S->Marcas & ~T500GPU_CON_CACHE)) return STATUS_INVALID_PARAMETER;
    m = (MEM *)ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*m), ETIQ);
    if (!m) return st;
    m->Tam = S->Tam; m->Cache = S->Marcas != 0; m->Refs = 1; m->Ajena = TRUE;
    m->Mdl = IoAllocateMdl((PVOID)(ULONG_PTR)S->Dir, m->Tam, FALSE, FALSE, NULL);
    if (!m->Mdl) { ExFreePoolWithTag(m, ETIQ); return st; }
    __try { MmProbeAndLockPages(m->Mdl, UserMode, IoWriteAccess); }
    __except (EXCEPTION_EXECUTE_HANDLER) { st = GetExceptionCode(); IoFreeMdl(m->Mdl); ExFreePoolWithTag(m, ETIQ); return st; }
    WdfWaitLockAcquire(g_Candado, NULL);
    if (PonerEnGpu(m)) { g_Mem += m->Tam; st = Entregar(m, F, S); }
    SueltaMem(m);
    WdfWaitLockRelease(g_Candado);
    return st;
}
static NTSTATUS KEnvuelve(WDFFILEOBJECT F, const T500GPU_K *K, T500GPU_MEM *S)
{
    MEM *m = (MEM *)ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*m), ETIQ); NTSTATUS st = STATUS_INSUFFICIENT_RESOURCES;
    if (!m) return st;
    m->Tam = K->Tam; m->Cache = K->Cache != 0; m->Refs = 1; m->Ajena = TRUE; m->Mdl = (PMDL)K->Mdl;
    WdfWaitLockAcquire(g_Candado, NULL);
    if (PonerEnGpu(m)) { g_Mem += m->Tam; st = Entregar(m, F, S); }
    if (NT_SUCCESS(st)) SueltaMem(m);
    else {                              /* las paginas siguen siendo de quien llama */
        if (m->Va) {
            const ULONG p = (m->Va - VA_INI) >> 12, n = m->Tam >> 12;
            for (ULONG i = 0; i < n; i++) g_L3[(p + i) >> 9][(p + i) & 511] = 0;
            OlvidaTraducciones(); RtlClearBits(&g_Mapa, p, n + 1); g_Mem -= m->Tam;
        }
        ExFreePoolWithTag(m, ETIQ);
    }
    WdfWaitLockRelease(g_Candado);
    return st;
}
static NTSTATUS KAbre(ULONG Nombre, T500GPU_K *K)
{
    NTSTATUS st = STATUS_OBJECT_NAME_NOT_FOUND;
    WdfWaitLockAcquire(g_Candado, NULL);
    MEM *m = PorNombre(Nombre);
    if (m) { Otra(m); K->Mem = m; K->Mdl = m->Mdl; K->Tam = m->Tam; K->Cache = m->Cache; st = STATUS_SUCCESS; }
    WdfWaitLockRelease(g_Candado);
    return st;
}
static NTSTATUS Comparte(WDFFILEOBJECT F, ULONG Id, ULONG *Nombre)
{
    NTSTATUS st = STATUS_INVALID_HANDLE;
    static ULONG semilla;
    WdfWaitLockAcquire(g_Candado, NULL);
    if (Id && Id < MAX_BO && g_Bo[Id] && !g_Bo[Id]->Suelta && g_Bo[Id]->Dueno == F) {
        MEM *m = g_Bo[Id]->M;
        if (!semilla) semilla = (ULONG)KeQueryPerformanceCounter(NULL).QuadPart ^ (ULONG)((ULONG_PTR)m >> 4);
        while (!m->Nombre) {
            ULONG n = (RtlRandomEx(&semilla) << 1) ^ RtlRandomEx(&semilla);
            if (!n || PorNombre(n)) continue;
            m->Nombre = n; m->Sig = g_ConNombre; g_ConNombre = m;
        }
        *Nombre = m->Nombre;
        st = STATUS_SUCCESS;
    }
    WdfWaitLockRelease(g_Candado);
    return st;
}
static NTSTATUS Abre(WDFFILEOBJECT F, T500GPU_MEM *S)
{
    NTSTATUS st = STATUS_OBJECT_NAME_NOT_FOUND;
    WdfWaitLockAcquire(g_Candado, NULL);
    MEM *m = PorNombre(S->Id);
    if (m) st = Entregar(m, F, S);
    WdfWaitLockRelease(g_Candado);
    return st;
}

/* ---------------- encender y apagar ---------------- */
/* La RAM: la GPU casi siempre la espera a ella.  Con la GPU encendida se pide lo mas rapido, como Android a 900 MHz; al apagarla, algo menos */
static BOOLEAN g_RamAlta; static ULONG64 g_RamMs;
static VOID Ram(BOOLEAN Alta)
{
    static LONG dicho;
    NTSTATUS st;
    if (g_RamAlta == Alta) return;
    st = RpmRecurso(0x326B6C63 /* clk2 */, 0, 0x007A484B /* KHz */, Alta ? 0x7FFFFFFF : 1017600);
    if (NT_SUCCESS(st)) g_RamAlta = Alta;
    if (Alta && NT_SUCCESS(st)) {       /* una vez por encendido: el bus de la pantalla y el rotador, y el general.  No se bajan */
        static BOOLEAN hecho;
        if (!hecho) {
            const NTSTATUS a = RpmRecurso(0x69786D6D /* mmxi */, 1, 0x007A484B, 0x7FFFFFFF), b = RpmRecurso(0x316B6C63 /* clk1 */, 2, 0x007A484B, 0x7FFFFFFF);
            hecho = TRUE;
            Log("buses al maximo: pantalla %08X, general %08X", a, b);
        }
    }
    if (InterlockedIncrement(&dicho) <= 3) Log("RAM %s: %08X", Alta ? "al maximo" : "a 1017 MHz", st);
}
static VOID ApagarGpu(VOID)             /* con el candado */
{
    if (!g_Encendida) return;
    Contar();
    OrdenesParar(); Apagar(); Desmapear();
    if (g_Vel[g_VelAhora].Nivel > 256) RpmRecurso(0x78637772, 0, 0x6C766C76, 256);      /* la tension, otra vez a la normal: despues de quitar la velocidad */
    g_VelAhora = 0;
    g_Encendida = FALSE; g_Elegidos = FALSE;
}
static BOOLEAN EncenderGpu(VOID)        /* con el candado */
{
    static BOOLEAN primera = TRUE;
    GROUP_AFFINITY una = { 0 }, vieja;
    ULONG hecho = Hecho();
    BOOLEAN ok;
    if (g_Encendida) return TRUE;
    una.Mask = 1;
    KeSetSystemGroupAffinityThread(&una, &vieja);
    g_Servicio = TRUE; g_Callado = !primera;
    if (primera) Log("---- encender la GPU para los programas ----");
    ok = Etapas(6);
    if (ok) {
        *(volatile ULONG *)(g_T[5].Va + 0x200) = hecho;
        g_Encendida = TRUE;
        g_Alta = Velocidad(&g_Vel[VEL_ALTA]);
        if (!g_Alta) { VelocidadQuita(); g_Alta = Velocidad(&g_Vel[3]); }
        if (!g_Alta) { VelocidadQuita(); ok = Velocidad(&g_Vel[0]); }
        g_Lenta = FALSE; g_FinAntes = 0; g_Contado = hecho; g_SubeMs = Ahora();
        Ram(TRUE); g_RamMs = Ahora();
    }
    if (!ok) { g_Callado = FALSE; Log("la GPU no se ha podido encender"); g_Encendida = TRUE; ApagarGpu(); }
    else if (primera) { DECLARE_CONST_UNICODE_STRING(nP, L"Paso"); primera = FALSE; ParamPon(&nP, 0); Log("---- GPU lista para los programas ----"); }
    g_Callado = FALSE;
    KeRevertToUserGroupAffinityThread(&vieja);
    return ok;
}
static VOID Marcha(BOOLEAN Lenta)       /* cambiar entre 19,2 MHz y la PLL, que sigue encendida */
{
    if (g_Lenta == Lenta) return;
    if (Lenta) Rcg(0x101C, 0); else PonNucleo();
    g_Lenta = Lenta;
}
static VOID Calor(VOID)                 /* con el candado y la GPU en marcha: sensor 15 (cpugov.c) */
{
    ULONG v, freno = g_Freno; LONG t;
    if (!g_Tsens) { PHYSICAL_ADDRESS pa; pa.QuadPart = 0x04411000; g_Tsens = (PUCHAR)MmMapIoSpaceEx(pa, 0x200, PAGE_READWRITE | PAGE_NOCACHE); if (!g_Tsens) return; }
    v = READ_REGISTER_ULONG((volatile ULONG *)(g_Tsens + 0xA0 + 4 * 15));
    if (!(v & (1u << 21))) return;
    t = (LONG)(v & 0xFFF); if (t & 0x800) t |= ~0xFFF;
    if (t >= 950) freno = 2; else if (t >= 850) freno = max(freno, 1); else if (t < 780) freno = 0;
    if (freno != g_Freno) { g_Freno = freno; if (!g_Lenta) PonNucleo(); Log("calor: %d,%d C, nucleo a %u MHz", t / 10, t % 10, g_Vel[g_VelAhora].MHz * 2 / (2 + g_Freno)); }
}
/* Medir de verdad, con la GPU trabajando: ciclos del nucleo y contadores internos.  Solo si Parameters\MideGpu = 1 (se mira cada medio segundo):
 * MideVel, la velocidad (0 a 4, g_Vel); MideReposo = 1, relojes siempre andando.  Con MideGpu = 0 vuelve todo a lo normal. */
static VOID Mide(VOID)                  /* con el candado, desde Vigila */
{
    static const USHORT sp[] = { 0, 1, 40, 44, 7, 71, 6, 4 }, rb[] = { 0, 5, 22, 29, 32, 35 };
    enum { N = 1 + ARRAYSIZE(sp) + ARRAYSIZE(rb) };
    static ULONG64 mira, a[N], ta, tr, oa; static ULONG vel = 4, reposo;
    ULONG64 v[N], t, o; const ULONG64 ya = Ahora();
    if (ya - mira >= 500) {
        DECLARE_CONST_UNICODE_STRING(n1, L"MideGpu"); DECLARE_CONST_UNICODE_STRING(n2, L"MideVel"); DECLARE_CONST_UNICODE_STRING(n3, L"MideReposo");
        const BOOLEAN si = Param(&n1, 0) == 1;
        const ULONG q = si ? min(Param(&n2, VEL_ALTA), VEL_ALTA) : VEL_ALTA, p = si ? Param(&n3, 0) : 0;
        mira = ya;
        if (!g_Encendida || g_Lenta) { ta = 0; return; }
        if ((si || g_Mide) && (q != g_VelAhora || p != reposo || q != vel || !g_Elegidos)) {
            BOOLEAN ok = TRUE;
            if (q != g_VelAhora) { g_Callado = TRUE; ok = Velocidad(&g_Vel[q]); g_Callado = FALSE; }
            GW(0xAE, p ? 0 : 0xAAA8AA82);
            vel = q; reposo = p; ta = 0;
            Log("medir: %s, nucleo a %u MHz (%s), relojes %s", si ? "si" : "no, todo como siempre", g_Vel[g_VelAhora].MHz, ok ? "bien" : "NO SE PUEDE", p ? "siempre andando" : "en reposo cuando no hacen falta");
        }
        g_Mide = si;
    }
    if (!g_Mide || !g_Encendida || g_Lenta) { ta = 0; return; }
    if (!g_Elegidos) {
        GW(0x8D0, 0);
        for (ULONG i = 0; i < ARRAYSIZE(sp); i++) GW(0xAE10 + i, sp[i]);
        for (ULONG i = 0; i < ARRAYSIZE(rb); i++) GW(0x8E10 + i, rb[i]);
        g_Elegidos = TRUE; ta = 0; return;
    }
    if (ta && ya - ta < 1000) return;
    Contar();
    t = GR(0x980) | ((ULONG64)GR(0x981) << 32); o = g_Ocupada;
    for (ULONG i = 0; i < N; i++) { const ULONG d = i == 0 ? 0x400 : i <= ARRAYSIZE(sp) ? 0x4A6 + 2 * (i - 1) : 0x4D6 + 2 * (i - 1 - ARRAYSIZE(sp)); v[i] = GR(d) | ((ULONG64)GR(d + 1) << 32); }
    if (ta) {
        const ULONG64 dt = t - tr, c = v[0] - a[0];
        if (dt && c && c < 1ull << 40) {
            #define CM(i) (ULONG)((v[i] - a[i]) * 100 / c)              /* por cada 100 ciclos */
            Log("medido: %u MHz de verdad (pedidos %u), ocupada %u%%.  Por cada 100 ciclos, SP: ocupado %u, ALU %u, cuentas %u, instrucciones %u, sin ejecutar %u, EU %u, espera al RB %u, a texturas %u",
                (ULONG)(c * 192 / 10 / dt), g_Vel[g_VelAhora].MHz, (ULONG)((o - oa) * 100 / dt), CM(1), CM(2), CM(3), CM(4), CM(5), CM(6), CM(7), CM(8));
            Log("  RB: ocupado %u, sin nada del SP %u, puntos %u, puntos 3D %u, color %u, espera al CCU %u", CM(9), CM(10), CM(11), CM(12), CM(13), CM(14));
        }
    }
    for (ULONG i = 0; i < N; i++) a[i] = v[i];
    ta = ya; tr = t; oa = o;
}
static VOID Colgada(PCSTR Por)          /* con el candado */
{
    Log("LA GPU SE HA PARADO (%s): trabajo %u de %u; anillo %u de %u, estado %08X %08X, avisos %08X, CP %08X, fallo %08X, protegido %08X", Por, Hecho(), g_Mandado, GR(0x806), g_Wptr, GR(0x210), GR(0x213), GR(0x201), GR(0x823), GR(0x821), GR(0x824));
    Log("  IB1 %08X faltan %X; IB2 %08X faltan %X; SMMU %08X en %08X (%08X)", GR(0x928), GR(0x92A), GR(0x92B), GR(0x92D), SR(CTX(0x58)), SR(CTX(0x60)), SR(CTX(0x68)));
    g_Cuelgues++;
    ApagarGpu();
    *(volatile ULONG *)(g_T[5].Va + 0x200) = g_Mandado;
}

/* ---------------- trabajos ---------------- */
static NTSTATUS Manda(const T500GPU_TRABAJO *T, ULONG *Num)
{
    const ULONG hacen = T->N * 4 + 32;
    ULONG libres = 0;
    NTSTATUS st = STATUS_SUCCESS;
    if (!T->N || T->N > T500GPU_MAX_IB) return STATUS_INVALID_PARAMETER;
    for (ULONG i = 0; i < T->N; i++) if (T->Ib[i].Va < VA_INI || (T->Ib[i].Va & 3) || !T->Ib[i].Bytes || (T->Ib[i].Bytes & 3) || T->Ib[i].Bytes > 0x3FFFFC) return STATUS_INVALID_PARAMETER;
    WdfWaitLockAcquire(g_Candado, NULL);
    if (!EncenderGpu()) { WdfWaitLockRelease(g_Candado); return STATUS_DEVICE_NOT_READY; }
    Marcha(FALSE);
    for (ULONG i = 0; i < 3000; i++) {
        libres = (GR(0x806) + ANILLO / 4 - g_Wptr - 1) % (ANILLO / 4);
        if (libres >= hacen) break;
        Espera(1);
    }
    if (libres < hacen) { Colgada("el anillo no se vacia"); st = STATUS_IO_DEVICE_ERROR; }
    else {
        if (Hecho() == g_Mandado) { g_AvanceMs = Ahora(); g_AvanceN = g_Mandado; }
        Contar();
        Suceso(0x18, FALSE); Suceso(0x19, FALSE);
        Orden(0x3E, 3); Pon(0x980 | (2u << 18) | (1u << 30)); Pon(VA_NOTAS + RELOJ(g_Mandado + 1)); Pon(0);
        for (ULONG i = 0; i < T->N; i++) { Orden(0x3F, 3); Pon(T->Ib[i].Va); Pon(0); Pon(T->Ib[i].Bytes / 4); }
        g_Mandado++;
        g_De[g_Mandado % RELOJES] = Quien(g_Mandado);
        Orden(0x46, 4); Pon(0x04 | (1u << 30)); Pon(VA_NOTAS + RELOJ(g_Mandado) + 8); Pon(0); Pon(0);
        Orden(0x46, 4); Pon(0x04); Pon(VA_NOTAS + 0x200); Pon(0); Pon(g_Mandado);       /* al acabar y vaciar sus caches, apuntar el numero */
        __dsb(_ARM64_BARRIER_SY);
        GW(0x807, g_Wptr);
        g_UltimoMs = Ahora();
        *Num = g_Mandado;
        KeSetEvent(&g_HayTrabajo, 0, FALSE);
    }
    WdfWaitLockRelease(g_Candado);
    return st;
}
static NTSTATUS EsperaTrabajo(ULONG N, ULONG Ms)
{
    const ULONG64 fin = Ahora() + min(Ms, 10000u);
    LARGE_INTEGER d;
    if (!N) N = g_Mandado;
    if ((LONG)(g_Mandado - N) < 0) return STATUS_INVALID_PARAMETER;
    for (ULONG i = 0; i < 10 && Ms; i++) { if (Acabado(N)) return STATUS_SUCCESS; KeStallExecutionProcessor(10); }
    d.QuadPart = -5000;                 /* 0,5 ms */
    for (;;) {
        if (Acabado(N)) return STATUS_SUCCESS;
        if (Ahora() >= fin) return STATUS_IO_TIMEOUT;
        KeDelayExecutionThread(KernelMode, FALSE, &d);
    }
}

static VOID Vigila(PVOID C)
{
    UNREFERENCED_PARAMETER(C);
    while (!g_Fin) {
        KeWaitForSingleObject(&g_HayTrabajo, Executive, KernelMode, FALSE, NULL);
        while (!g_Fin) {
            BOOLEAN sigue;
            Espera(50);
            WdfWaitLockAcquire(g_Candado, NULL);
            Limpiar();
            {                           /* de vez en cuando, si ha cambiado mucho */
                static ULONG antes; static ULONG64 cuando; const ULONG dif = g_Mem > antes ? g_Mem - antes : antes - g_Mem;
                {
                    static ULONG64 vaciaMs; LARGE_INTEGER f;
                    if (g_VaciaN && Ahora() - vaciaMs > 10000) {
                        KeQueryPerformanceCounter(&f);
                        Log("cache vaciada %u veces en %u s, %u KB y %u us cada una", g_VaciaN, vaciaMs ? (ULONG)((Ahora() - vaciaMs) / 1000) : 0, (ULONG)(g_VaciaB / g_VaciaN >> 10), (ULONG)(g_VaciaT * 1000000 / f.QuadPart / g_VaciaN));
                        g_VaciaN = 0; g_VaciaT = g_VaciaB = 0; vaciaMs = Ahora();
                    }
                }
                if (Ahora() - cuando > 20000 && dif > (48u << 20)) { cuando = Ahora(); antes = g_Mem; CuentaMem("cada rato"); }
            }
            if (g_Encendida) {
                const ULONG h = Hecho();
                const ULONG64 t = Ahora();
                if (h != g_AvanceN) { g_AvanceN = h; g_AvanceMs = t; }
                if (h != g_Mandado) { if (t - g_AvanceMs > 3000) Colgada("un trabajo no acaba"); }
                else if (t - g_UltimoMs > APAGA_MS) { ApagarGpu(); Ram(FALSE); }
                else if (t - g_UltimoMs > 100) Marcha(TRUE);
                Mide();
                if (g_Encendida && !g_Lenta && t - g_CalorMs > 1000) { g_CalorMs = t; Calor(); }
                if (g_Encendida && !g_RamAlta && t - g_RamMs > 3000) { g_RamMs = t; Ram(TRUE); }
                if (g_Encendida && !g_Alta && t - g_SubeMs > 3000) {        /* al encender Windows, T500Rpm puede no estar todavia */
                    g_SubeMs = t;
                    g_Alta = Velocidad(&g_Vel[VEL_ALTA]) || Velocidad(&g_Vel[3]);
                    if (!g_Alta) Velocidad(&g_Vel[0]);
                    else if (g_Lenta) { g_Lenta = FALSE; Marcha(TRUE); }
                    Log("otro intento de subir la velocidad: %s", g_Alta ? "bien" : "no");
                }
            }
            sigue = g_Encendida || g_Muriendo;
            if (!sigue) KeClearEvent(&g_HayTrabajo);
            WdfWaitLockRelease(g_Candado);
            if (!sigue) break;
        }
    }
    PsTerminateSystemThread(0);
}

/* ---------------- lo que piden los programas ---------------- */
static VOID EvtEnElPrograma(WDFDEVICE D, WDFREQUEST R)      /* se atiende aqui mismo: la memoria hay que ponerla en su proceso */
{
    WDF_REQUEST_PARAMETERS p; PVOID e = NULL, s = NULL; ULONG_PTR sale = 0; NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST;
    WDFFILEOBJECT f = WdfRequestGetFileObject(R);
    UNREFERENCED_PARAMETER(D);
    WDF_REQUEST_PARAMETERS_INIT(&p);
    WdfRequestGetParameters(R, &p);
    if (p.Type != WdfRequestTypeDeviceControl) { WdfRequestComplete(R, st); return; }
    switch (p.Parameters.DeviceIoControl.IoControlCode) {
    case IOCTL_T500GPU_INFO:
        if (NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(T500GPU_INFO), &s, NULL))) {
            T500GPU_INFO *i = (T500GPU_INFO *)s;
            i->Version = T500GPU_VERSION; i->Gpu = 610; i->Chip = 0x06010000; i->Gmem = 0x21000; i->GmemBase = 0x100000; i->MHz = g_Vel[VEL_ALTA].MHz; i->Trabajo = Hecho(); i->Cuelgues = g_Cuelgues;
            sale = sizeof(*i);
        }
        break;
    case IOCTL_T500GPU_NUEVA:
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(T500GPU_MEM), &e, NULL)) && NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(T500GPU_MEM), &s, NULL))) {
            T500GPU_MEM m = *(T500GPU_MEM *)e;
            st = Nueva(f, &m);
            if (NT_SUCCESS(st)) { *(T500GPU_MEM *)s = m; sale = sizeof(m); }
        }
        break;
    case IOCTL_T500GPU_ABRE:
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(T500GPU_MEM), &e, NULL)) && NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(T500GPU_MEM), &s, NULL))) {
            T500GPU_MEM m = *(T500GPU_MEM *)e;
            st = Abre(f, &m);
            if (NT_SUCCESS(st)) { *(T500GPU_MEM *)s = m; sale = sizeof(m); }
        }
        break;
    case IOCTL_T500GPU_ENVUELVE:
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(T500GPU_MEM), &e, NULL)) && NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(T500GPU_MEM), &s, NULL))) {
            T500GPU_MEM m = *(T500GPU_MEM *)e;
            st = Envuelve(f, &m);
            if (NT_SUCCESS(st)) { *(T500GPU_MEM *)s = m; sale = sizeof(m); }
        }
        break;
    case IOCTL_T500GPU_K_ENVUELVE:
        if (WdfRequestGetRequestorMode(R) != KernelMode) { st = STATUS_ACCESS_DENIED; break; }
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(T500GPU_K), &e, NULL)) && NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(T500GPU_MEM), &s, NULL))) {
            const T500GPU_K k = *(T500GPU_K *)e; T500GPU_MEM m = { 0 };
            st = KEnvuelve(f, &k, &m);
            if (NT_SUCCESS(st)) { *(T500GPU_MEM *)s = m; sale = sizeof(m); }
        }
        break;
    case IOCTL_T500GPU_K_ABRE:
        if (WdfRequestGetRequestorMode(R) != KernelMode) { st = STATUS_ACCESS_DENIED; break; }
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(ULONG), &e, NULL)) && NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(T500GPU_K), &s, NULL))) {
            T500GPU_K k = { 0 };
            st = KAbre(*(ULONG *)e, &k);
            if (NT_SUCCESS(st)) { *(T500GPU_K *)s = k; sale = sizeof(k); }
        }
        break;
    case IOCTL_T500GPU_PROGRAMAS:
        if (NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(g_Prog), &s, NULL))) {
            T500GPU_PROGRAMA *q = (T500GPU_PROGRAMA *)s;
            WdfWaitLockAcquire(g_Candado, NULL);
            Contar();
            RtlCopyMemory(q, g_Prog, sizeof(g_Prog));
            WdfWaitLockRelease(g_Candado);
            for (ULONG i = 0; i < T500GPU_N_PROGRAMAS; i++) q[i].Us = q[i].Us * 10 / 192;       /* dentro van en marcas de 19,2 MHz */
            sale = sizeof(g_Prog);
        }
        break;
    case IOCTL_T500GPU_K_ULTIMO:
        if (WdfRequestGetRequestorMode(R) != KernelMode) { st = STATUS_ACCESS_DENIED; break; }
        if (NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(T500GPU_CUENTA), &s, NULL))) {
            T500GPU_CUENTA *c = (T500GPU_CUENTA *)s;
            WdfWaitLockAcquire(g_Candado, NULL);
            Contar();
            c->Mandado = g_Mandado; c->MHz = g_Encendida ? g_Vel[g_VelAhora].MHz * 2 / (2 + g_Freno) : 0; c->Us = g_Ocupada * 10 / 192;
            WdfWaitLockRelease(g_Candado);
            sale = sizeof(*c);
        }
        break;
    case IOCTL_T500GPU_K_SUELTA:
        if (WdfRequestGetRequestorMode(R) != KernelMode) { st = STATUS_ACCESS_DENIED; break; }
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(T500GPU_K), &e, NULL))) {
            WdfWaitLockAcquire(g_Candado, NULL);
            SueltaMem((MEM *)((T500GPU_K *)e)->Mem);
            WdfWaitLockRelease(g_Candado);
        }
        break;
    case IOCTL_T500GPU_COMPARTE:
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(ULONG), &e, NULL)) && NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(ULONG), &s, NULL))) {
            ULONG n = 0;
            st = Comparte(f, *(ULONG *)e, &n);
            if (NT_SUCCESS(st)) { *(ULONG *)s = n; sale = sizeof(n); }
        }
        break;
    case IOCTL_T500GPU_SUELTA:
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(ULONG), &e, NULL))) {
            const ULONG id = *(ULONG *)e;
            WdfWaitLockAcquire(g_Candado, NULL);
            if (!id || id >= MAX_BO || !g_Bo[id] || g_Bo[id]->Suelta || g_Bo[id]->Dueno != f) st = STATUS_INVALID_HANDLE; else Soltar(id);
            WdfWaitLockRelease(g_Candado);
        }
        break;
    case IOCTL_T500GPU_CACHE:
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(ULONG), &e, NULL))) {
            const ULONG id = *(ULONG *)e;
            WdfWaitLockAcquire(g_Candado, NULL);
            if (!id || id >= MAX_BO || !g_Bo[id] || !g_Bo[id]->M->Cache || !g_Bo[id]->User || g_Bo[id]->Dueno != f || g_Bo[id]->Proc != PsGetCurrentProcess()) st = STATUS_INVALID_HANDLE;
            else {
                const ULONG64 t0 = KeQueryPerformanceCounter(NULL).QuadPart;
                __try { T500Olvidar(g_Bo[id]->User, g_Bo[id]->M->Tam); } __except (EXCEPTION_EXECUTE_HANDLER) { st = GetExceptionCode(); }
                g_VaciaN++; g_VaciaB += g_Bo[id]->M->Tam; g_VaciaT += KeQueryPerformanceCounter(NULL).QuadPart - t0;
            }
            WdfWaitLockRelease(g_Candado);
        }
        break;
    case IOCTL_T500GPU_MANDA:
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(T500GPU_TRABAJO), &e, NULL)) && NT_SUCCESS(st = WdfRequestRetrieveOutputBuffer(R, sizeof(ULONG), &s, NULL))) {
            ULONG n = 0;
            st = Manda((const T500GPU_TRABAJO *)e, &n);
            if (NT_SUCCESS(st)) { *(ULONG *)s = n; sale = sizeof(n); }
        }
        break;
    case IOCTL_T500GPU_ESPERA:
        if (NT_SUCCESS(st = WdfRequestRetrieveInputBuffer(R, sizeof(T500GPU_ESPERA), &e, NULL))) st = EsperaTrabajo(((T500GPU_ESPERA *)e)->Trabajo, ((T500GPU_ESPERA *)e)->Ms);
        break;
    }
    WdfRequestCompleteWithInformation(R, st, sale);
}
static VOID EvtAbrir(WDFDEVICE D, WDFREQUEST R, WDFFILEOBJECT F)
{
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(F);
    if (InterlockedIncrement(&g_Abiertos) == 1) ExSetTimerResolution(5000, TRUE);
    WdfRequestComplete(R, STATUS_SUCCESS);
}
static VOID EvtCerrar(WDFFILEOBJECT F)      /* tambien si el programa se cierra de golpe */
{
    WdfWaitLockAcquire(g_Candado, NULL);
    for (ULONG i = 1; i < MAX_BO; i++) if (g_Bo[i] && g_Bo[i]->Dueno == F) Soltar(i);
    KeSetEvent(&g_HayTrabajo, 0, FALSE);
    WdfWaitLockRelease(g_Candado);
    if (InterlockedDecrement(&g_Abiertos) == 0) ExSetTimerResolution(0, FALSE);
}

static VOID ServicioFin(WDFOBJECT O)
{
    UNREFERENCED_PARAMETER(O);
    g_Fin = TRUE;
    if (g_Hilo) { KeSetEvent(&g_HayTrabajo, 0, FALSE); KeWaitForSingleObject(g_Hilo, Executive, KernelMode, FALSE, NULL); ObDereferenceObject(g_Hilo); g_Hilo = NULL; }
    ApagarGpu();
    OrdenesSoltar();
    if (g_Bo) { for (ULONG i = 1; i < MAX_BO; i++) if (g_Bo[i]) Destruir(i); Entierra(TRUE); ExFreePoolWithTag(g_Bo, ETIQ); g_Bo = NULL; }
    for (ULONG i = 0; i < ARRAYSIZE(g_L3); i++) if (g_L3[i]) { MmFreeContiguousMemorySpecifyCache(g_L3[i], PAGE_SIZE, MmWriteCombined); g_L3[i] = NULL; }
    if (g_Mapa.Buffer) { ExFreePoolWithTag(g_Mapa.Buffer, ETIQ); g_Mapa.Buffer = NULL; }
}
static NTSTATUS ServicioInicio(WDFDEVICE Dev)
{
    HANDLE h; PULONG bits; NTSTATUS st;
    WDF_OBJECT_ATTRIBUTES a;
    DECLARE_CONST_UNICODE_STRING(enlace, L"\\DosDevices\\Global\\T500Gpu");
    g_Fin = FALSE;
    KeInitializeEvent(&g_HayTrabajo, NotificationEvent, FALSE);
    WDF_OBJECT_ATTRIBUTES_INIT(&a); a.ParentObject = WdfGetDriver();
    if (!g_Candado && !NT_SUCCESS(st = WdfWaitLockCreate(&a, &g_Candado))) return st;
    g_Bo = (BO **)ExAllocatePool2(POOL_FLAG_NON_PAGED, MAX_BO * sizeof(*g_Bo), ETIQ);
    bits = (PULONG)ExAllocatePool2(POOL_FLAG_NON_PAGED, (SIZE_T)(VA_PAGS / 8), ETIQ);
    if (!g_Bo || !bits) { if (bits) ExFreePoolWithTag(bits, ETIQ); return STATUS_INSUFFICIENT_RESOURCES; }
    RtlInitializeBitMap(&g_Mapa, bits, (ULONG)VA_PAGS);
    if (!NT_SUCCESS(st = PsCreateSystemThread(&h, THREAD_ALL_ACCESS, NULL, NULL, NULL, Vigila, NULL))) return st;
    ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, &g_Hilo, NULL);
    ZwClose(h);
    return WdfDeviceCreateSymbolicLink(Dev, &enlace);
}
