/*
 * interfaz.h - T500Wifi: lo que une las dos mitades del driver.
 *   red.cpp    habla con Windows (WiFiCx, NetAdapterCx): recibe ordenes y paquetes, y los deja aqui
 *   nucleo.c   habla con la radio y contesta.  Un solo hilo
 */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif

enum { Q_NADA, Q_BUSCAR, Q_CONECTAR, Q_CAMBIAR, Q_DESCONECTAR, Q_REINICIAR, Q_RADIO, Q_MODO, Q_CLAVES, Q_CLAVES_FUERA, Q_SAE, Q_DESCUBRIR, Q_ESCUCHAR, Q_ANUNCIAR, Q_PEDIR, Q_RESPONDER, Q_GRUPO, Q_CERRAR, Q_DEJAR_ENTRAR };   /* ordenes de Windows */
enum { A_FIN, A_REDES, A_ASOCIADO, A_DESASOCIADO, A_ENLACE, A_RADIO, A_SAE, A_MEJOR = 8, A_ACCION = 20, A_PIDE_ENTRAR, A_CANAL };                                                      /* avisos nuestros */

typedef struct _ENCARGO {
    LIST_ENTRY Lista;
    PVOID Req;                  /* si Windows espera la respuesta (las claves); si no, NULL: ya se le dijo "recibido" */
    ULONG Que, Tx, N;           /* Tx: numero de la orden, para avisar luego de que ha terminado */
    USHORT Puerto;
    UCHAR D[1];                 /* sus campos, sin la cabecera */
} ENCARGO;

/* De red.cpp, las usa el nucleo (a PASSIVE) */
ENCARGO *RedEncargo(BOOLEAN Sae);                                       /* siguiente orden, o NULL.  Sae: solo las de WPA3 */
VOID RedSuelta(ENCARGO *E, LONG Estado);                                /* acabada: contesta si hay Req, y libera */
VOID RedAviso(ULONG Aviso, ULONG Que, ULONG Tx, USHORT Puerto, LONG Estado, const UCHAR *D, ULONG N);
BOOLEAN RedAbortar(ULONG Tx);                                           /* ha pedido Windows dejarla? */
/* Cual: 0 = la tarjeta de siempre, 1 = la del grupo de Wi-Fi Direct */
ULONG RedSaca(ULONG Cual, UCHAR *B, ULONG Cabe);                                 /* copia el siguiente paquete que sale; 0 = no hay; > Cabe = no cabe */
VOID RedSacado(ULONG Cual);                                              /* ese ya esta */
BOOLEAN RedMete(ULONG Cual, const UCHAR *H, ULONG Nh, const UCHAR *D, ULONG N, ULONG Suma);   /* un paquete que llega: cabecera y resto; FALSE si no habia sitio.  Suma: 1 = la de IP esta bien, 2 = la de TCP o UDP */
VOID RedToca(VOID);                                                     /* despertar a Windows si hay algo hecho */

/* Del nucleo, las usa red.cpp */
extern KEVENT g_Trabajo;                                                /* hay algo que hacer */
extern volatile ULONG64 g_Cuenta[6];                                    /* paquetes que salen, llegan, salen mal, llegan mal; bytes que salen, llegan */
extern volatile BOOLEAN g_Denso;                                        /* mucho trafico: el hilo ya da vueltas solo, no hace falta despertarlo */
extern volatile ULONG g_Prisa;                                          /* lo que pide Windows: 0 y 1 puede dormir; 2 que conteste rapido, 3 que corra, 4 sin dormir */
extern volatile BOOLEAN g_PantallaFuera;
/* Wi-Fi Direct: numeros que Windows da a sus dos piezas.  El aparato busca y se empareja; el papel es la tarjeta que entra en un grupo */
#define SIN_PUERTO 0xFFFF
extern volatile USHORT g_PAparato, g_PPapel;
extern volatile LONG g_Llegan; extern ULONG g_Dicho[400];                   /* ordenes de Windows: numero y puerto de las primeras */
extern ULONG g_Variante;                                                 /* con que datos se ofrece Wi-Fi Direct; 0 = no se ofrece */
extern volatile LONG g_Buscadas;                                        /* busquedas que ha pedido Windows */
extern UCHAR g_DirPapel[6], g_DirAparato[6];                                             /* la direccion de esa tarjeta */
BOOLEAN NucleoDirecto(VOID);                                            /* hay que ofrecer Wi-Fi Direct a Windows? */
VOID NucleoVuelca(PCSTR Que, ULONG Id, ULONG Puerto, const UCHAR *D, ULONG N);
NTSTATUS NucleoEmpezar(UCHAR Mac[6]);                                   /* PASSIVE.  La primera vez espera a que la radio diga su direccion */
VOID NucleoParar(VOID); BOOLEAN NucleoRelevo(VOID);
VOID NucleoApagar(VOID);
VOID NucleoLog(PCSTR Que, ULONG A, ULONG B);
#ifdef __cplusplus
}
#endif
