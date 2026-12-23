/* t500gpu.h - lo que un programa le pide a T500Gpu (\\.\T500Gpu).  Lo usan el driver y nuestro Mesa (freedreno). */
#pragma once
#define T500GPU_VERSION 1u
#define T500GPU_IOCTL(n) CTL_CODE(FILE_DEVICE_UNKNOWN, 0x920 + (n), METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_T500GPU_INFO    T500GPU_IOCTL(0)      /* sale T500GPU_INFO */
#define IOCTL_T500GPU_NUEVA   T500GPU_IOCTL(1)      /* entra y sale T500GPU_MEM: pedir memoria que ven el programa y la GPU */
#define IOCTL_T500GPU_SUELTA  T500GPU_IOCTL(2)      /* entra ULONG (id); se libera de verdad cuando la GPU acabe con lo ya mandado */
#define IOCTL_T500GPU_MANDA   T500GPU_IOCTL(3)      /* entra T500GPU_TRABAJO, sale ULONG (numero de trabajo) */
#define IOCTL_T500GPU_ESPERA  T500GPU_IOCTL(4)      /* entra T500GPU_ESPERA; STATUS_TIMEOUT -> ERROR_TIMEOUT */

typedef struct { unsigned int Version, Gpu, Chip, Gmem, GmemBase, MHz, Trabajo, Cuelgues; } T500GPU_INFO;     /* Trabajo: el ultimo acabado */
typedef struct { unsigned long long Dir; unsigned int Tam, Marcas, Id, Va; } T500GPU_MEM;     /* Dir: en el programa; Va: en la GPU.  Marcas: 0 */
#define T500GPU_MAX_IB 64
typedef struct { unsigned int N, Nada; struct { unsigned int Va, Bytes; } Ib[T500GPU_MAX_IB]; } T500GPU_TRABAJO;
typedef struct { unsigned int Trabajo, Ms; } T500GPU_ESPERA;
