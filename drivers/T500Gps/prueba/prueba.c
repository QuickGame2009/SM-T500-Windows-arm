// Las sesiones de T500Gps en un PC con Linux:  sh corre.sh <carpeta con gnssdriver.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <assert.h>
typedef uint32_t ULONG,DWORD; typedef int32_t LONG,BOOL,NTSTATUS; typedef uint8_t BYTE,UCHAR,BOOLEAN; typedef uint16_t WCHAR,USHORT; typedef char CHAR; typedef uint64_t ULONG64; typedef int64_t LONG64,LONGLONG; typedef void VOID,*PVOID;
typedef struct{DWORD dwLowDateTime,dwHighDateTime;}FILETIME; typedef struct{LONGLONG QuadPart;}LARGE_INTEGER;
#define TRUE 1
#define FALSE 0
#define MAX_PATH 260
#define ANYSIZE_ARRAY 1
#define NTDDI_WINBLUE 1
#define NTDDI_VERSION 2
#define WINAPI_FAMILY_PARTITION(x) 1
#define DEFINE_GUID(...)
#define RtlCopyMemory memcpy
#define RtlZeroMemory(a,b) memset(a,0,b)
#define ARRAYSIZE(a) (sizeof(a)/sizeof(a[0]))
#define min(a,b) ((a)<(b)?(a):(b))
#define STATUS_SUCCESS 0
#define STATUS_NOT_SUPPORTED ((NTSTATUS)0xC00000BB)
#define STATUS_DEVICE_BUSY ((NTSTATUS)0x80000011)
#define STATUS_INVALID_DEVICE_STATE ((NTSTATUS)0xC0000184)
#define STATUS_NOT_FOUND ((NTSTATUS)0xC0000225)
#define KeQuerySystemTime(t) ((t)->QuadPart=77)
#include "gnssdriver.h"
#include "../../common/t500gps.h"
#include "../src/sesiones.h"
static ULONG F(float f){ULONG v;memcpy(&v,&f,4);return v;}
static double D(ULONG64 v){double d;memcpy(&d,&v,8);return d;}
static GNSS_FIXSESSION_PARAM P(ULONG id,int tipo,ULONG exacta,ULONG cada){GNSS_FIXSESSION_PARAM p;memset(&p,0,sizeof p);p.Size=sizeof p;p.FixSessionID=id;p.SessionType=tipo;p.HorizontalAccuracy=exacta;if(tipo==3)p.ContinuousParam.PreferredInterval=cada;return p;}
static T500GPS_DATO Dato(float duda,int conf,int final){T500GPS_DATO d;memset(&d,0,sizeof d);d.Tam=sizeof d;double la=39.5,lo=-0.5;memcpy(&d.Lat,&la,8);memcpy(&d.Lon,&lo,8);d.Vale=TG_DUDA|TG_ALTURA|TG_DOP|TG_HORA;d.Duda=F(duda);d.Confianza=conf;d.Altura=F(61.25f);d.Pdop=F(1.5f);d.Utc=1798911000000ull;d.Final=final;d.N=2;d.Sat[0]=(T500GPS_SATELITE){7,1,F(45),F(120),F(42.5f)};d.Sat[1].Num=78;return d;}
int main(){GNSS_EVENT e;
 float v[]={0,1,-1,0.1f,12.5f,-180,359.99f,1e-30f,123456.7f};for(int i=0;i<9;i++)assert(D(Doble(F(v[i])))==(double)v[i]);assert(isnan(D(Doble(0x7fc00000)))&&isnan(D(NAN64)));
 assert(Entero(F(7))==7&&Entero(F(7.01f))==8&&Entero(F(0.2f))==1&&!Entero(F(0))&&!Entero(F(-3))&&Entero(F(16777216))==16777216&&Entero(F(1e20f))==0x7fffffff&&Entero(F(1e-9f))==1&&Entero(F(40000000))==40000000);
 // una vez: provisional mientras no llega a lo pedido, buena cuando llega
 GNSS_FIXSESSION_PARAM p=P(5,1,20,0);assert(!SesEncendido()&&SesEmpezar(&p,(PVOID)1,1000)==0&&SesEncendido());GNSS_FIXSESSION_PARAM q=P(6,1,20,0);assert(SesEmpezar(&q,0,1000)==STATUS_DEVICE_BUSY);
 assert(SesDe(5)==S_UNA&&SesDe(6)<0&&!g_Ses[S_UNA].Nueva);T500GPS_DATO d=Dato(40,63,1);SesLlega(&d,2000);assert(g_Ses[S_UNA].Nueva);memset(&e,0xA5,sizeof e);SesDa(S_UNA,&e,2000);
 assert(!g_Ses[S_UNA].Nueva&&e.Size==sizeof e&&e.EventType==GNSS_Event_FixAvailable&&e.EventDataSize==sizeof(GNSS_FIXDATA)&&e.FixData.FixSessionID==5&&!e.FixData.IsFinalFix&&!e.FixData.FixStatus);
 assert(e.FixData.BasicData.Latitude==39.5&&e.FixData.BasicData.Longitude==-0.5&&e.FixData.BasicData.Altitude==61.25&&isnan(e.FixData.BasicData.Speed)&&isnan(e.FixData.BasicData.Heading)&&e.FixData.AccuracyData.HorizontalAccuracy==70);
 assert(e.FixData.SatelliteData.SatelliteCount==2&&e.FixData.SatelliteData.SatelliteArray[0].SignalToNoiseRatio==42.5&&e.FixData.SatelliteData.SatelliteArray[0].UsedInPositiong&&!e.FixData.SatelliteData.SatelliteArray[1].UsedInPositiong);
 {ULONG64 t;memcpy(&t,&e.FixData.FixTimeStamp,8);assert(t/10000-11644473600000ull==1798911000000ull);}
 d=Dato(11,63,1);SesLlega(&d,3000);SesDa(S_UNA,&e,3000);assert(e.FixData.IsFinalFix&&e.FixData.AccuracyData.HorizontalAccuracy==20);
 d=Dato(300,63,1);SesLlega(&d,4000);SesDa(S_UNA,&e,4000);assert(!e.FixData.IsFinalFix);SesLlega(&d,17100);SesDa(S_UNA,&e,17100);assert(e.FixData.IsFinalFix);d.Final=0;SesLlega(&d,18000);SesDa(S_UNA,&e,18000);assert(!e.FixData.IsFinalFix);
 // seguido, a la vez, cada 5 s; y avisa si se pierde
 p=P(9,3,0,5);assert(!SesEmpezar(&p,(PVOID)2,20000)&&!g_Ses[S_SEGUIDO].Nueva&&!SesReloj(100000));d=Dato(5,95,1);int n=0;for(ULONG t=100000;t<121000;t+=1000){SesLlega(&d,t);if(g_Ses[S_SEGUIDO].Nueva){n++;SesDa(S_SEGUIDO,&e,t);assert(e.FixData.IsFinalFix&&e.FixData.FixSessionID==9&&e.FixData.AccuracyData.HorizontalAccuracy==5);}}assert(n==5);
 assert(!SesReloj(139000)&&SesReloj(141000)&&g_Ses[S_SEGUIDO].Nueva);SesDa(S_SEGUIDO,&e,141000);assert(e.FixData.FixStatus==STATUS_NOT_FOUND&&e.FixData.IsFinalFix&&!SesReloj(200000));SesLlega(&d,201000);assert(g_Ses[S_SEGUIDO].Nueva);SesDa(S_SEGUIDO,&e,201000);assert(!e.FixData.FixStatus);
 p=P(9,3,0,1);assert(!SesCambiar(&p)&&g_Ses[S_SEGUIDO].Cada==1000);p=P(8,3,0,1);assert(SesCambiar(&p)<0);p=P(9,1,0,1);assert(SesCambiar(&p)<0);p=P(12,2,0,0);assert(SesEmpezar(&p,0,0)==STATUS_NOT_SUPPORTED);
 // la ultima conocida: al momento, y sin encender nada
 p=P(30,4,0,0);memset(g_Ses,0,sizeof g_Ses);assert(!SesEmpezar(&p,0,0)&&!SesEncendido()&&g_Ses[S_ULTIMA].Nueva);SesDa(S_ULTIMA,&e,0);assert(!e.FixData.FixStatus&&e.FixData.BasicData.Latitude==39.5);g_HayDato=0;g_Ses[S_ULTIMA].Nueva=1;SesDa(S_ULTIMA,&e,0);assert(e.FixData.FixStatus&&!e.FixData.BasicData.Latitude);
 puts("SESIONES BIEN");}
