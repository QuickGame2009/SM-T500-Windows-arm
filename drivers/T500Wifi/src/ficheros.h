/*
 * ficheros.h - T500Wifi: los tres servicios que el modem espera de nosotros.  Lo incluye nucleo.c.
 *   rmtfs (14):   sus particiones de ajustes (modemst1, modemst2, fsg, fsc).  Son unicas de cada tablet (IMEI, calibracion):
 *                 SE SIRVEN DE UNA COPIA EN RAM.  Lo que el modem escribe se queda en la RAM.  NUNCA SE ESCRIBE EN LA eMMC.
 *   TFTP (4096):  ficheros sueltos; de aqui saca el firmware del Wi-Fi.  De C:\Windows\T500Wifi; los que escribe, a la RAM.
 *   servreg (64): en que parte de cada procesador esta cada servicio.
 * Referencias: github.com/linux-msm rmtfs, tqftpserv y pd-mapper (BSD-3)
 */
#pragma once
#ifdef CON_RADIO
#define P_WLFW   0x4003u
static VOID WlfwLlega(const PAQ *P);     /* wlfw.h */
static VOID GpsLlega(const PAQ *P);      /* gps.h */
#endif
#define P_RMTFS 0x4000u
#define P_TFTP  0x4001u
#define P_REG   0x4002u
#define P_SUELTO 0x4100u
#define RM_TAM  0x200000u

static VOID Servicios(VOID)
{
    BOOLEAN ok = QServicio(14, 1, P_RMTFS);
    ok = QServicio(4096, 1, P_TFTP) && ok;
    ok = QServicio(64, 0x101, P_REG) && ok;
    Log("QRTR: servicios anunciados%s", ok ? "" : ": MAL");
}

/* ---------------- QMI: tipo, numero de peticion, orden, largo, y campos {numero, largo, valor} ---------------- */
typedef struct { UCHAR B[1024]; ULONG N; } RESP;
static ULONG L16(const UCHAR *P) { return P[0] | ((ULONG)P[1] << 8); }
static ULONG L32(const UCHAR *P) { return L16(P) | (L16(P + 2) << 16); }
static const UCHAR *Campo(const PAQ *P, UCHAR Num, ULONG *N)
{
    ULONG o = 7;
    *N = 0;
    while (o + 3 <= P->N) { ULONG t = L16(P->D + o + 1); if (t > P->N - o - 3) return NULL; if (P->D[o] == Num) { *N = t; return P->D + o + 3; } o += 3 + t; }
    return NULL;
}
static BOOLEAN Campo32(const PAQ *P, UCHAR Num, ULONG *V) { ULONG n; const UCHAR *c = Campo(P, Num, &n); if (!c || n != 4) return FALSE; *V = L32(c); return TRUE; }
static VOID Mete(RESP *R, UCHAR Num, const VOID *D, ULONG N)
{
    if (R->N + 3 + N > sizeof(R->B)) return;
    R->B[R->N] = Num; R->B[R->N + 1] = (UCHAR)N; R->B[R->N + 2] = (UCHAR)(N >> 8);
    RtlCopyMemory(R->B + R->N + 3, D, N); R->N += 3 + N;
}
static VOID Empieza(RESP *R, const PAQ *P, ULONG Error)
{
    USHORT r[2]; r[0] = Error != 0; r[1] = (USHORT)Error;
    R->B[0] = 2; RtlCopyMemory(R->B + 1, P->D + 1, 4); R->N = 7;
    Mete(R, 2, r, 4);
}
static VOID Contesta(RESP *R, const PAQ *P)
{
    ULONG n = R->N - 7;
    R->B[5] = (UCHAR)n; R->B[6] = (UCHAR)(n >> 8);
    if (!QMandar(P->APuerto, P->DePuerto, R->B, R->N)) Log("QMI: no se pudo contestar al puerto %X", P->DePuerto);
}

/* ---------------- rmtfs ---------------- */
typedef struct { PCSTR Ruta; PCWSTR Particion; PUCHAR D; ULONG N, Lee, Escribe; } PARTIDA;
static PARTIDA g_Parti[] = {
    { "/boot/modem_fs1", L"modemst1" }, { "/boot/modem_fs2", L"modemst2" }, { "/boot/modem_fsg", L"fsg" }, { "/boot/modem_fsc", L"fsc" },
};
static PUCHAR g_Rm; static ULONG64 g_RmFis; static ULONG g_RmCuantas;

static VOID Rmtfs(const PAQ *P)
{
    static RESP r; ULONG orden, n, id = 0; const UCHAR *c;
    if (P->N < 7 || P->D[0] != 0) return;
    orden = L16(P->D + 3); g_RmCuantas++;
    switch (orden) {
    case 1: {       /* abrir */
        CHAR ruta[65]; ULONG i;
        c = Campo(P, 1, &n);
        if (!c) { Empieza(&r, P, 2); break; }
        n = min(n, 64); RtlCopyMemory(ruta, c, n); ruta[n] = 0;
        for (i = 0; i < ARRAYSIZE(g_Parti); i++) if (g_Parti[i].D && !strcmp(ruta, g_Parti[i].Ruta)) break;
        Log("RMTFS: abrir %s: %s", ruta, i < ARRAYSIZE(g_Parti) ? "bien" : "no esta");
        Empieza(&r, P, i < ARRAYSIZE(g_Parti) ? 0 : 1);
        if (i < ARRAYSIZE(g_Parti)) Mete(&r, 0x10, &i, 4);
        break;
    }
    case 2: Empieza(&r, P, Campo32(P, 1, &id) ? 0 : 2); Log("RMTFS: cerrar %u", id); break;
    case 3: {       /* leer (0) o escribir (1) una lista de {sector, direccion fisica, sectores} */
        ULONG error = 0, cuantos, n3; const UCHAR *l = Campo(P, 3, &n3); BOOLEAN esc; ULONG tot = 0, pri = 0;
        c = Campo(P, 2, &n);
        if (!Campo32(P, 1, &id) || !c || n != 1 || !l || n3 < 1 || n3 < 1 + 12u * l[0]) { Empieza(&r, P, 2); break; }
        esc = c[0] != 0; cuantos = l[0];
        if (id >= ARRAYSIZE(g_Parti) || !g_Parti[id].D) error = 1;
        for (ULONG i = 0; i < cuantos && !error; i++) {
            ULONG64 sec = (ULONG64)L32(l + 1 + 12 * i) * 512, fis = L32(l + 5 + 12 * i), t = (ULONG64)L32(l + 9 + 12 * i) * 512, rm, cabe;
            if (!i) pri = L32(l + 1);
            if (fis < g_RmFis || (rm = fis - g_RmFis) > RM_TAM || t > RM_TAM - rm) { Log("RMTFS: direccion fuera de sitio (%llX, %llX)", fis, t); error = 1; break; }
            cabe = sec >= g_Parti[id].N ? 0 : min(t, g_Parti[id].N - sec);
            if (esc) {
                if (cabe != t) { Log("RMTFS: escribir fuera de la particion (%llX, %llX)", sec, t); error = 1; break; }
                RtlCopyMemory(g_Parti[id].D + sec, g_Rm + rm, (SIZE_T)t); g_Parti[id].Escribe += (ULONG)t;
            } else {
                RtlCopyMemory(g_Rm + rm, g_Parti[id].D + sec, (SIZE_T)cabe);
                if (cabe < t) RtlZeroMemory(g_Rm + rm + cabe, (SIZE_T)(t - cabe));
                g_Parti[id].Lee += (ULONG)t;
            }
            tot += (ULONG)t;
        }
        Dsb();
        if (g_RmCuantas < 60 || error) Log("RMTFS: %s %u, sector %u, %u KB en %u trozos%s", esc ? "escribir (en RAM)" : "leer", id, pri, tot >> 10, cuantos, error ? ": MAL" : "");
        Empieza(&r, P, error);
        break;
    }
    case 4: {       /* pedir la zona de memoria compartida */
        ULONG tam = 0; ULONG64 d = g_RmFis;
        if (!Campo32(P, 1, &id) || !Campo32(P, 2, &tam)) { Empieza(&r, P, 2); break; }
        Log("RMTFS: %u pide %u KB: %s", id, tam >> 10, tam <= RM_TAM ? "bien" : "NO CABE");
        Empieza(&r, P, tam <= RM_TAM ? 0 : 1);
        if (tam <= RM_TAM) Mete(&r, 0x10, &d, 8);
        break;
    }
    case 5: { UCHAR bien = 0; Empieza(&r, P, 0); Mete(&r, 0x10, &bien, 1); break; }
    default: Log("RMTFS: orden %u desconocida", orden); Empieza(&r, P, 2); break;
    }
    Contesta(&r, P);
}

/* ---------------- donde esta cada servicio ---------------- */
static VOID Registro(const PAQ *P)
{
    static const struct { PCSTR Servicio, Donde; ULONG Inst; } t[] = {      /* de los .jsn de la tablet, y wlan_pd como en Linux (qcom_pd_mapper.c, sm6115): sin "kernel/elf_loader" el modem no carga el Wi-Fi */
        { "tms/servreg", "msm/modem/root_pd", 180 }, { "gps/gps_service", "msm/modem/root_pd", 180 }, { "tms/servreg", "msm/adsp/root_pd", 74 },
        { "tms/servreg", "msm/adsp/sensor_pd", 74 }, { "tms/servreg", "msm/adsp/audio_pd", 74 }, { "avs/audio", "msm/adsp/audio_pd", 74 }, { "tms/servreg", "msm/cdsp/root_pd", 76 },
        { "tms/servreg", "msm/modem/wlan_pd", 180 }, { "kernel/elf_loader", "msm/modem/wlan_pd", 180 }, { "wlan/fw", "msm/modem/wlan_pd", 180 },
    };
    static RESP r; ULONG orden, n; const UCHAR *c; CHAR s[65]; UCHAR l[512]; ULONG o = 1; USHORT cuantos = 0, rev = 1;
    if (P->N < 7 || P->D[0] != 0) return;
    orden = L16(P->D + 3); c = Campo(P, 1, &n);
    if (!c) { Empieza(&r, P, 2); Contesta(&r, P); return; }
    n = min(n, 64); RtlCopyMemory(s, c, n); s[n] = 0;
    Empieza(&r, P, 0);
    if (orden == 0x21) {
        for (ULONG i = 0; i < ARRAYSIZE(t); i++) if (!strcmp(t[i].Servicio, s)) {
            ULONG k = (ULONG)strlen(t[i].Donde); RtlZeroMemory(l + o + 1 + k, 9);
            l[o] = (UCHAR)k; RtlCopyMemory(l + o + 1, t[i].Donde, k); RtlCopyMemory(l + o + 1 + k, &t[i].Inst, 4); o += 10 + k; cuantos++;
        }
        l[0] = (UCHAR)cuantos;
        Log("SERVREG: donde esta \"%s\": %u", s, cuantos);
        Mete(&r, 0x10, &cuantos, 2); Mete(&r, 0x11, &rev, 2);
        if (cuantos) Mete(&r, 0x12, l, o);
    } else if (orden == 0x24) {
        CHAR q[161]; c = Campo(P, 2, &n); n = c ? min(n, 160) : 0; if (n) RtlCopyMemory(q, c, n); q[n] = 0;
        Log("SERVREG: SE HA CAIDO %s: %s", s, q);
    } else Log("SERVREG: orden %X", orden);
    Contesta(&r, P);
}

/* ---------------- TFTP ---------------- */
typedef struct { CHAR Nombre[136]; PUCHAR D; ULONG N, Cabe; BOOLEAN Hay; } FICH;
static FICH g_Fich[48]; static ULONG g_FichN;
typedef struct { BOOLEAN Usa, Escribe; ULONG Mio, Suyo, Blk, Ven, Seek, Total, Ultimo, Cuando, Bytes; FICH *F; } CLI;
static CLI g_Tftp[16]; static ULONG g_Suelto = P_SUELTO;
static UCHAR g_Bloque[0x10000 + 4];

/* modem.c: leer C:\Windows\T500Wifi\<Rel>.  FALSE si no existe; un fichero vacio da TRUE y 0 bytes */
static BOOLEAN DiscoLee(PCSTR Rel, PUCHAR *D, ULONG *N);

/* "/readonly/..." -> ruta dentro de T500Wifi; NULL si no es de esas */
static PCSTR Traduce(PCSTR R)
{
    static const PCSTR pre[] = { "/readonly/firmware/image/", "/readonly/vendor/firmware_mnt/image/", "/readonly/vendor/firmware/" };
    for (ULONG i = 0; i < ARRAYSIZE(pre); i++) if (!strncmp(R, pre[i], strlen(pre[i]))) return R + strlen(pre[i]);
    return NULL;
}
static FICH *Fichero(PCSTR Ruta, BOOLEAN Crear)
{
    PCSTR rel = Traduce(Ruta), n = rel ? rel : Ruta; FICH *f; ULONG k = (ULONG)strlen(n);
    if (!k || k >= sizeof(f->Nombre) || strstr(n, "..") || strchr(n, '\\') || strchr(n, ':') || (!rel && strncmp(Ruta, "/readwrite/", 11)) || (rel && Crear)) return NULL;
    for (ULONG i = 0; i < g_FichN; i++) if (!strcmp(g_Fich[i].Nombre, n)) { if (!g_Fich[i].Hay && Crear) g_Fich[i].Hay = TRUE; return g_Fich[i].Hay ? &g_Fich[i] : NULL; }
    if (g_FichN >= ARRAYSIZE(g_Fich) || (!rel && !Crear)) return NULL;
    f = &g_Fich[g_FichN];
    RtlZeroMemory(f, sizeof(*f)); RtlCopyMemory(f->Nombre, n, k + 1);
    f->Hay = rel ? DiscoLee(rel, &f->D, &f->N) : TRUE;
    f->Cabe = f->N; g_FichN++;
    return f->Hay ? f : NULL;
}
static VOID TError(ULONG Mio, ULONG Suyo, UCHAR Num, PCSTR Que)
{
    UCHAR b[64] = { 0, 5, 0, 0 }; ULONG n = min((ULONG)strlen(Que), 58);
    b[3] = Num; RtlCopyMemory(b + 4, Que, n); b[4 + n] = 0;
    QMandar(Mio, Suyo, b, 5 + n);
}
static VOID TBloque(CLI *C, ULONG I)            /* I empieza en 1 */
{
    ULONG o = (I - 1) * C->Blk, n = o >= C->Total ? 0 : min(C->Blk, C->Total - o);
    g_Bloque[0] = 0; g_Bloque[1] = 3; g_Bloque[2] = (UCHAR)(I >> 8); g_Bloque[3] = (UCHAR)I;
    if (n) RtlCopyMemory(g_Bloque + 4, C->F->D + C->Seek + o, n);
    if (!QMandar(C->Mio, C->Suyo, g_Bloque, 4 + n)) Log("TFTP: no se pudo mandar el bloque %u", I);
    C->Bytes += n;
}
static VOID TCierra(CLI *C, PCSTR Que) { if (C->Bytes >= 0x10000 || C->Escribe) Log("TFTP: %s %s, %u bytes desde %u: %s", C->Escribe ? "escrito" : "leido", C->F->Nombre, C->Bytes, C->Seek, Que); C->Usa = FALSE; QControl(Q_SIN_CLIENTE, YO, C->Mio, 0, 0); }

static BOOLEAN Numero(PCSTR S, ULONG *V) { ULONG v = 0; if (!*S) return FALSE; for (; *S; S++) { if (*S < '0' || *S > '9' || v > 400000000) return FALSE; v = v * 10 + (*S - '0'); } *V = v; return TRUE; }

static VOID TPide(const PAQ *P, BOOLEAN Escribe)
{
    static const PCSTR nom[6] = { "blksize", "timeoutms", "tsize", "wsize", "rsize", "seek" };      /* en el orden de la respuesta */
    PCSTR s = (PCSTR)P->D + 2, fin = (PCSTR)P->D + P->N, ruta = s; ULONG v[6] = { 512, 1000, 0, 1, 0, 0 }, mio = g_Suelto++, quien = P->DePuerto; BOOLEAN hay[6] = { 0 }, opc = FALSE; FICH *f; CLI *c = NULL;
    if (g_Suelto > 0x7FFF) g_Suelto = P_SUELTO;
    s += strlen(s) + 1;                         /* P->D acaba siempre en 0 */
    if (s >= fin || _stricmp(s, "octet")) { TError(mio, quien, 4, "Only octet mode supported"); return; }
    for (s += strlen(s) + 1; s < fin; ) {
        PCSTR o = s, x; ULONG i;
        s += strlen(s) + 1; if (s >= fin) break;
        x = s; s += strlen(s) + 1; opc = TRUE;
        for (i = 0; i < 6; i++) if (!_stricmp(o, nom[i])) break;
        if (i == 6) { Log("TFTP: opcion %s = %s, ignorada", o, x); continue; }
        if (!Numero(x, &v[i])) { TError(mio, quien, 8, "Option negotiation failed"); return; }
        hay[i] = TRUE;
    }
    if (v[0] < 8 || v[0] > 0x10000 || !v[3] || v[3] > 256) { TError(mio, quien, 8, "Option negotiation failed"); return; }
    f = Fichero(ruta, Escribe);
    if (!f || !Escribe || v[5] == 0) Log("TFTP: %s %s (bloque %u, ventana %u, pide %u desde %u): %s, %u bytes", Escribe ? "escribir (en RAM)" : "leer", ruta, v[0], v[3], v[4], v[5], f ? "bien" : "no esta", f ? f->N : 0);
    if (!f) { TError(mio, quien, Escribe ? 2 : 1, Escribe ? "Access violation" : "file not found"); return; }
    for (ULONG i = 0; i < ARRAYSIZE(g_Tftp); i++) if (!g_Tftp[i].Usa || (!c && Ms() - g_Tftp[i].Cuando > 60000)) { c = &g_Tftp[i]; if (!c->Usa) break; }
    if (!c) { TError(mio, quien, 0, "Resources temporarily unavailable"); return; }
    RtlZeroMemory(c, sizeof(*c));
    c->Usa = TRUE; c->Escribe = Escribe; c->Mio = mio; c->Suyo = quien; c->Blk = v[0]; c->Ven = v[3]; c->Seek = v[5]; c->F = f; c->Cuando = Ms();
    if (Escribe) { if (!hay[5]) f->N = 0; }
    else { c->Seek = min(c->Seek, f->N); c->Total = f->N - c->Seek; if (v[4]) c->Total = min(c->Total, v[4]); if (hay[2]) v[2] = f->N; }
    if (opc) {
        CHAR b[256]; ULONG n = 2;
        b[0] = 0; b[1] = 6;
        hay[0] = hay[1] = hay[3] = TRUE;        /* como tqftpserv: estas, siempre */
        for (ULONG i = 0; i < 6; i++) {
            if (!hay[i] || (i == 4 && !v[4])) continue;
            RtlStringCbPrintfA(b + n, sizeof(b) - n, "%s", nom[i]); n += (ULONG)strlen(nom[i]) + 1;
            RtlStringCbPrintfA(b + n, sizeof(b) - n, "%u", v[i]); n += (ULONG)strlen(b + n) + 1;
        }
        QMandar(mio, quien, b, n);
    } else if (Escribe) { UCHAR a[4] = { 0, 4, 0, 0 }; QMandar(mio, quien, a, 4); }
    else TBloque(c, 1);
}

static VOID TSigue(CLI *C, const PAQ *P)
{
    ULONG op, b;
    if (P->N < 4 || P->DePuerto != C->Suyo) return;
    op = ((ULONG)P->D[0] << 8) | P->D[1]; b = ((ULONG)P->D[2] << 8) | P->D[3];
    C->Cuando = Ms();
    if (op == 5) { if (b != 9) Log("TFTP: el modem corta %s: %u %s", C->F->Nombre, b, P->D + 4); TCierra(C, "acaba el modem"); return; }      /* 9 = solo queria saber cuanto mide */
    if (!C->Escribe) {
        ULONG ult = C->Total / C->Blk + 1, i;
        if (op != 4) { TError(C->Mio, C->Suyo, 4, "Expected ACK opcode"); TCierra(C, "orden rara"); return; }
        i = C->Ultimo + ((b - C->Ultimo) & 0xFFFF);
        if (i > ult) return;                    /* repetido */
        C->Ultimo = i;
        if (i >= ult) { TCierra(C, "completo"); return; }
        for (ULONG k = 1; k <= C->Ven && i + k <= ult && !g_Can.Roto; k++) TBloque(C, i + k);
    } else {
        ULONG n = P->N - 4, o = C->Seek + C->Bytes; FICH *f = C->F;
        if (op != 3 || n > C->Blk) { TError(C->Mio, C->Suyo, 4, "Expected DATA opcode"); TCierra(C, "orden rara"); return; }
        if (b != ((C->Ultimo + 1) & 0xFFFF)) { TError(C->Mio, C->Suyo, 4, "Block number out of sequence"); TCierra(C, "bloque desordenado"); return; }
        if (o + n > 0x400000) { TError(C->Mio, C->Suyo, 3, "Disk full"); TCierra(C, "demasiado grande"); return; }
        if (o + n > f->Cabe) {
            ULONG t = (o + n + 0x10000) & ~0xFFFFu; PUCHAR d = (PUCHAR)Pide(t);     /* a cero */
            if (!d) { TError(C->Mio, C->Suyo, 3, "Disk full"); TCierra(C, "sin memoria"); return; }
            if (f->D) { RtlCopyMemory(d, f->D, f->N); Suelta(f->D); }
            f->D = d; f->Cabe = t;
        }
        RtlCopyMemory(f->D + o, P->D + 4, n); C->Bytes += n; f->N = max(f->N, o + n); C->Ultimo++;
        if (C->Ultimo % C->Ven == 0 || n < C->Blk) { UCHAR a[4] = { 0, 4, 0, 0 }; a[2] = P->D[2]; a[3] = P->D[3]; QMandar(C->Mio, C->Suyo, a, 4); }
        if (n < C->Blk) TCierra(C, "completo");
    }
}

static VOID SeFue(ULONG Puerto) { for (ULONG i = 0; i < ARRAYSIZE(g_Tftp); i++) if (g_Tftp[i].Usa && g_Tftp[i].Suyo == Puerto) TCierra(&g_Tftp[i], "el modem cierra"); }

static VOID Datos(const PAQ *P)
{
    if (P->APuerto == P_RMTFS) { Rmtfs(P); return; }
    if (P->APuerto == P_REG) { Registro(P); return; }
#ifdef CON_RADIO
    if (P->APuerto == P_WLFW) { WlfwLlega(P); return; }
    if (P->APuerto == 0x4004u) { GpsLlega(P); return; }
#endif
    if (P->APuerto == P_TFTP) {
        ULONG op = P->N >= 4 ? ((ULONG)P->D[0] << 8) | P->D[1] : 0;
        if (op == 1 || op == 2) TPide(P, op == 2); else Log("TFTP: orden %u", op);
        return;
    }
    for (ULONG i = 0; i < ARRAYSIZE(g_Tftp); i++) if (g_Tftp[i].Usa && g_Tftp[i].Mio == P->APuerto) { TSigue(&g_Tftp[i], P); return; }
}
