/* seguridad.h - protecciones de la carga en Windows, las mismas que en la UEFI (CargaApagadaDxe).  Lo incluye pmic.c.
 *   Corte: con la batería por encima de 4,45 V, a 60 °C o más, o a -10 °C o menos, la carga se para (0x1042 bit 0) y vuelve
 *   al bajar 100 mV o alejarse 5 °C.  Es además de lo que lleva el chip.  Paradas: si la carga se para sola, primero se
 *   apaga y se enciende solo la carga; el USB-C se reconecta después y por debajo del 90 %.  Desde la sexta parada, 10 mV menos de
 *   tope cada tres, hasta 40 mV.  Parameters: CargaPausa (1 = cortada), Paradas (desde que se enchufó). */
#define SEG_V_CORTE  4450
#define SEG_T_ALTA   600
#define SEG_T_BAJA   (-100)
static BOOLEAN g_SegOk, g_Pausa, g_Espera;       /* g_Espera: casi llena, no se carga (ciclos.h) */
static ULONG   g_FvMenos, g_Paradas, g_Intento, g_ParadaMs;

/* El bit 0 de 0x1042 tiene que estar puesto cuando carga: si no, en esta tablet va al revés y no se toca */
static VOID SegInit(PMIC_STATE *p)
{
    UCHAR v = 0, cs = 0;
    g_SegOk = FALSE; g_Pausa = FALSE; g_Espera = FALSE;
    if (!SpmiRead(p, 0x1042, &v, 1) || !SpmiRead(p, 0x1006, &cs, 1)) return;
    cs &= 7;
    if (!(v & 1) && cs >= 1 && cs <= 5) { HxLog("CARGA: 1042=%02X y cargando: sin corte de seguridad propio", v); return; }
    g_SegOk = TRUE;
    g_Pausa = !(v & 1);                 /* Windows se cortó con la carga parada: ya volverá cuando se pueda */
}

static VOID SegMirar(PMIC_STATE *p, LONG Mv, LONG T)     /* cada vuelta del hilo.  T: décimas de grado, -9999 sin dato */
{
    static ULONG altas;
    BOOLEAN hay = T > -400 && T < 1000, mal;
    UCHAR v = 0;
    if (!g_SegOk) return;
    altas = Mv > SEG_V_CORTE ? altas + 1 : 0;
    if (g_Pausa) mal = Mv > SEG_V_CORTE - 100 || (hay && (T > SEG_T_ALTA - 50 || T < SEG_T_BAJA + 50));
    else mal = altas >= 4 || (hay && (T >= SEG_T_ALTA || T <= SEG_T_BAJA));
    if (mal == g_Pausa || !SpmiRead(p, 0x1042, &v, 1)) return;
    if (!SpmiWriteCarga(p, 0x1042, (UCHAR)(mal || g_Espera ? v & ~0x01 : v | 0x01))) return;
    g_Pausa = mal;
    HxLog("CARGA: %s (%ld mV, %ld decimas de grado)", mal ? "PARADA POR SEGURIDAD" : "vuelve tras el corte de seguridad", Mv, T);
    ParamSet(L"CargaPausa", mal, FALSE);
}

static VOID SegFin(PMIC_STATE *p)       /* el driver se va: manda el chip */
{
    UCHAR v = 0;
    if ((g_Pausa || g_Espera) && SpmiRead(p, 0x1042, &v, 1)) (VOID)SpmiWriteCarga(p, 0x1042, (UCHAR)(v | 0x01));
    g_Pausa = FALSE; g_Espera = FALSE;
}

/* El vigilante del cargador.  El arranque de Samsung lo deja puesto (0x1651 = 62, 0x1653 = 8C): si nadie lo atiende en unos 2 minutos, el
 * PMI632 deja de cargar (0x1006 = 47).  Era la causa de las paradas (30-dic).  Se atiende cada 10 s y se deja puesto: si Windows
 * se cuelga, la carga se para sola. */
static VOID AtenderVigilante(PMIC_STATE *p, BOOLEAN Ya)
{
    static ULONGLONG ult; static BOOLEAN dicho;
    const ULONGLONG t = KeQueryInterruptTime();
    BOOLEAN ok;
    if (!Ya && t - ult < 10ULL * 10000000) return;
    ult = t;
    if (!p->MiscRw && Ya) p->MiscRw = MapCanal(p, 0x1643);
    ok = p->MiscRw && SpmiPet(p);
    if (!dicho || !ok) { static ULONG n; if (n++ < 5) HxLog("CARGA: vigilante del cargador %s", ok ? "atendido (cada 10 s)" : "SIN ATENDER: la carga se parara cada 2 minutos"); dicho = TRUE; }
}

static VOID CargaOtraVez(PMIC_STATE *p)
{
    UCHAR v = 0;
    if (!g_SegOk || g_Pausa || g_Espera || !SpmiRead(p, 0x1042, &v, 1)) return;
    (VOID)SpmiWriteCarga(p, 0x1042, (UCHAR)(v & ~0x01));
    HxSleepMs(200);
    AtenderVigilante(p, TRUE);
    (VOID)SpmiWriteCarga(p, 0x1042, (UCHAR)(v | 0x01));
}

static VOID ParadaCero(VOID) { g_Intento = 0; g_ParadaMs = 0; g_Paradas = 0; g_FvMenos = 0; }      /* desenchufado */

/* Qué hacer.  0 nada; 1 apagar y encender la carga; 2 reconectar el USB-C; 3 rendirse y avisar; 4 acaba de pararse (apuntarlo) */
static ULONG ParadaMirar(BOOLEAN Parada, ULONG Pct, ULONG Ms)
{
    static const ULONG espera[6] = { 2000, 5000, 10000, 10000, 10000, 20000 };
    static BOOLEAN antes;
    BOOLEAN nueva = Parada && !antes;
    antes = Parada;
    if (!Parada) { g_Intento = 0; g_ParadaMs = 0; return 0; }
    if (nueva) {
        g_Paradas++;
        if (g_Paradas > 5 && g_Paradas % 3 == 0 && g_FvMenos < 4) g_FvMenos++;
        return 4;
    }
    g_ParadaMs += Ms;
    if (g_ParadaMs < espera[g_Intento < 6 ? g_Intento : 5]) return 0;
    g_ParadaMs = 0;
    if (g_Intento < 3 && g_SegOk) { g_Intento++; return 1; }
    if (g_Intento < 3) g_Intento = 3;
    if (Pct >= 95) return 0;                    /* casi llena: no se insiste ni se avisa */
    if (g_Intento < 6 && Pct < 90) { g_Intento++; return 2; }
    return 3;
}
