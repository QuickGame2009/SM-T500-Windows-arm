/* t500venus.h - como hablan los programas con el driver T500Venus (descodificador de video).
 *
 *   h = CreateFile("\\\\.\\T500Venus", GENERIC_READ, ...)
 *   ABRIR    enciende Venus y abre una sesion (solo hay una a la vez: ERROR_BUSY si la tiene otro)
 *   DATOS    una imagen comprimida entera (Annex B) con su marca de tiempo; ERROR_BUSY = no hay hueco, reintentar
 *   ESPERAR  que hay de nuevo (hasta Ms milisegundos)
 *   IMAGEN   copia la imagen Indice en NV12 (Paso bytes por fila) y devuelve la memoria a Venus; sin salida = no copiarla
 *   CERRAR   cierra la sesion (tambien al cerrar h).  Venus se apaga solo si pasan 5 s sin que nadie lo use. */
#pragma once
#define T500VENUS_VERSION 1

#define VENUS_H264 1
#define VENUS_HEVC 2
#define VENUS_VP9  3
#define VENUS_EN_ORDEN 0x100                         /* con el codec: dar cada imagen segun se descodifica, no en el orden de verlas (H.264) */

typedef struct { ULONG Version, Codec, Ancho, Alto; } VENUS_ABRIR;

#define VENUS_FIN 1                                 /* Flags: no hay mas datos; vaciar lo que quede (Tam = 0) */
typedef struct { ULONG64 Ts; ULONG Flags, Tam; } VENUS_DATOS;       /* detras van los Tam bytes */

#define VENUS_NADA   0
#define VENUS_LISTA  1                              /* hay una imagen: pedirla con IMAGEN */
#define VENUS_ACABADO 2                             /* tras VENUS_FIN, ya han salido todas */
typedef struct { ULONG Que, Indice; ULONG64 Ts; ULONG Ancho, Alto, Huecos, Pendientes; } VENUS_AVISO;   /* Huecos: cuantos DATOS caben */

typedef struct { ULONG Indice, Paso; } VENUS_IMAGEN;

#define IOCTL_VENUS_ABRIR   CTL_CODE(FILE_DEVICE_UNKNOWN, 0x910, METHOD_BUFFERED,   FILE_ANY_ACCESS)
#define IOCTL_VENUS_DATOS   CTL_CODE(FILE_DEVICE_UNKNOWN, 0x911, METHOD_BUFFERED,   FILE_ANY_ACCESS)
#define IOCTL_VENUS_ESPERAR CTL_CODE(FILE_DEVICE_UNKNOWN, 0x912, METHOD_BUFFERED,   FILE_ANY_ACCESS)   /* entra ULONG Ms, sale VENUS_AVISO */
#define IOCTL_VENUS_IMAGEN  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x913, METHOD_OUT_DIRECT, FILE_ANY_ACCESS)
#define IOCTL_VENUS_CERRAR  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x914, METHOD_BUFFERED,   FILE_ANY_ACCESS)
#define IOCTL_VENUS_NOTA    CTL_CODE(FILE_DEVICE_UNKNOWN, 0x915, METHOD_BUFFERED,   FILE_ANY_ACCESS)   /* texto para el registro; solo con Parameters\\Notas = 1 */
