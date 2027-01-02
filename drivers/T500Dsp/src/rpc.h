/*
 * rpc.h - T500Dsp: llamadas de ida y vuelta con el ADSP (FastRPC, canal fastrpcglink-apps-dsp).  Lo incluye dsp.c.
 * El proceso de los sensores («sensor_pd») lee su configuracion llamando a funciones nuestras como si fueran suyas: abrir, leer, listar...
 * Nosotros nos quedamos preguntando «que quieres?» (next2); cada respuesta es una llamada suya, y su resultado va en la pregunta siguiente.
 * Los argumentos van en una memoria nuestra que el ADSP ve por el SMMU con el flujo 0x1C3.
 * LO QUE EL ADSP ESCRIBE SE ACEPTA Y SE TIRA: nunca se toca la particion persist ni nuestra copia.
 * Referencias: drivers/misc/fastrpc.c (Linux); el orden de los campos, de github.com/linux-msm/hexagonrpc
 */
#pragma once
#define RPC_SID    3u                   /* compute-cb@3 del DT: flujo 0x1C3 */
#define RPC_TAM    0x20000u
#define RPC_ENTRA  0x4000u              /* lo mas grande que puede traer una llamada suya */
#define RPC_SALE   0x12000u
#define PD_SENSORES 2u

typedef struct { const VOID *D; ULONG N; } RPCARG;
static PUCHAR g_RpcB; static ULONG64 g_RpcF; static ULONG g_RpcOff[8], g_RpcCtx;
static volatile BOOLEAN g_RpcHecho; static LONG g_RpcRet; static BOOLEAN g_RpcEspera;

static VOID RpcLlega(const UCHAR *D, ULONG N)
{
    ULONG64 c; LONG r;
    if (N < 12) { Log("RPC: mensaje de %u bytes", N); return; }
    RtlCopyMemory(&c, D, 8); RtlCopyMemory(&r, D + 8, 4);
    if (!g_RpcEspera || ((ULONG)c & 0xFF0) != g_RpcCtx) { Log("RPC: respuesta que no toca (%llX, %d)", c, r); return; }
    g_RpcRet = r; g_RpcEspera = FALSE; g_RpcHecho = TRUE;
}
/* Manda una llamada.  A: primero los de entrada (D y N) y luego los de salida (solo N).  La respuesta se mira despues en g_RpcHecho */
static BOOLEAN RpcManda(ULONG Handle, ULONG Metodo, const RPCARG *A, ULONG Entran, ULONG Salen, ULONG Cliente)
{
    const ULONG n = Entran + Salen, meta = n * 32 + 16 * 8 + 64 * 4 + 4; ULONG o = meta;
    struct { LONG Cliente, Hilo; ULONG64 Ctx; ULONG Handle, Sc; ULONG64 Dir, Tam; } m;
    ULONG64 *arg = (ULONG64 *)g_RpcB, *pag = (ULONG64 *)(g_RpcB + n * 24); ULONG *lis = (ULONG *)(g_RpcB + n * 16);
    C_ASSERT(sizeof(m) == 40);
    if (n > ARRAYSIZE(g_RpcOff) || g_RpcEspera) return FALSE;
    RtlZeroMemory(g_RpcB, meta);
    for (ULONG i = 0; i < n; i++) {
        ULONG64 f, ff;
        arg[2 * i] = 0; arg[2 * i + 1] = A[i].N; lis[2 * i] = A[i].N ? 1 : 0; lis[2 * i + 1] = i;
        g_RpcOff[i] = o;
        if (!A[i].N) continue;
        o = (o + 127) & ~127u;
        if (A[i].N > RPC_TAM - o) { Log("RPC: no cabe (%u)", A[i].N); return FALSE; }
        g_RpcOff[i] = o; arg[2 * i] = (ULONG64)(ULONG_PTR)(g_RpcB + o);
        f = g_RpcF + o; ff = f + A[i].N - 1;
        pag[2 * i] = (f & ~0xFFFull) | ((ULONG64)RPC_SID << 32); pag[2 * i + 1] = ((ff >> 12) - (f >> 12) + 1) << 12;
        if (i < Entran) RtlCopyMemory(g_RpcB + o, A[i].D, A[i].N); else RtlZeroMemory(g_RpcB + o, min(A[i].N, 64u));
        o += A[i].N;
    }
    Dsb();
    g_RpcCtx = (g_RpcCtx + 0x10) & 0xFF0; if (!g_RpcCtx) g_RpcCtx = 0x10;
    m.Cliente = (LONG)Cliente; m.Hilo = 1; m.Ctx = g_RpcCtx | PD_SENSORES; m.Handle = Handle; m.Sc = (min(Metodo, 31u) << 24) | (Entran << 16) | (Salen << 8);
    m.Dir = n ? g_RpcF | ((ULONG64)RPC_SID << 32) : 0; m.Tam = n ? (o + 0xFFFull) & ~0xFFFull : 0;
    g_RpcHecho = FALSE; g_RpcEspera = TRUE;
    if (CanalMandar(C_RPC, &m, sizeof(m))) return TRUE;
    g_RpcEspera = FALSE;
    return FALSE;
}
/* Igual, y espera.  0 = bien */
static LONG RpcHaz(ULONG Handle, ULONG Metodo, const RPCARG *A, ULONG Entran, ULONG Salen, ULONG Cliente, PCSTR Que)
{
    if (!RpcManda(Handle, Metodo, A, Entran, Salen, Cliente)) { Log("RPC: %s: no se puede mandar", Que); return -1; }
    if (!Hasta(&g_RpcHecho, 10000)) { Log("RPC: %s: no contesta", Que); return -1; }
    Dsb();
    if (g_RpcRet) Log("RPC: %s: %d", Que, g_RpcRet);
    return g_RpcRet;
}

static BOOLEAN RpcAbrir(VOID)           /* memoria, SMMU, y entrar en el proceso de los sensores */
{
    PHYSICAL_ADDRESS alto, cero; ULONG id = 1, p[2], h; RPCARG a[4]; static const CHAR nombre[] = "adsp_default_listener";
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    if (!g_RpcB) g_RpcB = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(RPC_TAM, cero, alto, cero, MmWriteCombined);
    if (!g_RpcB) { Log("RPC: sin memoria"); return FALSE; }
    g_RpcF = (ULONG64)MmGetPhysicalAddress(g_RpcB).QuadPart;
    { const HANDLE t = SmmuTurno(); const BOOLEAN ok = SmmuFlujo(0x1C0 | RPC_SID); SmmuFin(t); if (!ok) return FALSE; }
    a[0].D = &id; a[0].N = 4;
    if (RpcHaz(1, 0, a, 1, 0, 0, "entrar en los sensores")) return FALSE;
    p[0] = sizeof(nombre); p[1] = 256;
    a[0].D = p; a[0].N = 8; a[1].D = nombre; a[1].N = sizeof(nombre); a[2].D = a[3].D = NULL; a[2].N = 8; a[3].N = 256;
    if (RpcHaz(0, 0, a, 2, 2, 1, "abrir las llamadas")) return FALSE;
    RtlCopyMemory(p, g_RpcB + g_RpcOff[2], 8);
    if (p[1]) { Log("RPC: abrir las llamadas: %d", (LONG)p[1]); return FALSE; }
    h = p[0];
    if (RpcHaz(h, 0, NULL, 0, 0, 1, "apuntarse a las llamadas")) return FALSE;
    p[0] = h; p[1] = 0; a[0].D = p; a[0].N = 8; a[1].D = a[2].D = NULL; a[1].N = 4; a[2].N = 0;
    RpcHaz(0, 1, a, 1, 2, 1, "cerrar");
    if (RpcHaz(3, 3, NULL, 0, 0, 1, "empezar a escuchar")) return FALSE;
    Log("RPC: dentro del proceso de los sensores");
    return TRUE;
}

/* Memoria que nos pide el ADSP para el: se le da y no se recupera */
static LONG RpcMasMemoria(ULONG64 Tam, ULONG Marcas, ULONG64 *Donde)
{
    PHYSICAL_ADDRESS alto, cero; PUCHAR b; RPCARG a[3]; ULONG64 pag[2], v; LONG r; struct { LONG Cliente; ULONG Marcas; ULONG64 Vir; LONG Num; LONG Hueco; } q = { 0 };
    cero.QuadPart = 0; alto.QuadPart = 0xFFFFFFFF;
    if (!Tam || Tam > 0x400000) return 2;
    Tam = (Tam + 0xFFF) & ~0xFFFull;
    b = (PUCHAR)MmAllocateContiguousMemorySpecifyCache((SIZE_T)Tam, cero, alto, cero, MmWriteCombined);
    if (!b) return 2;
    RtlZeroMemory(b, (SIZE_T)Tam); Dsb();
    pag[0] = (ULONG64)MmGetPhysicalAddress(b).QuadPart | ((ULONG64)RPC_SID << 32); pag[1] = Tam;
    q.Cliente = 1; q.Marcas = Marcas; q.Num = sizeof(pag);
    a[0].D = &q; a[0].N = sizeof(q); a[1].D = pag; a[1].N = sizeof(pag); a[2].D = NULL; a[2].N = 8;
    r = RpcHaz(1, 4, a, 2, 1, 0, "dar memoria");
    if (r) return r;                    /* por si acaso el ADSP se la ha quedado, no se suelta */
    RtlCopyMemory(&v, g_RpcB + g_RpcOff[2], 8);
    *Donde = v;
    return 0;
}

/* ---------------- los ficheros que se le ensenan ---------------- */
#define FICHEROS 48u
typedef struct { UCHAR Que; PUCHAR D; ULONG N, Pos, Fecha; HANDLE H; BOOLEAN Empezado; } FICH;       /* Que: 0 libre, 1 fichero, 2 carpeta, 3 sumidero */
static FICH g_Fi[FICHEROS]; static ULONG g_FiAbre, g_FiFalta, g_FiTira;

/* De una ruta de Android a la nuestra, dentro de C:\Windows\T500Dsp\sensores */
static BOOLEAN Raro(PCSTR R) { for (; *R; R++) if (*R < 32 || strchr("\\:*?\"<>|", *R)) return TRUE; return FALSE; }      /* letras que no valen en un nombre de Windows */
static BOOLEAN Ruta(PCSTR R, PSTR Sale, ULONG Cabe)
{
    static const struct { PCSTR De, A; } t[] = {
        { "/mnt/vendor/persist/sensors/registry/", "persist/" }, { "/persist/sensors/registry/", "persist/" },
        { "/system/vendor/etc/sensors/", "vendor/" }, { "/vendor/etc/sensors/registry/config", "vendor/config" }, { "/vendor/etc/sensors/", "vendor/" },
    };
    for (ULONG i = 0; i < ARRAYSIZE(t); i++) {
        const ULONG n = (ULONG)strlen(t[i].De);
        if (strncmp(R, t[i].De, n)) continue;
        PCSTR r = R + n; const CHAR *s;
        while ((s = strstr(r, "/../")) != NULL && r[0] != '.' && strchr(r, '/') == s) r = s + 4;     /* pide "registry/../sns_reg_version" */
        if (strstr(r, "..") || Raro(r) || !NT_SUCCESS(RtlStringCbPrintfA(Sale, Cabe, "%s%s", t[i].A, r))) return FALSE;
        for (ULONG k = (ULONG)strlen(Sale); k && Sale[k - 1] == '/'; ) Sale[--k] = 0;
        return TRUE;
    }
    return FALSE;
}
/* Lo que Android cuenta de si mismo, como en el arranque original de esta tablet */
static PCSTR Soc(PCSTR R)
{
    static const struct { PCSTR N, V; } t[] = { { "hw_platform", "QRD\n" }, { "platform_subtype", "QRD\n" }, { "platform_subtype_id", "0\n" }, { "platform_version", "65536\n" }, { "soc_id", "417\n" }, { "revision", "1.0\n" } };
    static const CHAR c[] = "/sys/devices/soc0/";
    if (strncmp(R, c, sizeof(c) - 1)) return NULL;
    for (ULONG i = 0; i < ARRAYSIZE(t); i++) if (!strcmp(R + sizeof(c) - 1, t[i].N)) return t[i].V;
    return NULL;
}
static ULONG FiLibre(VOID) { for (ULONG i = 1; i < FICHEROS; i++) if (!g_Fi[i].Que) return i; return 0; }
static FICH *FiDe(ULONG64 I) { return I && I < FICHEROS && g_Fi[I].Que ? &g_Fi[I] : NULL; }
static VOID FiCerrar(FICH *F) { if (F->D) ExFreePoolWithTag(F->D, 'psDT'); if (F->H) ZwClose(F->H); RtlZeroMemory(F, sizeof(*F)); }
static ULONG FiAbrir(PCSTR R)           /* 0 = no esta */
{
    CHAR s[200]; const ULONG i = FiLibre(); PCSTR soc = Soc(R);
    if (!i) { Log("sensores: demasiados ficheros abiertos"); return 0; }
    if (soc) {
        g_Fi[i].N = (ULONG)strlen(soc); g_Fi[i].D = (PUCHAR)ExAllocatePool2(POOL_FLAG_PAGED, g_Fi[i].N, 'psDT');
        if (!g_Fi[i].D) return 0;
        RtlCopyMemory(g_Fi[i].D, soc, g_Fi[i].N);
    } else if (!Ruta(R, s, sizeof(s)) || !DiscoLee(s, &g_Fi[i].D, &g_Fi[i].N, &g_Fi[i].Fecha)) return 0;
    g_Fi[i].Que = 1; g_FiAbre++;
    return i;
}

/* ---------------- atender una llamada suya ---------------- */
static struct { PUCHAR D; ULONG N; BOOLEAN Mal; } g_Sa;
static PUCHAR Sale(ULONG N)             /* un hueco de salida: largo, alineado a 8, y N bytes a cero */
{
    PUCHAR p;
    ULONG o = g_Sa.N, q = o + 4;
    if (N) q = (q + 7) & ~7u;
    if (N > RPC_SALE || q + N > RPC_SALE) { g_Sa.Mal = TRUE; return NULL; }
    RtlZeroMemory(g_Sa.D + o, q + N - o); RtlCopyMemory(g_Sa.D + o, &N, 4);
    p = g_Sa.D + q; g_Sa.N = q + N;
    return p;
}
static BOOLEAN Texto(const RPCARG *A) { return A->N && !((const CHAR *)A->D)[A->N - 1]; }
static BOOLEAN DelRegistro(PCSTR R) { return strstr(R, "/sensors/registry/") != NULL; }
#define E_MAL 1
#define E_PARM 14
#define E_NO  20

static LONG Archivos(ULONG Met, const RPCARG *A, ULONG N, const ULONG *P, ULONG Pn)       /* apps_std */
{
    FICH *f = Pn ? FiDe(P[0]) : NULL; PUCHAR s; ULONG v[2];
    switch (Met) {
    case 2: case 23: return 0;                                  /* vaciar, asegurar */
    case 3: if (!f) return E_MAL; FiCerrar(f); return 0;
    case 4: {                                                   /* leer */
        ULONG n;
        if (Pn < 2 || !f || f->Que == 2) return E_MAL;
        n = f->Que == 3 ? 0 : min(P[1], f->N - f->Pos); v[0] = n; v[1] = n < P[1];
        s = Sale(8); if (s) RtlCopyMemory(s, v, 8);
        s = Sale(P[1]); if (s && n) RtlCopyMemory(s, f->D + f->Pos, n);
        if (!g_Sa.Mal) f->Pos += n;
        return 0;
    }
    case 5: if (Pn < 2 || !f || f->Que != 3) return E_MAL; v[0] = P[1]; v[1] = 0; s = Sale(8); if (s) RtlCopyMemory(s, v, 8); return 0;      /* escribir: a la basura */
    case 8: if (!f) return E_MAL; s = Sale(4); if (s) RtlCopyMemory(s, &f->Pos, 4); return 0;
    case 9: {
        LONG64 q;
        if (Pn < 3 || !f) return E_MAL;
        if (f->Que == 3) return 0;
        q = (LONG64)(LONG)P[1] + (P[2] == 0 ? 0 : P[2] == 1 ? f->Pos : f->N);
        if (P[2] > 2 || q < 0 || q > f->N) return E_MAL;
        f->Pos = (ULONG)q; return 0;
    }
    case 10: { ULONG64 l; if (!f) return E_MAL; l = f->N; s = Sale(8); if (s) RtlCopyMemory(s, &l, 8); return 0; }
    case 19: {                                                  /* abrir: 1 variable, 2 separador, 3 nombre, 4 modo */
        PCSTR r, m; ULONG i;
        if (N < 5 || !Texto(&A[3]) || !Texto(&A[4])) return E_PARM;
        r = (PCSTR)A[3].D; m = (PCSTR)A[4].D;
        if (m[0] == 'w' || m[0] == 'a') {
            if (!DelRegistro(r)) { Log("sensores: quiere escribir en %s: no", r); return E_NO; }
            i = FiLibre(); if (!i) return E_MAL;
            g_Fi[i].Que = 3; g_FiTira++;
        } else {
            i = FiAbrir(r);
            if (!i) { if (g_FiFalta++ < 25) Log("sensores: no esta %s", r); return E_MAL; }
            if (g_FiAbre <= 8) Log("sensores: abre %s (%u bytes)", r, g_Fi[i].N);
        }
        s = Sale(4); if (s) RtlCopyMemory(s, &i, 4);
        return 0;
    }
    case 24: return N < 2 || !Texto(&A[1]) ? E_PARM : DelRegistro((PCSTR)A[1].D) ? 0 : E_NO;                    /* borrar */
    case 26: {
        CHAR q[200]; ULONG i = FiLibre(); ULONG64 h;
        if (N < 2 || !Texto(&A[1])) return E_PARM;
        if (!i || !Ruta((PCSTR)A[1].D, q, sizeof(q)) || (g_Fi[i].H = DiscoCarpeta(q)) == NULL) { Log("sensores: no esta la carpeta %s", (PCSTR)A[1].D); return E_MAL; }
        g_Fi[i].Que = 2; h = i; s = Sale(8); if (s) RtlCopyMemory(s, &h, 8);
        return 0;
    }
    case 27: if (Pn < 2 || !f) return E_MAL; FiCerrar(f); return 0;
    case 28: {
        CHAR nom[256] = { 0 }; ULONG fin;
        if (Pn < 2 || !f || f->Que != 2) return E_MAL;
        fin = !DiscoSigue(f->H, !f->Empezado, nom, 255); f->Empezado = TRUE;
        s = Sale(264); if (s) { RtlCopyMemory(s + 4, nom, 255); RtlCopyMemory(s + 260, &fin, 4); }
        return 0;
    }
    case 31: {                                                  /* como es: P[0] es el propio 31 */
        ULONG64 e[12] = { 0 }; ULONG i;
        if (N < 2 || !Texto(&A[1])) return E_PARM;
        i = FiAbrir((PCSTR)A[1].D);
        if (!i) {                       /* una carpeta? */
            CHAR q[200]; HANDLE h = Ruta((PCSTR)A[1].D, q, sizeof(q)) ? DiscoCarpeta(q) : NULL;
            if (!h) { if (g_FiFalta++ < 25) Log("sensores: no esta %s", (PCSTR)A[1].D); return E_MAL; }
            ZwClose(h); e[2] = 1; e[3] = 0040755 | (2ull << 32); s = Sale(96); if (s) RtlCopyMemory(s, e, 96);
            return 0;
        }
        e[2] = 1; e[3] = 0100644 | (1ull << 32); e[5] = g_Fi[i].N; e[6] = e[8] = e[10] = g_Fi[i].Fecha;        /* tsz, dev, ino, modo y enlaces, rdev, tamano, y las tres fechas con sus ns */
        FiCerrar(&g_Fi[i]);
        s = Sale(96); if (s) RtlCopyMemory(s, e, 96);
        return 0;
    }
    case 32: return Pn < 2 || (f = FiDe(P[1])) == NULL || f->Que != 3 ? E_MAL : 0;                              /* recortar */
    case 33: return N < 3 || !Texto(&A[1]) || !Texto(&A[2]) ? E_PARM : DelRegistro((PCSTR)A[1].D) && DelRegistro((PCSTR)A[2].D) ? 0 : E_NO;     /* cambiar de nombre */
    }
    { static ULONG dichos; if (dichos++ < 20) Log("sensores: funcion %u de ficheros sin hacer", Met); }
    return E_NO;
}
static LONG Llamada(ULONG Handle, ULONG Sc, const RPCARG *A, ULONG N)
{
    ULONG p[16] = { 0 }, pn = 0, met = (Sc >> 24) & 31; PUCHAR s;
    if (N) { RtlCopyMemory(p, A[0].D, min(A[0].N, sizeof(p))); pn = min(A[0].N, sizeof(p)) / 4; }
    if (Sc & 0xFF) return E_PARM;
    if (met == 31) { if (!pn) return E_PARM; met = p[0]; }
    if (Handle == 0) {                                          /* abrir y cerrar grupos de funciones */
        if (met == 0) {
            ULONG v[2] = { 0, 0 };
            if (N < 2 || pn < 2 || !Texto(&A[1])) return E_PARM;
            v[0] = !strcmp((PCSTR)A[1].D, "apps_std") ? 1 : !strcmp((PCSTR)A[1].D, "apps_mem") ? 2 : 0;
            Log("sensores: pide las funciones \"%s\": %s", (PCSTR)A[1].D, v[0] ? "si" : "no las hay");
            if (!v[0]) return -5;
            s = Sale(8); if (s) RtlCopyMemory(s, v, 8);
            Sale(p[1]);
            return 0;
        }
        if (met == 1) { Sale(4); Sale(pn > 1 ? p[1] : 0); return 0; }
    } else if (Handle == 1) return Archivos(met, A, N, p, pn);
    else if (Handle == 2 && met == 2 && pn >= 10) {             /* apps_mem: heap, marcas, marcas del otro lado, hueco, direccion, tamano */
        ULONG64 v[2] = { 0, 0 }, tam; LONG r;
        RtlCopyMemory(&tam, p + 6, 8);
        if (pn >= 10 && p[2] != 0x1000) { Log("sensores: pide memoria de un tipo raro (%X)", p[2]); return E_NO; }
        r = RpcMasMemoria(tam, p[2], &v[1]);
        Log("sensores: pide %u KB de memoria: %d", (ULONG)(tam >> 10), r);
        if (r) return r;
        s = Sale(16); if (s) RtlCopyMemory(s, v, 16);
        return 0;
    }
    { static ULONG dichos; if (dichos++ < 20) Log("sensores: llamada %X, funcion %u: no la hay", Handle, met); }
    return E_NO;
}

static struct { ULONG Turno; LONG Fin; BOOLEAN Vivo; PUCHAR Entra; ULONG Hechas; } g_Es;       /* la pregunta en marcha */
static BOOLEAN EscuchaSigue(VOID)       /* devolver el resultado anterior y preguntar por la siguiente */
{
    ULONG p[4]; RPCARG a[4];
    p[0] = g_Es.Turno; p[1] = (ULONG)g_Es.Fin; p[2] = g_Sa.N; p[3] = RPC_ENTRA;
    a[0].D = p; a[0].N = 16; a[1].D = g_Sa.D; a[1].N = g_Sa.N; a[2].D = a[3].D = NULL; a[2].N = 16; a[3].N = RPC_ENTRA;
    return RpcManda(3, 4, a, 2, 2, 1);
}
static BOOLEAN EscuchaEmpieza(VOID)
{
    if (!g_Sa.D) g_Sa.D = (PUCHAR)ExAllocatePool2(POOL_FLAG_PAGED, RPC_SALE, 'psDT');
    if (!g_Es.Entra) g_Es.Entra = (PUCHAR)ExAllocatePool2(POOL_FLAG_PAGED, RPC_ENTRA, 'psDT');
    if (!g_Sa.D || !g_Es.Entra) return FALSE;
    g_Sa.N = 0; g_Es.Turno = 0; g_Es.Fin = -1;
    return g_Es.Vivo = EscuchaSigue();
}
/* Una llamada, si ha llegado.  Devuelve si habia algo */
static BOOLEAN EscuchaAtender(VOID)
{
    ULONG v[4], n, o = 0, k; RPCARG a[8]; LONG r = 0;
    if (!g_Es.Vivo || !g_RpcHecho) return FALSE;
    g_RpcHecho = FALSE; Dsb();
    if (g_RpcRet) { Log("RPC: el ADSP deja de llamar (%d, tras %u llamadas)", g_RpcRet, g_Es.Hechas); g_Es.Vivo = FALSE; return FALSE; }
    RtlCopyMemory(v, g_RpcB + g_RpcOff[2], 16);                 /* turno, a quien, que y cuantos bytes */
    if (v[3] > RPC_ENTRA) { Log("RPC: llamada demasiado grande (%u bytes)", v[3]); r = E_MAL; }
    RtlCopyMemory(g_Es.Entra, g_RpcB + g_RpcOff[3], min(v[3], RPC_ENTRA));
    n = (v[2] >> 16) & 0xFF;
    if (n > ARRAYSIZE(a)) r = E_PARM;
    for (k = 0; k < n && !r; k++) {
        ULONG t;
        if (o + 4 > v[3]) { r = E_PARM; break; }
        RtlCopyMemory(&t, g_Es.Entra + o, 4); o += 4;
        if (t) o = (o + 7) & ~7u;
        if (o > v[3] || t > v[3] - o) { r = E_PARM; break; }
        a[k].D = g_Es.Entra + o; a[k].N = t; o += t;
    }
    g_Sa.N = 0; g_Sa.Mal = FALSE;
    if (!r) r = Llamada(v[1], v[2], a, n);
    if (g_Sa.Mal) { Log("RPC: la respuesta no cabe"); r = E_MAL; }
    if (r) g_Sa.N = 0;
    g_Es.Turno = v[0]; g_Es.Fin = r; g_Es.Hechas++;
    if (!EscuchaSigue()) { Log("RPC: no se puede seguir escuchando"); g_Es.Vivo = FALSE; }
    return TRUE;
}
