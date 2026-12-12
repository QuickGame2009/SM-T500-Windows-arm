#pragma once
#include "device.h"
/* I2C por software en GPIO4/5 (bus 1) o GPIO6/7 (bus 2). Ver i2cbb.c. */
NTSTATUS BbInit (PDEVICE_CONTEXT Ctx, ULONG Bus);
NTSTATUS BbRead (PDEVICE_CONTEXT Ctx, ULONG Bus, UCHAR Addr, UCHAR Reg, UCHAR *Data, ULONG Len);
NTSTATUS BbWrite(PDEVICE_CONTEXT Ctx, ULONG Bus, UCHAR Addr, UCHAR Reg, const UCHAR *Data, ULONG Len);
BOOLEAN  BbProbe(PDEVICE_CONTEXT Ctx, ULONG Bus, UCHAR Addr);
VOID     BbScan (PDEVICE_CONTEXT Ctx, ULONG Bus);
