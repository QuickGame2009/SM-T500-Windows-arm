/* t500gpu.h - lo que un programa le pide a T500Gpu (\\.\T500Gpu).  Lo usan el driver y nuestro Mesa (freedreno). */
#pragma once
#define T500GPU_VERSION 2u
#define T500GPU_IOCTL(n) CTL_CODE(FILE_DEVICE_UNKNOWN, 0x920 + (n), METHOD_BUFFERED, FILE_ANY_ACCESS)
#define IOCTL_T500GPU_INFO    T500GPU_IOCTL(0)      /* sale T500GPU_INFO */
#define IOCTL_T500GPU_NUEVA   T500GPU_IOCTL(1)      /* entra y sale T500GPU_MEM: pedir memoria que ven el programa y la GPU */
#define IOCTL_T500GPU_SUELTA  T500GPU_IOCTL(2)      /* entra ULONG (id); se libera de verdad cuando la GPU acabe con lo ya mandado */
#define IOCTL_T500GPU_MANDA   T500GPU_IOCTL(3)      /* entra T500GPU_TRABAJO, sale ULONG (numero de trabajo) */
#define IOCTL_T500GPU_ESPERA  T500GPU_IOCTL(4)      /* entra T500GPU_ESPERA; STATUS_TIMEOUT -> ERROR_TIMEOUT */
#define IOCTL_T500GPU_CACHE   T500GPU_IOCTL(5)      /* entra ULONG (id): antes de leer con el procesador lo que haya escrito la GPU en memoria con cache */
#define IOCTL_T500GPU_COMPARTE T500GPU_IOCTL(6)     /* entra ULONG (id), sale ULONG (nombre): para que la abra otro programa */
#define IOCTL_T500GPU_ABRE     T500GPU_IOCTL(7)     /* entra T500GPU_MEM con el nombre en Id, sale T500GPU_MEM.  Misma memoria y misma Va */
#define IOCTL_T500GPU_ENVUELVE T500GPU_IOCTL(8)     /* entra T500GPU_MEM con Dir y Tam (paginas enteras del programa) y Marcas (como las tenga el programa), sale T500GPU_MEM: la GPU ve esas mismas paginas */
/* solo para otros drivers */
#define IOCTL_T500GPU_K_ABRE   T500GPU_IOCTL(9)     /* entra ULONG (nombre), sale T500GPU_K: las paginas, sujetas hasta K_SUELTA */
#define IOCTL_T500GPU_K_SUELTA T500GPU_IOCTL(10)    /* entra T500GPU_K */
#define IOCTL_T500GPU_K_ENVUELVE T500GPU_IOCTL(11)  /* entra T500GPU_K con Mdl (paginas sujetas, sin cache: si sale bien se las queda) y Tam, sale T500GPU_MEM en el programa que llama */
#define IOCTL_T500GPU_K_ULTIMO T500GPU_IOCTL(12)    /* sale T500GPU_CUENTA */
typedef struct { unsigned int Mandado, MHz; unsigned long long Us; } T500GPU_CUENTA;     /* ultimo trabajo mandado; cuanto lleva trabajado la GPU desde siempre */
typedef struct { void *Mem, *Mdl; unsigned int Tam, Cache; } T500GPU_K;

typedef struct { unsigned int Version, Gpu, Chip, Gmem, GmemBase, MHz, Trabajo, Cuelgues; } T500GPU_INFO;     /* Trabajo: el ultimo acabado */
#define T500GPU_CON_CACHE 1u           /* para leer el resultado con el procesador; no vale para escribir en ella */
typedef struct { unsigned long long Dir; unsigned int Tam, Marcas, Id, Va; } T500GPU_MEM;     /* Dir: en el programa; Va: en la GPU.  Marcas: 0 o T500GPU_CON_CACHE */
#define T500GPU_MAX_IB 64
typedef struct { unsigned int N, Nada; struct { unsigned int Va, Bytes; } Ib[T500GPU_MAX_IB]; } T500GPU_TRABAJO;
typedef struct { unsigned int Trabajo, Ms; } T500GPU_ESPERA;
