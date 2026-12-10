#pragma once
#include <ntddk.h>

/*
 * pmic — PMI632 (cargador, USB-C y medidor QG) por el árbitro SPMI v5
 * (0x01C40000), EE 0. Ver doc del proyecto claude/pmic-usb-c-carga.md.
 *
 * La UEFI deja el OTG (5 V de salida por el USB-C) siempre encendido y el
 * Type-C en solo SINK. Así el hub/teclado tiene corriente pero la tablet no
 * carga nunca. Este módulo:
 *   - Detecta un cargador (bit VBUS error de 0x150B: entra VBUS externo con el
 *     OTG encendido) -> apaga el OTG (0x1140 = 0) -> la tablet carga.
 *   - Al quitar el cargador (sin USBIN y sin CC) -> enciende el OTG otra vez.
 *   - Da a Windows una batería (clase de batería, battc.sys) con % estimado
 *     por la tensión del QG y si está cargando.
 * La única escritura al PMIC es 0x1140 (DCDC_CMD_OTG), como hace Linux.
 *
 * Valores en HKLM\SYSTEM\CurrentControlSet\Services\HimaxSpiTouch\Parameters:
 *   PmicDiag    (por defecto 1) 0 = no tocar el PMIC en absoluto.
 *   PmicAuto    (por defecto 1) 0 = solo leer (no cambia el OTG).
 *   PmicBattery (por defecto 1) 0 = no dar la batería a Windows.
 *   PmicMs      (por defecto 500) intervalo de sondeo.
 *   PmicGuard   lo pone el driver antes del primer acceso y lo borra si sale bien.
 *               Si al arrancar sigue puesto, se desactiva solo (PmicDiag=0).
 */

typedef struct _PMIC_STATE {
    PETHREAD Thread;
    KEVENT   Stop;
    BOOLEAN  Running;
    PUCHAR   Core;     /* 0x01C40000, 0x1100 */
    PUCHAR   Cnfg;     /* 0x01C0A000, 0x1000 */
    PUCHAR   Obsrvr;   /* 0x03E00000, 0x10000 (EE 0) */
    PUCHAR   DcdcRw;   /* canal de escritura del APID del DCDC (0x01E00000 + 0x10000*apid) */
    USHORT   Apid[16]; /* APID por periférico de la tabla PmicPeriphs; 0xFFFF = no hay */

    /* Batería para Windows (battery.c). La escribe el hilo y la leen las llamadas de battc. */
    PVOID    ClassHandle;
    KMUTEX   ClassLock;
    BOOLEAN  ClassLockInit;
    volatile LONG BattValid;  /* hay lecturas del QG */
    ULONG    BattTag;
    volatile LONG Mv;         /* tensión, mV */
    volatile LONG Ma;         /* corriente, mA (+ = descarga) */
    volatile LONG Pct;        /* % estimado */
    volatile LONG Online;     /* cargador conectado y OTG apagado */
    volatile LONG Charging;   /* el cargador está cargando */
} PMIC_STATE;

struct _DEVICE_CONTEXT;
NTSTATUS PmicStart(struct _DEVICE_CONTEXT *Ctx);
VOID     PmicStop (struct _DEVICE_CONTEXT *Ctx);

/* battery.c */
NTSTATUS BattInit  (struct _DEVICE_CONTEXT *Ctx);   /* SelfManagedIoInit */
VOID     BattUnload(struct _DEVICE_CONTEXT *Ctx);   /* SelfManagedIoCleanup */
VOID     BattNotify(struct _DEVICE_CONTEXT *Ctx);   /* cambio de estado */
NTSTATUS BattIoctl (struct _DEVICE_CONTEXT *Ctx, PIRP Irp);  /* STATUS_NOT_SUPPORTED = no es de battc */
