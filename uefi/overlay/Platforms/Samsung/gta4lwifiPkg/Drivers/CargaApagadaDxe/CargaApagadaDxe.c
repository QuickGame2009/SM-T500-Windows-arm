/** @file
  Carga con la tablet apagada (Galaxy Tab A7 SM-T500, SM6115).

  Con la tablet apagada, al enchufar el cargador el cargador de arranque de Samsung la enciende
  (modo de carga) y arranca la particion boot, que es esta UEFI.  Este driver mira en el PMIC por
  que se encendio y, si fue solo por el cable, en lugar de arrancar Windows muestra una pantalla
  de carga y espera:
    - boton de encendido mantenido 1 s  -> sigue el arranque de Windows;
    - pulsacion corta                   -> vuelve a mostrar la pantalla (se apaga a los 20 s);
    - cable desenchufado                -> se apaga la tablet.
  El chip de carga (PMI632) carga solo mientras tanto.

  Razon de encendido: PON del PM6125 (SID 0), PON_REASON1 en 0x08C0 (PON gen2):
    0x80 tecla de encendido, 0x40 cable (CBLPWR), 0x01 reinicio por hardware.
  Medido en la tablet (18-dic): boton 0x80, reinicio 0x01, cargador con la tablet apagada 0x40,
  reinicio con el cargador puesto 0x41.  Pantalla de carga si está el cable y no la tecla:
  (razon & 0xC0) == 0x40 (también al reiniciar con el cargador puesto, pedido el 18-dic).

  Lectura del PMIC por el arbitro SPMI v5 (observador del EE 0), como el driver T500Pmic de Windows.
**/
#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/IoLib.h>
#include <Library/DebugLib.h>
#include <Library/PrintLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/TimerLib.h>
#include <Library/BaseLib.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/BlockIo.h>

#define SPMI_CORE      0x01C40000UL
#define SPMI_CORE_LEN  0x1100
#define SPMI_CNFG      0x01C0A000UL
#define SPMI_OBS       0x03E00000UL     /* observador del EE 0 */
#define ARB_VERSION    0x0000
#define ARB_APID_MAP(n) (0x900 + 4 * (n))
#define ARB_OWNER(n)    (0x700 + 4 * (n))
#define ARB_MAX_APID   ((SPMI_CORE_LEN - 0x900) / 4)
#define OBS_CMD        0x00
#define OBS_STATUS     0x08
#define OBS_RDATA0     0x18
#define OP_EXT_READL   1u

/* Periféricos que se usan: SID 0 PON (0x08), SID 2 CHGR (0x10), USBIN (0x13), QG (0x48), DCDC (0x11) y,
   opcional, TYPEC (0x15) para la carga rápida. */
typedef struct { UINT8 Sid; UINT8 Periph; UINT16 Apid; } PERIF;
STATIC PERIF mPerif[] = { { 0, 0x08, 0xFFFF }, { 2, 0x10, 0xFFFF }, { 2, 0x13, 0xFFFF }, { 2, 0x48, 0xFFFF }, { 2, 0x11, 0xFFFF },
                          { 2, 0x15, 0xFFFF }, { 2, 0x16, 0xFFFF }, { 2, 0x31, 0xFFFF }, { 2, 0x12, 0xFFFF } };
#define N_OBLIG 5   /* los 5 primeros son imprescindibles */
#define P_PON   0
#define P_CHGR  1
#define P_USBIN 2
#define P_QG    3
#define P_DCDC  4
#define P_TYPEC 5
#define P_MISC  6
#define P_ADC   7
#define P_BATIF 8

STATIC BOOLEAN mHecho;

STATIC
BOOLEAN
BuscarApids (VOID)
{
  UINT32  Ver = MmioRead32 (SPMI_CORE + ARB_VERSION);
  if (Ver < 0x50000000 || Ver >= 0x60000000) {
    return FALSE;
  }
  for (UINT32 n = 0; n < ARB_MAX_APID; n++) {
    UINT32 Reg = MmioRead32 (SPMI_CORE + ARB_APID_MAP (n));
    if (Reg == 0) {
      continue;
    }
    UINT32 Ppid  = (Reg >> 8) & 0xFFF;
    UINT32 Owner = MmioRead32 (SPMI_CNFG + ARB_OWNER (n)) & 7;
    for (UINTN i = 0; i < ARRAY_SIZE (mPerif); i++) {
      if ((Ppid & 0xFF) != mPerif[i].Periph || (Ppid >> 8) != mPerif[i].Sid) {
        continue;
      }
      if (mPerif[i].Apid == 0xFFFF || Owner == 0) {
        mPerif[i].Apid = (UINT16)n;
      }
    }
  }
  for (UINTN i = 0; i < N_OBLIG; i++) {
    if (mPerif[i].Apid == 0xFFFF) {
      return FALSE;
    }
  }
  return TRUE;
}

/* Lee Len (1..4) bytes del periférico P a partir del registro Reg (0x00-0xFF). */
STATIC
BOOLEAN
SpmiLeer (UINTN P, UINT8 Reg, UINT8 *Buf, UINTN Len)
{
  UINTN   Off = SPMI_OBS + 0x80 * (UINTN)mPerif[P].Apid;
  UINT32  St  = 0;

  MmioWrite32 (Off + OBS_CMD, (OP_EXT_READL << 27) | ((UINT32)Reg << 4) | ((UINT32)(Len - 1) & 7));
  for (UINTN t = 0; t < 1000; t++) {
    St = MmioRead32 (Off + OBS_STATUS);
    if (St & 1) {
      break;
    }
    gBS->Stall (1);
  }
  if (!(St & 1) || (St & 0xE)) {
    return FALSE;
  }
  UINT32 D = MmioRead32 (Off + OBS_RDATA0);
  for (UINTN k = 0; k < Len; k++) {
    Buf[k] = (UINT8)(D >> (8 * k));
  }
  return TRUE;
}

STATIC
UINT8
Leer1 (UINTN P, UINT8 Reg, UINT8 Defecto)
{
  UINT8 v;
  return SpmiLeer (P, Reg, &v, 1) ? v : Defecto;
}


/* ---------- Por que se reiniciaba al rato de cargar (29-dic) ----------
   Diagnostico en la pantalla: motivos de encendido y apagado del PM6125 (PON gen2: C0 encendido, C2 reinicio en
   caliente, C5 apagado, C7 clase de apagado, C8-C9 fallo, CA S3, CB por software), su vigilante (54-57) y el del
   procesador (APSS WDT, 0x0F017000), que se para mientras se carga: aqui nadie lo atiende. */
#define WDT_EN   0x0F017008UL
#define WDT_STS  0x0F01700CUL
STATIC UINT8   mMotivo[12], mPmicWd[4];
STATIC UINT32  mWdtEn, mWdtSts;

STATIC
VOID
VigilanteFuera (VOID)
{
  for (UINTN i = 0; i < 12; i += 4) {
    (VOID)SpmiLeer (P_PON, (UINT8)(0xC0 + i), mMotivo + i, 4);
  }
  (VOID)SpmiLeer (P_PON, 0x54, mPmicWd, 4);
  mWdtEn  = MmioRead32 (WDT_EN);
  mWdtSts = MmioRead32 (WDT_STS);
  if (mWdtEn & 1) {
    MmioWrite32 (WDT_EN, mWdtEn & ~1u);
  }
}

STATIC
VOID
VigilanteComoEstaba (VOID)
{
  if (mWdtEn & 1) {
    MmioWrite32 (WDT_EN - 4, 1);       /* RST: empezar la cuenta de cero */
    MmioWrite32 (WDT_EN, mWdtEn);
  }
}

/* Esperar con el procesador parado (WFI) en vez de dar vueltas: calienta y gasta menos.  Solo si llegan las
   interrupciones del temporizador de la UEFI, que son las que lo despiertan; si no, la espera de siempre. */
STATIC volatile UINT32  mLatidos;
STATIC BOOLEAN          mPuedeParar;

STATIC VOID EFIAPI Latido (IN EFI_EVENT Event, IN VOID *Context) { mLatidos++; }

STATIC
VOID
PrepararEspera (VOID)
{
  EFI_EVENT  Ev;
  if (EFI_ERROR (gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_NOTIFY, Latido, NULL, &Ev))) {
    return;
  }
  if (!EFI_ERROR (gBS->SetTimer (Ev, TimerPeriodic, 100000))) {       /* 10 ms */
    gBS->Stall (200 * 1000);
    mPuedeParar = mLatidos >= 5;
  }
  gBS->CloseEvent (Ev);
}

STATIC
VOID
Esperar100ms (VOID)
{
  if (!mPuedeParar) {
    gBS->Stall (100 * 1000);
    return;
  }
  UINT64  Hz = GetPerformanceCounterProperties (NULL, NULL);
  UINT64  T0 = GetPerformanceCounter ();
  while (GetPerformanceCounter () - T0 < Hz / 10) {
    __asm__ volatile ("dsb sy\n\twfi");
  }
}

/* ---------- Escritura en el PMIC y carga rápida (20-dic) ----------
   Canal de escritura del APID (0x01E00000 + 0x10000 * apid), solo si es del EE 0 (como T500Pmic). */
#define SPMI_CHNLS  0x01E00000UL
#define RW_CMD      0x00
#define RW_STATUS   0x08
#define RW_WDATA0   0x10

STATIC
BOOLEAN
SpmiEscribirN (UINTN P, UINT8 Reg, UINT32 Val, UINT32 Len)     /* Len 1 o 2; el primer byte es el bajo de Val */
{
  if (mPerif[P].Apid == 0xFFFF || (MmioRead32 (SPMI_CNFG + ARB_OWNER (mPerif[P].Apid)) & 7) != 0) {
    return FALSE;
  }
  UINTN   Ch = SPMI_CHNLS + 0x10000 * (UINTN)mPerif[P].Apid;
  UINT32  St = 0;
  MmioWrite32 (Ch + RW_WDATA0, Val);
  MmioWrite32 (Ch + RW_CMD, (0u << 27) | ((UINT32)Reg << 4) | (Len - 1));   /* OP_EXT_WRITEL */
  for (UINTN t = 0; t < 1000; t++) {
    St = MmioRead32 (Ch + RW_STATUS);
    if (St & 1) {
      break;
    }
    gBS->Stall (1);
  }
  return (St & 1) && !(St & 0xE);
}

STATIC BOOLEAN SpmiEscribir (UINTN P, UINT8 Reg, UINT8 Val) { return SpmiEscribirN (P, Reg, Val, 1); }

/* Tension que llega del cargador, en mV (0 = no se sabe): conversor del PMI632 (adc5-lite, 0x3100), canal 8, entre 16.
   El DT de la tablet: vadc@3100, usb_in_v_div_16, referencia de 1875 mV; fondo de escala 0x70E4. */
STATIC
UINTN
TensionEntrada (VOID)
{
  UINT8  D[2] = { 0 }, St = 0;
  if (mPerif[P_ADC].Apid == 0xFFFF || !SpmiEscribir (P_ADC, 0x42, 0x28) || !SpmiEscribir (P_ADC, 0x43, 0) ||
      !SpmiEscribir (P_ADC, 0x44, 0x08) || !SpmiEscribir (P_ADC, 0x45, 0) || !SpmiEscribir (P_ADC, 0x46, 0x80) ||
      !SpmiEscribir (P_ADC, 0x47, 0x80)) {
    return 0;
  }
  for (UINTN i = 0; i < 10; i++) {
    gBS->Stall (1000);
    if (SpmiLeer (P_ADC, 0x08, &St, 1) && (St & 0x03) == 0x01) {      /* acabada, y ninguna pendiente */
      if (!SpmiLeer (P_ADC, 0x50, D, 2)) {
        return 0;
      }
      UINTN  Mv = (UINTN)(D[0] | (D[1] << 8)) * 1875 * 16 / 0x70E4;
      return Mv < 16000 ? Mv : 0;
    }
  }
  return 0;
}

/* Lo mismo que hace T500Pmic en Windows, con los limites de Android para esta tablet (30-dic, pedido por el usuario):
     a 5 V, 1550 mA (1500 si el cargador anuncia 1,5 A por el Rp).
   Aqui NO se piden los 9 V de Quick Charge: probado el 30-dic, el cargador se perdia al cambiar y la tablet se apagaba.  Windows si.
   Limite de entrada = ICL (USBIN 0x70); carga de la bateria = FCC (CHGR 0x61), 2,5 A como mucho y menos segun la temperatura.
   El AICL del PMIC baja la corriente si el cargador no aguanta; JEITA y la regulación térmica del chip siguen activas.
   Antes de arrancar Windows se dejan los valores que había (T500Pmic hace lo suyo). */
#define ICL_5V   1550
#define FCC_MA   2500
STATIC BOOLEAN  mCrActivo;
STATIC UINT8    mCrFcc0 = 0xEE, mCrIcl0, mCrOpt0, mCrOvr0;
STATIC UINT32   mCrIclMa;
STATIC UINTN    mVin, mVinMin;        /* tension del cargador: ahora y la mas baja (mV) */

/* El vigilante del cargador.  El arranque de Samsung lo deja puesto (0x1651 = 62, 0x1653 = 8C): si nadie lo atiende en unos 2 minutos,
   el PMI632 deja de cargar (0x1006 = 47).  Era la causa de que la carga se parara cada dos minutos (30-dic; Android lo atiende, y en
   Linux para esta tablet vieron lo mismo).  Se atiende cada 10 s y se deja puesto: si esto se cuelga, la carga se para sola. */
STATIC
VOID
AtenderVigilante (VOID)
{
  (VOID)SpmiEscribir (P_MISC, 0x43, 0x01);                                  /* BARK_BITE_WDOG_PET */
}

STATIC
VOID
CargaRapida (VOID)
{
  if (mPerif[P_TYPEC].Apid == 0xFFFF) {
    return;
  }
  UINT8    Snk = Leer1 (P_TYPEC, 0x06, 0);       /* TYPE_C_SNK_STATUS: bit1 Rp 3 A, bit2 Rp 1,5 A */
  BOOLEAN  Qc  = (Leer1 (P_USBIN, 0x08, 0) & 0x60) != 0;
  UINT32   Icl = (Snk & 0x02) ? ICL_5V : (Snk & 0x04) ? 1500 : 0;
  if (Qc) {
    Icl = ICL_5V;
  }
  if (Icl == 0 || (mCrActivo && Icl == mCrIclMa)) {
    return;                                       /* cargador sin anuncio de corriente: se deja como está */
  }
  if (mCrFcc0 == 0xEE) {                          /* los valores originales se guardan solo la primera vez */
    UINT8  f;
    if (!SpmiLeer (P_CHGR, 0x61, &f, 1) || !SpmiLeer (P_USBIN, 0x70, &mCrIcl0, 1) ||
        !SpmiLeer (P_USBIN, 0x66, &mCrOpt0, 1) || !SpmiLeer (P_USBIN, 0x42, &mCrOvr0, 1)) {
      return;
    }
    mCrFcc0 = f;
  }
  if (!mCrActivo) {
    if (!SpmiEscribir (P_CHGR, 0x61, FCC_MA / 50)) {
      DEBUG ((DEBUG_WARN, "CargaApagada: sin permiso de escritura en el PMIC; carga normal\n"));
      return;
    }
    mCrActivo = TRUE;
  }
  mCrIclMa = Icl;
  (VOID)SpmiEscribir (P_USBIN, 0x70, (UINT8)(Icl / 50));
  (VOID)SpmiEscribir (P_USBIN, 0x66, (UINT8)((mCrOpt0 & ~0x03) | 0x01));   /* modo HC */
  (VOID)SpmiEscribir (P_USBIN, 0x42, 0x01);                                  /* ICL override */
  DEBUG ((DEBUG_WARN, "CargaApagada: ICL %u mA, FCC %u mA (antes FCC %02x ICL %02x)\n", Icl, FCC_MA, mCrFcc0, mCrIcl0));
}

STATIC
VOID
CargaRapidaFin (VOID)
{
  if (!mCrActivo) {
    return;
  }
  (VOID)SpmiEscribir (P_USBIN, 0x42, mCrOvr0);
  (VOID)SpmiEscribir (P_USBIN, 0x70, mCrIcl0);
  (VOID)SpmiEscribir (P_USBIN, 0x66, mCrOpt0);
  (VOID)SpmiEscribir (P_CHGR, 0x61, mCrFcc0);
  mCrActivo = FALSE;
}

/* Las mismas zonas que T500Pmic (CargaCuidar): con frio o calor, menos corriente y menos tension.  Decimas de grado */
STATIC CONST struct { INT16 Desde; UINT16 FccMa, FvMv; } mZonas[] = {
  { -400, 100, 4100 }, { 0, 1000, 4100 }, { 100, 1500, 4400 }, { 120, 3000, 4400 },
  { 420, 1500, 4400 }, { 450, 1000, 4100 }, { 500, 500, 4100 }, { 550, 100, 4100 }
};
#define ZONA_NORMAL    3
#define ZONA_SIN_DATO  100
STATIC UINTN    mZona = ZONA_SIN_DATO;
STATIC UINT8    mFccSinRapida = 0xEE;
STATIC BOOLEAN  mLimiteTemp;          /* tension rebajada a proposito: si se para, es normal */
STATIC UINT8    mFvBase;              /* 0x70 de la tension maxima normal; 0 = no se toca */
STATIC UINT8    mFvMenos;             /* pasos de 10 mV que se han quitado por pararse tanto (hasta 4: 4,36 V) */
STATIC BOOLEAN  mPausa;               /* corte de seguridad */
STATIC BOOLEAN  mEspera, mHechaC;     /* casi llena: no se carga; ha terminado de verdad: se ensena 100 % */
STATIC UINTN    mLleno = 92;          /* % del medidor cuando ya no se carga mas; se ensena como 100 % */
#define V_CORTE     4450              /* mV, dos medidas seguidas */
#define T_CORTE_ALTA  600             /* decimas de grado; se vuelve 5 grados despues */
#define T_CORTE_BAJA  (-100)

/* Corte de seguridad, ademas del que lleva el chip: bateria con demasiada tension, muy caliente o helada */
STATIC
VOID
Seguridad (UINTN mV, INTN t)
{
  STATIC UINTN  Altas;
  BOOLEAN       Hay = t > -400 && t < 1000, Mal;
  UINT8         v;
  Altas = mV > V_CORTE ? Altas + 1 : 0;
  if (mPausa) {
    Mal = mV > V_CORTE - 100 || (Hay && (t > T_CORTE_ALTA - 50 || t < T_CORTE_BAJA + 50));
  } else {
    Mal = Altas >= 2 || (Hay && (t >= T_CORTE_ALTA || t <= T_CORTE_BAJA));
  }
  if (Mal == mPausa || !SpmiLeer (P_CHGR, 0x42, &v, 1)) {
    return;
  }
  if (SpmiEscribir (P_CHGR, 0x42, (UINT8)(Mal || mEspera ? v & ~0x01 : v | 0x01))) {
    mPausa = Mal;
  }
}

/* ---- Como Android (31-dic): final de la carga y tope segun los ciclos ----
   La carga termina al bajar de 300 mA (Android, 150): CHGR 0x67-0x68, 16 bits, primero el alto, mA * 32767 / 5000, negativo al cargar.
   El tope baja con la edad de la bateria.  Los ciclos (por 100) los cuenta T500Pmic y los deja en \\T500-ciclos.txt de la ESP;
   sin ese fichero, el de 400 a 699 ciclos. */
STATIC CONST struct { UINT16 Desde; UINT8 Fv; } mTablaCiclos[] = { { 0, 80 }, { 300, 78 }, { 400, 76 }, { 700, 74 }, { 1000, 69 } };
#define FV_SIN_CICLOS  76
STATIC UINTN  mCiclos;                /* por 100; 0 = no se sabe */
STATIC UINT8  mFinAntes[5] = { 0xEE, 0xEE, 0xEE, 0xEE, 0xEE };   /* 0x67-0x6A y 0xC0 al empezar */

STATIC
VOID
FinDeCarga (VOID)
{
  if (!SpmiLeer (P_CHGR, 0x67, mFinAntes, 4)) {
    return;
  }
  mFinAntes[4] = Leer1 (P_CHGR, 0xC0, 0xEE);
  if (mFinAntes[0] != 0xF8 || mFinAntes[1] != 0x52) {
    (VOID)SpmiEscribirN (P_CHGR, 0x67, 0x52F8, 2);
  }
}

STATIC
UINT8
FvPorCiclos (UINTN Ciclos)            /* por 100 */
{
  UINT8  Fv = FV_SIN_CICLOS;
  if (Ciclos == 0) {
    return Fv;
  }
  for (UINTN i = 0; i < ARRAY_SIZE (mTablaCiclos); i++) {
    if (Ciclos / 100 >= mTablaCiclos[i].Desde) {
      Fv = mTablaCiclos[i].Fv;
    }
  }
  return Fv;
}

STATIC
UINTN
LeerNumero (CONST CHAR8 *L, UINTN Tam)      /* "ciclos 0056697" */
{
  UINTN  n = 0, i = 7, k = 0;
  if (Tam < 14 || CompareMem (L, "ciclos ", 7) != 0) {
    return 0;
  }
  for (; i < Tam && L[i] >= '0' && L[i] <= '9'; i++, k++) {
    n = n * 10 + (UINTN)(L[i] - '0');
  }
  return k == 7 && n <= 1000000 ? n : 0;
}

STATIC
UINTN
LlenoPorCiclos (UINT8 Fv) { return Fv >= 80 ? 98 : Fv >= 78 ? 95 : Fv >= 76 ? 92 : Fv >= 74 ? 90 : 85; }

STATIC
UINTN
LeerLleno (CONST CHAR8 *L, UINTN Tam)       /* despues de los ciclos: "lleno 092" */
{
  if (Tam < 25 || CompareMem (L + 16, "lleno ", 6) != 0) {
    return 0;
  }
  UINTN  n = 0;
  for (UINTN i = 22; i < 25; i++) {
    if (L[i] < '0' || L[i] > '9') {
      return 0;
    }
    n = n * 10 + (UINTN)(L[i] - '0');
  }
  return n >= 75 && n <= 100 ? n : 0;
}

STATIC UINTN Visto (UINTN Pct256) { return mHechaC ? 100 * 256 : MIN (Pct256 * 100 / mLleno, 100 * 256); }

STATIC
VOID
CargaBit (VOID)                       /* 0x1042 bit 0: cargar o no */
{
  UINT8  v;
  if (SpmiLeer (P_CHGR, 0x42, &v, 1)) {
    UINT8  q = (UINT8)(mPausa || mEspera ? v & ~0x01 : v | 0x01);
    if (q != v) {
      (VOID)SpmiEscribir (P_CHGR, 0x42, q);
    }
  }
}

STATIC
UINTN
ZonaDe (INTN t)
{
  UINTN  z = 0;
  for (UINTN i = 1; i < ARRAY_SIZE (mZonas); i++) {
    if (t >= mZonas[i].Desde) {
      z = i;
    }
  }
  return z;
}

STATIC
VOID
CuidarBateria (INTN t)                /* t = -9999: sin lectura */
{
  UINTN  z = ZONA_SIN_DATO, Fcc = 1500, Fv = 4400;
  UINT8  Base = mCrActivo ? FCC_MA / 50 : mCrFcc0, v;
  if (t > -400 && t < 1000) {
    z = ZonaDe (t);                   /* para volver hacia lo normal hay que pasarse 2 grados */
    if (mZona != ZONA_SIN_DATO && mZona > ZONA_NORMAL && z < mZona) {
      z = ZonaDe (t + 20); if (z > mZona) z = mZona;
    } else if (mZona < ZONA_NORMAL && z > mZona) {
      z = ZonaDe (t - 20); if (z < mZona) z = mZona;
    }
    Fcc = mZonas[z].FccMa; Fv = mZonas[z].FvMv;
  }
  mZona = z;
  mLimiteTemp = Fv < 4400;
  if (Base == 0xEE) {                 /* sin carga rapida: lo que habia, que se guarda al necesitarlo */
    if (!SpmiLeer (P_CHGR, 0x61, &Base, 1)) {
      return;
    }
    mFccSinRapida = mFccSinRapida == 0xEE ? Base : mFccSinRapida;
    Base = mFccSinRapida;
  }
  UINT8  Rf = (UINT8)MIN (Fcc / 50, Base);
  if (SpmiLeer (P_CHGR, 0x61, &v, 1) && v != Rf) {
    (VOID)SpmiEscribir (P_CHGR, 0x61, Rf);
  }
  UINT8  Rv = (UINT8)MIN ((Fv - 3600) / 10, (UINTN)(mFvBase - mFvMenos));
  if (mFvBase != 0 && SpmiLeer (P_CHGR, 0x70, &v, 1) && v != Rv) {
    (VOID)SpmiEscribir (P_CHGR, 0x70, Rv);
  }
}

STATIC
VOID
CuidarFin (VOID)                      /* antes de Windows: sin rebajas por temperatura (T500Pmic pone las suyas) */
{
  mPausa = mEspera = FALSE;
  CargaBit ();
  if (mFccSinRapida != 0xEE && mCrFcc0 == 0xEE) {
    (VOID)SpmiEscribir (P_CHGR, 0x61, mFccSinRapida);
  }
  if (mFvBase != 0) {
    (VOID)SpmiEscribir (P_CHGR, 0x70, mFvBase);
  }
}

/* ---------- Medidor de batería CW2017 (I2C 0x63) por I2C por software en GPIO6 (SDA) / GPIO7 (SCL) ----------
 * Igual que T500Pmic (i2cbb.c): drenador abierto, bajo = OE=1 con salida 0, alto = OE=0 (pull-ups de la placa).
 * Al terminar se dejan los dos pines como estaban. */
#define TLMM_BASE     0x00500000UL
#define TLMM_CTL(n)   (TLMM_BASE + 0x1000UL * (n))
#define TLMM_IO(n)    (TLMM_BASE + 0x1000UL * (n) + 4)
#define CTL_OE        (1u << 9)
#define CTL_LIBRES    (~((0xFu << 2) | CTL_OE | 0x3u | (0x7u << 6)))   /* sin función, OE, pull ni fuerza */
#define SDA 6
#define SCL 7
STATIC UINT32 mCtl[2], mCtlOrig[2];

STATIC VOID Bajo (UINTN Pin) { MmioWrite32 (TLMM_CTL (Pin), mCtl[Pin - SDA] | CTL_OE); }
STATIC VOID Suelto (UINTN Pin) { MmioWrite32 (TLMM_CTL (Pin), mCtl[Pin - SDA]); }
STATIC UINT32 Nivel (UINTN Pin) { return MmioRead32 (TLMM_IO (Pin)) & 1; }
STATIC VOID Espera (VOID) { gBS->Stall (5); }

STATIC BOOLEAN SclAlto (VOID)
{
  Suelto (SCL);
  for (UINTN t = 0; t < 1000; t++) {
    if (Nivel (SCL)) {
      return TRUE;
    }
    gBS->Stall (1);
  }
  return FALSE;
}
STATIC BOOLEAN Inicio (VOID) { Suelto (SDA); if (!SclAlto ()) return FALSE; Espera (); Bajo (SDA); Espera (); Bajo (SCL); Espera (); return TRUE; }
STATIC VOID Fin (VOID) { Bajo (SDA); Espera (); SclAlto (); Espera (); Suelto (SDA); Espera (); }
STATIC BOOLEAN Escribir (UINT8 v)
{
  for (INTN i = 7; i >= 0; i--) {
    if (v & (1 << i)) Suelto (SDA); else Bajo (SDA);
    Espera (); if (!SclAlto ()) return FALSE; Espera (); Bajo (SCL);
  }
  Suelto (SDA); Espera ();
  if (!SclAlto ()) return FALSE;
  BOOLEAN Ack = Nivel (SDA) == 0;
  Espera (); Bajo (SCL); Espera ();
  return Ack;
}
STATIC UINT8 Leer (BOOLEAN Ack)
{
  UINT8 v = 0;
  Suelto (SDA);
  for (INTN i = 7; i >= 0; i--) {
    Espera (); SclAlto ();
    if (Nivel (SDA)) v |= (UINT8)(1 << i);
    Espera (); Bajo (SCL);
  }
  if (Ack) Bajo (SDA); else Suelto (SDA);
  Espera (); SclAlto (); Espera (); Bajo (SCL); Suelto (SDA); Espera ();
  return v;
}

/* Lee Len registros del CW2017 desde Reg.  Configura y devuelve los pines como estaban. */
STATIC BOOLEAN CwLeer (UINT8 Reg, UINT8 *Buf, UINTN Len)
{
  BOOLEAN Ok = FALSE;
  for (UINTN i = 0; i < 2; i++) {
    mCtlOrig[i] = MmioRead32 (TLMM_CTL (SDA + i));
    if (((mCtlOrig[i] & (0xFu << 2)) == 0) && (mCtlOrig[i] & CTL_OE)) {
      return FALSE;     /* el pin es una salida GPIO de otra cosa: no se toca */
    }
    mCtl[i] = mCtlOrig[i] & CTL_LIBRES;
  }
  for (UINTN i = 0; i < 2; i++) {
    MmioWrite32 (TLMM_IO (SDA + i), 0);
    MmioWrite32 (TLMM_CTL (SDA + i), mCtl[i]);
  }
  for (UINTN k = 0; k < 9 && !Nivel (SDA); k++) {   /* recuperar el bus */
    Bajo (SCL); Espera (); SclAlto (); Espera ();
  }
  Fin ();
  if (Inicio () && Escribir (0x63 << 1) && Escribir (Reg) && Inicio () && Escribir ((0x63 << 1) | 1)) {
    for (UINTN i = 0; i < Len; i++) {
      Buf[i] = Leer (i + 1 < Len);
    }
    Ok = TRUE;
  }
  Fin ();
  for (UINTN i = 0; i < 2; i++) {
    MmioWrite32 (TLMM_CTL (SDA + i), mCtlOrig[i]);
  }
  return Ok;
}

/* % (en 1/256), mV y temperatura (décimas de °C) del CW2017, como CwSample de T500Pmic.
 * FALSE si no contesta o no está en modo normal. */
STATIC BOOLEAN CwMedir (UINTN *Pct256, UINTN *mV, INTN *TempDc)
{
  UINT8 b[7] = { 0 };
  if (!CwLeer (0x02, b, 7)) {     /* 0x02 VCELL (2), 0x04 SOC (2), 0x06 TEMP, 0x07, 0x08 MODO */
    return FALSE;
  }
  *mV     = (((UINTN)b[0] << 8) | b[1]) * 5 / 16;
  *Pct256 = ((UINTN)b[2] << 8) | b[3];
  if (*Pct256 > 100 * 256) {
    *Pct256 = 100 * 256;
  }
  *TempDc = (INTN)b[4] * 10 / 2 - 400;
  return b[6] == 0x00 && b[2] <= 100 && *mV > 2500 && *mV < 4600;
}

/* % aproximado por tensión (la misma tabla que T500Pmic; cargando marca algo de más). */
STATIC
UINTN
PorTension (UINTN mV)
{
  STATIC CONST UINT16 Ocv[] = { 3400, 3600, 3700, 3750, 3800, 3850, 3900, 3950, 4000, 4100, 4200, 4300, 4350 };
  STATIC CONST UINT8  Pct[] = {    0,    3,    8,   20,   33,   45,   55,   62,   69,   81,   91,   98,  100 };
  if (mV <= Ocv[0]) {
    return 0;
  }
  for (UINTN i = 1; i < ARRAY_SIZE (Ocv); i++) {
    if (mV < Ocv[i]) {
      return Pct[i - 1] + (mV - Ocv[i - 1]) * (Pct[i] - Pct[i - 1]) / (Ocv[i] - Ocv[i - 1]);
    }
  }
  return 100;
}

/* ---------- Cargador puesto pero sin cargar ----------
   El PMI632 pasaba a "desactivada" (1006 = 47) con el cargador puesto: era su vigilante (AtenderVigilante).  Por si aun pasa:
   Hasta el 29-dic se apagaba el Type-C 0,5 s y se dejaba en "solo recibir" (0x1544 = 02), el modo que pone el cargador de arranque:
   asi no volvia a ver el cargador y a los 35 s la tablet se apagaba (y el cable la encendia otra vez).  Ahora:
   1) apagar y encender solo la carga (0x1042 bit 0), hasta 3 veces;  2) reconectar el Type-C, dejandolo en 0x00 como T500Pmic en
   Windows, donde vuelve, hasta 3 veces;  3) si sigue igual, aviso en pantalla hasta desenchufar.  Con el 90 % o mas no se
   toca el conector. */
STATIC UINTN    mSinCargaN, mSinCargaIntento, mParadas, mBlandos;
STATIC BOOLEAN  mLlena, mAlta;  /* 95 % o mas; 90 % o mas (lo pone Medir) */
STATIC UINT8    mSinCargaAviso; /* 1 = sigue sin cargar, 2 = con aviso de humedad */
STATIC UINT8    mParadaEstado[8];     /* al pararse: 1007 100D 1010 (CHGR), 1210 (BATIF), 1310 (USBIN), 1107 110A 1110 (DCDC) */
STATIC UINTN    mParadaVin;           /* y la tension del cargador en ese momento */

STATIC
VOID
Reconectar (VOID)
{
  UINT8 Wp = 0;
  if (SpmiLeer (P_TYPEC, 0x72, &Wp, 1) && (Wp & 0x10)) {
    (VOID)SpmiEscribir (P_TYPEC, 0x72, (UINT8)(Wp & ~0x10));
  }
  (VOID)SpmiEscribir (P_TYPEC, 0x44, 0x01);                 /* TYPEC_DISABLE_CMD */
  gBS->Stall (500 * 1000);
  (VOID)SpmiEscribir (P_TYPEC, 0x44, 0x00);
}

STATIC
VOID
CargaOtraVez (VOID)
{
  UINT8 v;
  if (!SpmiLeer (P_CHGR, 0x42, &v, 1)) {
    return;
  }
  (VOID)SpmiEscribir (P_CHGR, 0x42, (UINT8)(v & ~0x01));
  gBS->Stall (200 * 1000);
  AtenderVigilante ();
  (VOID)SpmiEscribir (P_CHGR, 0x42, (UINT8)(v | 0x01));      /* encendida, aunque Windows la dejara parada por seguridad */
}

/* Cada 5 s.  Casi llena (menos de 3 puntos por debajo de su maximo) o terminada: no se carga, y la tablet va con el cargador; vuelve al bajar
   3 puntos.  Si termino a 4,10 V por frio o calor, vuelve a cargar cuando se pasa.  Igual que ciclos.h de T500Pmic. */
#define ESP_BAJA  3
STATIC
VOID
EsperaMirar (UINT8 Estado, UINTN Pct256)
{
  STATIC BOOLEAN  Dentro, PorLimite;
  STATIC UINTN    Ref;
  UINTN           Pct = (Pct256 + 128) / 256;
  if (!Dentro) {
    Dentro = TRUE;
    mEspera = Pct + ESP_BAJA > mLleno;
    Ref = mLleno;
    CargaBit ();                      /* tambien la enciende, si algo la habia dejado apagada */
    return;
  }
  if (mEspera) {
    if (Pct + ESP_BAJA <= Ref) {
      mEspera = mHechaC = FALSE;
      CargaBit ();
      gBS->Stall (1000 * 1000);       /* que el estado cambie antes de volver a mirarlo */
    }
    return;
  }
  if (Estado != 5 || mPausa) {
    return;
  }
  if (mLimiteTemp) {
    PorLimite = TRUE;
    return;
  }
  if (PorLimite) {
    PorLimite = FALSE;
    CargaOtraVez ();
    return;
  }
  Ref = MIN (Pct, mLleno);
  mHechaC = Pct + 8 >= mLleno;
  mEspera = TRUE;
  CargaBit ();
}

/* Cada 100 ms.  0 = nada; 1 = ha apagado y encendido la carga; 2 = ha reconectado (el cable desaparece un momento) */
STATIC
UINTN
VigilarCarga (BOOLEAN Cable)
{
  STATIC CONST UINTN Espera[6] = { 20, 50, 100, 100, 100, 200 };   /* decimas de segundo */
  STATIC UINTN       Descon;
  STATIC BOOLEAN     Antes;
  if (mPerif[P_TYPEC].Apid == 0xFFFF) {
    return 0;
  }
  UINT8   Cs     = Leer1 (P_CHGR, 0x06, 4) & 7;
  BOOLEAN Parada = Cable && !mEspera && (Cs == 0 || Cs == 7);
  if (Parada && !Antes) {
    mParadas++;
    mParadaEstado[0] = Leer1 (P_CHGR, 0x07, 0xEE);  mParadaEstado[1] = Leer1 (P_CHGR, 0x0D, 0xEE);
    mParadaEstado[2] = Leer1 (P_CHGR, 0x10, 0xEE);  mParadaEstado[3] = mPerif[P_BATIF].Apid == 0xFFFF ? 0xEE : Leer1 (P_BATIF, 0x10, 0xEE);
    mParadaEstado[4] = Leer1 (P_USBIN, 0x10, 0xEE); mParadaEstado[5] = Leer1 (P_DCDC, 0x07, 0xEE);
    mParadaEstado[6] = Leer1 (P_DCDC, 0x0A, 0xEE);  mParadaEstado[7] = Leer1 (P_DCDC, 0x10, 0xEE);
    mParadaVin       = TensionEntrada ();
    if (mParadas > 5 && mParadas % 3 == 0 && mFvMenos < 4) {       /* se para mucho: puede ser el tope de la bateria.  10 mV menos */
      mFvMenos++;
    }
  }
  Antes  = Parada;
  Descon = Cable ? 0 : Descon + 1;
  if (Descon >= 200) {                        /* desenchufado de verdad: empezar de cero */
    mSinCargaIntento = 0; mSinCargaAviso = 0; mSinCargaN = 0;
  }
  if (!Parada || mLlena || mLimiteTemp || mPausa) {                    /* con la bateria llena es normal que no cargue */
    STATIC UINTN Bien;
    Bien = Parada ? 0 : Bien + 1;
    if (Bien >= 600 && !mSinCargaAviso) {     /* un minuto cargando: los intentos, a cero */
      mSinCargaIntento = 0;
    }
    mSinCargaN = 0;
    return 0;
  }
  if (mSinCargaAviso || ++mSinCargaN < Espera[mSinCargaIntento < 6 ? mSinCargaIntento : 5]) {
    return 0;
  }
  mSinCargaN = 0;
  if (mSinCargaIntento < 3) {
    mSinCargaIntento++;
    mBlandos++;
    CargaOtraVez ();
    return 1;
  }
  if (mSinCargaIntento < 6 && !mAlta) {
    mSinCargaIntento++;
    Reconectar ();
    mCrActivo = FALSE;          /* volver a poner la carga rapida (los originales ya estan guardados) */
    return 2;
  }
  mSinCargaAviso = (Leer1 (P_TYPEC, 0x0B, 0) & 0x80) ? 2 : 1;
  return 0;
}

/* ---------- Medidas de la carga (cada 5 s, también con la pantalla en negro) ---------- */
#define CAPACIDAD_MAH  7040
typedef struct {
  BOOLEAN  Ok, DelMedidor;
  UINTN    Pct256, mV;
  INTN     TempDc, mA;        /* mA > 0 = entra en la batería */
  UINTN    IclmA;             /* límite de corriente de entrada del cargador */
  UINT8    Estado, Apsd;
  UINTN    T0, Pct0;          /* primera muestra para la velocidad de carga (décimas de s, %/256) */
  UINTN    T;                 /* décimas de segundo desde que salió la pantalla */
} MEDIDA;
STATIC MEDIDA mM;

STATIC
VOID
Medir (UINTN Tick)
{
  UINT8 V[4] = { 0 };
  mM.T = Tick;
  mM.DelMedidor = CwMedir (&mM.Pct256, &mM.mV, &mM.TempDc);
  if (SpmiLeer (P_QG, 0xC0, V, 4)) {      /* QG: tensión (194,637 uV) y corriente (152,588 uA, > 0 = descarga) */
    INT16 Ir = (INT16)(V[2] | (V[3] << 8));
    mM.mA = -(INTN)(((INT64)Ir * 152588LL) / 1000000LL);
    if (!mM.DelMedidor) {
      mM.mV     = (UINTN)(((UINT64)(V[0] | (V[1] << 8)) * 194637ULL) / 1000000ULL);
      mM.Pct256 = PorTension (mM.mV) * 256;
      mM.TempDc = -9999;
    }
  }
  mM.Ok     = mM.mV > 2500 && mM.mV < 4600;
  mM.Estado = Leer1 (P_CHGR, 0x06, 0xFF) & 7;          /* BATTERY_CHARGER_STATUS_1 */
  mM.Apsd   = Leer1 (P_USBIN, 0x08, 0);                /* APSD_RESULT_STATUS */
  mM.IclmA  = (UINTN)Leer1 (P_DCDC, 0x07, 0) * 50;     /* ICL_STATUS, 50 mA por paso */
  mVin = TensionEntrada ();
  if (mVin > 3000 && (mVinMin == 0 || mVin < mVinMin)) {
    mVinMin = mVin;
  }
  mLlena = mM.Ok && Visto (mM.Pct256) >= 95 * 256;
  mAlta  = mM.Ok && Visto (mM.Pct256) >= 90 * 256;
  if (mM.Ok && mM.DelMedidor && mM.T0 == 0) {
    mM.T0 = Tick; mM.Pct0 = mM.Pct256;
  }
}

/* ---------- Registro en la particion de arranque (29-dic) ----------
   \\T500-carga.txt en la ESP: 32 lineas de 128 letras, una por cada vez que se carga con la tablet apagada.  La de ahora se
   vuelve a escribir en su sitio cada minuto y cuando pasa algo, asi que si la tablet se apaga sola queda como iba.  La linea
   de la vez anterior sale en la pantalla.  Solo se usa la particion que tiene el arranque de Windows. */
#define REG_LARGO   128
#define REG_LINEAS  32
STATIC EFI_FILE_PROTOCOL  *mReg;
STATIC UINTN               mRegLinea, mRegNumero;
STATIC CHAR8               mAntes[REG_LARGO + 1];
STATIC UINTN               mCortes, mCorteMax, mCorteAhora, mReconexiones;   /* veces sin cable, la mas larga y la de ahora (decimas) */
STATIC UINT8               mCorteEstado[4];                                  /* al empezar el ultimo corte: 1310, 1308, 150B, 1006 */

STATIC
EFI_FILE_PROTOCOL *
BuscarFichero (CONST CHAR16 *Nombre, UINT64 Modo)
{
  EFI_HANDLE  *H = NULL;
  UINTN       N  = 0;
  EFI_FILE_PROTOCOL  *Bien = NULL;
  if (EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &N, &H))) {
    return NULL;
  }
  for (UINTN i = 0; i < N && Bien == NULL; i++) {
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
    EFI_FILE_PROTOCOL                *Raiz, *F;
    if (EFI_ERROR (gBS->HandleProtocol (H[i], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs)) || EFI_ERROR (Fs->OpenVolume (Fs, &Raiz))) {
      continue;
    }
    if (!EFI_ERROR (Raiz->Open (Raiz, &F, L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi", EFI_FILE_MODE_READ, 0))) {
      F->Close (F);
      if (EFI_ERROR (Raiz->Open (Raiz, &Bien, (CHAR16 *)Nombre, Modo, 0))) {
        Bien = NULL;
      }
    }
    Raiz->Close (Raiz);
  }
  gBS->FreePool (H);
  return Bien;
}

STATIC EFI_FILE_PROTOCOL *RegBuscar (VOID) { return BuscarFichero (L"\\T500-carga.txt", EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE); }

/* Despues de RegAbrir, que conecta los discos */
STATIC
VOID
CiclosLeer (VOID)
{
  EFI_FILE_PROTOCOL  *F = BuscarFichero (L"\\T500-ciclos.txt", EFI_FILE_MODE_READ);
  CHAR8              L[32];
  UINTN              Tam = sizeof (L);
  mLleno = 0;
  if (F == NULL) {
    return;
  }
  if (!EFI_ERROR (F->Read (F, &Tam, L))) {
    mCiclos = LeerNumero (L, Tam);
    mLleno  = mCiclos != 0 ? LeerLleno (L, Tam) : 0;
  }
  F->Close (F);
}

STATIC
VOID
RegAbrir (VOID)
{
  STATIC CHAR8  Todo[REG_LARGO * REG_LINEAS];
  mReg = RegBuscar ();
  if (mReg == NULL) {                       /* los discos pueden no estar conectados todavia */
    EFI_HANDLE  *H = NULL;
    UINTN       N  = 0;
    if (!EFI_ERROR (gBS->LocateHandleBuffer (ByProtocol, &gEfiBlockIoProtocolGuid, NULL, &N, &H))) {
      for (UINTN i = 0; i < N; i++) {
        gBS->ConnectController (H[i], NULL, NULL, TRUE);
      }
      gBS->FreePool (H);
    }
    mReg = RegBuscar ();
  }
  if (mReg == NULL) {
    return;
  }
  UINTN  Tam = sizeof (Todo);
  SetMem (Todo, sizeof (Todo), ' ');
  if (EFI_ERROR (mReg->SetPosition (mReg, 0)) || EFI_ERROR (mReg->Read (mReg, &Tam, Todo))) {
    Tam = 0;
  }
  if (Tam < sizeof (Todo)) {
    SetMem (Todo + Tam, sizeof (Todo) - Tam, ' ');
  }
  UINTN  Ult = REG_LINEAS;
  for (UINTN i = 0; i < REG_LINEAS; i++) {
    CHAR8  *L = Todo + i * REG_LARGO;
    UINTN  n  = 0;
    if (L[0] != '#') {
      SetMem (L, REG_LARGO, ' ');
    }
    L[REG_LARGO - 2] = '\r'; L[REG_LARGO - 1] = '\n';
    if (L[0] != '#') {
      continue;
    }
    for (UINTN k = 1; k < 6 && L[k] >= '0' && L[k] <= '9'; k++) {
      n = n * 10 + (UINTN)(L[k] - '0');
    }
    if (n >= mRegNumero) {
      mRegNumero = n; Ult = i;
    }
  }
  if (Ult < REG_LINEAS) {
    CopyMem (mAntes, Todo + Ult * REG_LARGO, REG_LARGO - 2);
  }
  mRegLinea  = Ult < REG_LINEAS ? (Ult + 1) % REG_LINEAS : 0;
  mRegNumero = (mRegNumero + 1) % 100000;
  Tam = sizeof (Todo);
  if (EFI_ERROR (mReg->SetPosition (mReg, 0)) || EFI_ERROR (mReg->Write (mReg, &Tam, Todo)) || EFI_ERROR (mReg->Flush (mReg))) {
    mReg->Close (mReg);
    mReg = NULL;
  }
}

/* Fin: SIGUE mientras carga; SINCABLE, la apagamos nosotros; WINDOWS, se ha arrancado */
STATIC
VOID
RegEscribir (CONST CHAR8 *Fin, UINTN Tick)
{
  CHAR8  L[REG_LARGO + 1];
  if (mReg == NULL) {
    return;
  }
  SetMem (L, sizeof (L), ' ');
  UINTN  n = AsciiSPrint (L, sizeof (L), "#%05d %a %d,%d min %d,%d%% %dmV %dmA e%d cortes %d/%d/%d %02x%02x%02x%02x par %d %02x%02x%02x%02x%02x%02x%02x%02x int %d/%d v%d/%d/%d",
                          (INT32)mRegNumero, Fin, (INT32)(Tick / 600), (INT32)(Tick % 600 / 60), (INT32)(mM.Pct256 / 256), (INT32)(mM.Pct256 * 10 / 256 % 10),
                          (INT32)mM.mV, (INT32)mM.mA, (INT32)mM.Estado, (INT32)mCortes, (INT32)mCorteMax, (INT32)mCorteAhora,
                          mCorteEstado[0], mCorteEstado[1], mCorteEstado[2], mCorteEstado[3], (INT32)mParadas, mParadaEstado[0], mParadaEstado[1],
                          mParadaEstado[2], mParadaEstado[3], mParadaEstado[4], mParadaEstado[5], mParadaEstado[6], mParadaEstado[7],
                          (INT32)mBlandos, (INT32)mReconexiones, (INT32)mVin, (INT32)mVinMin, (INT32)mParadaVin);
  if (n < REG_LARGO - 2) {
    SetMem (L + n, REG_LARGO - 2 - n, ' ');
  }
  L[REG_LARGO - 2] = '\r'; L[REG_LARGO - 1] = '\n';
  UINTN  Tam = REG_LARGO;
  if (!EFI_ERROR (mReg->SetPosition (mReg, mRegLinea * REG_LARGO)) && !EFI_ERROR (mReg->Write (mReg, &Tam, L))) {
    mReg->Flush (mReg);
  }
}

STATIC
VOID
RegCerrar (VOID)
{
  if (mReg != NULL) {
    mReg->Close (mReg);
    mReg = NULL;
  }
}

STATIC CONST CHAR16 *
NombreEstado (UINT8 e)
{
  STATIC CONST CHAR16 *N[] = { L"inhibida", L"goteo", L"precarga", L"carga rapida", L"carga final (taper)",
                               L"completa", L"en pausa", L"desactivada" };
  return N[e & 7];
}

STATIC CONST CHAR16 *
NombreCargador (UINT8 a)
{
  if (a & 0x40) return L"Quick Charge 3";
  if (a & 0x20) return L"Quick Charge 2";
  if (a & 0x10) return L"flotante";
  if (a & 0x08) return L"cargador (DCP)";
  if (a & 0x04) return L"puerto de carga (CDP)";
  if (a & 0x02) return L"OCP";
  if (a & 0x01) return L"puerto USB de PC (SDP)";
  return L"desconocido";
}

STATIC
VOID
Linea (UINTN Fila, CONST CHAR16 *Fmt, ...)
{
  CHAR16   Buf[100];
  VA_LIST  Ap;
  VA_START (Ap, Fmt);
  UnicodeVSPrint (Buf, sizeof (Buf), Fmt, Ap);
  VA_END (Ap);
  gST->ConOut->SetCursorPosition (gST->ConOut, 2, Fila);
  gST->ConOut->OutputString (gST->ConOut, Buf);
}

STATIC
VOID
Pantalla (BOOLEAN Visible)
{
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL  *Con = gST->ConOut;

  if (Con == NULL) {
    return;
  }
  Con->SetAttribute (Con, EFI_TEXT_ATTR (EFI_LIGHTGREEN, EFI_BLACK));
  Con->ClearScreen (Con);
  Con->EnableCursor (Con, FALSE);
  if (!Visible) {
    return;
  }
  Linea (2, L"Cargando la bateria");
  Con->SetAttribute (Con, EFI_TEXT_ATTR (EFI_WHITE, EFI_BLACK));
  if (!mM.Ok) {
    Linea (4, L"Bateria: sin lectura");
  } else {
    UINTN P = mM.DelMedidor ? Visto (mM.Pct256) : mM.Pct256, P0 = Visto (mM.Pct0);      /* 100 % = su maximo segun los ciclos */
    UINTN Pct10 = P * 10 / 256;
    Linea (4, L"Bateria:      %s%d,%d %%", mM.DelMedidor ? L"" : L"~", (INT32)(Pct10 / 10), (INT32)(Pct10 % 10));
    Linea (5, L"Tension:      %d mV (tope %d; %d ciclos)", (INT32)mM.mV, (INT32)(3600 + 10 * Leer1 (P_CHGR, 0x70, 0)), (INT32)(mCiclos / 100));
    Linea (6, L"Corriente:    %d mA %s", (INT32)mM.mA, mM.mA >= 0 ? L"(entrando)" : L"(saliendo)");
    if (mM.mA > 0) {
      Linea (7, L"Potencia:     %d mW", (INT32)(mM.mV * (UINTN)mM.mA / 1000));
    }
    if (mM.TempDc > -9999) {
      INTN t = mM.TempDc < 0 ? -mM.TempDc : mM.TempDc;
      Linea (8, L"Temperatura:  %s%d,%d C", mM.TempDc < 0 ? L"-" : L"", (INT32)(t / 10), (INT32)(t % 10));
    }
    Linea (9,  L"Estado:       %s", mHechaC ? L"completa" : mEspera ? L"casi llena, no se carga" : NombreEstado (mM.Estado));
    Linea (10, L"Cargador:     %s, %d mV, limite de entrada %d mA", NombreCargador (mM.Apsd), (INT32)mVin, (INT32)mM.IclmA);

    /* Velocidad de carga: con el % del medidor, a partir de 1 minuto de medidas. */
    UINTN Dt = mM.T - mM.T0;                                /* décimas de segundo */
    if (mM.DelMedidor && mM.T0 != 0 && Dt >= 600 && P > P0) {
      UINTN Dp        = P - P0;                     /* subida en 1/256 de % */
      UINTN Milesimas = Dp * 10000 / (256 * Dt);                 /* milésimas de % por segundo */
      UINTN CentMin   = Dp * 60000 / (256 * Dt);                 /* centésimas de % por minuto */
      Linea (12, L"Velocidad:    +%d,%03d %%/s   (+%d,%02d %%/min)", (INT32)(Milesimas / 1000), (INT32)(Milesimas % 1000),
             (INT32)(CentMin / 100), (INT32)(CentMin % 100));
      if (P < 100 * 256) {
        UINTN Seg = (100 * 256 - P) * Dt / (10 * Dp);   /* lo que falta al ritmo medido */
        Linea (13, L"Tiempo hasta el 100 %%:  %d h %02d min (segun la velocidad medida)", (INT32)(Seg / 3600), (INT32)((Seg / 60) % 60));
      }
    } else if (mM.mA > 50 && P < 100 * 256) {
      UINTN Min = (100 * 256 - P) * CAPACIDAD_MAH * 60 / 256 / 100 / (UINTN)mM.mA;
      Linea (12, L"Velocidad:    midiendo... (hace falta 1 minuto)");
      Linea (13, L"Tiempo hasta el 100 %%:  ~%d h %02d min (segun la corriente)", (INT32)(Min / 60), (INT32)(Min % 60));
    }
    if (mHechaC || mM.Estado == 5) {
      Linea (13, L"Carga completa.                                                ");
    } else if (mEspera) {
      Linea (13, L"No hace falta cargar: vuelve a cargar cuando baje un poco.     ");
    }
  }
  if (mPausa) {
    Con->SetAttribute (Con, EFI_TEXT_ATTR (EFI_YELLOW, EFI_BLACK));
    Linea (14, L"Carga en pausa por seguridad: bateria muy caliente, muy fria o con tension alta.");
  } else if (mSinCargaAviso) {
    Con->SetAttribute (Con, EFI_TEXT_ATTR (EFI_YELLOW, EFI_BLACK));
    Linea (14, L"AVISO: el cargador esta puesto pero la carga se ha parado.");
    Linea (15, mSinCargaAviso == 2 ? L"Posible humedad o suciedad en el conector: secalo y vuelve a enchufar."
                                   : L"Desenchufa y vuelve a enchufar el cargador.");
  } else if (mSinCargaIntento) {
    Linea (14, L"La carga se ha parado: intento %d de volver a cargar...", (INT32)mSinCargaIntento);
  }
  Con->SetAttribute (Con, EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLACK));
  Linea (16, L"Manten pulsado el boton de encendido para arrancar Windows.");
  Linea (17, L"Pulsacion corta: encender la pantalla.  Sin cargador: se apaga.");
  Con->SetAttribute (Con, EFI_TEXT_ATTR (EFI_DARKGRAY, EFI_BLACK));
  Linea (18, L"Desde hace %d min; medidor %d,%d %% de %d; fin a 300 mA (%02x%02x %02x%02x %02x -> %02x%02x)", (INT32)(mM.T / 600), (INT32)(mM.Pct256 / 256), (INT32)(mM.Pct256 * 10 / 256 % 10), (INT32)mLleno, mFinAntes[0], mFinAntes[1], mFinAntes[2], mFinAntes[3], mFinAntes[4],
         Leer1 (P_CHGR, 0x67, 0xEE), Leer1 (P_CHGR, 0x68, 0xEE));
  Linea (19, L"PON %02x %02x %02x %02x  %02x %02x %02x %02x  %02x %02x %02x %02x", mMotivo[0], mMotivo[1], mMotivo[2], mMotivo[3],
         mMotivo[4], mMotivo[5], mMotivo[6], mMotivo[7], mMotivo[8], mMotivo[9], mMotivo[10], mMotivo[11]);
  Linea (20, L"WD %02x %02x %02x %02x  %x %x  %d", mPmicWd[0], mPmicWd[1], mPmicWd[2], mPmicWd[3], mWdtEn, mWdtSts, (INT32)mPuedeParar);
  Linea (21, L"Cortes %d (%d s); paradas %d (%d/%d) %02x%02x%02x%02x%02x%02x%02x%02x; registro %s", (INT32)mCortes, (INT32)(mCorteMax / 10),
         (INT32)mParadas, (INT32)mBlandos, (INT32)mReconexiones, mParadaEstado[0], mParadaEstado[1], mParadaEstado[2], mParadaEstado[3],
         mParadaEstado[4], mParadaEstado[5], mParadaEstado[6], mParadaEstado[7],
         mReg != NULL ? L"si" : L"NO");
  if (mAntes[0] == '#') {
    CHAR8  A[65];
    CopyMem (A, mAntes, 64); A[64] = 0;
    Linea (22, L"Vez anterior: %a", A);
    CopyMem (A, mAntes + 64, 62); A[62] = 0;
    Linea (23, L"              %a", A);
  }
}

/*
  Panel dormido mientras la pantalla de carga esta en negro (19-dic).  Antes solo se borraba la pantalla y la
  retroiluminacion seguia encendida.  El panel HX83102E controla su luz: se le manda por DSI (DSI0 0x05E94000,
  modo FIFO de comandos, igual que brillo.c de T500Plataforma) DCS 0x28 (display off) + 0x10 (sleep in) para
  dormirlo y 0x11 (sleep out) + 0x29 (display on) para despertarlo.
*/
#define DSI0                 0x05E94000UL
#define DSI_CTRL             0x0004
#define DSI_CMD_DMA_CTRL     0x003C
#define DSI_DMA_CMD_OFFSET   0x0048
#define DSI_DMA_CMD_LENGTH   0x004C
#define DSI_TRIG_CTRL        0x0084
#define DSI_DMA_SW_TRIGGER   0x0090
#define DSI_INT_CTRL         0x0110
#define DSI_TPG_CTRL         0x015C
#define DSI_TPG_DMA_INIT     0x017C
#define DSI_TPG_FIFO_RESET   0x01EC

STATIC BOOLEAN  mPanelDormido = FALSE;

STATIC
BOOLEAN
EnviarDcs (UINT8 Cmd)
{
  UINT32 W0 = 1u | (0x39u << 16) | (0xC0u << 24);          /* DCS long write, 1 byte, ultimo */
  UINT32 W1 = Cmd | 0xFFFFFF00u;
  UINT32 Ctrl = MmioRead32 (DSI0 + DSI_CTRL);
  UINT32 Trig = MmioRead32 (DSI0 + DSI_TRIG_CTRL);
  UINT32 Dma  = MmioRead32 (DSI0 + DSI_CMD_DMA_CTRL);
  if ((Ctrl & 1) == 0) {
    return FALSE;                                          /* DSI apagado */
  }
  MmioWrite32 (DSI0 + DSI_TRIG_CTRL, (Trig & ~0x7u) | 0x4);
  MmioWrite32 (DSI0 + DSI_CTRL, Ctrl | (1u << 2));
  MmioWrite32 (DSI0 + DSI_TPG_CTRL, (1u << 1) | (1u << 2) | (0x3u << 16));
  MmioWrite32 (DSI0 + DSI_TPG_DMA_INIT, W0);
  MmioWrite32 (DSI0 + DSI_TPG_DMA_INIT, W1);
  MmioWrite32 (DSI0 + DSI_CMD_DMA_CTRL, (Dma & ~((1u << 31) | (1u << 30) | (1u << 26))) | (1u << 30) | (1u << 28));
  MmioWrite32 (DSI0 + DSI_DMA_CMD_OFFSET, 0);
  MmioWrite32 (DSI0 + DSI_DMA_CMD_LENGTH, 8);
  MmioWrite32 (DSI0 + DSI_INT_CTRL, MmioRead32 (DSI0 + DSI_INT_CTRL) | 1u);
  MmioWrite32 (DSI0 + DSI_DMA_SW_TRIGGER, 1);
  BOOLEAN Hecho = FALSE;
  for (UINTN i = 0; i < 200 && !Hecho; i++) {
    if (MmioRead32 (DSI0 + DSI_INT_CTRL) & 1u) {
      Hecho = TRUE;
    } else {
      gBS->Stall (100);
    }
  }
  MmioWrite32 (DSI0 + DSI_INT_CTRL, MmioRead32 (DSI0 + DSI_INT_CTRL) | 1u);
  MmioWrite32 (DSI0 + DSI_TPG_CTRL, 0);
  MmioWrite32 (DSI0 + DSI_TPG_FIFO_RESET, 1);
  gBS->Stall (1);
  MmioWrite32 (DSI0 + DSI_TPG_FIFO_RESET, 0);
  MmioWrite32 (DSI0 + DSI_CMD_DMA_CTRL, Dma);
  MmioWrite32 (DSI0 + DSI_CTRL, Ctrl);
  MmioWrite32 (DSI0 + DSI_TRIG_CTRL, Trig);
  return Hecho;
}

STATIC
VOID
PanelEncendido (BOOLEAN Encender)
{
  if (Encender == !mPanelDormido) {
    return;
  }
  if (Encender) {
    EnviarDcs (0x11);
    gBS->Stall (120 * 1000);
    EnviarDcs (0x29);
    gBS->Stall (20 * 1000);
    mPanelDormido = FALSE;
  } else {
    EnviarDcs (0x28);
    gBS->Stall (20 * 1000);
    EnviarDcs (0x10);
    gBS->Stall (120 * 1000);
    mPanelDormido = TRUE;
  }
}

STATIC
VOID
EFIAPI
AlArrancarCarga (IN EFI_EVENT Event, IN VOID *Context)
{
  (VOID)Context;
  if (mHecho) {
    return;
  }
  mHecho = TRUE;
  gBS->CloseEvent (Event);

  if (!BuscarApids ()) {
    DEBUG ((DEBUG_WARN, "CargaApagada: sin SPMI, se sigue\n"));
    return;
  }
  UINT8 Razon = Leer1 (P_PON, 0xC0, 0);
  DEBUG ((DEBUG_WARN, "CargaApagada: PON_REASON1 = 0x%02x\n", Razon));
  if ((Razon & 0xC0) != 0x40) {
    return;   /* botón, reinicio u otra cosa: arranque normal */
  }
  if (Razon & 0x01) {
    /* Reinicio con cable.  Si es el de un PC (APSD = SDP), p. ej. al salir de TWRP: arranque normal.  La deteccion
       del tipo de cable puede no haber terminado aun, asi que se espera hasta 1,5 s (19-dic: al salir del recovery
       a veces entraba en la pantalla de carga y, al quitar el cable, la tablet se apagaba). */
    for (UINTN i = 0; i < 15; i++) {
      if (Leer1 (P_USBIN, 0x08, 0) & 0x01) {
        return;
      }
      if ((Leer1 (P_USBIN, 0x10, 0x10) & 0x10) == 0) {
        return;   /* ya no hay cable: arranque normal */
      }
      gBS->Stall (100 * 1000);
    }
  }

  gBS->SetWatchdogTimer (0, 0, 0, NULL);
  VigilanteFuera ();
  {
    UINT8  Fv;                    /* tension maxima: segun los ciclos, como Android y T500Pmic (3,6 V + 10 mV por paso) */
    if (SpmiLeer (P_CHGR, 0x70, &Fv, 1) && Fv >= 40 && Fv < 100) {
      mFvBase = FV_SIN_CICLOS;    /* aunque Windows la dejara mas baja por calor */
      if (Fv != mFvBase) {
        (VOID)SpmiEscribir (P_CHGR, 0x70, mFvBase);
      }
    }
  }
  PrepararEspera ();
  AtenderVigilante ();
  FinDeCarga ();
  CargaRapida ();
  Medir (1);
  Seguridad (mM.mV, mM.TempDc);
  CuidarBateria (mM.TempDc);
  RegAbrir ();
  CiclosLeer ();
  if (mFvBase != 0) {
    mFvBase = FvPorCiclos (mCiclos);
    CuidarBateria (mM.TempDc);
  }
  if (mLleno == 0) {
    mLleno = LlenoPorCiclos (FvPorCiclos (mCiclos));
  }
  if (mM.Ok && mM.DelMedidor) {
    EsperaMirar (mM.Estado, mM.Pct256);
  }
  RegEscribir ("SIGUE", 0);
  Pantalla (TRUE);

  UINTN  Visible = 200;   /* décimas de segundo que queda encendida la pantalla */
  UINTN  Pulsado = 0;
  UINTN  SinCable = 0;
  BOOLEAN SinRapida = FALSE;   /* ha habido un corte: ya no se sube la corriente */
  UINTN  Margen = 0;       /* decimas de segundo que quedan sin hacer caso al cable, tras reconectar */
  UINTN  Tick = 0;
  for (;;) {
    Esperar100ms ();
    Tick++;
    BOOLEAN Tecla = (Leer1 (P_PON, 0x10, 0) & 0x01) != 0;     /* PON INT_RT_STS bit0 = KPDPWR */
    BOOLEAN Cable = (Leer1 (P_USBIN, 0x10, 0x10) & 0x10) != 0;   /* USBIN INT_RT_STS bit4 = enchufado */

    if (Tecla) {
      if (++Pulsado >= 10) {      /* 1 s mantenido: arrancar */
        RegEscribir ("WINDOWS", Tick);
        RegCerrar ();
        CargaRapidaFin ();
        CuidarFin ();
        AtenderVigilante ();
        VigilanteComoEstaba ();
        PanelEncendido (TRUE);
        gST->ConOut->SetAttribute (gST->ConOut, EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLACK));
        gST->ConOut->ClearScreen (gST->ConOut);
        return;
      }
    } else {
      if (Pulsado > 0) {          /* pulsación corta: encender la pantalla otra vez */
        PanelEncendido (TRUE);
        Medir (Tick);
        Pantalla (TRUE);
        Visible = 200;
      }
      Pulsado = 0;
    }

    UINTN  Hecho = VigilarCarga (Cable);
    if (Hecho == 1) {
      RegEscribir ("SIGUE", Tick);
    } else if (Hecho == 2) {
      mReconexiones++;
      RegEscribir ("SIGUE", Tick);
      Margen = 300;               /* 30 s: hay cargadores que cortan al reconectar */
      if (!SinRapida) CargaRapida ();
      Medir (Tick);
      if (Visible > 0) {
        Pantalla (TRUE);
      }
    }

    if (Margen > 0) {
      Margen--;
    }
    if (Cable) {
      mCorteAhora = 0;
    } else {
      if (++mCorteAhora == 1) {   /* empieza un corte: apuntar como estaba el conector */
        mCortes++;
        mCorteEstado[0] = Leer1 (P_USBIN, 0x10, 0xEE);
        mCorteEstado[1] = Leer1 (P_USBIN, 0x08, 0xEE);
        mCorteEstado[2] = mPerif[P_TYPEC].Apid == 0xFFFF ? 0xEE : Leer1 (P_TYPEC, 0x0B, 0xEE);
        mCorteEstado[3] = Leer1 (P_CHGR, 0x06, 0xEE);
        RegEscribir ("SIGUE", Tick);
      }
      if (mCorteAhora > mCorteMax) {
        mCorteMax = mCorteAhora;
      }
      if (mCorteAhora == 20) {    /* 2 s: volver a la carga normal, por si el cargador se ha protegido */
        CargaRapidaFin ();
        SinRapida = TRUE;
      }
    }
    SinCable = (Cable || Margen > 0) ? 0 : SinCable + 1;
    /* 20 s seguidos.  Si el conector dice que sigue habiendo algo enchufado (150B bit 0), dos minutos */
    if (SinCable >= 200 && (SinCable >= 1200 || mPerif[P_TYPEC].Apid == 0xFFFF || !(Leer1 (P_TYPEC, 0x0B, 0) & 0x01))) {
      Medir (Tick);
      RegEscribir ((Razon & 0x01) ? "WINDOWS" : "SINCABLE", Tick);
      if (!(Razon & 0x01)) {
        RegCerrar ();
      }
      if (Razon & 0x01) {         /* venia de un reinicio (se queria arrancar): seguir con Windows en vez de apagar */
        RegEscribir ("WINDOWS", Tick);
        RegCerrar ();
        CargaRapidaFin ();
        CuidarFin ();
        AtenderVigilante ();
        VigilanteComoEstaba ();
        PanelEncendido (TRUE);
        gST->ConOut->SetAttribute (gST->ConOut, EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLACK));
        gST->ConOut->ClearScreen (gST->ConOut);
        return;
      }
      mPausa = mEspera = FALSE;
      CargaBit ();
      gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);   /* encendida solo por el cargador: apagar */
    }

    if ((Tick % 100) == 0) {
      AtenderVigilante ();
    }
    if ((Tick % 50) == 0) {
      if (!SinRapida) CargaRapida ();             /* por si el anuncio de corriente del cargador aun no estaba al entrar */
      Medir (Tick);               /* medidas cada 5 s, aunque la pantalla esté en negro */
      Seguridad (mM.mV, mM.TempDc);
      CuidarBateria (mM.TempDc);
      if (Cable && mM.Ok && mM.DelMedidor) {
        EsperaMirar (mM.Estado, mM.Pct256);
      }
    }
    if ((Tick % 600) == 0) {
      RegEscribir ("SIGUE", Tick);   /* cada minuto */
    }
    if (Visible > 0) {
      if (--Visible == 0) {
        Pantalla (FALSE);         /* pantalla en negro para gastar menos */
        PanelEncendido (FALSE);   /* y el panel dormido: sin retroiluminacion */
      } else if ((Tick % 50) == 0) {
        Pantalla (TRUE);          /* actualizar cada 5 s */
      }
    }
  }
}

/*
  20-dic: QUITADO.  Subir aqui la CPU a velocidad media (PERF_STATE 0x920 de qcom,cpufreq-hw) antes de Windows
  dejaba la copia de memoria en 1,1-1,5 GB/s en vez de 4,1 (todo iba lento), aunque luego el gobernador pusiera
  la CPU al maximo.  Probado: misma UEFI sin esto = 4,1 GB/s.  La specialize vuelve a ir a la velocidad del
  cargador de arranque.
*/

STATIC
VOID
EFIAPI
AlArrancar (IN EFI_EVENT Event, IN VOID *Context)
{
  AlArrancarCarga (Event, Context);   /* pantalla de carga si toca; si vuelve, se arranca Windows */
}

EFI_STATUS
EFIAPI
CargaApagadaEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_EVENT  Ev;
  (VOID)ImageHandle;
  (VOID)SystemTable;
  return EfiCreateEventReadyToBootEx (TPL_CALLBACK, AlArrancar, NULL, &Ev);
}
