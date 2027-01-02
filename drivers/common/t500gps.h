/*
 * t500gps.h - entre T500Wifi (tiene el modem, y con el los satelites) y T500Gps (el GPS que ve Windows).
 * Un objeto de aviso, \Callback\T500Gps: Argument1 dice que pasa y Argument2 lleva el dato, que solo vale durante el aviso.  Todo a PASSIVE.
 * Los decimales van tal cual llegan, en bits (float o double de IEEE): en el nucleo no se hacen cuentas con ellos.
 */
#pragma once
/* una hora que no sea 0, que es "nunca".  Con | 1 salia un milisegundo del futuro */
static __inline ULONG NoCero(ULONG T) { return T ? T : 1; }
#define T500GPS_OBJETO L"\\Callback\\T500Gps"
enum { T500GPS_EMPEZAR = 1, T500GPS_PARAR, T500GPS_ESTAS,                /* de T500Gps */
       T500GPS_LISTO = 0x10, T500GPS_NO_ESTA, T500GPS_POSICION };        /* de T500Wifi.  La ultima, con T500GPS_DATO */
enum { TG_ALTURA = 1, TG_VELOCIDAD = 2, TG_RUMBO = 4, TG_DUDA = 8, TG_DOP = 16, TG_HORA = 32 };      /* que campos valen */
typedef struct { ULONG Num, Usado, Altura, Rumbo, Fuerza; } T500GPS_SATELITE;                           /* los tres ultimos, float */
typedef struct {
    ULONG Tam, Vale, Final;
    ULONG64 Lat, Lon;                            /* double, grados */
    ULONG Altura, Velocidad, Rumbo;              /* float: m sobre el mar, m/s, grados */
    ULONG Duda, Confianza;                       /* float: m; en % */
    ULONG Pdop, Hdop, Vdop;                      /* float */
    ULONG64 Utc;                                 /* ms desde 1970 */
    ULONG N; T500GPS_SATELITE Sat[64];
} T500GPS_DATO;
