/* t500video.h - ensenar video en una capa propia de la pantalla (DPU) del SM-T500, por debajo del escritorio.
 *
 * Los programas lo piden al driver T500Venus (\\.\T500Venus, GENERIC_READ) y este se lo pasa a T500Display:
 *   IOCTL_VIDEO_MOSTRAR  ensena una imagen NV12: la primera que tiene lista Venus (VID_VENUS; se le devuelve) o una de la memoria
 *                        del programa (va como "salida" de DeviceIoControl).  Vuelve cuando ya esta girada; sale en el siguiente refresco.
 *   IOCTL_VIDEO_SITIO    la misma imagen en otro sitio o con otras opciones (mover la ventana, sacar los controles en pausa).
 *   IOCTL_VIDEO_QUITAR   vuelve al escritorio de siempre.  Tambien al cerrar h, y solo si pasan 2 s sin ninguna orden (el
 *                        programa se ha colgado): en pausa hay que repetir SITIO o ESTADO.
 *   IOCTL_VIDEO_ESTADO   que hay y como va.
 *   IOCTL_VIDEO_ROTADOR  quien gira el escritorio (solo administrador, para pruebas): 0 la CPU, 1 la CPU copia y el rotador gira,
 *                        2 el rotador lee la imagen de Windows directamente.
 * Solo un programa a la vez (ERROR_BUSY).
 *
 * El programa pinta su ventana de T500VIDEO_CLAVE donde quiere que se vea el video.  Lo que pinte encima (controles, subtitulos) y
 * las ventanas o menus de otros programas lo tapan, punto a punto.  Con VID_SOLO se apaga la capa del escritorio: solo se ve
 * el video, con lo que sobre en negro. */
#pragma once
#define T500VIDEO_VERSION 1
#define T500VIDEO_CLAVE   0x00020103u       /* 0x00RRGGBB: casi negro, para que un punto suelto de ese color no se note */

#define VID_VENUS    0x01                   /* la imagen es la Indice de Venus */
#define VID_SOLO     0x02                   /* sin escritorio */
#define VID_CPU      0x04                   /* que gire la CPU aunque haya rotador (pruebas) */
#define VID_BT601    0x08                   /* colores BT.601; si no, BT.709 */
#define VID_COMPLETO 0x10                   /* niveles 0-255; si no, 16-235 */
#define VID_GIRO(n)  (((n) & 3) << 8)       /* girar antes la imagen n cuartos de vuelta a la derecha (videos de movil) */

typedef struct {
    ULONG Version, Flags, Indice;
    ULONG Ancho, Alto, Paso;                /* de la imagen en memoria: NV12, el color justo detras del brillo.  Con VID_VENUS no se miran */
    LONG  X, Y, An, Al;                     /* donde, en puntos del escritorio; puede salirse de la pantalla */
} VIDEO_MOSTRAR;

#define VIDEO_NADA    0
#define VIDEO_SOLO    1
#define VIDEO_VENTANA 2
typedef struct {
    ULONG Version;
    ULONG Lista, Rotador;                   /* Rotador: bit 0 gira el escritorio, bit 1 gira NV12, bit 2 avisa por interrupcion */
    ULONG EscAncho, EscAlto, Giro;          /* el escritorio, y como esta girado respecto al panel (1, 2, 3, 4 = 0, 90, 180, 270) */
    ULONG Estado, Quiere;                   /* lo que se ve y lo pedido: la ventana espera a que Windows pinte una vez */
    ULONG Imagenes, UsGiro, UsGiroPeor, UsTotal;     /* de video: cuantas, y microsegundos en girar la ultima, la peor y todas */
    ULONG Cortes, Refrescos;                /* veces que a la DPU le faltaron datos; refrescos de la pantalla */
    ULONG ModoEsc, EscN, EscUs, EscPeor, EscMpix;   /* escritorio desde el ultimo cambio de modo: imagenes, us, la peor, millones de puntos */
    ULONG RotFallos, RotMhz;
} VIDEO_ESTADO;

#define IOCTL_VIDEO_MOSTRAR CTL_CODE(FILE_DEVICE_UNKNOWN, 0x916, METHOD_IN_DIRECT, FILE_ANY_ACCESS)
#define IOCTL_VIDEO_QUITAR  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x917, METHOD_BUFFERED,  FILE_ANY_ACCESS)
#define IOCTL_VIDEO_ESTADO  CTL_CODE(FILE_DEVICE_UNKNOWN, 0x918, METHOD_BUFFERED,  FILE_ANY_ACCESS)
#define IOCTL_VIDEO_ROTADOR CTL_CODE(FILE_DEVICE_UNKNOWN, 0x919, METHOD_BUFFERED,  FILE_WRITE_ACCESS)
#define IOCTL_VIDEO_SITIO   CTL_CODE(FILE_DEVICE_UNKNOWN, 0x91A, METHOD_BUFFERED,  FILE_ANY_ACCESS)     /* entra VIDEO_MOSTRAR */

#ifdef T500VIDEO_NUCLEO
/* Entre T500Venus y T500Display: \Callback\T500Video.  Argument1 = T500VIDEO_MAGIA, Argument2 = VIDEO_PEDIDO; a PASSIVE_LEVEL, y
 * ExNotifyCallback no vuelve hasta que T500Display ha acabado.  Si nadie contesta, St se queda como estaba. */
#define T500VIDEO_MAGIA   ((PVOID)(ULONG_PTR)0x54355631)
#define PED_MOSTRAR 1
#define PED_SITIO   2
#define PED_QUITAR  3
#define PED_ESTADO  4
#define PED_ROTADOR 5
#define PED_APAGAR  6                       /* Windows se apaga o se reinicia con normalidad */
typedef struct {
    ULONG Tam, Que;
    NTSTATUS St;
    VIDEO_MOSTRAR M;
    const PFN_NUMBER *Pfn;                  /* paginas de la imagen */
    ULONG Paginas, Desde, Uv;               /* Desde: primer byte dentro de la primera pagina; Uv: donde empieza el color */
    PUCHAR Va;                              /* la misma imagen, para la CPU */
    BOOLEAN Limpiar;                        /* la ha escrito la CPU: hay que vaciar la cache para que la vea el rotador */
    VIDEO_ESTADO E;
    ULONG Modo;
} VIDEO_PEDIDO;
#endif
