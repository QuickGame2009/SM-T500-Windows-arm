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
  reinicio con el cargador puesto 0x41.  Pantalla de carga solo si es exactamente cable sin reinicio
  ni tecla: (razon & 0xC1) == 0x40.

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

/* Periféricos que se usan: SID 0 PON (0x08), SID 2 CHGR (0x10), USBIN (0x13), QG (0x48). */
typedef struct { UINT8 Sid; UINT8 Periph; UINT16 Apid; } PERIF;
STATIC PERIF mPerif[] = { { 0, 0x08, 0xFFFF }, { 2, 0x10, 0xFFFF }, { 2, 0x13, 0xFFFF }, { 2, 0x48, 0xFFFF } };
#define P_PON   0
#define P_CHGR  1
#define P_USBIN 2
#define P_QG    3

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
  for (UINTN i = 0; i < ARRAY_SIZE (mPerif); i++) {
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

STATIC
VOID
Pantalla (BOOLEAN Visible)
{
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL  *Con = gST->ConOut;
  CHAR16                           Linea[96];
  UINT8                            V[2] = { 0, 0 };
  UINTN                            mV   = 0;
  UINT8                            Est  = Leer1 (P_CHGR, 0x06, 0xFF) & 7;   /* BATTERY_CHARGER_STATUS_1 */

  if (Con == NULL) {
    return;
  }
  Con->SetAttribute (Con, EFI_TEXT_ATTR (EFI_LIGHTGREEN, EFI_BLACK));
  Con->ClearScreen (Con);
  Con->EnableCursor (Con, FALSE);
  if (!Visible) {
    return;
  }
  if (SpmiLeer (P_QG, 0xC0, V, 2)) {     /* QG: tensión de la batería, 194,637 uV por unidad */
    mV = (UINTN)(((UINT64)(V[0] | (V[1] << 8)) * 194637ULL) / 1000000ULL);
  }
  Con->SetCursorPosition (Con, 2, 2);
  Con->OutputString (Con, L"Cargando la bateria");
  Con->SetAttribute (Con, EFI_TEXT_ATTR (EFI_WHITE, EFI_BLACK));
  Con->SetCursorPosition (Con, 2, 4);
  if (mV > 2500 && mV < 4600) {
    UnicodeSPrint (Linea, sizeof (Linea), L"Bateria: %d %%  (%d mV)%s", (INT32)PorTension (mV), (INT32)mV,
                   Est == 5 ? L"  -  carga completa" : L"");
  } else {
    UnicodeSPrint (Linea, sizeof (Linea), L"Bateria: sin lectura");
  }
  Con->OutputString (Con, Linea);
  Con->SetCursorPosition (Con, 2, 7);
  Con->OutputString (Con, L"Manten pulsado el boton de encendido para arrancar Windows.");
  Con->SetCursorPosition (Con, 2, 8);
  Con->OutputString (Con, L"Si desenchufas el cargador, la tablet se apaga.");
}

STATIC
VOID
EFIAPI
AlArrancar (IN EFI_EVENT Event, IN VOID *Context)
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
  if ((Razon & 0xC1) != 0x40) {
    return;   /* botón, reinicio u otra cosa: arranque normal */
  }

  gBS->SetWatchdogTimer (0, 0, 0, NULL);
  Pantalla (TRUE);

  UINTN  Visible = 200;   /* décimas de segundo que queda encendida la pantalla */
  UINTN  Pulsado = 0;
  UINTN  SinCable = 0;
  UINTN  Tick = 0;
  for (;;) {
    gBS->Stall (100 * 1000);
    Tick++;
    BOOLEAN Tecla = (Leer1 (P_PON, 0x10, 0) & 0x01) != 0;     /* PON INT_RT_STS bit0 = KPDPWR */
    BOOLEAN Cable = (Leer1 (P_USBIN, 0x10, 0x10) & 0x10) != 0;   /* USBIN INT_RT_STS bit4 = enchufado */

    if (Tecla) {
      if (++Pulsado >= 10) {      /* 1 s mantenido: arrancar */
        gST->ConOut->SetAttribute (gST->ConOut, EFI_TEXT_ATTR (EFI_LIGHTGRAY, EFI_BLACK));
        gST->ConOut->ClearScreen (gST->ConOut);
        return;
      }
    } else {
      if (Pulsado > 0) {          /* pulsación corta: encender la pantalla otra vez */
        Pantalla (TRUE);
        Visible = 200;
      }
      Pulsado = 0;
    }

    SinCable = Cable ? 0 : SinCable + 1;
    if (SinCable >= 20) {         /* 2 s sin cable: apagar */
      gRT->ResetSystem (EfiResetShutdown, EFI_SUCCESS, 0, NULL);
    }

    if (Visible > 0) {
      if (--Visible == 0) {
        Pantalla (FALSE);         /* pantalla en negro para gastar menos */
      } else if ((Tick % 50) == 0) {
        Pantalla (TRUE);          /* actualizar la tensión cada 5 s */
      }
    }
  }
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
