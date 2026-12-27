/*
 * smem.h - T500Dsp: memoria compartida entre los procesadores del chip (SMEM) y avisos SMP2P.  Lo incluye dsp.c.
 * XBL la deja preparada al encender: una particion para cada pareja de procesadores (0 = nosotros, 2 = ADSP) con cosas numeradas.
 * Referencias (Linux): drivers/soc/qcom/smem.c, smp2p.c
 */
#pragma once
#define SMEM_FIS      0x46000000ull
#define SMEM_TAM      0x200000u
#define MUTEX_FIS     0x00343000ull     /* tcsr_mutex 0x00340000, cerrojo 3 */
#ifndef QUIEN                           /* T500Modem define los suyos antes de incluir este fichero */
#define QUIEN         "ADSP"
#define ADSP_HOST     2
#define DE_ADSP       443               /* smp2p: lo que dice el ADSP */
#define A_ADSP        429               /* smp2p: lo que le decimos */
#define SMEM_FALLO    423               /* por que se ha caido el ADSP (texto) */
#define AVISO_SMP2P   (1u << 10)
#endif

static PUCHAR g_Smem, g_Mutex, g_Part;
static ULONG g_PartTam, g_PartLinea;

#pragma pack(push, 1)
typedef struct { USHORT Marca, Item; ULONG Tam; USHORT RelDatos, RelCab; ULONG Res; } SMEM_ENT;
typedef struct { UCHAR Magia[4]; USHORT H0, H1; ULONG Tam, FinSin, FinCon, Res[3]; } SMEM_PART;
typedef struct { ULONG Magia, VerFun; USHORT De, A, Total, Validas; ULONG Marcas; struct { CHAR Nombre[16]; ULONG Valor; } E[16]; } SMP2P;
#pragma pack(pop)
C_ASSERT(sizeof(SMEM_ENT) == 16 && sizeof(SMEM_PART) == 32 && sizeof(SMP2P) == 340);

/* La tabla de particiones esta en los ultimos 4 KB */
static BOOLEAN SmemAbrir(VOID)
{
    const volatile ULONG *t = (const volatile ULONG *)(g_Smem + SMEM_TAM - 4096); ULONG n;
    const volatile ULONG *v = (const volatile ULONG *)(g_Smem + 64);
    Log("SMEM: version %08X, lista %u, libre %u; tabla %08X version %u, %u particiones", v[7], v[32], v[34], t[0], t[1], t[2]);
    if (t[0] != 0x434F5424 /* $TOC */ || (n = t[2]) > 80) { Log("SMEM: no hay tabla de particiones"); return FALSE; }
    for (ULONG i = 0; i < n; i++) {
        const volatile ULONG *e = t + 8 + 12 * i; ULONG h = e[3], h0 = h & 0xFFFF, h1 = h >> 16; const SMEM_PART *p;
        if (!e[0] || !e[1] || !((h0 == 0 && h1 == ADSP_HOST) || (h1 == 0 && h0 == ADSP_HOST))) continue;
        if ((e[0] & 7) || e[0] >= SMEM_TAM || e[1] > SMEM_TAM - e[0]) { Log("SMEM: particion del " QUIEN " fuera de sitio (%X, %X)", e[0], e[1]); return FALSE; }
        p = (const SMEM_PART *)(g_Smem + e[0]);
        if (*(const ULONG *)p->Magia != 0x54525024 /* $PRT */ || p->Tam != e[1] || p->FinSin > p->Tam || p->FinCon > p->Tam || p->FinSin > p->FinCon) { Log("SMEM: particion del " QUIEN " rota"); return FALSE; }
        g_Part = g_Smem + e[0]; g_PartTam = e[1]; g_PartLinea = e[4] ? e[4] : 32;
        Log("SMEM: particion %u-%u en +%X, %u KB, usada hasta %X, con cache desde %X", h0, h1, e[0], e[1] >> 10, p->FinSin, p->FinCon);
        return TRUE;
    }
    Log("SMEM: no hay particion para el " QUIEN);
    return FALSE;
}

static PVOID SmemBuscar(ULONG Item, ULONG *Tam)
{
    const volatile SMEM_PART *p = (const volatile SMEM_PART *)g_Part; ULONG o = sizeof(SMEM_PART), fin = p->FinSin, paso;
    if (Tam) *Tam = 0;
    if (fin > g_PartTam) return NULL;
    while (o + sizeof(SMEM_ENT) <= fin) {
        const volatile SMEM_ENT *e = (const volatile SMEM_ENT *)(g_Part + o); ULONG t = e->Tam, c = e->RelCab;
        if (e->Marca != 0xA5A5 || t > g_PartTam || o + sizeof(SMEM_ENT) + c + t > fin) return NULL;
        if (e->Item == Item) { if (Tam) *Tam = t - min(e->RelDatos, t); return g_Part + o + sizeof(SMEM_ENT) + c; }
        o += sizeof(SMEM_ENT) + c + t;
    }
    /* las que van con cache crecen desde el final hacia abajo */
    paso = ((ULONG)sizeof(SMEM_ENT) + g_PartLinea - 1) & ~(g_PartLinea - 1); fin = p->FinCon; o = g_PartTam - paso;
    while (o >= fin && o < g_PartTam) {
        const volatile SMEM_ENT *e = (const volatile SMEM_ENT *)(g_Part + o); ULONG t = e->Tam;
        if (e->Marca != 0xA5A5 || t > o) return NULL;
        if (e->Item == Item) { if (Tam) *Tam = t - min(e->RelDatos, t); return g_Part + o - t; }
        if (t + paso > o) return NULL;
        o -= t + paso;
    }
    return NULL;
}

/* Como SmemBuscar; si no existe, la crea (a cero) */
static PVOID SmemCrear(ULONG Item, ULONG Pide, ULONG *Tam)
{
    volatile SMEM_PART *p = (volatile SMEM_PART *)g_Part; PVOID r = SmemBuscar(Item, Tam); ULONG i, o, t = (Pide + 7) & ~7u; volatile SMEM_ENT *e;
    if (r) return r;
    for (i = 0; i < 1000; i++) {
        W32(g_Mutex, 0, 1); Dsb();
        if (R32(g_Mutex, 0) == 1) break;
        Espera(1);
    }
    if (i == 1000) { Log("SMEM: el cerrojo lo tiene otro (%u)", R32(g_Mutex, 0)); return NULL; }
    o = p->FinSin;
    if (o + sizeof(SMEM_ENT) + t <= p->FinCon) {
        e = (volatile SMEM_ENT *)(g_Part + o);
        e->Marca = 0xA5A5; e->Item = (USHORT)Item; e->Tam = t; e->RelDatos = (USHORT)(t - Pide); e->RelCab = 0; e->Res = 0;
        r = g_Part + o + sizeof(SMEM_ENT);
        RtlZeroMemory(r, t);
        Dsb();
        p->FinSin = o + sizeof(SMEM_ENT) + t;
        if (Tam) *Tam = Pide;
    } else Log("SMEM: no queda sitio para %u (%u bytes)", Item, Pide);
    Dsb();
    W32(g_Mutex, 0, 0); Dsb();
    return r;
}

/* ---------------- SMP2P: un numero de 32 bits con nombre en cada sentido ---------------- */
#define SMP2P_MAGIA 0x504D5324
#define B_FATAL  1
#define B_LISTO  2
#define B_SUELTA 4                      /* ya no necesita que le mantengamos la alimentacion */
#define B_PARADO 8
static volatile SMP2P *g_Sal, *g_Ent;

static BOOLEAN Smp2pPreparar(VOID)
{
    ULONG t = 0;
    g_Sal = (volatile SMP2P *)SmemCrear(A_ADSP, sizeof(SMP2P), &t);
    if (!g_Sal || t < sizeof(SMP2P)) return FALSE;
    g_Ent = (volatile SMP2P *)SmemBuscar(DE_ADSP, &t);
    if (g_Ent && t < sizeof(SMP2P)) g_Ent = NULL;
    if (g_Ent) for (ULONG i = 0; i < 16; i++) g_Ent->E[i].Valor = 0;    /* de la vez anterior; ahora el ADSP esta parado */
    RtlZeroMemory((PVOID)g_Sal, sizeof(SMP2P));
    g_Sal->De = 0; g_Sal->A = ADSP_HOST; g_Sal->Total = 16; g_Sal->Validas = 1;
    RtlCopyMemory((PVOID)g_Sal->E[0].Nombre, "master-kernel", 14);
    g_Sal->Magia = SMP2P_MAGIA;
    Dsb();
    g_Sal->VerFun = 2;                  /* version 2, sin funciones opcionales */
    Dsb();
    W32(g_Apcs, 8, AVISO_SMP2P);
    return TRUE;
}

static ULONG Smp2pEstado(VOID)          /* los bits de "slave-kernel" */
{
    ULONG t, n;
    if (!g_Ent) { g_Ent = (volatile SMP2P *)SmemBuscar(DE_ADSP, &t); if (g_Ent && t < sizeof(SMP2P)) g_Ent = NULL; }
    if (!g_Ent || !(g_Ent->VerFun & 0xFF)) return 0;
    if ((g_Ent->VerFun & 0xFF) < (g_Sal->VerFun & 0xFF)) { Log("SMP2P: el " QUIEN " usa la version %u", g_Ent->VerFun & 0xFF); g_Sal->VerFun = g_Ent->VerFun & 0xFF; Dsb(); W32(g_Apcs, 8, AVISO_SMP2P); }
    n = min(g_Ent->Validas, 16);
    for (ULONG i = 0; i < n; i++) {
        CHAR b[16];
        for (ULONG k = 0; k < 16; k++) b[k] = g_Ent->E[i].Nombre[k];
        if (!strncmp(b, "slave-kernel", 16)) return g_Ent->E[i].Valor;
    }
    return 0;
}

static VOID PorQueCayo(VOID)
{
    ULONG t; const volatile UCHAR *s = (const volatile UCHAR *)SmemBuscar(SMEM_FALLO, &t); CHAR b[201]; ULONG k = 0;
    if (!s) { Log(QUIEN ": no dice por que"); return; }
    for (; k < sizeof(b) - 1 && k < t && s[k]; k++) b[k] = s[k] >= 32 && s[k] < 127 ? (CHAR)s[k] : ' ';
    b[k] = 0;
    Log(QUIEN ": dice \"%s\"", b);
}
