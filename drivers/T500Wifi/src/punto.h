/*
 * punto.h - T500Wifi: llevar un grupo (zona con cobertura inalambrica, y dueno de un grupo de Wi-Fi Direct).  Lo incluye wdi.h, despues de directo.h.
 * Usa la segunda conexion de la radio, como punto de acceso.  Las balizas las manda la radio con una plantilla nuestra, y guarda ella los paquetes de los que duermen.
 * Quien entra y quien no, y el saludo de WPA2, lo hace Windows: aqui se le pregunta y se contesta lo que diga.
 * Canal: el de la red de casa si se puede, para no tener que turnarse; si no, el que pida Windows.
 * Referencia: IEEE 802.11; documentacion WDI de Microsoft; Linux (ISC): drivers/net/wireless/ath/ath10k/{mac,wmi-tlv}.c
 */
#pragma once
#define N_CLI 8u
typedef struct { BOOLEAN Usa, Alta, Aso, Pide, Clave, Wmm, Re, Fuera; UCHAR Dir[6]; ULONG Cuando, N; UCHAR T[800]; } CLIENTE;      /* T: su peticion de asociacion, sin la cabecera */
static CLIENTE g_Cli[N_CLI];
static struct { BOOLEAN Segura, Viejas, Clave; UCHAR Ssid[32]; ULONG SsidN, Canal, Mhz, Ancho, Centro, Modo, Baliza, Dtim, BalN; UCHAR Bal[900]; } g_Pto;
static struct { UCHAR Baliza[400], Resp[400]; ULONG BalizaN, RespN; UCHAR Cap; } g_Anuncia;            /* lo que Windows quiere anadir */

static CLIENTE *Cliente(const UCHAR *Dir) { for (ULONG i = 0; i < N_CLI; i++) if (g_Cli[i].Usa && !memcmp(g_Cli[i].Dir, Dir, 6)) return &g_Cli[i]; return NULL; }
static CLIENTE_CLAVE *ClienteClave(const UCHAR *Dir) { CLIENTE *c = Cliente(Dir); return c && c->Alta ? &c->Clave : NULL; }
static VOID ClaveDeTodos(VOID) { g_Pto.Clave = TRUE; }
static VOID NoContesta(const UCHAR *Dir)        /* la radio da por perdido a alguien */
{
    CLIENTE *c = g_PtoVa ? Cliente(Dir) : NULL; const ULONG a = g_Cual;
    Log("WMI: %02X:..:%02X no contesta", Dir[0], Dir[5]);
    if (c) c->Fuera = TRUE;
    else for (g_Cual = 0; g_Cual < 2; g_Cual++) if (!memcmp(Dir, g_Ap, 6)) SeCorto(1);
    g_Cual = a;
}
static ULONG CabeceraP(UCHAR *B, UCHAR Tipo, const UCHAR *A)
{
    RtlZeroMemory(B, 24); B[0] = Tipo; RtlCopyMemory(B + 4, A, 6); RtlCopyMemory(B + 10, g_MacDos, 6); RtlCopyMemory(B + 16, g_MacDos, 6);
    g_Num++; B[22] = (UCHAR)(g_Num << 4); B[23] = (UCHAR)(g_Num >> 4);
    return 24;
}
/* ---- que canal ---- */
static BOOLEAN CanalVale(ULONG C) { for (ULONG i = 0; i < ARRAYSIZE(g_Canales); i++) if (g_Canales[i].Canal == C) return g_Canales[i].Modo == 1 && (C <= 14 || g_Alto5 >= g_Canales[i].Mhz); return FALSE; }      /* sin radar y a plena potencia */
static ULONG CanalCasa(VOID) { return g_ConectadoT[0] && CanalVale(g_ApCanalT[0]) ? g_ApCanalT[0] : 0; }
static ULONG CanalTranquilo(VOID)               /* de los tres de 2,4 GHz que no se pisan, el que menos redes tiene alrededor */
{
    static const UCHAR c[3] = { 1, 6, 11 }; ULONG mejor = 0, menos = ~0u;
    for (ULONG i = 0; i < 3; i++) {
        ULONG n = 0;
        for (ULONG k = 0; k < ARRAYSIZE(g_Red); k++) if (g_Red[k].Hay && g_Red[k].Canal <= 14 && Ms() - g_Red[k].Cuando < 120000 && (LONG)g_Red[k].Canal - (LONG)c[i] < 4 && (LONG)c[i] - (LONG)g_Red[k].Canal < 4) n += g_Red[k].Dbm > -60 ? 3 : 1;
        if (n < menos) { menos = n; mejor = c[i]; }
    }
    return mejor;
}
static ULONG PuntoCanal(const ENCARGO *O, BOOLEAN Obliga)
{
    const UCHAR *p, *q; ULONG n, k, casa = CanalCasa(), primero = 0; BOOLEAN hay = FALSE, dos = FALSE, cinco = FALSE;
    p = WTlv(O->D, O->N, 0x82, 0, &n);
    if (p && n >= 8 && CanalVale(L32(p + 4))) return L32(p + 4);         /* acordado con el otro */
    for (ULONG i = 0; (p = WTlv(O->D, O->N, 0x127, i, &n)) != NULL; i++) {
        ULONG banda = 0; BOOLEAN lista = FALSE;
        for (ULONG o = 0; o + 4 <= n; ) { const ULONG t = L16(p + o), l = L16(p + o + 2); if (l > n - o - 4) break; if (t == 0x39 && l == 4) banda = L32(p + o + 4); o += 4 + l; }
        q = WTlv(p, n, 0x41, 0, &k);
        for (ULONG x = 0; q && x + 4 <= k; x += 4) { const ULONG c = L32(q + x); lista = TRUE; if (!CanalVale(c)) continue; if (!primero) primero = c; if (c == casa) return casa; if (c <= 14) dos = TRUE; else cinco = TRUE; }
        hay = TRUE;
        if (!lista) { if (banda == 1) dos = TRUE; if (banda == 2) cinco = TRUE; if (casa && banda == (casa <= 14 ? 1u : 2u)) return casa; }
    }
    if (!hay && casa) return casa;
    if (primero) return primero;
    if (dos || !hay) return CanalTranquilo();
    if (cinco) return CanalVale(36) ? 36 : 0;
    return Obliga ? 0 : CanalTranquilo();
}

/* ---- lo que dice el punto de acceso de si mismo ---- */
static ULONG CamposP2p(UCHAR *B, BOOLEAN Baliza)
{
    ULONG o = 6; static const UCHAR cab[6] = { 221, 0, 0x50, 0x6F, 0x9A, 9 };
    if (!Baliza) return DirectoP2p(B, NULL, 0, (UCHAR)(g_Anuncia.Cap | 1));
    RtlCopyMemory(B, cab, 6);
    B[o++] = 2; B[o++] = 2; B[o++] = 0; B[o++] = g_Yo.Hay ? g_Yo.Cap : 0x25; B[o++] = (UCHAR)(g_Anuncia.Cap | 1);
    B[o++] = 3; B[o++] = 6; B[o++] = 0; RtlCopyMemory(B + o, g_Mac, 6); o += 6;
    B[1] = (UCHAR)(o - 2);
    return o;
}
static ULONG CamposRed(UCHAR *B, ULONG O, BOOLEAN Asoc, ULONG *Tim)    /* de las velocidades en adelante */
{
    static const UCHAR v1[] = { 1, 8, 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C }, v2[] = { 1, 8, 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x12, 0x18, 0x24 }, v3[] = { 50, 4, 0x30, 0x48, 0x60, 0x6C };
    static const UCHAR wmm[] = { 221, 24, 0x00, 0x50, 0xF2, 2, 1, 1, 0, 0,  0x03, 0xA4, 0, 0,  0x27, 0xA4, 0, 0,  0x42, 0x43, 0x5E, 0,  0x62, 0x32, 0x2F, 0 };
    const BOOLEAN dos = g_Pto.Canal <= 14, viejas = dos && g_Pto.Viejas; ENLACE *e = &g_EnT[1];
#define PON(x) do { RtlCopyMemory(B + O, x, sizeof(x)); O += sizeof(x); } while (0)
    if (viejas) PON(v2); else PON(v1);
    if (!Asoc && dos) { B[O++] = 3; B[O++] = 1; B[O++] = (UCHAR)g_Pto.Canal; }
    if (Tim) { *Tim = O; B[O++] = 5; B[O++] = 4; B[O++] = 0; B[O++] = (UCHAR)g_Pto.Dtim; B[O++] = 0; B[O++] = 0; }
    if (!Asoc && dos) { B[O++] = 42; B[O++] = 1; B[O++] = 0; }
    if (viejas) PON(v3);
    if (!Asoc && g_Pto.Segura) O += RsnMeter(B + O, e);
    O += HtMeter(B + O, e);
    RtlZeroMemory(B + O, 24); B[O] = 61; B[O + 1] = 22; B[O + 2] = (UCHAR)g_Pto.Canal; if (g_Pto.Ancho >= 40) B[O + 3] = (UCHAR)(4 | (((g_Pto.Canal - 36) / 4) & 1 ? 3 : 1)); O += 24;
    if (g_Pto.Modo >= 8) { O += VhtMeter(B + O); B[O++] = 192; B[O++] = 5; B[O++] = 1; B[O++] = (UCHAR)((g_Pto.Centro - 5000) / 5); B[O++] = 0; B[O++] = 0xFC; B[O++] = 0xFF; }
    PON(wmm);
#undef PON
    return O;
}
static ULONG PuntoTrama(UCHAR *B, UCHAR Tipo, const UCHAR *A, ULONG *Tim)       /* baliza (0x80) o respuesta a quien llama (0x50) */
{
    const BOOLEAN bal = Tipo == 0x80; ULONG o = CabeceraP(B, Tipo, A); const ULONG cap = 0x0401 | (g_Pto.Segura ? 0x10 : 0) | (g_Pto.Canal <= 14 ? 0x20 : 0);
    RtlZeroMemory(B + o, 8); o += 8; B[o++] = (UCHAR)g_Pto.Baliza; B[o++] = (UCHAR)(g_Pto.Baliza >> 8); B[o++] = (UCHAR)cap; B[o++] = (UCHAR)(cap >> 8);
    B[o++] = 0; B[o++] = (UCHAR)g_Pto.SsidN; RtlCopyMemory(B + o, g_Pto.Ssid, g_Pto.SsidN); o += g_Pto.SsidN;
    o = CamposRed(B, o, FALSE, bal ? Tim : NULL);
    if (bal) { RtlCopyMemory(B + o, g_Anuncia.Baliza, g_Anuncia.BalizaN); o += g_Anuncia.BalizaN; }       /* el campo de Wi-Fi Direct de la baliza lo pone la radio (PlantillasPoner) */
    else { RtlCopyMemory(B + o, g_Anuncia.Resp, g_Anuncia.RespN); o += g_Anuncia.RespN; if (!LlevaWfa(g_Anuncia.Resp, g_Anuncia.RespN, 9)) o += CamposP2p(B + o, FALSE); }
    return o;
}
static BOOLEAN PlantillasPoner(VOID)
{
    static UCHAR b[1400]; ORDEN o; ULONG *p, n, tim = 0;
    n = CamposP2p(b, TRUE);
    o = Nueva(); p = Tlv(&o, 0x5A, 8); p[0] = 1; p[1] = n; p = Tlv(&o, 0x11, (n + 3) & ~3u); RtlCopyMemory(p, b, n);
    if (!WmiMandar(&o, 0xD003)) return FALSE;
    n = PuntoTrama(b, 0x80, g_Todos, &tim); g_Pto.BalN = min(n - 24, sizeof(g_Pto.Bal)); RtlCopyMemory(g_Pto.Bal, b + 24, g_Pto.BalN);
    o = Nueva(); p = Tlv(&o, 0x67, 12); p[0] = 1; p[1] = tim; p[2] = n; Tlv(&o, 0x69, 8); p = Tlv(&o, 0x11, (n + 3) & ~3u); RtlCopyMemory(p, b, n);
    if (!WmiMandar(&o, 0x7003)) return FALSE;
    n = PuntoTrama(b, 0x50, g_Todos, NULL);
    o = Nueva(); p = Tlv(&o, 0x68, 8); p[0] = 1; p[1] = n; Tlv(&o, 0x69, 8); p = Tlv(&o, 0x11, (n + 3) & ~3u); RtlCopyMemory(p, b, n);
    return WmiMandar(&o, 0x7007);
}
/* ---- clientes ---- */
static VOID ClienteQuitar(CLIENTE *C, ULONG Motivo, ULONG Estado)       /* Motivo: se le dice adios con el; 0 = ya se ha ido el */
{
    const ULONG a = g_Cual; UCHAR d[6]; const BOOLEAN estaba = C->Aso;
    RtlCopyMemory(d, C->Dir, 6); g_Cual = 1;
    if (Motivo) { UCHAR b[26]; CabeceraP(b, 0xC0, d); b[24] = (UCHAR)Motivo; b[25] = 0; if (C->Alta) { GestionMandar(b, 26); for (ULONG i = 0; i < 10; i++) { Vuelta(); Espera(1); } } }
    if (C->Alta) EquipoBaja(d);
    RtlZeroMemory(C, sizeof(*C));
    if (estaba) { Log("PUNTO: se va %02X:..:%02X (%u)", d[0], d[5], Estado); DesasociadoContar(d, Estado); }
    g_Cual = a;
}
static VOID PuntoGestion(const UCHAR *D, ULONG N, UCHAR Tipo)           /* con g_Cual = 1 */
{
    CLIENTE *c = Cliente(D + 10); static ULONG dichos;
    if (Tipo == 0xB0 && N >= 30) {
        UCHAR b[30]; ULONG mal = L16(D + 24) ? 13 : 0;
        if (L16(D + 26) != 1) return;
        if (c && (c->Alta || c->Aso)) { ClienteQuitar(c, 0, 13); c = NULL; }       /* empieza de nuevo */
        if (!c && !mal) { for (ULONG i = 0; i < N_CLI && !c; i++) if (!g_Cli[i].Usa) c = &g_Cli[i]; if (c) { RtlZeroMemory(c, sizeof(*c)); c->Usa = TRUE; RtlCopyMemory(c->Dir, D + 10, 6); } else mal = 17; }
        if (c) c->Cuando = Ms();
        CabeceraP(b, 0xB0, D + 10); RtlZeroMemory(b + 24, 6); b[26] = 2; b[28] = (UCHAR)mal; if (mal == 13) { b[24] = D[24]; b[25] = D[25]; }
        GestionMandar(b, 30);
        if (dichos++ < 40) Log("PUNTO: llama %02X:..:%02X (%u)", D[10], D[15], mal);
    } else if ((Tipo == 0x00 || Tipo == 0x20) && c && !c->Pide && !c->Aso) {
        const ULONG n = N - 24;
        if (n < 10 || n > sizeof(c->T)) return;
        RtlCopyMemory(c->T, D + 24, n); c->N = n; c->Re = Tipo == 0x20; c->Pide = TRUE; c->Cuando = Ms();
        { TIRA t = WNueva(); const ULONG a = WAbre(&t, 0x8F), e = WAbre(&t, 0x7D); WMas(&t, c->Dir, 6); W8b(&t, c->Re); WCierra(&t, e); WPon(&t, 0x2E, c->T, c->N); WCierra(&t, a); Avisar(A_PIDE_ENTRAR, &t); }
        if (dichos++ < 40) Log("PUNTO: %02X:..:%02X pide entrar: lo decide Windows", c->Dir[0], c->Dir[5]);
    } else if ((Tipo == 0xC0 || Tipo == 0xA0) && c) ClienteQuitar(c, 0, 13);
}
static VOID PuntoSondeo(const UCHAR *D, ULONG N)                        /* alguien llama: la radio solo nos pasa a los que llevan WPS o Wi-Fi Direct */
{
    static UCHAR b[1400]; static ULONG cuando, veces; ULONG k; const UCHAR *s = Ie(D + 24, N - 24, 0, &k); const ULONG a = g_Cual;
    if (!s || (k && (k != g_Pto.SsidN || memcmp(s, g_Pto.Ssid, k)) && (k != 7 || memcmp(s, "DIRECT-", 7)))) return;
    if (Ms() - cuando > 1000) { cuando = Ms(); veces = 0; }
    if (++veces > 15) return;
    g_Cual = 1; GestionMandar(b, PuntoTrama(b, 0x50, D + 10, NULL)); g_Cual = a;
}
/* Lo que hay que contestar, pero llega en mitad de otra cosa: mientras se espera a la radio puede haber una orden a medio escribir (g_Ord).  Se guarda, y se
   atiende en la siguiente vuelta */
static struct { UCHAR Que; ULONG Cual, N; UCHAR T[824]; } g_Tarde[12]; static ULONG g_TardeN;
enum { T_PUNTO, T_SONDEO, T_SAQUERY, T_ESCUCHA };
static VOID Luego(UCHAR Que, const UCHAR *D, ULONG N)
{
    if (g_TardeN >= ARRAYSIZE(g_Tarde) || N > sizeof(g_Tarde[0].T)) return;
    g_Tarde[g_TardeN].Que = Que; g_Tarde[g_TardeN].Cual = g_Cual; g_Tarde[g_TardeN].N = N; RtlCopyMemory(g_Tarde[g_TardeN++].T, D, N);
}
static VOID EscuchaContestar(const UCHAR *D, ULONG N);
static VOID LuegoMirar(VOID)
{
    static UCHAR t[824];
    while (g_TardeN) {
        const ULONG n = g_Tarde[0].N; const UCHAR que = g_Tarde[0].Que; const ULONG cual = g_Tarde[0].Cual;
        RtlCopyMemory(t, g_Tarde[0].T, n); g_TardeN--; RtlMoveMemory(&g_Tarde[0], &g_Tarde[1], g_TardeN * sizeof(g_Tarde[0]));
        g_Cual = cual;
        if (que == T_SAQUERY) GestionResponder(t, n);
        else if (que == T_ESCUCHA) EscuchaContestar(t, n);
        else if (g_PtoVa && que == T_SONDEO) PuntoSondeo(t, n);
        else if (g_PtoVa) { g_Cual = 1; PuntoGestion(t, n, t[0] & 0xFC); }
        g_Cual = 0;
    }
}
/* Windows ha decidido si entra */
static VOID PuntoContestar(const ENCARGO *O)
{
    static UCHAR b[1400]; static ENLACE e; static RED r; const UCHAR *p, *q, *v; ULONG n, k = 0, o, t, motivo = 0, pares; CLIENTE *c = NULL; BOOLEAN si; TIRA w; ULONG x;
    p = WTlv(O->D, O->N, 0x8F, 0, &n); q = p ? WTlv(p, n, 0x7D, 0, &k) : NULL; if (q && k >= 6) c = Cliente(q);
    p = WTlv(O->D, O->N, 0x97, 0, &n); si = p && n >= 1 && p[0]; if (p && n >= 3) motivo = L16(p + 1);
    if (!c || !c->Pide || !g_PtoVa || c->Fuera) { Log("PUNTO: contestar a alguien que ya no esta"); if (c) c->Pide = FALSE; Fin(O->Que, O->Tx, O->Puerto, MAL); return; }
    g_Cual = 1; c->Pide = FALSE; c->Cuando = Ms();
    o = CabeceraP(b, c->Re ? 0x30 : 0x10, c->Dir);
    if (si) {
        /* lo acordado con el, para la radio: la misma cuenta que con un punto de acceso, con sus campos */
        const ULONG salto = c->Re ? 10 : 4;
        RtlZeroMemory(&e, sizeof(e)); RtlZeroMemory(&r, sizeof(r)); r.Mhz = g_Pto.Mhz; r.Canal = g_Pto.Canal; e.R = &r; RtlCopyMemory(e.Dir, c->Dir, 6);
        e.Aid = (ULONG)(c - g_Cli) + 1; e.Akm = g_Pto.Segura ? 2 : 0; e.Ancho = g_Pto.Ancho; e.Modo = g_Pto.Modo; e.Centro = g_Pto.Centro;
        RtlCopyMemory(e.Contesta, c->T, 2); RtlCopyMemory(e.Contesta + 6, c->T + salto, c->N - salto); e.ContestaN = c->N - salto + 6;
        q = Ie(e.Contesta + 6, e.ContestaN - 6, 45, &k); v = Ie(e.Contesta + 6, e.ContestaN - 6, 191, &t);
        if (e.Modo >= 8 && (!v || t < 12)) { e.Ancho = q && k >= 26 && (q[0] & 2) ? 40 : 20; e.Modo = e.Ancho == 40 ? 6 : 4; }
        g_EquipoHay = FALSE;
        si = PuntoOrden(0x61, 0x6001, c->Dir, 16);
        if (si) { c->Alta = TRUE; if (!RadioEspera(&g_EquipoHay, 2000)) Log("HTT: no confirma el alta del cliente; se sigue"); si = PuntoContar(&e); c->Wmm = e.Wmm; }
        if (!si) motivo = 1;
    }
    b[o++] = (UCHAR)(0x01 | (g_Pto.Segura ? 0x10 : 0) | (g_Pto.Canal <= 14 ? 0x20 : 0)); b[o++] = 4;
    if (!si && !motivo) motivo = 1;
    b[o++] = si ? 0 : (UCHAR)motivo; b[o++] = si ? 0 : (UCHAR)(motivo >> 8); pares = si ? 0xC000 | ((ULONG)(c - g_Cli) + 1) : 0; b[o++] = (UCHAR)pares; b[o++] = (UCHAR)(pares >> 8);
    o = CamposRed(b, o, TRUE, NULL);
    for (ULONG i = 0; (p = WTlv(O->D, O->N, 0x5, i, &n)) != NULL; i++) if (n <= 500 && o + n <= 1200) { RtlCopyMemory(b + o, p, n); o += n; }
    if (LlevaWfa(c->T + 4, c->N - 4, 9)) { static const UCHAR nada[] = { 221, 4, 0x50, 0x6F, 0x9A, 9 }; RtlCopyMemory(b + o, nada, sizeof(nada)); o += sizeof(nada); }
    if (LlevaWfa(c->T + 4, c->N - 4, 10)) { RtlCopyMemory(b + o, g_Tele, sizeof(g_Tele)); o += sizeof(g_Tele); }
    g_Salio = FALSE;
    if (GestionMandar(b, o)) for (const ULONG t0 = Ms(); Ms() - t0 < 300 && !(g_Salio && g_SalioN == g_GestionN) && Vivo(); ) { Vuelta(); RedToca(); Espera(1); }
    Log("PUNTO: %02X:..:%02X %s (%u), modo %u, %u MHz, respuesta %s", c->Dir[0], c->Dir[5], si ? "DENTRO" : "no entra", motivo, e.Modo, e.Ancho, g_Salio && !g_SalioMal ? "recibida" : "sin confirmar");
    w = WNueva(); x = WAbre(&w, 0x76); WMas(&w, c->Dir, 6); W8b(&w, c->Re); W8b(&w, c->Re); W32b(&w, g_Pto.Segura ? 7 : 1); W32b(&w, g_Pto.Segura ? 4 : 0); W32b(&w, g_Pto.Segura ? 4 : 0); WCierra(&w, x);
    WPon(&w, 0x2F, b + 24, o - 24);
    WPon(&w, 0x78, g_Pto.Bal, g_Pto.BalN);      /* la documentacion dice solo los campos, pero Windows se salta 12 bytes para buscar el RSN: con ellos fuera no lo encuentra y echa al cliente */
    { const ULONG fis = e.Modo >= 8 ? 8 : e.Modo >= 4 ? 7 : g_Pto.Canal > 14 ? 4 : 6; WPon(&w, 0x19, &fis, 4); }
    if (si) { c->Aso = TRUE; RedAviso(A_FIN, O->Que, O->Tx, O->Puerto, 0, w.B, w.N); }
    else { if (c->Alta) EquipoBaja(c->Dir); RtlZeroMemory(c, sizeof(*c)); RedAviso(A_FIN, O->Que, O->Tx, O->Puerto, 0, w.B, w.N); }
    g_Cual = 0;
}
/* ---- abrir y cerrar ---- */
static VOID CanalContar(ULONG Canal)            /* a Windows, en que canal esta el grupo; antes de decirle que ya esta */
{
    TIRA t = WNueva(); ULONG a = WAbre(&t, 0x82), v = 1; static const UCHAR es[3] = { 'E', 'S', 4 };
    WMas(&t, es, 3); W8b(&t, ClaseDe(Canal)); W32b(&t, Canal); WCierra(&t, a);
    WPon(&t, 0x102, &v, 4);
    v = Canal <= 14 ? 1 : 2; a = WAbre(&t, 0x13D); { const UCHAR no = 0; WPon(&t, 0x39, &v, 4); WPon(&t, 0x13E, &no, 1); } WCierra(&t, a);
    RedAviso(A_CANAL, 0, 0, g_PPapel, 0, t.B, t.N);
}
static VOID PuntoCerrar(ULONG Estado)
{
    ORDEN o; ULONG *p;
    if (!g_PtoVa && !g_VdevVaT[1]) return;
    g_Cual = 1;
    for (ULONG i = 0; i < N_CLI; i++) if (g_Cli[i].Usa) ClienteQuitar(&g_Cli[i], 3, Estado);
    if (g_PtoVa) { o = Nueva(); p = Tlv(&o, 0x5E, 4); p[0] = 1; WmiMandar(&o, 0x5007); }
    g_PtoVa = FALSE; g_Pto.Clave = FALSE;
    if (g_VdevVa) { g_VdevParo = FALSE; o = Nueva(); p = Tlv(&o, 0x5D, 4); p[0] = 1; WmiMandar(&o, 0x5006); RadioEspera(&g_VdevParo, 3000); g_VdevVa = FALSE; }
    g_Cual = 0;
    Log("PUNTO: cerrado");
}
static LONG PuntoAbrir(const ENCARGO *O)
{
    const UCHAR *p; ULONG n, na, dbm = 20; ORDEN o; ULONG *w; BOOLEAN ok; ENLACE *e = &g_EnT[1];
    if (!g_Lista || !g_Encendida) return MAL;
    DescubrirFin(0); BusquedaFin(0); BuscarParar();
    PuntoCerrar(7); Salirse();
    RtlZeroMemory(&g_Pto, sizeof(g_Pto)); RtlZeroMemory(g_Cli, sizeof(g_Cli)); RtlZeroMemory(e, sizeof(*e));
    p = WTlv(O->D, O->N, 0x3B, 0, &n); if (!p || !n || n > 32) return MAL;
    RtlCopyMemory(g_Pto.Ssid, p, n); g_Pto.SsidN = n; g_Pto.Baliza = 100; g_Pto.Dtim = 1; g_Pto.Viejas = TRUE;
    p = WTlv(O->D, O->N, 0xAB, 0, &n);
    if (p && n >= 8) { const ULONG b = L32(p), d = L32(p + 4); if (b >= 50 && b <= 1000) g_Pto.Baliza = b; if (d && d < 10) g_Pto.Dtim = d; if (n >= 10) g_Pto.Viejas = p[9] != 0; }
    g_Pto.Canal = PuntoCanal(O, p && n >= 12 && p[11]);
    if (!g_Pto.Canal) { Log("PUNTO: no hay canal de los que pide Windows"); return MAL; }
    p = WTlv(O->D, O->N, 0x3C, 0, &na); g_Pto.Segura = EnLista(p, na, 7);
    if (!g_Pto.Segura && !EnLista(p, na, 1)) { Log("PUNTO: seguridad que no tenemos (%u)", Primero(p, na)); return MAL; }
    g_Pto.Mhz = MhzDe(g_Pto.Canal);
    if (g_Pto.Canal >= 36 && g_Pto.Canal <= 48 && g_VhtCap) { g_Pto.Ancho = 80; g_Pto.Centro = 5210; g_Pto.Modo = 10; } else { g_Pto.Ancho = 20; g_Pto.Centro = g_Pto.Mhz; g_Pto.Modo = g_Pto.Canal <= 14 ? 5 : 4; }
    for (ULONG i = 0; i < ARRAYSIZE(g_Canales); i++) if (g_Canales[i].Mhz == g_Pto.Mhz) dbm = g_Canales[i].Dbm;
    e->Ancho = g_Pto.Ancho; e->Centro = g_Pto.Centro; e->Modo = g_Pto.Modo; e->Akm = g_Pto.Segura ? 2 : 0; e->Pareja = e->Grupo = g_Pto.Segura ? 4 : 0;
    Log("PUNTO: a abrir el grupo en el canal %u, %u MHz, %s%s (en casa, %u)", g_Pto.Canal, g_Pto.Ancho, g_Pto.Segura ? "WPA2" : "abierto", g_Pto.Viejas ? ", con aparatos antiguos" : "", g_ConectadoT[0] ? g_ApCanalT[0] : 0);
    if (g_SiestaVa) SiestaPoner(FALSE);
    if (!PapelAlta(TRUE)) return MAL;
    g_Cual = 1;
    o = Nueva(); w = Tlv(&o, 0x58, 72); w[0] = 1; w[2] = g_Pto.Baliza; w[3] = g_Pto.Dtim; w[5] = g_Pto.SsidN; RtlCopyMemory(w + 6, g_Pto.Ssid, g_Pto.SsidN);
    w = Tlv(&o, 0x50, 24); CanalPon(w, g_Pto.Mhz, g_Pto.Centro, g_Pto.Modo, 0x800 | (g_Pto.Modo >= 8 ? 0x1000 : 0), dbm); if (g_Pto.Centro > g_Pto.Mhz) w[3] |= 0x40;
    Tlv(&o, 0x12, 0);
    g_VdevEmpezo = FALSE; ok = WmiMandar(&o, 0x5003);
    if (ok) { g_VdevVa = TRUE; ok = RadioEspera(&g_VdevEmpezo, 5000) && !g_VdevMal; if (!ok) Log("WMI: el canal no arranca (%u)", g_VdevEmpezo ? g_VdevMal : 999); }
    ok = ok && VdevPon(3, g_Pto.Baliza) && VdevPon(0xD, g_Pto.Dtim) && VdevPon(7, 2) /* hueco corto */ && PdevPon(7, 0) && PlantillasPoner();
    if (ok) { o = Nueva(); w = Tlv(&o, 0x5C, 16); w[0] = 1; w[1] = 0; PonMac(w + 2, g_MacDos); ok = WmiMandar(&o, 0x5005); }
    if (ok) { TurnosPoner(NULL, 0); g_PtoVa = TRUE; }
    g_Cual = 0;
    if (!ok) { PuntoCerrar(7); return MAL; }
    CanalContar(g_Pto.Canal);
    Log("PUNTO: GRUPO ABIERTO");
    return 0;
}
static VOID PuntoEchar(const ENCARGO *O)        /* Windows echa a uno, o a todos */
{
    ULONG n; const UCHAR *p = WTlv(O->D, O->N, 0x36, 0, &n); const ULONG motivo = p && n >= 8 && L16(p + 6) && L16(p + 6) < 256 ? L16(p + 6) : 3;
    for (ULONG i = 0; i < N_CLI; i++) if (g_Cli[i].Usa && (!p || n < 6 || (p[0] & 1) || !memcmp(p, g_Cli[i].Dir, 6))) ClienteQuitar(&g_Cli[i], motivo, 7);
}
/* ---- paquetes ---- */
static BOOLEAN PuntoDatos(const UCHAR *D, ULONG N, ULONG Suma)          /* de un cliente, para Windows */
{
    UCHAR b[24]; const ULONG h = D[0] & 0x80 ? 26 : 24; CLIENTE *c = Cliente(D + 10);
    if (!c || !c->Aso || N < h + 8 || N > 2048 || (D[0] & 0x0C) != 0x08 || (D[0] & 0x40)) return FALSE;
    if (g_Pto.Segura && !c->Clave && (D[h + 6] != 0x88 || D[h + 7] != 0x8E)) return TRUE;      /* sin clave solo pasa el saludo */
    c->Cuando = g_Meneo = Ms();
    RtlCopyMemory(b, D, 24); b[0] &= 0x0F; b[1] &= ~0x40;
    if (RedMete(1, b, 24, D + h, N - h, Suma)) { g_Cuenta[1]++; g_Cuenta[5] += N; if (Suma & 2) g_Sumas++; } else g_Cuenta[3]++;
    return TRUE;
}
/* De Windows a un cliente, o a todos.  TRUE si ya esta (o no es para nadie); FALSE si no cabe ahora */
static BOOLEAN PuntoSale(UCHAR *B, ULONG N)
{
    UCHAR da[6], sa[6]; const UCHAR como = B[1] & 3; CLIENTE *c;
    /* la cabecera, como la manda un punto de acceso: destino, nosotros, origen.  Windows podria darla de otra forma */
    RtlCopyMemory(da, como == 1 ? B + 16 : B + 4, 6); RtlCopyMemory(sa, como == 2 ? B + 16 : B + 10, 6);
    { static ULONG dichos; if (dichos++ < 1) Log("PUNTO: Windows da los paquetes con la cabecera %02X%02X", B[0], B[1]); }
    B[1] = (UCHAR)((B[1] & ~0x43) | 2); RtlCopyMemory(B + 4, da, 6); RtlCopyMemory(B + 10, g_MacDos, 6); RtlCopyMemory(B + 16, sa, 6);
    if (da[0] & 1) { BOOLEAN hay = FALSE; for (ULONG i = 0; i < N_CLI; i++) if (g_Cli[i].Aso) hay = TRUE; if (!hay) return TRUE; if (!HttMandar(B, N, NULL, 0, 16, !g_Pto.Clave, FALSE)) return FALSE; }
    else { c = Cliente(da); if (!c || !c->Aso) { g_Cuenta[2]++; return TRUE; } if (!HttMandar(B, N, NULL, 0, Prioridad(B, N, c->Wmm), !c->Clave, FALSE)) return FALSE; }
    g_Cuenta[0]++; g_Cuenta[4] += N;
    return TRUE;
}
/* Una trama de gestion que es para nuestro punto de acceso, o para el aparato que escucha.  Solo se guarda */
static BOOLEAN PuntoLlega(const UCHAR *D, ULONG N, UCHAR Tipo, ULONG Canal)
{
    if (Tipo == 0x40) { if (g_PtoVa) Luego(T_SONDEO, D, N); else if (Canal == g_Escu.Canal && g_Escu.Va) Luego(T_ESCUCHA, D, N); return TRUE; }
    if (!g_PtoVa || memcmp(D + 4, g_MacDos, 6) || memcmp(D + 16, g_MacDos, 6) || Tipo == 0xD0) return FALSE;
    if (!(D[1] & 0x40)) Luego(T_PUNTO, D, N);
    return TRUE;
}
static VOID LuegoSaQuery(const UCHAR *D, ULONG N) { if (g_Mfp && D[32] == 8) Luego(T_SAQUERY, D, N); }
/* Una vez por vuelta: los que se han ido, y los que se quedaron a medias */
static VOID PuntoMirar(VOID)
{
    if (!g_PtoVa) return;
    for (ULONG i = 0; i < N_CLI; i++) {
        CLIENTE *c = &g_Cli[i];
        if (!c->Usa) continue;
        if (c->Fuera) ClienteQuitar(c, 0, 13);
        else if (!c->Aso && Ms() - c->Cuando > 8000) ClienteQuitar(c, 0, 13);
    }
}
/* Anadir o cambiar lo que se anuncia, con el grupo ya abierto */
static VOID PuntoAnunciar(const ENCARGO *O)
{
    const UCHAR *p, *q; ULONG n, k;
    if ((p = WTlv(O->D, O->N, 0x77, 0, &n)) != NULL && n >= 1) g_Anuncia.Cap = p[0];
    if ((p = WTlv(O->D, O->N, 0x8A, 0, &n)) != NULL) {
        q = WTlv(p, n, 0x98, 0, &k); if (q && k <= sizeof(g_Anuncia.Baliza)) { RtlCopyMemory(g_Anuncia.Baliza, q, k); g_Anuncia.BalizaN = k; }
        q = WTlv(p, n, 0x93, 0, &k); if (q && k <= sizeof(g_Anuncia.Resp)) { RtlCopyMemory(g_Anuncia.Resp, q, k); g_Anuncia.RespN = k; }
    }
    if (g_PtoVa) { g_Cual = 1; PlantillasPoner(); g_Cual = 0; }
}
