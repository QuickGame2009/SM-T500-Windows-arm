/* t500smmu.h - T500Dsp, T500Wifi, T500Venus y T500Display buscan hueco (entrada y contexto) en el mismo SMMU, y al encender lo hacen casi a la vez.
 * Con esto lo buscan y lo cogen de uno en uno.  Solo a PASSIVE_LEVEL. */
#pragma once
#include "t500turno.h"
static HANDLE SmmuTurno(VOID) { UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\KernelObjects\\T500Smmu"); return TurnoPedir(&n, 2000, NULL); }       /* nadie tarda ni un milisegundo: a los 2 s se sigue igual */
static VOID SmmuFin(HANDLE H) { TurnoFin(H); }
