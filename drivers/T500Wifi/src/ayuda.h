/*
 * ayuda.h - T500Wifi: la ayuda para el receptor de satelites, que trae T500Gps de internet: la hora, la posicion aproximada y las orbitas de los proximos dias.  Lo incluye gps.h.
 * Las orbitas van en trozos de 1 KB; el siguiente no se manda hasta que el modem avisa de que tiene el anterior.  Solo van a la memoria del modem por su propio servicio: aqui no se escribe en la eMMC.
 */
#pragma once
static T500GPS_AYUDAS *volatile g_AyNueva[TA_CLASES];            /* las deja T500Gps desde su hilo; aqui se recogen */
static LONG64 g_AyHora; static struct { ULONG64 Lat, Lon; ULONG Duda; } g_AySitio; static T500GPS_AYUDAS *g_AyOrb;
static ULONG g_AyFalta, g_AyTrozo, g_AyTrozos, g_AyCabe, g_AyDesde, g_AyPuestas, g_AyMal; static USHORT g_AyOrden = 0x35; static BOOLEAN g_AyVa, g_AySeguir, g_AyOtra;

static VOID AyudaOye(const T500GPS_AYUDAS *D)
{
    T500GPS_AYUDAS *c;
    if (!D || D->Tam != sizeof(*D) || D->Clase >= TA_CLASES || D->N > 512 * 1024 || (D->Clase == TA_ORBITAS && (!D->N || !D->Orbitas))) return;
    c = (T500GPS_AYUDAS *)ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(*c) + D->N, ETIQ); if (!c) return;
    *c = *D; c->Orbitas = (UCHAR *)(c + 1); if (D->N) RtlCopyMemory(c + 1, D->Orbitas, D->N);
    c = (T500GPS_AYUDAS *)InterlockedExchangePointer((PVOID volatile *)&g_AyNueva[D->Clase], c);
    if (c) ExFreePoolWithTag(c, ETIQ);
    KeSetEvent(&g_Trabajo, 0, FALSE);
}
static VOID AyudaCoge(VOID)
{
    for (ULONG i = 0; i < TA_CLASES; i++) {
        T500GPS_AYUDAS *c;
        if (!g_AyNueva[i] || (i == TA_ORBITAS && g_AyVa)) continue;            /* a medias no se cambian */
        c = (T500GPS_AYUDAS *)InterlockedExchangePointer((PVOID volatile *)&g_AyNueva[i], NULL); if (!c) continue;
        g_AyFalta |= 1 << i;
        if (i == TA_ORBITAS) { if (g_AyOrb) ExFreePoolWithTag(g_AyOrb, ETIQ); g_AyOrb = c; g_AyMal = 0; continue; }
        if (i == TA_HORA) g_AyHora = c->Hora; else { g_AySitio.Lat = c->Lat; g_AySitio.Lon = c->Lon; g_AySitio.Duda = c->Duda ? c->Duda : 1; }
        ExFreePoolWithTag(c, ETIQ);
    }
}
static VOID AyudaOtraVez(VOID) { g_AyVa = g_AySeguir = FALSE; g_AyPuestas = 0; if (g_AyOrb) g_AyFalta |= 1 << TA_ORBITAS; if (g_AySitio.Duda) g_AyFalta |= 1 << TA_SITIO; }      /* el modem se ha caido: no se acuerda */
static VOID AyudaFuera(VOID)
{
    for (ULONG i = 0; i < TA_CLASES; i++) { T500GPS_AYUDAS *c = (T500GPS_AYUDAS *)InterlockedExchangePointer((PVOID volatile *)&g_AyNueva[i], NULL); if (c) ExFreePoolWithTag(c, ETIQ); }
    if (g_AyOrb) { ExFreePoolWithTag(g_AyOrb, ETIQ); g_AyOrb = NULL; }
    g_AyFalta = 0; g_AyHora = 0; g_AySitio.Duda = 0; g_AyVa = g_AySeguir = FALSE; g_AyPuestas = 0;
}
static ULONG AyFloat(ULONG V) { ULONG e = 150; if (!V) return 0; while (V >> 24) { V >>= 1; e++; } while (!(V >> 23)) { V <<= 1; e--; } return e << 23 | (V & 0x7FFFFF); }      /* entero -> float, en bits */
/* Cuanto fiarse.  Con las Wi-Fi de alrededor acierta; por la direccion de internet puede caer en otra ciudad, y con una duda falsa el receptor buscaria donde no es */
static ULONG AyDuda(ULONG M) { return M < 1000 ? max(M, 100) * 3 : M < 25000 ? M * 20 : 500000; }
static VOID AyudaSitio(VOID)
{
    UCHAR m[80]; ULONG o; const UCHAR conf = 68;
    g_AyFalta &= ~(1u << TA_SITIO);
    o = Pon(m, 7, 0x10, &g_AySitio.Lat, 8); o = Pon(m, o, 0x11, &g_AySitio.Lon, 8); o = Pon32(m, o, 0x12, AyFloat(AyDuda(g_AySitio.Duda))); o = Pon(m, o, 0x13, &conf, 1);
    o = Pon32(m, o, 0x1D, 3);                    /* sale de las redes Wi-Fi */
    GpsManda(g_Gps.Puerto, 0x39, m, o);
}
static VOID AyudaTrozo(VOID)
{
    static UCHAR m[1100]; const ULONG de = g_AyTrozo * g_AyCabe, n = min(g_AyCabe, g_AyOrb->N - de); USHORT k = (USHORT)g_AyTrozos; ULONG o;
    g_AySeguir = FALSE;
    o = Pon32(m, 7, 1, g_AyOrb->N); o = Pon(m, o, 2, &k, 2); k = (USHORT)(g_AyTrozo + 1); o = Pon(m, o, 3, &k, 2);
    m[o] = 4; m[o + 1] = (UCHAR)(n + 2); m[o + 2] = (UCHAR)((n + 2) >> 8); m[o + 3] = (UCHAR)n; m[o + 4] = (UCHAR)(n >> 8); RtlCopyMemory(m + o + 5, g_AyOrb->Orbitas + de, n); o += 5 + n;
    if (g_AyOrden == 0x35) o = Pon32(m, o, 0x10, 0);                            /* formato XTRA */
    GpsManda(g_Gps.Puerto, g_AyOrden, m, o);
}
/* Hay dos ordenes para lo mismo, segun la edad del modem: si no quiere una, la otra */
static VOID AyudaFallo(ULONG E)
{
    if (!g_AyVa) return;
    Log("GPS: el modem no quiere las orbitas: trozo %u de %u, orden %X, error %u", g_AyTrozo + 1, g_AyTrozos, g_AyOrden, E);
    g_AyVa = g_AySeguir = FALSE;
    if (++g_AyMal < 2) { g_AyOrden = g_AyOrden == 0x35 ? 0xA7 : 0x35; g_AyOtra = TRUE; }
}
static VOID AyudaSigue(const PAQ *P)             /* aviso: trozo recibido */
{
    ULONG e = 0;
    if (!g_AyVa) return;
    Campo32(P, 1, &e);
    if (e) { AyudaFallo(e); return; }
    if (++g_AyTrozo < g_AyTrozos) { g_AySeguir = TRUE; return; }
    g_AyVa = FALSE; g_AyMal = 0; g_AyPuestas = NoCero(Ms());
    Log("GPS: el modem ya tiene las orbitas: %u bytes en %u ms, orden %X", g_AyOrb->N, Ms() - g_AyDesde, g_AyOrden);
}
static VOID AyudaPideOrbitas(const PAQ *P)
{
    ULONG n, k = 0; const UCHAR *c = Campo(P, 1, &n); const UCHAR *s;
    if (c && n >= 8) { const ULONG t = L32(c + 4); g_AyCabe = t >= 64 && t < 1024 ? t : 1024; Log("GPS: pide las orbitas de los proximos dias: hasta %u bytes, en trozos de %u%s", L32(c), t, g_AyOrb ? "" : "; aun no las tenemos"); }
    else Log("GPS: pide las orbitas de los proximos dias%s", g_AyOrb ? "" : "; aun no las tenemos");
    if ((s = Campo(P, 0x10, &n)) != NULL && n) for (ULONG o = 1; k < s[0] && o < n && o + 1 + s[o] <= n; o += 1 + s[o], k++) { CHAR t[100]; const ULONG z = min(s[o], sizeof(t) - 1); RtlCopyMemory(t, s + o + 1, z); t[z] = 0; Log("GPS:   de %s", t); }
    if (g_AyOrb && !g_AyVa && (!g_AyPuestas || Ms() - g_AyPuestas > 600000)) g_AyFalta |= 1 << TA_ORBITAS;
    GpsAvisa(T500GPS_PIDE, NULL);                /* si estan viejas, T500Gps las renueva */
}
/* Con el receptor en marcha y sin nada a medias */
static VOID AyudaVuelta(VOID)
{
    if (g_AyVa) { if (g_AySeguir) AyudaTrozo(); else if (Ms() - g_Gps.Mando > 5000) AyudaFallo(98); return; }
    if (g_AyFalta & 1 << TA_HORA) { UCHAR m[64]; g_AyFalta &= ~(1u << TA_HORA); if (!g_Gps.Fijado) GpsManda(g_Gps.Puerto, 0x38, m, GpsPonHora(m)); return; }
    if (g_AyFalta & 1 << TA_SITIO) { if (g_Gps.Fijado) g_AyFalta &= ~(1u << TA_SITIO); else AyudaSitio(); return; }
    if (!(g_AyFalta & 1 << TA_ORBITAS) && !g_AyOtra) return;
    g_AyFalta &= ~(1u << TA_ORBITAS); g_AyOtra = FALSE;
    if (!g_AyOrb) return;
    if (!g_AyCabe) g_AyCabe = 1024;
    g_AyTrozo = 0; g_AyTrozos = (g_AyOrb->N + g_AyCabe - 1) / g_AyCabe; g_AyVa = TRUE; g_AyDesde = Ms();
    AyudaTrozo();
}
