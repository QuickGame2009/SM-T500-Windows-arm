/* t500dsp.h - lo que T500Dsp (el ADSP) ofrece a T500Audio (la tarjeta de sonido de Windows).
 * Se pide con una orden interna, que solo puede mandar otro driver.  Quien la pide guarda el FILE_OBJECT abierto mientras use las funciones:
 * asi T500Dsp no se descarga por debajo. */
#pragma once
#define T500DSP_NOMBRE L"\\Device\\T500Dsp"
#define IOCTL_T500DSP_SONIDO CTL_CODE(FILE_DEVICE_UNKNOWN, 0x930, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define T500DSP_VERSION 2                /* 2: tambien graba */
#define T500DSP_TROZO   1920            /* 10 ms a 48 kHz, 16 bits, estereo: se lee de la memoria de Windows de trozo en trozo */
#define T500DSP_COLA    6               /* trozos que van por delante, ya en el ADSP */
typedef VOID T500DSP_AVISO(PVOID Ctx);  /* a DISPATCH_LEVEL, y con el cerrojo cogido: no llamar desde ahi a las de abajo */
typedef struct _T500DSP_LADO {
    BOOLEAN (*Abrir)(PUCHAR Base, ULONG Tam, ULONG CadaCuanto, T500DSP_AVISO *Aviso, PVOID Ctx);      /* memoria circular, no paginada; CadaCuanto: bytes entre avisos, 0 = sin avisos.  FALSE: ya hay otro */
    VOID (*Cerrar)(PVOID Ctx);          /* al volver ya no se toca esa memoria ni se avisa */
    VOID (*Marcha)(PVOID Ctx, BOOLEAN Si);
    VOID (*AlPrincipio)(PVOID Ctx);
    ULONG64 (*Posicion)(PVOID Ctx);     /* bytes gastados (o grabados) desde el principio.  Hasta DISPATCH_LEVEL */
} T500DSP_LADO;
typedef struct _T500DSP_SONIDO { ULONG Version; T500DSP_LADO Suena, Graba; } T500DSP_SONIDO;
