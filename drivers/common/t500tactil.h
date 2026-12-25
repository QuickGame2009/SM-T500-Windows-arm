/* t500tactil.h - \\.\T500Tactil (HimaxSpiTouch): mandar los movimientos del dedo de uno en uno mientras se arrastra una ventana.
 * Windows pone en cola todos los toques; si el programa tarda en cada uno (Edge al cambiar de tamano), la ventana sigue moviendose segundos despues.
 * Con el freno puesto, un movimiento solo sale si se ha pedido con SIGUE (o si han pasado 250 ms).  Apoyar y levantar dedos sale siempre.
 * El freno se quita solo al cerrar la conexion.  Lo usa apps/T500Ventanas. */
#pragma once
#define IOCTL_T500TACTIL_FRENO CTL_CODE(FILE_DEVICE_UNKNOWN, 0x940, METHOD_BUFFERED, FILE_ANY_ACCESS)     /* entra ULONG: 1 pone, 0 quita */
#define IOCTL_T500TACTIL_SIGUE CTL_CODE(FILE_DEVICE_UNKNOWN, 0x941, METHOD_BUFFERED, FILE_ANY_ACCESS)     /* entra ULONG (ms, 500 como mucho): deja pasar uno y espera a que salga */
