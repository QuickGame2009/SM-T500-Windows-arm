/* t500gpu_programas.h - cuanta GPU se lleva cada programa (T500Gpu).  Los contadores solo suben: hay que restar dos lecturas. */
#pragma once
#include "t500gpu.h"
#define IOCTL_T500GPU_PROGRAMAS T500GPU_IOCTL(13)   /* sale T500GPU_PROGRAMA [T500GPU_N_PROGRAMAS] */
#define T500GPU_N_PROGRAMAS 24
typedef struct { unsigned int Pid, Trabajos; unsigned long long Us; char Nombre[16]; } T500GPU_PROGRAMA;
