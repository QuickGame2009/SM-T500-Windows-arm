/* t500scm.h - llamadas a TrustZone (SCM de Qualcomm).  Hace falta T500Smc, en T500Venus/src/smc.asm, y llamar siempre desde el mismo nucleo.
 * DE UNA EN UNA: las llamadas largas (comprobar una firma) se interrumpen y hay que repetirlas.  Si entre medias se cuela la de otro driver, TrustZone puede
 * no volver y la tablet se queda congelada: pasaba al encender, con el ADSP y el modem a la vez (1-ene).  Linux tambien tiene un candado para todas.
 * Referencia (Linux): drivers/firmware/qcom/qcom_scm*.c */
#pragma once
#include "t500turno.h"
extern VOID T500Smc(ULONG64 *R);

#define SCM_STD_SIP64  0x42000000u      /* llamada estandar, 64 bits, propietario SIP */
#define SCM_FN(s, c)   ((((ULONG)(s) & 0xFF) << 8) | ((c) & 0xFF))
#define SVC_PIL   0x02
#define SVC_MP    0x0C

/* Devuelve x0 (0 = bien, negativo = error); Info = cuantos argumentos son y de que tipo; *Res = primer resultado. */
static LONG Scm4(ULONG Fn, ULONG Info, ULONG64 A, ULONG64 B, ULONG64 C, ULONG64 D, ULONG64 *Res)
{
    ULONG64 r[8] = { 0 };
    ULONG vueltas = 0; BOOLEAN tarde = FALSE; UNICODE_STRING nt = RTL_CONSTANT_STRING(L"\\KernelObjects\\T500TrustZone"); const HANDLE turno = TurnoPedir(&nt, 10000, &tarde);
    if (!turno) Log("TZ: %s", tarde ? "10 s esperando el turno: se sigue sin el" : "no hay turno");
    r[0] = SCM_STD_SIP64 | Fn;
    r[1] = Info; r[2] = A; r[3] = B; r[4] = C; r[5] = D;
    for (;;) {
        T500Smc(r);
        if ((LONG)r[0] != 1) break;     /* 1 = interrumpida: hay que repetirla con x0 = 1 y el x6 devuelto */
        if (++vueltas > 100000) { TurnoFin(turno); Log("TZ: demasiadas interrupciones"); return -99; }
        r[0] = 1; r[1] = Info; r[2] = A; r[3] = B; r[4] = C; r[5] = D; r[7] = 0;
    }
    TurnoFin(turno);
    if (Res) *Res = r[1];
    return (LONG)r[0];
}

static LONG Scm(ULONG Fn, ULONG Info, ULONG64 A, ULONG64 B, ULONG64 C, ULONG64 *Res) { return Scm4(Fn, Info, A, B, C, 0, Res); }
static LONG Scm1(ULONG Fn, ULONG64 Arg, ULONG64 *Res) { return Scm(Fn, 1, Arg, 0, 0, Res); }

