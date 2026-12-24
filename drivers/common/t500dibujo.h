/* t500dibujo.h - lo que comparten T500Dibujo (la tarjeta grafica) y la DLL de Direct3D (nuestro Mesa). */
#pragma once
#define T500D_MAGIA 0x35443354u
/* lo que acompana a cada memoria compartida.  Nombre: el de T500Gpu (IOCTL_T500GPU_ABRE); 0 si no tiene.  Dxgi: DXGI_FORMAT; Formato: D3DDDIFORMAT */
typedef struct { unsigned int Magia, Tam, Ancho, Alto, Paso, Formato, Nombre, Dxgi, Marcas, Clase, Libre[2]; } T500D_MEM;      /* Clase: las que pide Windows: 1 a 3, o 16 + tipo de GDI */
typedef struct { unsigned int Magia, Version; } T500D_INFO;
/* D3DKMTEscape: las mismas ordenes que \\.\T500Gpu, a traves de la tarjeta, para los programas que no pueden abrir el dispositivo */
#define T500D_DATOS 1000
#define T500D_ENVUELVE 0xA10Cu        /* Codigo: Datos entra el D3DKMT_HANDLE de una imagen de Windows que este puesta; sale su nombre en T500Gpu y el id con el que soltarla (IOCTL_T500GPU_SUELTA por aqui) */
#define T500D_DICE  0xD1CEu           /* Codigo: Datos es una linea para el registro del driver */
typedef struct { unsigned int Magia, Codigo, Entra, Sale; int Estado; unsigned int Hechos; unsigned char Datos[T500D_DATOS]; } T500D_ESCAPE;
