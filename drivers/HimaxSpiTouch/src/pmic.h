#pragma once
#include <ntddk.h>

/*
 * pmic — diagnóstico de SOLO LECTURA del PMI632 (cargador, USB-C y medidor QG)
 * por el árbitro SPMI v5 (0x01C40000), canal observador del EE 0.
 *
 * Objetivo: ver en C:\Windows\HimaxSpiTouch.log (líneas "PMIC:") qué cambia al
 * conectar un cargador, un hub/teclado o nada. Es el paso previo a cambiar solo
 * entre modo host y modo dispositivo, y a dar el % de batería a Windows.
 *
 * Única escritura: la orden de LECTURA en el registro CMD del canal observador
 * (así lee Linux). No se escribe ningún registro del PMIC.
 *
 * Valores en HKLM\SYSTEM\CurrentControlSet\Services\HimaxSpiTouch\Parameters:
 *   PmicDiag  (DWORD, por defecto 1) 0 = desactivado.
 *   PmicMs    (DWORD, por defecto 1000) intervalo de sondeo.
 *   PmicGuard lo pone el driver antes del primer acceso y lo borra si sale bien.
 *             Si al arrancar sigue puesto, el acceso reinició la tablet: se
 *             desactiva solo (PmicDiag=0) para no entrar en bucle.
 */

typedef struct _PMIC_STATE {
    PETHREAD Thread;
    KEVENT   Stop;
    BOOLEAN  Running;
    PUCHAR   Core;     /* 0x01C40000, 0x1100 */
    PUCHAR   Cnfg;     /* 0x01C0A000, 0x1000 */
    PUCHAR   Obsrvr;   /* 0x03E00000, 0x10000 (EE 0) */
    USHORT   Apid[16]; /* APID por periférico de la tabla PmicPeriphs; 0xFFFF = no hay */
} PMIC_STATE;

struct _DEVICE_CONTEXT;
NTSTATUS PmicStart(struct _DEVICE_CONTEXT *Ctx);
VOID     PmicStop (struct _DEVICE_CONTEXT *Ctx);
