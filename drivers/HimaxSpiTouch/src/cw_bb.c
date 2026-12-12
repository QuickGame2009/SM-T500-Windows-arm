/*
 * cw_bb.c — I2C por software (bit-bang) en los pines del SE2 (GPIO6 = SDA, GPIO7 = SCL)
 * para leer el medidor de batería CW2017 (0x63).
 *
 * Por qué: el SE2 (0x04A88000) tiene firmware I2C pero en el DTB va con DMA GPI; en modo
 * FIFO la orden se queda colgada (STATUS=F1/41, TX watermark sin vaciarse). En vez de
 * programar el GPI se manejan los dos pines como GPIO en drenador abierto:
 *   nivel bajo = OE=1 con salida 0;  nivel alto = OE=0 (resistencias de pull-up de la placa).
 */
#include <ntddk.h>
#include <wdf.h>
#include "device.h"
#include "pmic.h"
#include "tlmm.h"
#include "util.h"

#define BB_SDA   6
#define BB_SCL   7
#define BB_US    5          /* medio periodo: ~100 kHz */

static ULONG CtlBase[2];

static VOID PinLow(PDEVICE_CONTEXT c, ULONG i, ULONG g)
{
    WRITE_REGISTER_ULONG((volatile ULONG *)(c->Tlmm + TLMM_CTL(g)), CtlBase[i] | TLMM_CTL_OE);
}
static VOID PinRelease(PDEVICE_CONTEXT c, ULONG i, ULONG g)
{
    WRITE_REGISTER_ULONG((volatile ULONG *)(c->Tlmm + TLMM_CTL(g)), CtlBase[i]);
}
static ULONG PinIn(PDEVICE_CONTEXT c, ULONG g) { return TlmmReadInput(c, g) & 1; }

#define SDA_LO()  PinLow(c, 0, BB_SDA)
#define SDA_HI()  PinRelease(c, 0, BB_SDA)
#define SCL_LO()  PinLow(c, 1, BB_SCL)
#define SDA_IN()  PinIn(c, BB_SDA)
#define DLY()     KeStallExecutionProcessor(BB_US)

static BOOLEAN SclHi(PDEVICE_CONTEXT c)
{
    PinRelease(c, 1, BB_SCL);
    for (ULONG t = 0; t < 1000; t++) {          /* el esclavo puede alargar el reloj */
        if (PinIn(c, BB_SCL)) return TRUE;
        KeStallExecutionProcessor(1);
    }
    return FALSE;
}

static BOOLEAN Start(PDEVICE_CONTEXT c)
{
    SDA_HI(); if (!SclHi(c)) return FALSE; DLY();
    SDA_LO(); DLY(); SCL_LO(); DLY();
    return TRUE;
}

static VOID Stop(PDEVICE_CONTEXT c)
{
    SDA_LO(); DLY(); (VOID)SclHi(c); DLY(); SDA_HI(); DLY();
}

/* Devuelve TRUE si el esclavo da ACK. */
static BOOLEAN WriteByte(PDEVICE_CONTEXT c, UCHAR b)
{
    for (int i = 7; i >= 0; i--) {
        if (b & (1 << i)) SDA_HI(); else SDA_LO();
        DLY(); if (!SclHi(c)) return FALSE; DLY(); SCL_LO();
    }
    SDA_HI(); DLY();
    if (!SclHi(c)) return FALSE;
    BOOLEAN ack = SDA_IN() == 0;
    DLY(); SCL_LO(); DLY();
    return ack;
}

static UCHAR ReadByte(PDEVICE_CONTEXT c, BOOLEAN Ack)
{
    UCHAR b = 0;
    SDA_HI();
    for (int i = 7; i >= 0; i--) {
        DLY(); (VOID)SclHi(c);
        if (SDA_IN()) b |= (UCHAR)(1 << i);
        DLY(); SCL_LO();
    }
    if (Ack) SDA_LO(); else SDA_HI();
    DLY(); (VOID)SclHi(c); DLY(); SCL_LO(); SDA_HI(); DLY();
    return b;
}

/* Pone GPIO6/7 como GPIO, sin forzar nada, y libera el bus si un esclavo lo dejó a medias. */
NTSTATUS CwBbInit(PDEVICE_CONTEXT c)
{
    if (!c->Tlmm) return STATUS_DEVICE_NOT_READY;
    ULONG g[2] = { BB_SDA, BB_SCL };
    for (ULONG i = 0; i < 2; i++) {
        ULONG ctl = TlmmReadRaw(c, g[i], 0);
        /* función 0 (GPIO), sin pull interno (la placa tiene pull-ups), fuerza 2 mA, OE=0 */
        CtlBase[i] = ctl & ~(TLMM_CTL_FUNC_MASK | TLMM_CTL_OE | TLMM_CTL_PULL_MASK | TLMM_CTL_DRV_MASK);
        WRITE_REGISTER_ULONG((volatile ULONG *)(c->Tlmm + TLMM_IO(g[i])), 0);   /* salida 0 */
        WRITE_REGISTER_ULONG((volatile ULONG *)(c->Tlmm + TLMM_CTL(g[i])), CtlBase[i]);
        HxLog("CW: GPIO%u CTL %08X -> %08X, entrada=%u", g[i], ctl, CtlBase[i], PinIn(c, g[i]));
    }
    /* Recuperación del bus: hasta 9 pulsos de reloj mientras SDA esté abajo. */
    for (ULONG k = 0; k < 9 && !SDA_IN(); k++) { SCL_LO(); DLY(); (VOID)SclHi(c); DLY(); }
    Stop(c);
    if (!SDA_IN() || !PinIn(c, BB_SCL)) {
        HxLog("CW: el bus sigue bloqueado (SDA=%u SCL=%u)", SDA_IN(), PinIn(c, BB_SCL));
        return STATUS_DEVICE_BUSY;
    }
    return STATUS_SUCCESS;
}

NTSTATUS CwBbRead(PDEVICE_CONTEXT c, UCHAR Addr, UCHAR Reg, UCHAR *Data, ULONG Len)
{
    KIRQL old;
    NTSTATUS s = STATUS_SUCCESS;
    KeRaiseIrql(DISPATCH_LEVEL, &old);       /* que el reloj no se quede parado a medias */
    if (!Start(c))                              { s = STATUS_IO_TIMEOUT; goto done; }
    if (!WriteByte(c, (UCHAR)(Addr << 1)))      { s = STATUS_NO_SUCH_DEVICE; goto stop; }
    if (!WriteByte(c, Reg))                     { s = STATUS_DEVICE_PROTOCOL_ERROR; goto stop; }
    if (!Start(c))                              { s = STATUS_IO_TIMEOUT; goto done; }   /* inicio repetido */
    if (!WriteByte(c, (UCHAR)((Addr << 1) | 1))) { s = STATUS_NO_SUCH_DEVICE; goto stop; }
    for (ULONG i = 0; i < Len; i++) Data[i] = ReadByte(c, i + 1 < Len);
stop:
    Stop(c);
done:
    KeLowerIrql(old);
    return s;
}
