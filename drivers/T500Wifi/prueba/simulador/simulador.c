#include <unistd.h>
// simulacion: el hilo de verdad (qrtr.h, ficheros.h) contra un modem fingido
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <stddef.h>
#include <time.h>
#include <assert.h>
typedef uint32_t ULONG; typedef int32_t LONG; typedef uint8_t UCHAR,*PUCHAR,BOOLEAN; typedef uint16_t USHORT; typedef char CHAR; typedef const char *PCSTR; typedef const uint16_t *PCWSTR; typedef void VOID,*PVOID; typedef uint64_t ULONG64; typedef int64_t LONGLONG; typedef size_t SIZE_T; typedef int64_t LONG64;
typedef union { LONGLONG QuadPart; } LARGE_INTEGER;
#define TRUE 1
#define FALSE 0
#define ARRAYSIZE(a) (sizeof(a)/sizeof((a)[0]))
#define min(a,b) ((a)<(b)?(a):(b))
#define max(a,b) ((a)>(b)?(a):(b))
#define C_ASSERT(x) _Static_assert(x,"")
#define FIELD_OFFSET(t,f) ((ULONG)offsetof(t,f))
#define RtlCopyMemory memcpy
#define RtlMoveMemory memmove
#define RtlZeroMemory(a,n) memset((void*)(a),0,n)
#define _stricmp strcasecmp
#include <strings.h>
#define RtlStringCbPrintfA snprintf
#define ETIQ 0
#define POOL_FLAG_PAGED 0
static void*IEP(void*volatile*a,void*b){void*c=*a;*a=b;return c;}
#define InterlockedExchangePointer IEP
static LONG vivos; static void *ExAllocatePool2(int a,size_t n,int t){vivos++;return calloc(1,n);} static void ExFreePoolWithTag(void*p,int t){vivos--;free(p);}
static int duerme,inact;
static LARGE_INTEGER KeQueryPerformanceCounter(LARGE_INTEGER*f){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);LARGE_INTEGER r;r.QuadPart=t.tv_sec*1000000LL+t.tv_nsec/1000;if(f)f->QuadPart=1000000;return r;}
typedef void *HANDLE; static HANDLE SmmuTurno(void) { return 0; } static void SmmuFin(HANDLE h) { }
static ULONG g_Apcs_; 
#define Dsb() __sync_synchronize()
static ULONG R32(void*b,ULONG o);static VOID W32(void*b,ULONG o,ULONG v);
static void *g_Apcs;
#define AVISO_GLINK 1
static VOID Log(PCSTR f,...){va_list a;va_start(a,f);printf("   ");vprintf(f,a);printf("\n");va_end(a);}
static void Modem(void);
static VOID Espera(ULONG n){Modem();}
static ULONG desc[8] __attribute__((aligned(8))); static UCHAR f1[0x4000],f2[0x4000]; static BOOLEAN hayrx;
static PVOID SmemBuscar(ULONG i,ULONG*t){ if(i==480&&hayrx){*t=0x4000;return f2;} *t=0;return 0;}
static PVOID SmemCrear(ULONG i,ULONG p,ULONG*t){*t=p;return i==478?(void*)desc:f1;}
#define L(x) u##x

#include <sys/mman.h>
typedef union{LONGLONG QuadPart;}PHYSICAL_ADDRESS; typedef struct{int x;}KEVENT; static KEVENT g_Fin;
#define KeReadStateEvent(x) 0
#define ROUND_TO_PAGES(x) (((x)+4095)&~4095)
#define MmWriteCombined 0
#define MmCached 1
static void CacheLinea(ULONG64 a);      /* la memoria con cache: la radio escribe en otra copia, y solo se ve al vaciar la linea */
#define UNREFERENCED_PARAMETER(x) (void)x
#define RtlSecureZeroMemory(a,n) memset(a,0,n)
#define B_FATAL 1
static ULONG Smp2pEstado(void){return 2;}
static void*MmAllocateContiguousMemorySpecifyCache(size_t n,PHYSICAL_ADDRESS a,PHYSICAL_ADDRESS b,PHYSICAL_ADDRESS c,int k){void*p=mmap(0,n,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_32BIT,-1,0);return p==MAP_FAILED?0:p;}
static PHYSICAL_ADDRESS MmGetPhysicalAddress(void*p){PHYSICAL_ADDRESS r;r.QuadPart=(LONGLONG)p;return r;}
#define CON_RADIO

typedef struct _LE{struct _LE*F,*B;}LIST_ENTRY;typedef int NTSTATUS;static ULONG akm=2;static int mudo,noasoc;int tkip;
#include "qrtr.h"
#include "ficheros.h"
static BOOLEAN DiscoLee(PCSTR r,PUCHAR*D,ULONG*N){if(strcmp(r,"bdwlan.bin"))return 0;*N=26328;*D=malloc(*N);for(int i=0;i<*N;i++)(*D)[i]=i*7;vivos++;return 1;}
#include "wlfw.h"
#include "radio.h"
#include "redes.h"
#include "interfaz.h"
#include "wdi.h"
#define WDI_RELEVO
#define RTL_CONSTANT_STRING(x) 0
#define UNICODE_STRING int
#define OBJECT_ATTRIBUTES int
#define InitializeObjectAttributes(a,b,c,d,e) (void)0
#define OBJ_KERNEL_HANDLE 0
#define OBJ_CASE_INSENSITIVE 0
#define NT_SUCCESS(s) ((s)>=0)
#define REG_QWORD 11
#define KeyValuePartialInformation 2
#define KEY_READ 0
#define KEY_WRITE 0
#define POOL_FLAG_NON_PAGED 0
#define FW_SESION L"T500Wifi"
typedef struct{ULONG TitleIndex,Type,DataLength;UCHAR Data[1];}KEY_VALUE_PARTIAL_INFORMATION;
static ULONG64 relevo_;static int MmIsAddressValid(void*p){return p!=0;}
static int ZwOpenKey(HANDLE*h,int a,int*o){*h=(HANDLE)1;return 0;}static int ZwClose(HANDLE h){return 0;}
static int ZwSetValueKey(HANDLE h,int*n,int t,int ty,void*d,ULONG k){assert(k==8);memcpy(&relevo_,d,8);return 0;}static int ZwDeleteValueKey(HANDLE h,int*n){relevo_=0;return 0;}
static int ZwQueryValueKey(HANDLE h,int*n,int c,void*v,ULONG k,ULONG*r){if(!relevo_)return -1;KEY_VALUE_PARTIAL_INFORMATION*i=v;i->DataLength=8;memcpy(i->Data,&relevo_,8);return 0;}
static PUCHAR g_Smem,g_Mutex,g_Part,g_Meta;static ULONG g_PartTam,g_PartLinea,g_MetaTam;static BOOLEAN g_Pas,g_EnMarcha;static ULONG*g_Sal,*g_Ent;
#include "relevo.h"
static struct{char n[24];ULONG v;}par[40];static ULONG*Par(const uint16_t*n){char s[24];int i=0;do s[i]=n[i];while(n[i++]&&i<23);for(i=0;par[i].n[0]&&strcmp(par[i].n,s);i++);strcpy(par[i].n,s);return&par[i].v;}
static BOOLEAN ParamPon(const uint16_t*n,ULONG v){*Par(n)=v;return 1;}
#define KeQuerySystemTime(t) ((t)->QuadPart=(time(0)+11644473600ll)*10000000ll)
#define KeQueryInterruptTime() ((ULONG64)Ms()*10000)
typedef struct{void(*f)(void*,void*,void*);}CALLBACK_OBJECT,*PCALLBACK_OBJECT;static CALLBACK_OBJECT cbo;static int avisos[3],ayp;static double glat=39.4913,glon=-0.4627;static ULONG avd,avsat,avus;static void GpsMira(ULONG q,void*d);
#define ExCreateCallback(a,b,c,d) (*(a)=&cbo,0)
#define ExRegisterCallback(a,b,c) ((a)->f=(void*)(b),(void*)1)
#define ExUnregisterCallback(x) (void)0
#define ObDereferenceObject(x) (void)0
#define ExNotifyCallback(a,b,c) GpsMira((ULONG)(size_t)(b),c)
#define OBJ_PERMANENT 0
#define KeSetEvent(a,b,c) (void)0
#define ULONG_PTR size_t
#include "gps.h"
static void GpsMira(ULONG q,void*d){if(q==0x13){ayp++;return;}assert(q>=0x10&&q<=0x12);avisos[q-0x10]++;if(q==0x12){T500GPS_DATO*x=d;double la;assert(x->Tam==sizeof*x);memcpy(&la,&x->Lat,8);assert(la==glat&&x->Vale==TG_DUDA);avd=x->Final;avsat=x->N;avus=0;for(ULONG i=0;i<x->N;i++)avus+=x->Sat[i].Usado;}}
// ---- modem fingido: lee f1 (desc[1] cabeza, desc[0] cola), escribe f2 (desc[3], desc[2])
static ULONG mh(void){return (desc[1]-desc[0])&0x3fff;}
static void mir(void*d,ULONG o,ULONG n){for(ULONG i=0;i<n;i++)((UCHAR*)d)[i]=f1[(desc[0]+o+i)&0x3fff];}
static void pasa(ULONG n){desc[0]=(desc[0]+((n+7)&~7))&0x3fff;}
typedef struct{ULONG n;UCHAR d[70000];}MS; static MS *cola[4000];static int cp,cu; // para enviar
static ULONG hu[200][2];static int hn;static BOOLEAN husa[200];
static void met(const void*d,ULONG n){ULONG h=desc[3];for(ULONG i=0;i<n;i++)f2[(h+i)&0x3fff]=((UCHAR*)d)[i];desc[3]=(h+((n+7)&~7))&0x3fff;}
static ULONG sitio(void){return 0x3fff-((desc[3]-desc[2])&0x3fff);}
static int fase,reuso=1; static UCHAR rx[80000];static ULONG rn;
static void Recibe(UCHAR*d,ULONG n); static int pidio;
static ULONG mide[]={0x400,0x400,0x2800,0x2800};
static void Modem(void){
  if(!fase){fase=1;hayrx=1;ULONG v[2]={0|(1<<16),1};met(v,8);ULONG o[4]={2|(7<<16),7,0,0};memcpy(o+2,"IPCRTR",7);met(o,16);ULONG o2[4]={2|(8<<16),3,0,0};memcpy(o2+2,"DS",3);met(o2,16);}
  while(mh()>=8){ULONG m[4];mir(m,0,8);ULONG c=m[0]&0xffff;
    if(c==0){pasa(8);ULONG r[2]={1|(1<<16),1};met(r,8);}
    else if(c==2){pasa(16);ULONG r[2]={4|((m[0]>>16)<<16),0};met(r,8);for(int i=0;i<4;i++){ULONG h[4]={5|(7<<16),1,mide[i],100+i};met(h,16);}
      cola[cu]=calloc(1,sizeof(MS));ULONG q[13]={1,2,0,0xfffffffe,0,20,1,0xfffffffe,2};memcpy(cola[cu]->d,q,52);cola[cu++]->n=52;}
    else if(c==5){mir(m,0,16);pasa(16);int k;for(k=0;k<hn&&hu[k][1]!=m[3];k++);hu[k][0]=m[2];hu[k][1]=m[3];husa[k]=0;if(k==hn)hn++;}
    else if(c==9||c==12){ULONG h[4];mir(h,0,16);assert(mh()>=16+h[2]);assert((h[0]>>16)==1);mir(rx+rn,16,h[2]);rn+=h[2];pasa(16+h[2]);if(!h[3]){ULONG id=h[1];assert(id>=100);ULONG r[2]={(14)|(7<<16),id};ULONG n=rn;rn=0;met(r,8);Recibe(rx,n);}}
    else if(c==7){pasa(8);ULONG h[4]={5|(7<<16),1,m[1]+100,104+pidio++};met(h,16);ULONG r[2]={8|(7<<16),1};met(r,8);}
    else if(c==8){pasa(8);} else if(c==14||c==6){pasa(8);for(int k=0;k<hn;k++)if(hu[k][1]==m[1])husa[k]=0;}
    else pasa(8);
  }
  while(cp<cu&&sitio()>cola[cp]->n+64&&hn){MS*m=cola[cp];int b=-1;for(int k=0;k<hn;k++)if(!husa[k]&&hu[k][0]>=m->n&&(b<0||hu[k][0]<hu[b][0]))b=k;
    if(b<0){int cabe=0;for(int k=0;k<hn;k++)if(hu[k][0]>=m->n)cabe=1;static ULONG pedi;if(!cabe&&pedi!=m->n){pedi=m->n;ULONG r[2]={7|(7<<16),m->n};met(r,8);}break;}
    husa[b]=1;ULONG a=(m->n+1)/2;a=(a+7)&~7;if(a>m->n)a=m->n;ULONG h[4]={9|(7<<16),hu[b][1],a,m->n-a};met(h,16);{ULONG t=desc[3];for(ULONG i=0;i<a;i++)f2[(t+i)&0x3fff]=m->d[i];desc[3]=(t+((a+7)&~7))&0x3fff;}
    if(m->n>a){h[0]=12|(7<<16);h[2]=m->n-a;h[3]=0;met(h,16);met(m->d+a,m->n-a);}
    free(m);cp++;}
}
// ---- QRTR del modem: solo WLFW
static void Manda(ULONG dep,ULONG ap,const void*d,ULONG n){MS*m=cola[cu++]=calloc(1,sizeof(MS));ULONG q[8]={1,1,0,dep,0,n,1,ap};memcpy(m->d,q,32);memcpy(m->d+32,d,n);m->n=32+((n+3)&~3);}
static UCHAR bdf[30000];static ULONG bdfn;static int encendida,trozos;
static ULONG tl(UCHAR*b,ULONG o,UCHAR t,const void*d,ULONG n){b[o]=t;b[o+1]=n;b[o+2]=n>>8;memcpy(b+o+3,d,n);return o+3+n;}
static void aviso(ULONG port,ULONG ord){UCHAR a[7]={4,1,0,ord,ord>>8,0,0};Manda(0x77,port,a,7);}
static const UCHAR*cam(const UCHAR*p,ULONG n,UCHAR t,ULONG*l){ULONG o=7;while(o+3<=n){ULONG k=p[o+1]|p[o+2]<<8;if(p[o]==t){*l=k;return p+o+3;}o+=3+k;}return 0;}
static int gpsn,gpsmal;static ULONG gpsord[99];static ULONG gport;static int aymal,aycabe=1024;static ULONG ayn;static UCHAR ayb[9000];
static ULONG gav(UCHAR*a,ULONG ord,ULONG o){a[0]=4;a[1]=1;a[2]=0;a[3]=ord;a[4]=ord>>8;a[5]=o-7;a[6]=(o-7)>>8;return o;}
static void GpsDa(int est,int con){UCHAR a[900];ULONG o=7,e=est,t=1;UCHAR s=1;float d=12.5f;o=tl(a,o,1,&e,4);o=tl(a,o,2,&s,1);if(con){o=tl(a,o,0x10,&glat,8);o=tl(a,o,0x11,&glon,8);o=tl(a,o,0x12,&d,4);o=tl(a,o,0x23,&t,4);UCHAR u[11]={5,1,0,2,0,3,0,4,0,5,0};o=tl(a,o,0x2c,u,11);}Manda(0x88,gport,a,gav(a,0x24,o));}
static void GpsSat(int n){UCHAR a[900],l[600];l[0]=n;for(int i=0;i<n;i++){UCHAR*q=l+1+28*i;ULONG v=0xff,s=i%2?5:1,t=i<3?2:1;USHORT id=i+1;float f=i<3?30.5f+i:0;memset(q,0,28);memcpy(q,&v,4);memcpy(q+4,&s,4);memcpy(q+8,&id,2);q[10]=1;memcpy(q+11,&t,4);memcpy(q+24,&f,4);}ULONG o=7;UCHAR z=0;o=tl(a,o,1,&z,1);o=tl(a,o,0x10,l,1+28*n);Manda(0x88,gport,a,gav(a,0x25,o));}
static void Recibe(UCHAR*d,ULONG n){ULONG q[8];memcpy(q,d,32);UCHAR*p=d+32;
  if(q[4]){MS*m=cola[cu++]=calloc(1,sizeof(MS));ULONG r[13]={1,7,0,q[7],0,20,1,q[3],7,0,q[7]};memcpy(m->d,r,52);m->n=52;}
  if(q[1]==1&&q[7]==0x88||q[1]==1&&q[7]==0x99){gport=q[3];assert((p[5]|p[6]<<8)==q[5]-7);ULONG ord=p[3]|p[4]<<8,k;gpsord[gpsn++]=ord;const UCHAR*c=cam(p,q[5],1,&k);
   if(ord==0x21)assert(k==8&&*(ULONG64*)c==0x1f3);if(ord==0x22){assert(k==1&&c[0]==1);c=cam(p,q[5],0x13,&k);assert(k==4&&*(ULONG*)c==1000);}if(ord==0x38){assert(k==8);LONGLONG x=*(LONGLONG*)c-(LONGLONG)time(0)*1000;assert(x>-2000&&x<2000);}if(ord==0x3a)assert(*(ULONG*)c==1);
   if(ord==0x39){double a,b;float d;memcpy(&a,cam(p,q[5],0x10,&k),8);memcpy(&b,cam(p,q[5],0x11,&k),8);memcpy(&d,cam(p,q[5],0x12,&k),4);assert(a==glat&&b==glon&&d==200000);}
   if(ord==0x35||ord==0xa7){const UCHAR*tt=cam(p,q[5],1,&k);assert(*(ULONG*)tt==2500);tt=cam(p,q[5],2,&k);int de=L16(tt);tt=cam(p,q[5],3,&k);int es=L16(tt);tt=cam(p,q[5],4,&k);int z=L16(tt);assert(k==z+2&&z<=aycabe&&de==(2499+aycabe)/aycabe&&es==(int)(ayn/aycabe)+1&&!cam(p,q[5],0x10,&k)==(ord==0xa7));
    int mal=aymal&&ord==0x35;if(!mal){memcpy(ayb+ayn,tt+2,z);ayn+=z;}if(aymal==2&&mal){UCHAR r[60]={2};memcpy(r+1,p+1,4);USHORT no[2]={1,71};ULONG o=tl(r,7,2,no,4);r[5]=o-7;Manda(q[7],q[3],r,o);return;}
    UCHAR r[60]={2};memcpy(r+1,p+1,4);USHORT ok[2]={0,0};ULONG o=tl(r,7,2,ok,4);r[5]=o-7;Manda(q[7],q[3],r,o);ULONG st=mal?2:0;UCHAR a[40];USHORT e2=es;o=tl(a,7,1,&st,4);o=tl(a,o,0x10,&e2,2);Manda(0x88,gport,a,gav(a,ord,o));return;}
   if(ord==0x4a&&gpsmal)return;UCHAR r[60]={2};memcpy(r+1,p+1,4);USHORT ok[2]={0,0};ULONG o=tl(r,7,2,ok,4);if(ord==0x2d){UCHAR z=1;o=tl(r,o,1,&z,1);}r[5]=o-7;Manda(q[7],q[3],r,o);return;}
  if(q[1]==4&&*(ULONG*)(p+4)==64){MS*m=cola[cu++]=calloc(1,sizeof(MS));ULONG r[13]={1,4,0,0xfffffffe,0,20,1,0xfffffffe,4,69,1,0,0x77};memcpy(m->d,r,52);m->n=52;return;}
  if(q[1]!=1)return;assert(q[7]==0x77&&(p[5]|p[6]<<8)==q[5]-7);
  ULONG ord=p[3]|p[4]<<8,k,o;UCHAR r[300];USHORT ok[2]={0,0};const UCHAR*c;r[0]=2;memcpy(r+1,p+1,4);
  if(ord==0x34){c=cam(p,q[5],0x10,&k);if(k==4){ok[0]=1;ok[1]=1;}}
  o=tl(r,7,2,ok,4);
  if(ord==0x20){ULONG64 z=1;o=tl(r,o,0x10,&z,8);}
  if(ord==0x24){ULONG a[2]={0x150,0x4007};o=tl(r,o,0x10,a,8);ULONG b=0xff;o=tl(r,o,0x11,&b,4);b=0x40670000;o=tl(r,o,0x12,&b,4);UCHAR v[25]={0x99,3,0x32,0,3,'h','o','y'};o=tl(r,o,0x13,v,8);o=tl(r,o,0x14,"WLAN.HL.3.2.4",13);}
  if(ord==0x2D){c=cam(p,q[5],1,&k);assert(k==8&&*(ULONG64*)c==0x51900000);UCHAR z[14]={1};*(ULONG64*)(z+1)=0x51900000;*(ULONG*)(z+9)=0x100000;o=tl(r,o,3,z,14);}
  if(ord==0x25){trozos++;c=cam(p,q[5],0x13,&k);ULONG t=c[0]|c[1]<<8;assert(t==k-2);memcpy(bdf+bdfn,c+2,t);bdfn+=t;c=cam(p,q[5],0x14,&k);if(c[0]){for(int i=0;i<26328;i++)assert(bdf[i]==(UCHAR)(i*7));assert(bdfn==26328);}}
  if(ord==0x23){c=cam(p,q[5],0x11,&k);assert(c[0]==12&&k==241);c=cam(p,q[5],0x12,&k);assert(k==1+12*c[0]);c=cam(p,q[5],0x13,&k);assert(k==49);}
  if(ord==0x22)encendida=1;
  r[5]=o-7;r[6]=(o-7)>>8;Manda(0x77,q[3],r,o);
  if(ord==0x24)aviso(q[3],0x2B); if(ord==0x26)aviso(q[3],0x21);
}
// ---- la radio
static ULONG reg[0x250000/4];static ULONG cp_[12],vi_[12];static int nacida;static UCHAR smmu[0x80000];
static void Paquete(ULONG c,const void*d,ULONG n){ // a la cola c
  ULONG b=0x240000+0x1000*c,N=reg[(b+0x14)/4];assert(N);assert(vi_[c]!=reg[(b+0x40)/4]&&"sin huecos");CED*r=(CED*)(size_t)reg[(b+0xc)/4]+vi_[c];assert(!r->Bytes);memcpy((void*)(size_t)r->Dir,d,n);r->Bytes=n;vi_[c]=(vi_[c]+1)&(N-1);reg[(b+0x48)/4]=vi_[c];}
static void Htc(ULONG c,UCHAR ep,const void*d,ULONG n,int cred){static UCHAR b[2100];memset(b,0,8);b[0]=ep;ULONG t=cred?8:0;ULONG l=n+t;b[1]=cred?2:0;b[2]=l;b[3]=l>>8;b[4]=t;memcpy(b+8,d,n);if(cred){UCHAR z[8]={1,4,0,0,2,cred,0,0};memcpy(b+8+n,z,8);}Paquete(c,b,8+l);}
static UCHAR ev[2048];static ULONG en;static ULONG*T(ULONG tag,ULONG n){ev[en]=n;ev[en+1]=n>>8;ev[en+2]=tag;ev[en+3]=tag>>8;memset(ev+en+4,0,n);en+=4+n;return(ULONG*)(ev+en-n);}
static void E0(ULONG id){*(ULONG*)ev=id;en=4;} static void E1(void){Htc(2,2,ev,en,0);}
static const UCHAR AP[6]={0x10,0x20,0x30,0x40,0x50,0x60},YOM[6]={0x8c,0xe5,1,2,3,4};
static int fuerza;static void Gest(const UCHAR*f,ULONG n,ULONG canal){E0(0x7001);ULONG*p=T(0x2C,40);p[0]=canal;p[1]=fuerza;p[4]=n;UCHAR*q=(UCHAR*)T(0x11,(n+3)&~3);memcpy(q,f,n);E1();}
static ULONG Baliza(UCHAR*f,const UCHAR*ap,const char*s,UCHAR tipo,ULONG canal){memset(f,0,36);f[0]=tipo;memset(f+4,255,6);memcpy(f+10,ap,6);memcpy(f+16,ap,6);f[32]=100;f[34]=0x11;f[35]=4;ULONG o=36,k=strlen(s);f[o++]=0;f[o++]=k;memcpy(f+o,s,k);o+=k;static const UCHAR v[]={1,8,0x8c,0x12,0x98,0x24,0xb0,0x48,0x60,0x6c,48,20,1,0,0,0xf,0xac,4,1,0,0,0xf,0xac,4,1,0,0,0xf,0xac,2,0,0};memcpy(f+o,v,sizeof v);if(akm)f[o+sizeof v-3]=akm;else{memset(f+o+10,0,22);f[o+10]=200;f[o+11]=20;f[34]=1;}o+=sizeof v;
  f[o]=45;f[o+1]=26;memset(f+o+2,0,26);f[o+2]=0xef;f[o+3]=1;f[o+4]=0x17;f[o+5]=0xff;f[o+6]=0xff;o+=28;f[o]=61;f[o+1]=22;memset(f+o+2,0,22);f[o+2]=canal;f[o+3]=5;o+=24;f[o]=191;f[o+1]=12;ULONG vc=0x0f8259b2;memcpy(f+o+2,&vc,4);USHORT m=0xfffa;memcpy(f+o+6,&m,2);f[o+8]=f[o+9]=0;memcpy(f+o+10,&m,2);f[o+12]=f[o+13]=0;o+=14;f[o]=192;f[o+1]=5;f[o+2]=1;f[o+3]=42;f[o+4]=0;f[o+5]=f[o+6]=0;o+=7;
  static const UCHAR w[]={221,24,0,0x50,0xf2,2,1,1};memcpy(f+o,w,8);memset(f+o+8,0,18);o+=26;return o;}
static int llamadas,fuerza=20;static int arr,claves,datos,vueltas;static ULONG64 anillo,idx;static ULONG rxlee;static UCHAR ultaso[900];static ULONG ultason;static int modoch,sin_ptk;
static UCHAR sombra[16][CACHO],igual[16][CACHO];
static void CacheLinea(ULONG64 a){for(ULONG i=0;i<16;i++)if(g_RxCacho[i].V&&a>=(ULONG64)g_RxCacho[i].V&&a<(ULONG64)g_RxCacho[i].V+CACHO){ULONG o=(ULONG)(a-(ULONG64)g_RxCacho[i].V);UCHAR*v=g_RxCacho[i].V+o;if(memcmp(v,igual[i]+o,64))memcpy(sombra[i]+o,v,64);memcpy(v,sombra[i]+o,64);memcpy(igual[i]+o,v,64);return;}}
static UCHAR*Radio(ULONG64 f){for(ULONG i=0;i<g_RxCachoN;i++)if(f>=g_RxCacho[i].F&&f<g_RxCacho[i].F+CACHO)return sombra[i]+(f-g_RxCacho[i].F);assert(0);return 0;}
static void DatoRx(const UCHAR*f,ULONG n){ULONG w=*(ULONG*)(size_t)idx;assert(rxlee!=w);ULONG64 b=((ULONG64*)(size_t)anillo)[rxlee];rxlee=(rxlee+1)&2047;{UCHAR*z=Radio(b);assert(*(ULONG*)z==0);*(ULONG*)z=0x80000000;*(ULONG*)(z+32)=0x1400;memcpy(z+356,f,n);}UCHAR m[20]={0x12,0,1,0,0,0,1,0};memcpy(m+8,&b,8);m[16]=n;m[17]=n>>8;Htc(1,1,m,20,0);}
static int vuelve,vueltos,solo;
static int p2p,p2pv,nvdev,roc,pd,pdmudo,gvdev,gcanal,gpeer,gup,gclaves,gaso,ocs,intrusos;static const UCHAR GO[6]={0x32,1,2,3,4,0xa1},YO2[6]={0x8e,0xe5,1,2,0x83,4};static UCHAR gasof[900];static ULONG gason;static int gwpa;static int apv,apself,apcanal,apup,bal,prbt,gobcn,cuentas,tratos;static UCHAR tbal[1200],tprb[1200],trato[900];static ULONG tbaln,tprbn,tim,traton;static const UCHAR CL[2][6]={{0xa8,1,1,1,1,1},{0xa8,2,2,2,2,2}};static int clpeer[2],clresp[2],clauth[2],clkey[2],gtk;static UCHAR aresp[900];static ULONG arespn;static const UCHAR*ultap;static UCHAR apdat[1700];static ULONG apdatn;static int apcif;
static void Busca2(const UCHAR*d,ULONG n){ULONG t,k;const ULONG*p=(void*)Marca(d,n,0x4d,0,&t);const ULONG*c=(void*)Marca(d,n,0x10,0,&k);assert(p2pv++?p[16]==3&&c[0]==2412&&c[1]==2437&&c[2]==2462:p[16]==37);assert(p[18]==1);
  const ULONG*s=(void*)Marca(d,n,0x13,0,&t);assert(t==36&&p[18]==1&&(p[14]&8)&&s[0]==7&&!memcmp(s+1,"DIRECT-",7));const UCHAR*ie=(void*)Marca(d,n,0x11,0,&t);ULONG L=p[19],o=0;assert(L<=t);while(o<L){assert(ie[o]==221);o+=2+ie[o+1];}assert(o==L);
  ULONG q=6,w=ie[1]+2;while(q<w)q+=4+(ie[q+2]<<8|ie[q+3]);assert(q==w&&EsWps(ie,L));UCHAR b[99];assert(CampoWfa(ie,L,9,b,99)==13&&CampoWfa(ie,L,10,b,99)==9);
  static UCHAR f[900];UCHAR tv[6]={0x6a,1,2,3,4,5};ULONG z=Baliza(f,tv,"DIRECT-",0x50,6);memcpy(f+4,YOM,6);
  static const UCHAR a[]={221,45,0x50,0x6f,0x9a,9,2,2,0,0x25,0,13,31,0,0x6a,1,2,3,4,5,1,0x88,0,7,0,0x50,0xf2,4,0,1,0,0x10,0x11,0,7,'J','V','C',' ','%','s','4', 0,0,0,0,0};
  memcpy(f+z,a,42);f[z+1]=40;f[z+12]=28;z+=42;if(p2pv>1){static const UCHAR v[]={221,13,0x50,0x6f,0x9a,10,0,0,6,1,0x11,0x1c,0x44,0,200};memcpy(f+z,v,15);z+=15;}Gest(f,z,6);
  {UCHAR m[6]={0x6a,9,9,9,9,9};static const UCHAR mal[]={221,12,0x50,0x6f,0x9a,9,13,0xff,0xff,1,2,3,4,5};z=Baliza(f,m,"DIRECT-xy",0x50,11);memcpy(f+z,mal,14);Gest(f,z+14,11);}
  E0(0x3001);((ULONG*)T(0x24,24))[0]=2;E1();}
static void Orden(const UCHAR*d,ULONG n){ULONG id=*(ULONG*)d,t,t2;d+=4;n-=4;const ULONG*p;UCHAR f[1200];
  // comprobar que los campos cuadran
  {ULONG o=0;while(o<n){assert(o+4<=n);ULONG l=d[o]|d[o+1]<<8;assert(l%4==0);o+=4+l;}assert(o==n);}
  switch(id){
  case 1:p=(void*)Marca(d,n,0x4a,0,&t);assert(p&&t==28&&p[6]==2);p=(void*)Marca(d,n,0x4b,0,&t);assert(t==176&&p[28]==512&&p[43]==0x200&&p[13]==1&&p[2]==4);p=(void*)Marca(d,n,0x12,0,&t);assert(t==40&&p[3]==34*100&&p[8]==5*64);E0(2);p=T(0x23,36);memcpy((UCHAR*)p+24,YOM,6);E1();break;
  case 0x4001:case 0x4003:case 0x5008:case 0x6004:case 0x3002:break; case 0x9001:p=(void*)Marca(d,n,0x6c,0,&t);if(p[0]==1){assert(!p[1]);break;}assert(t==8&&!p[0]);duerme=p[1];break; case 0x9002:p=(void*)Marca(d,n,0x6d,0,&t);assert(t==12&&!p[0]&&p[1]==3&&p[2]==200);inact++;break;
  case 0x3003:p=(void*)Marca(d,n,0x4f,0,&t);assert(p[0]==37);p=(void*)Marca(d,n,0x12,0,&t);assert(t==37*28&&p[1]==2412&&p[2]==2412&&p[4]==0x1801);break;
  case 0x16001:{p=(void*)Marca(d,n,0x8f,0,&t);assert(t==20&&p[0]==1&&!memcmp(p+2,AP,6));cuentas++;E0(0x1D004);ULONG*q=T(0x46,40);q[0]=1;q[3]=1;q=T(0x11,20);memcpy(q,AP,6);q[3]=130000;q[4]=390000;E1();break;}
  case 0xD003:{p=(void*)Marca(d,n,0x5a,0,&t);assert(t==8&&p[0]==1&&apcanal);const UCHAR*z=(void*)Marca(d,n,0x11,0,&t);assert(z[0]==221&&z[1]+2==p[1]&&z[5]==9);gobcn++;break;}
  case 0x7003:{p=(void*)Marca(d,n,0x67,0,&t);assert(t==12&&p[0]==1);const UCHAR*z=(void*)Marca(d,n,0x11,0,&t);assert(p[2]<=t&&z[0]==0x80&&z[p[1]]==5);tbaln=p[2];memcpy(tbal,z,tbaln);tim=p[1];assert(Marca(d,n,0x69,0,&t)&&t==8);bal++;break;}
  case 0x7007:{p=(void*)Marca(d,n,0x68,0,&t);assert(t==8&&p[0]==1);const UCHAR*z=(void*)Marca(d,n,0x11,0,&t);assert(z[0]==0x50);tprbn=p[1];memcpy(tprb,z,tprbn);prbt++;break;}
  case 0x21001:p=(void*)Marca(d,n,0xcf,0,&t);assert(t==4&&p[0]==1);ocs++;break;
  case 0x5001:p=(void*)Marca(d,n,0x56,0,&t);if(p[0]==1&&p[1]==1&&p[2]==3&&!p2p){assert(!gvdev&&!apv&&!memcmp(p+3,YO2,6));apv=1;break;}if(p[0]==1&&p[1]==2&&p[2]==2&&!p2p){assert(t==20&&!gvdev&&!memcmp(p+3,YO2,6));gvdev=1;break;}assert(t==20&&(p[0]?p[0]==1&&memcmp(p+3,YOM,6)&&!nvdev++:!memcmp(p+3,YOM,6)));break; case 0x5002:p=(void*)Marca(d,n,0x57,0,&t);if(p[0]==1){int q0=p[0];E0(0x5006);T(0x10,4)[0]=q0;E1();p=(void*)Marca(d,n,0x57,0,&t);}if(apv){assert(!apself&&!apcanal&&!clpeer[0]&&!clpeer[1]);apv=0;break;}if(gvdev){assert(p[0]==1&&!gpeer&&!gcanal);gvdev=0;break;}assert(t==4&&p[0]==1&&nvdev--==1);break;
  case 0x3001:{p=(void*)Marca(d,n,0x4d,0,&t);if(p[14]&1){assert(t==100&&p[16]==1&&p[18]==0&&p[15]==p[5]);p=(void*)Marca(d,n,0x10,0,&t);assert(t==4&&p[0]==2437);roc++;E0(0x3001);((ULONG*)T(0x24,24))[0]=8;E1();break;}if(p2p){Busca2(d,n);break;}p=(void*)Marca(d,n,0x4d,0,&t);assert(t==100&&p[16]==(solo?3:37));p=(void*)Marca(d,n,0x10,0,&t);assert(solo?t==12&&p[0]==5180&&p[1]==5260&&p[2]==5500:t==148&&p[0]==2412&&p[32]==5745);UCHAR a2[6]={2,2,2,2,2,2},a3[6]={2,3,3,3,3,3};ULONG k=Baliza(f,a2,"vecino",0x80,6);Gest(f,k,6);k=Baliza(f,a3,"movil",0x80,149);Gest(f,k,149);k=Baliza(f,AP,"",0x80,36);Gest(f,k,36);k=Baliza(f,AP,"mi casa",0x50,36);Gest(f,k,36);k=Baliza(f,AP,"",0x80,36);Gest(f,k,36);E0(0x3001);p=T(0x24,24);((ULONG*)p)[0]=2;E1();break;}
  case 0x5003:{p=(void*)Marca(d,n,0x58,0,&t);assert(t==72);{int k=p[0];if(k&&apv){assert(apself&&p[5]==7&&!memcmp(p+6,"MI ZONA",7)&&p[2]==100);p=(void*)Marca(d,n,0x50,0,&t);apcanal=p[0];printf("   [radio] punto: canal %u centro %u modo %u\n",p[0],p[1],p[3]&63);E0(0x5001);T(0x28,16)[0]=1;E1();break;}p=(void*)Marca(d,n,0x50,0,&t);if(k){assert(k==1&&gvdev&&p[0]==2437&&p[2]==0);gcanal=1;E0(0x5001);T(0x28,16)[0]=1;E1();break;}}assert(t==24);printf("   [radio] canal %u centro %u modo %u marcas %X\n",p[0],p[1],p[3]&255,p[3]);modoch=p[3]&63;E0(0x5001);p=T(0x28,16);E1();break;}
  case 0x6001:{UCHAR m[12]={3,0,0,1,0};memcpy(m+5,(UCHAR*)Marca(d,n,0x61,0,&t)+4,6);assert(t==16);if(m[5]==0x6a){intrusos++;break;}{const ULONG*z=(void*)Marca(d,n,0x61,0,&t);if(z[0]==1&&apv){if(!memcmp(m+5,YO2,6))apself=1;else{int k=!memcmp(m+5,CL[1],6);assert(!memcmp(m+5,CL[k],6)&&apup);clpeer[k]=1;}}else if(z[0]==1){assert(gcanal&&!memcmp(m+5,GO,6));gpeer=1;}else assert(!memcmp(m+5,AP,6));}Htc(1,1,m,12,0);break;}
  case 0x7008:{p=(void*)Marca(d,n,0x1a6,0,&t);assert(t==28);const UCHAR*g=(void*)(size_t)p[3];ULONG k=p[5];assert(!memcmp(g,(void*)Marca(d,n,0x11,0,&t2),p[6]>k?k:p[6]));
    if(p[0]==1&&apv){const ULONG*pp=p;assert(!memcmp(g+10,YO2,6)&&!memcmp(g+16,YO2,6)&&!pp[2]);int c=!memcmp(g+4,CL[1],6);if(g[0]==0xb0){assert(L16(g+26)==2);clauth[c]=1+L16(g+28);}else if(g[0]==0x10||g[0]==0x30){assert(clpeer[c]||L16(g+26));clresp[c]++;memcpy(aresp,g,k);arespn=k;}else assert(g[0]==0xc0||g[0]==0x50);{ULONG ds=pp[1];E0(0x7006);ULONG*q9=T(0x1A7,20);q9[0]=ds;E1();}break;}
    if(p[0]==1&&g[0]!=0xd0){assert(gpeer&&!memcmp(g+4,GO,6)&&!memcmp(g+10,YO2,6)&&!memcmp(g+16,GO,6)&&!p[2]);UCHAR r[200]={0};memcpy(r+4,YO2,6);memcpy(r+10,GO,6);memcpy(r+16,GO,6);if(g[0]==0xb0){r[0]=0xb0;r[26]=2;Gest(r,30,6);}else if(g[0]==0){gaso++;gason=k;memcpy(gasof,g,k);r[0]=0x10;r[24]=0x11;r[28]=7;r[29]=0xc0;static const UCHAR v[]={1,8,0x8c,0x12,0x98,0x24,0xb0,0x48,0x60,0x6c};memcpy(r+30,v,10);Gest(r,40,6);}else assert(g[0]==0xc0);break;}
    if(g[0]==0x40){llamadas++;assert(!memcmp(g+4,AP,6)&&k==24+9+10);}
    if(g[0]==0xd0&&g[24]==4&&g[30]<7){tratos++;assert(!p[0]&&p[2]==2437);traton=k;memcpy(trato,g,k);{ULONG desc=p[1];E0(0x7006);ULONG*q9=T(0x1A7,20);q9[0]=desc;E1();}break;}
    if(g[0]==0xd0&&g[24]==4){static const UCHAR tv[6]={0x6a,1,2,3,4,5};assert(roc&&p[2]==2437&&!memcmp(g+4,tv,6)&&g[30]==7);assert(EsWps(g+32,k-32));UCHAR c9[300];ULONG w9=CampoWfa(g+32,k-32,9,c9,300),o9=0;while(o9<w9)o9+=3+(c9[o9+1]|c9[o9+2]<<8);assert(o9==w9&&w9>20);
      {ULONG desc=p[1];E0(0x7006);ULONG*q9=T(0x1A7,20);q9[0]=desc;q9[1]=pdmudo?1:0;E1();}pd++;if(!pdmudo){UCHAR r[60]={0xd0};memcpy(r+4,YOM,6);memcpy(r+10,tv,6);memcpy(r+16,tv,6);memcpy(r+24,g+24,8);r[30]=8;static const UCHAR w8[]={221,10,0,0x50,0xf2,4,0x10,8,0,2,0,0x80};memcpy(r+32,w8,12);Gest(r,44,6);}break;}
    if(mudo)break;if(g[0]==0x40){ULONG z=Baliza(f,AP,"mi casa",0x50,36);Gest(f,z,36);}if(g[0]==0xb0){assert(!memcmp(g+4,AP,6)&&!memcmp(g+10,YOM,6)&&k>=30);UCHAR r[60]={0xb0};memcpy(r+4,YOM,6);memcpy(r+10,AP,6);memcpy(r+16,AP,6);r[24]=g[24];r[26]=g[24]==3?g[26]:2;Gest(r,40,36);}
    if(g[0]==0&&vuelve){vuelve=0;vueltos++;UCHAR r[37]={0x10};memcpy(r+4,YOM,6);memcpy(r+10,AP,6);memcpy(r+16,AP,6);r[24]=0x11;r[26]=30;r[30]=56;r[31]=5;r[32]=3;r[33]=100;Gest(r,37,36);break;}
    if(g[0]==0){ultason=k;memcpy(ultaso,g,k);UCHAR r[400];ULONG z=Baliza(f,AP,"mi casa",0x80,36);memset(r,0,30);r[0]=0x10;memcpy(r+4,YOM,6);memcpy(r+10,AP,6);memcpy(r+16,AP,6);r[24]=0x11;r[28]=5;r[29]=0xc0;ULONG q=45;memcpy(r+30,f+q,z-q);Gest(r,30+z-q,36);}
    break;}
  case 0x6005:{p=(void*)Marca(d,n,0x65,0,&t);if(p[2]==1&&apv){int k=!memcmp(p,CL[1],6);assert(t==76&&!memcmp(p,CL[k],6)&&clpeer[k]&&p[4]==k+1);assert((p[5]&5)==1&&!(p[13]&0x40181800));printf("   [radio] cliente %d: marcas %X modo %u vel %u\n",k,p[5],p[14],p[17]);clpeer[k]=2;break;}if(p[2]==1){assert(t==76&&!memcmp(p,GO,6)&&p[4]==7&&p[17]==8);break;}assert(t==76&&p[4]==5&&p[14]==modoch&&p[17]==8&&p[18]==8&&!memcmp(p,AP,6));printf("   [radio] acordado: marcas %X vel %X ht %X vht %X mpdu %u dens %u\n",p[5],p[11],p[8],p[13],p[9],p[10]);p=(void*)Marca(d,n,0x66,0,&t);assert(t==16);printf("   [radio] vht %X %X\n",p[1],p[3]);break;}
  case 0x5005:p=(void*)Marca(d,n,0x5c,0,&t);if(p[0]==1&&apv){assert(!p[1]&&!memcmp(p+2,YO2,6)&&bal&&prbt&&gobcn);apup=1;break;}if(p[0]==1){assert(p[1]==7&&!memcmp(p+2,GO,6));gup=1;break;}assert(p[1]==5);arr=1;break;
  case 0x5009:{p=(void*)Marca(d,n,0x60,0,&t);if(p[0]==1&&apv){if(p[4]&1){assert(!memcmp(p+1,YO2,6)&&p[3]==1);gtk++;}else{int k=!memcmp(p+1,CL[1],6);assert(clpeer[k]==2&&!memcmp(p+1,CL[k],6));clkey[k]=1;}UCHAR m[28]={0xb,1};Htc(1,1,m,28,0);break;}if(p[0]==1){assert(!memcmp(p+1,GO,6)&&p[5]==4);gclaves++;UCHAR m[28]={0xb,1};Htc(1,1,m,28,0);break;}const UCHAR*k=(void*)Marca(d,n,0x11,0,&t);if(tkip&&p[5]==2){assert(t==32&&p[3]==2&&p[4]==1&&k[5]==5&&k[16]==0x88&&k[24]==0x80);tkip=3;UCHAR m[28]={0xb,1};Htc(1,1,m,28,0);break;}assert(p[20]==16&&p[5]==4);assert(t==16&&k[3]==0x33);claves++;UCHAR m[28]={0xb,1};Htc(1,1,m,28,0);break;}
  case 0x5007:p=(void*)Marca(d,n,0x5e,0,&t);if(p[0]==1)gup=apup=0;else arr=0;break; case 0x6002:p=(void*)Marca(d,n,0x62,0,&t);if(p[0]==1&&apv){if(!memcmp(p+1,YO2,6)){assert(!apcanal);apself=0;}else{int k=!memcmp(p+1,CL[1],6);assert(!memcmp(p+1,CL[k],6)&&clpeer[k]);clpeer[k]=clkey[k]=0;}}else if(p[0]==1){assert(!gup);gpeer=0;}E0(0x6007);T(0x29,16);E1();break; case 0x5006:p=(void*)Marca(d,n,0x5d,0,&t);if(p[0]==1){assert(!gpeer&&!apup);gcanal=apcanal=0;}E0(0x5002);T(0x29,4);E1();break;
  case 0x500D:p=(void*)Marca(d,n,0xc7,0,&t);assert(t==116&&p[0]<=1&&p[2]==15&&p[3]==1023&&p[4]>=2);break;
 default:printf("   [radio] orden %X\n",id);assert(0);}
}
static int saludo;
static void Mira(ULONG c){ULONG b=0x240000+0x1000*c,w=reg[g_Sombra[c]/4],N=reg[(b+8)/4];static UCHAR m[4096];ULONG n=0;
  while(cp_[c]!=w){CED*r=(CED*)(size_t)reg[b/4]+cp_[c];ULONG64 f=r->Dir&0x7ffffffffull;memcpy(m+n,(void*)(size_t)f,r->Bytes);n+=r->Bytes;int mas=r->Dir>>63;cp_[c]=(cp_[c]+1)&(N-1);((ULONG*)(size_t)reg[0x24c004/4])[c]=cp_[c];if(mas)continue;
    ULONG l=m[2]|m[3]<<8;assert(l==n-8);UCHAR*d=m+8;n=0;
    if(m[0]==0){ULONG id=d[0];if(id==2){static int e;UCHAR r2[8]={3,0,d[2],d[3],0,0,0,8};ULONG s=d[2]|d[3]<<8;r2[5]=s==0x300?1:s==0x100?2:3;assert(s==0x100?(d[4]==0&&d[5]==1):d[4]==8);if(s==0x600)r2[4]=1;Htc(2,0,r2,8,0);}
      else if(id==5){assert(l==12);E0(1);ULONG*p=T(0x20,184);p[1]=0x01000000;p[2]=53;p[9]=1;p[10]=0x0843|0x2;p[11]=0x339a79b2;p[12]=0xfffe;p[18]=2;p=T(0x21,36);p[0]=0x6c;p[5]=2312;p[6]=2732;p[7]=4912;p[8]=6100;p=T(0x10,128);p[9]=8;p[16]=2;p[19]=1;ULONG o=en;T(0x12,40);p=(ULONG*)(ev+o+4);p[0]=16|0x22<<16;p[1]=1;p[2]=98;p[3]=2;p[4]=0;p[5]=16|0x22<<16;p[6]=2;p[7]=64;p[8]=1;p[9]=0;E1();}}
    else if(m[0]==2){assert(m[1]&1);UCHAR z=0;static UCHAR cpia[2048];memcpy(cpia,d,l);UCHAR vac[4]={0};E0(0x1D004);Htc(2,2,ev,4,1);Orden(cpia,l);}
    else if(m[0]==1){if(d[0]==0){UCHAR v[4]={0,94,3};Htc(1,1,v,4,0);}else if(d[0]==6){assert(l==64&&d[3]==72);USHORT x;memcpy(&x,d+38,2);assert(x==511);}else if(d[0]==2){assert(l==48);memcpy(&idx,d+4,8);memcpy(&anillo,d+12,8);USHORT h[4];memcpy(h,d+20,8);assert(h[0]==2048&&h[1]==2048&&h[2]==0xffff&&h[3]==1023);memcpy(h,d+28,8);assert(h[0]==73&&h[1]==89);}else if(d[0]==5){}
      else if(d[0]==1){USHORT f1,ln,id2;ULONG64 fr;memcpy(&f1,d+2,2);int vd=f1&63;assert(vd<2&&(!vd||gup||apup));memcpy(&ln,d+4,2);memcpy(&id2,d+6,2);memcpy(&fr,d+8,8);assert(id2<512&&(d[1]>>5)==1);ULONG*e=(ULONG*)(size_t)fr;UCHAR*pl=(UCHAR*)(size_t)e[6];assert((e[7]>>16)==ln);datos++;assert(l==20+((min(ln,50)+3)&~3));UCHAR ec[1700];memcpy(ec,pl,ln);assert(!memcmp(d+20,pl,min(ln,50)));
        UCHAR c2[6]={7,0,1,0,id2,id2>>8};Htc(5,1,c2,6,0);if(vd&&apv){memcpy(apdat,ec,ln);apdatn=ln;apcif=!(d[1]&4);continue;}memcpy(ec+4,vd?YO2:YOM,6);memcpy(ec+10,vd?GO:AP,6);ec[1]=2;DatoRx(ec,ln);} else assert(0);}
  }}
static ULONG R32(void*b,ULONG o){if(b==g_W)return reg[o/4];if(b==g_Smmu){if(o==0x20)return 60;if(o==0x24)return 0x50000000|0x20;}return *(ULONG*)((char*)b+o);}
static VOID W32(void*b,ULONG o,ULONG v){if(b!=g_W){if(b==g_Smmu)*(ULONG*)((char*)b+o)=v;return;}reg[o/4]=v;
  if(o==0x24B040){assert(encendida);UCHAR r[12]={1,0,2,0,0,8,9,0};if(!saludo){saludo=1;Htc(2,0,r,8,0);}}
  for(ULONG c=0;c<12;c++)if(g_Sombra[c]==o&&v!=cp_[c])Mira(c);}

// ---- Windows fingido
static ENCARGO*eq[64];static int ea,eb;static ULONG aborta;static UCHAR txq[400][1700];static ULONG txn[400];static int txa,txb;static int rxc;static UCHAR rxu[1700];static ULONG rxun;
static struct{ULONG a,q,tx;LONG st;ULONG n;UCHAR d[9000];}av[4000];static int avn;static LONG ultreq;static int nreq;
ENCARGO*RedEncargo(BOOLEAN Sae){for(int i=ea;i<eb;i++)if(eq[i]&&(eq[i]->Que==Q_SAE)==!!Sae){ENCARGO*e=eq[i];eq[i]=0;while(ea<eb&&!eq[ea])ea++;if(ea==eb)ea=eb=0;return e;}return 0;}
VOID RedSuelta(ENCARGO*E,LONG s){if(E->Req){ultreq=s;nreq++;}free(E);}
static void Orden_(ULONG que,ULONG tx,void*req,const void*d,ULONG n){ENCARGO*e=malloc(sizeof(ENCARGO)+n);e->Req=req;e->Que=que;e->Tx=tx;e->N=n;e->Puerto=3;memcpy(e->D,d,n);eq[eb++]=e;}
static UCHAR tr[9000];static TIRA tt;static void tn(void){tt.B=tr;tt.N=0;tt.Cabe=sizeof tr;tt.Mal=0;}
static int saefase,sae_malconf;
VOID RedAviso(ULONG A,ULONG Q,ULONG Tx,USHORT P,LONG St,const UCHAR*D,ULONG N){assert(P==3||P==g_PAparato||P==g_PPapel);if(P!=3){static FILE*f2;if(!f2)f2=fopen("directo.bin","wb");ULONG h[2]={A*100+Q,N};fwrite(h,8,1,f2);fwrite(D,N,1,f2);fflush(f2);}else{static FILE*fo;static int c[9];if(!fo)fo=fopen("mensajes.bin","wb");if(N&&c[A]++<6){ULONG h[2]={A,N};fwrite(h,8,1,fo);fwrite(D,N,1,fo);fflush(fo);}}av[avn].a=A;av[avn].q=Q;av[avn].tx=Tx;av[avn].st=St;av[avn].n=N;memcpy(av[avn++].d,D,N);
  if(A==A_SAE){ULONG n;ULONG t=L32(WTlv(D,N,0x14B,0,&n));printf("   [win] SAE pide %u\n",t);UCHAR z[96];memset(z,0x5a,96);TIRA o=tt;tn();WPon(&tt,2,AP,6);ULONG r=t==0?0:t==1||t==4?1:t==2?3:9;if(t==1){const UCHAR*f=WTlv(D,N,0x14D,0,&n);assert(f&&L16(f)==3&&L16(f+2)==1);}if(t==2){const UCHAR*f=WTlv(D,N,0x14E,0,&n);assert(f&&L16(f+2)==2);}
    if(r==9)return;WPon(&tt,0x14F,&r,4);if(r==0){ULONG a=WAbre(&tt,0x150);USHORT g=19;WPon(&tt,0x152,&g,2);WPon(&tt,0x153,z,32);WPon(&tt,0x154,z,64);WCierra(&tt,a);}if(r==1){ULONG a=WAbre(&tt,0x151);USHORT g=1;WPon(&tt,0x156,&g,2);WPon(&tt,0x157,z,32);WCierra(&tt,a);}Orden_(Q_SAE,0,0,tr,tt.N);tt=o;}}
BOOLEAN RedAbortar(ULONG Tx){return Tx&&aborta==Tx;}
static UCHAR gtx[1700];static ULONG gtxn;static int grx;static UCHAR grxu[1700];
ULONG RedSaca(ULONG K,UCHAR*B,ULONG C){if(K){if(gtxn)memcpy(B,gtx,gtxn);return gtxn;}if(txa==txb)return 0;if(txn[txa]<=C)memcpy(B,txq[txa],txn[txa]);return txn[txa];}
VOID RedSacado(ULONG K){if(K){gtxn=0;return;}assert(txa!=txb);txa=(txa+1)%400;}
BOOLEAN RedMete(ULONG K,const UCHAR*H,ULONG Nh,const UCHAR*D,ULONG N,ULONG Suma){if(K){grx++;memcpy(grxu,H,Nh);memcpy(grxu+Nh,D,N);return 1;}rxc++;assert(Nh==24&&Suma==3);memcpy(rxu,H,Nh);memcpy(rxu+Nh,D,N);rxun=Nh+N;return 1;}
VOID RedToca(VOID){}
volatile ULONG64 g_Cuenta[6];volatile BOOLEAN g_Denso,g_PantallaFuera;volatile USHORT g_PAparato=SIN_PUERTO,g_PPapel=SIN_PUERTO;UCHAR g_DirPapel[6];VOID NucleoVuelca(PCSTR q,ULONG i,ULONG p,const UCHAR*d,ULONG n){printf("   %s: %u, puerto %u, %u bytes:",q,i,p,n);for(ULONG k=0;k<n;k++)printf("%02X",d[k]);puts("");}volatile ULONG g_Prisa;
static void volt(int n){for(int i=0;i<n;i++){Modem();RxTodo();QrtrAtender();if(g_Lista)RadioMirar(i&1);RedVuelta();}}
static int busca(ULONG a,int desde){for(int i=desde;i<avn;i++)if(av[i].a==a)return i;return -1;}
static void conecta(ULONG tx,ULONG algo,int mfp,int pmk){tn();ULONG c=WAbre(&tt,0x33);UCHAR s[16]={0,0,0,mfp};WPon(&tt,0x3f,s,16);WPon(&tt,0x3b,"mi casa",7);WPon(&tt,0x3c,&algo,4);ULONG z=4;ULONG cc[2]={4,2};WPon(&tt,0x3d,cc,8);WPon(&tt,0x3e,&z,4);UCHAR ie[4]={127,2,0,8};WPon(&tt,0x40,ie,4);WCierra(&tt,c);
  UCHAR ot[6]={9,9,9,9,9,9};c=WAbre(&tt,0x34);WPon(&tt,2,ot,6);WCierra(&tt,c);c=WAbre(&tt,0x34);WPon(&tt,2,AP,6);if(pmk){UCHAR k[16]={7};WPon(&tt,0x9f,k,16);}WCierra(&tt,c);Orden_(Q_CONECTAR,tx,0,tr,tt.N);}
static void claves_(int grupo,ULONG id){tn();ULONG c=WAbre(&tt,0x52);WPon(&tt,0x4c,AP,6);WPon(&tt,0x4d,&id,4);ULONG a=WAbre(&tt,0x4e);W32b(&tt,4);W32b(&tt,3);W8b(&tt,0);W32b(&tt,grupo?2:1);WCierra(&tt,a);UCHAR k[16];memset(k,0x33,16);WPon(&tt,0x50,k,16);WCierra(&tt,c);Orden_(Q_CLAVES,0,(void*)1,tr,tt.N);}
static void manda(ULONG n){UCHAR*h=txq[txb];memset(h,0,24);h[0]=8;h[1]=1;memcpy(h+4,AP,6);memcpy(h+10,YOM,6);for(ULONG j=0;j<n;j++)h[24+j]=n+j;txn[txb]=24+n;txb=(txb+1)%400;}
static void ciclo(ULONG tx,ULONG algo,int mfp,int pmk){int d=avn;conecta(tx,algo,mfp,pmk);volt(3);int i=busca(A_ASOCIADO,d);assert(i>=0);ULONG n,m;const UCHAR*p=WTlv(av[i].d,av[i].n,0x35,0,&n);assert(L32(WTlv(p,n,0x2d,0,&m))!=0);  // la primera no existe
  i=busca(A_ASOCIADO,i+1);assert(i>=0);p=WTlv(av[i].d,av[i].n,0x35,0,&n);const UCHAR*q=WTlv(p,n,0x2d,0,&m);assert(m==48&&L32(q)==0&&L32(q+9)==algo);q=WTlv(p,n,0x2e,0,&m);assert(q);printf("   peticion:");for(ULONG k=0;k<m;k++)printf(" %02X",q[k]);puts("");assert(WTlv(p,n,0x2f,0,&m)&&WTlv(p,n,0x30,0,&m)&&WTlv(p,n,0x19,0,&m));
  assert(busca(A_ENLACE,i)>0);int f=busca(A_FIN,i);assert(f>0&&av[f].q==Q_CONECTAR&&av[f].tx==tx&&!av[f].st&&g_Conectado);
  int r0=rxc;manda(100);if(algo!=1){claves_(0,0);claves_(1,1);}int nr=nreq;volt(3);assert(rxc==r0+1&&rxun==124&&rxu[0]==8&&rxu[1]==2&&!memcmp(rxu+24,txq[(txa+399)%400]+24,100));if(algo!=1)assert(nreq==nr+2&&!ultreq&&g_ClavePar);
  for(int v=0;v<40;v++){for(int k=0;k<300;k++)manda(8+(v*300+k)%1600);volt(6);assert(txa==txb);}assert(rxc==r0+12001);assert(g_TxLibres==512);}
static UCHAR of_conectar[]={0x33,0x00,0x41,0x00,0x3f,0x00,0x0e,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x3b,0x00,0x07,0x00,0x6d,0x69,0x20,0x63,0x61,0x73,0x61,0x3c,0x00,0x04,0x00,0x07,0x00,0x00,0x00,0x3d,0x00,0x08,0x00,0x04,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x3e,0x00,0x04,0x00,0x04,0x00,0x00,0x00,0x40,0x00,0x04,0x00,0x7f,0x02,0x00,0x08,0x34,0x00,0x76,0x00,0x02,0x00,0x06,0x00,0x10,0x20,0x30,0x40,0x50,0x60,0x0a,0x00,0x3c,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x0b,0x00,0x08,0x00,0xce,0xff,0xff,0xff,0x5a,0x00,0x00,0x00,0x3a,0x00,0x08,0x00,0x24,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x9f,0x00,0x10,0x00,0x01,0x02,0x03,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00};
static UCHAR of_buscar[]={0x02,0x00,0x06,0x00,0xff,0xff,0xff,0xff,0xff,0xff,0x3b,0x00,0x07,0x00,0x6d,0x69,0x20,0x63,0x61,0x73,0x61,0x06,0x00,0x0a,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x07,0x00,0x0c,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00};
static UCHAR of_claves[]={0x52,0x00,0x2f,0x00,0x4c,0x00,0x06,0x00,0x10,0x20,0x30,0x40,0x50,0x60,0x4e,0x00,0x0d,0x00,0x04,0x00,0x00,0x00,0x03,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x50,0x00,0x10,0x00,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x33,0x52,0x00,0x45,0x00,0x4d,0x00,0x04,0x00,0x02,0x00,0x00,0x00,0x4e,0x00,0x0d,0x00,0x02,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00,0x02,0x00,0x00,0x00,0x4b,0x00,0x28,0x00,0x49,0x00,0x10,0x00,0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0a,0x0b,0x0c,0x0d,0x0e,0x0f,0x4a,0x00,0x10,0x00,0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x8b,0x8c,0x8d,0x8e,0x8f};
int main(){setvbuf(stdout,0,_IONBF,0);g_W=(void*)reg;g_Smmu=smmu;g_Fin.x=0;assert(GlinkPreparar());TxOrden(G_VER,1,1);
 // antes de que la radio este
 {UCHAR on=1;tn();WPon(&tt,0xa0,&on,1);Orden_(Q_RADIO,5,0,tr,tt.N);Orden_(Q_REINICIAR,6,0,tr,0);conecta(7,7,0,0);RedSinRadio();assert(avn==3&&av[2].st&&!av[0].st);avn=0;}
 for(int i=0;i<200;i++){Modem();RxTodo();QrtrAtender();}assert(g_Wlfw);assert(RadioDespertar());assert(RadioArrancar());assert(RadioPreparar());g_Lista=TRUE;g_Puerto=3;BusquedaNuestra();volt(3);assert(avn==3&&av[0].a==A_REDES&&!g_Esc.Va);avn=0;
 {tn();UCHAR m[7]={1,3,0,0,0,1};WPon(&tt,6,m,7);WPon(&tt,0x3b,"",0);WPon(&tt,0x3b,"oculta",6);Orden_(Q_BUSCAR,77,0,tr,tt.N);volt(3);int f=busca(A_FIN,0);assert(f==3&&av[f].tx==77&&!av[f].st);for(int i=0;i<2;i++){ULONG n,m;assert(av[i].a==A_REDES);const UCHAR*p=WTlv(av[i].d,av[i].n,8,0,&n);assert(p);assert(WTlv(p,n,2,0,&m)&&WTlv(p,n,0xb,0,&m)&&WTlv(p,n,0x3a,0,&m));}assert(g_LlamarN==1);}
 ciclo(100,7,0,0);
 vuelve=1;ciclo(100,7,0,0);assert(vueltos==1);
 // busqueda con conexion
 {int d=avn;tn();Orden_(Q_BUSCAR,78,0,tr,0);volt(3);assert(busca(A_FIN,d)>0&&g_Conectado);}
 // la radio deja de oirlo: contesta a la llamada, y luego no
 {ULONG*q;int d=avn;usleep(20000);E0(0xB001);q=T(0x30,8);q[1]=2;E1();for(int i=0;i<20;i++){volt(1);usleep(20000);}assert(g_Conectado&&!g_SinBalizas&&llamadas>=1&&busca(A_DESASOCIADO,d)<0);
  llamadas=0;mudo=1;E0(0xB001);q=T(0x30,8);q[1]=2;E1();for(int i=0;i<250&&g_Conectado;i++){volt(1);usleep(20000);}mudo=0;printf("   llamadas %d\n",llamadas);assert(!g_Conectado&&llamadas>=7&&busca(A_DESASOCIADO,d)>0);
  ciclo(100,7,0,0);}
 // WPS: red con clave, entrar sin ella
 {int d=avn;static const UCHAR w[]={221,14,0,0x50,0xf2,4,0x10,0x4a,0,1,0x10,0x10,0x3a,0,1,1};tn();WPon(&tt,0x5,w,16);WPon(&tt,0x3b,"mi casa",7);Orden_(Q_BUSCAR,90,0,tr,tt.N);volt(3);assert(g_LlamarIeN==16&&av[busca(A_FIN,d)].tx==90);
  d=avn;tn();ULONG c=WAbre(&tt,0x33),al=1,ci=0;UCHAR s[16]={0};WPon(&tt,0x3f,s,16);WPon(&tt,0x3b,"mi casa",7);WPon(&tt,0x3c,&al,4);WPon(&tt,0x3d,&ci,4);WPon(&tt,0x3e,&ci,4);WPon(&tt,0x40,w,16);WCierra(&tt,c);c=WAbre(&tt,0x34);WPon(&tt,2,AP,6);WCierra(&tt,c);Orden_(Q_CONECTAR,91,0,tr,tt.N);volt(3);
  assert(g_Conectado&&!av[busca(A_FIN,d)].st&&g_En.Wps&&!g_En.Akm);ULONG k;assert(ultaso[24]&0x10);const UCHAR*q=ultaso+28;assert(!Ie(q,ultason-28,48,&k)&&EsWps(q,ultason-28));
  int r0=rxc;manda(100);volt(3);assert(rxc==r0+1);puts("   WPS bien");tn();WPon(&tt,0x3b,"",0);Orden_(Q_BUSCAR,92,0,tr,tt.N);volt(3);assert(!g_LlamarIeN);ciclo(100,7,0,0);}
 // como lo pide Windows de verdad: abierta + WEP, y sin campo WPS
 {int d=avn;for(int i=0;i<80;i++)if(g_Red[i].Hay&&!memcmp(g_Red[i].Dir,AP,6))g_Red[i].Wps=3;tn();ULONG c=WAbre(&tt,0x33),al=1,ci=0x101;UCHAR s[16]={0};WPon(&tt,0x3f,s,16);WPon(&tt,0x3b,"mi casa",7);WPon(&tt,0x3c,&al,4);WPon(&tt,0x3d,&ci,4);WPon(&tt,0x3e,&ci,4);WCierra(&tt,c);c=WAbre(&tt,0x34);WPon(&tt,2,AP,6);WCierra(&tt,c);Orden_(Q_CONECTAR,96,0,tr,tt.N);volt(3);
  assert(g_Conectado&&!av[busca(A_FIN,d)].st&&g_En.Wps&&!g_En.Akm);ULONG k,n,m;const UCHAR*q=ultaso+28;assert(!Ie(q,ultason-28,48,&k)&&EsWps(q,ultason-28));int i=busca(A_ASOCIADO,d);const UCHAR*p=WTlv(av[i].d,av[i].n,0x35,0,&n);p=WTlv(p,n,0x2d,0,&m);assert(L32(p)==0&&L32(p+9)==1&&L32(p+13)==0x101&&L32(p+17)==0x101);
  int r0=rxc;manda(100);volt(3);assert(rxc==r0+1);puts("   WPS como Windows, bien");ciclo(100,7,0,0);}
 // una red fuerte que se cuela en el canal de al lado
 {UCHAR a5[6]={2,5,5,5,5,5},f[1200];ULONG k=Baliza(f,a5,"fuerte",0x80,100);fuerza=50;Gest(f,k,100);volt(1);fuerza=5;Gest(f,k,116);volt(1);int v=0;for(int i=0;i<80;i++)if(g_Red[i].Hay&&!memcmp(g_Red[i].Dir,a5,6)){v++;assert(g_Red[i].Canal==100&&g_Red[i].Mhz==5500);g_Red[i].Cuando-=20000;}assert(v==1);LONG z=0;Gest(f,k,116);volt(1);for(int i=0;i<80;i++)if(g_Red[i].Hay&&!memcmp(g_Red[i].Dir,a5,6)){assert(g_Red[i].Canal==100);g_Red[i].Hay=0;}fuerza=20;puts("   canal de al lado, bien");}
 // la siesta
 {assert(g_Conectado&&!g_En.Wps&&!duerme);g_En.Entrada=Ms()-9000;volt(1);assert(!duerme);g_En.Entrada=Ms()-11000;volt(1);assert(duerme&&inact==1&&g_SiestaVa);volt(1);assert(inact==1);
  g_Meneo=Ms()-900;assert(RedRitmo(FALSE)==10);g_Meneo=Ms()-6000;assert(RedRitmo(FALSE)==25);g_PantallaFuera=1;assert(RedRitmo(FALSE)==40);g_PantallaFuera=0;
  g_Prisa=2;volt(1);assert(!duerme);g_Prisa=1;volt(1);assert(duerme&&inact==2);g_Ahorro=0;volt(1);assert(!duerme&&RedRitmo(FALSE)==5);g_Ahorro=1;volt(1);assert(duerme);
  int r0=rxc;manda(100);volt(3);assert(rxc==r0+1);g_SinBalizas=1;volt(1);assert(!duerme&&g_Conectado);volt(2);assert(!duerme);puts("   siesta, bien");}
 // Wi-Fi Direct: buscar una tele
 {int d=avn;p2p=1;p2pv=0;DirectoEmpezar();assert(g_Dir.Va);for(int i=0;i<12;i++){volt(2);usleep(60000);}assert(p2pv>=3&&g_Dir.N==2&&g_Dir.A[1].Tele&&g_Conectado);assert(busca(A_MEJOR,d)<0);
  for(int i=d;i<avn;i++)if(av[i].a==A_REDES){ULONG n,m;const UCHAR*p=WTlv(av[i].d,av[i].n,8,0,&n),*q=WTlv(p,n,9,0,&m);if(q){const UCHAR*s=Ie(q+12,m-12,0,&m);assert(!(m==7&&!memcmp(s,"DIRECT-",7)));}}
  g_Dir.Desde=Ms()-DIRECTO_MS-1;volt(3);assert(!g_Dir.Va&&!nvdev&&g_Conectado);p2p=0;int r0=rxc;manda(100);volt(3);assert(rxc==r0+1);tn();WPon(&tt,0x3b,"",0);Orden_(Q_BUSCAR,95,0,tr,tt.N);volt(3);assert(busca(A_FIN,d)>0&&!g_LlamarIeN&&!g_SoloN);puts("   Wi-Fi Direct, bien");}
 // lo mismo, pedido por Windows
 {g_PAparato=9;g_PPapel=10;memcpy(g_DirPapel,YO2,6);int d=avn;tn();{ULONG a=WAbre(&tt,0x96);ULONG b=WAbre(&tt,0x86);WMas(&tt,YOM,6);USHORT m=0x188,c=1,z=9;WMas(&tt,&m,2);WMas(&tt,&c,2);static const UCHAR ou[4]={0,0x50,0xf2,4};WMas(&tt,ou,4);WMas(&tt,&z,2);WCierra(&tt,b);WPon(&tt,0x92,"TABLET",6);WCierra(&tt,a);UCHAR c3[6]={0x25,0x25,1};WPon(&tt,0x84,c3,6);}
  Orden_(Q_ANUNCIAR,0,(void*)1,tr,tt.N);eq[eb-1]->Puerto=9;int nr=nreq;volt(1);assert(nreq==nr+1&&!ultreq&&g_Yo.NombreN==6&&g_Yo.Tipo[1]==1&&g_Yo.Tipo[7]==9&&g_Yo.Metodos==0x188);
  p2p=1;p2pv=0;tn();{UCHAR m[18]={3};m[5]=1;m[9]=1;m[13]=1;WPon(&tt,0xA9,m,18);}Orden_(Q_DESCUBRIR,300,0,tr,tt.N);eq[eb-1]->Puerto=9;volt(2);assert(g_Des.Va);for(int i=0;i<14;i++){volt(2);usleep(60000);}p2p=0;assert(!g_Des.Va&&p2pv==4);
  int f=busca(A_FIN,d),n1=0;assert(f>0&&av[f].q==Q_DESCUBRIR&&av[f].tx==300);for(int i=d;i<f;i++)if(av[i].a==A_REDES)n1++;assert(n1>=4);assert(g_Conectado&&g_Puerto==3);
  for(int v=0;v<2;v++){pdmudo=v;pd=0;d=avn;tn();ULONG a=WAbre(&tt,0x8B);static const UCHAR tv[6]={0x6a,1,2,3,4,5};W32b(&tt,6);WMas(&tt,tv,6);W8b(&tt,77);W32b(&tt,200);W32b(&tt,100);WCierra(&tt,a);a=WAbre(&tt,0x83);UCHAR gc[2]={0};WPon(&tt,0x85,gc,2);ULONG b=WAbre(&tt,0x75);WPon(&tt,0x91,tv,6);WPon(&tt,0x3b,"DIRECT-xy",9);WCierra(&tt,b);WCierra(&tt,a);
   Orden_(Q_PEDIR,301+v,0,tr,tt.N);eq[eb-1]->Puerto=9;volt(1);f=busca(A_FIN,d);assert(f>=0&&av[f].q==Q_PEDIR&&av[f].tx==301+v&&(v?av[f].st!=0&&pd>1:!av[f].st&&av[f].n>40&&pd==1));if(v){assert(gvdev);PapelBaja();}if(!v){int i=busca(A_ACCION,d);assert(i>=0&&i<f);ULONG n,m;const UCHAR*p=WTlv(av[i].d,av[i].n,0x79,0,&n);p=WTlv(p,n,0x7a,0,&m);assert(m==11&&L32(p)==7&&p[10]==77);}assert(!g_FueraMhz&&g_Conectado);}
  assert(!intrusos&&!gvdev);   /* el otro no se da de alta en la conexion de casa */
  d=avn;Orden_(Q_CONECTAR,310,0,tr,0);eq[eb-1]->Puerto=10;volt(1);assert(av[busca(A_FIN,d)].st&&g_Conectado&&g_Puerto==3);
  {static UCHAR f[900];memset(f,0,36);f[0]=0x50;memcpy(f+4,YOM,6);memcpy(f+10,GO,6);memcpy(f+16,GO,6);f[32]=100;f[34]=0x31;f[35]=4;ULONG z=36;static const UCHAR ies[]={0,9,'D','I','R','E','C','T','-','x','y',1,8,0x8c,0x12,0x98,0x24,0xb0,0x48,0x60,0x6c,3,1,6,48,20,1,0,0,0xf,0xac,4,1,0,0,0xf,0xac,4,1,0,0,0xf,0xac,2,0xc,0,
     221,16,0,0x50,0xf2,4,0x10,0x4a,0,1,0x10,0x10,0x41,0,1,1,0,0,221,13,0x50,0x6f,0x9a,10,0,0,6,1,0x11,0x1c,0x44,0,200};memcpy(f+z,ies,46);z+=46;memcpy(f+z,ies+46,16);f[z+1]=14;z+=16;memcpy(f+z,ies+64,15);z+=15;
   for(int v=0;v<2;v++){Gest(f,z,6);volt(1);d=avn;gwpa=v;tn();ULONG c=WAbre(&tt,0x33),al=v?7:1,ci=v?4:0x101;UCHAR s[14]={0};WPon(&tt,0x3f,s,14);WPon(&tt,0x3b,"DIRECT-xy",9);WPon(&tt,0x3c,&al,4);WPon(&tt,0x3d,&ci,4);WPon(&tt,0x3e,&ci,4);
    static const UCHAR w[]={221,14,0,0x50,0xf2,4,0x10,0x4a,0,1,0x10,0x10,0x3a,0,1,1};if(!v)WPon(&tt,0x40,w,16);WCierra(&tt,c);c=WAbre(&tt,0x34);WPon(&tt,2,GO,6);WCierra(&tt,c);int g0=gaso,x0=grx,r1=rxc,m0=avn;
    Orden_(Q_CONECTAR,320+v,0,tr,tt.N);eq[eb-1]->Puerto=10;volt(2);int i=busca(A_FIN,d);assert(i>0&&av[i].q==Q_CONECTAR&&!av[i].st&&av[i].tx==320+v&&g_ConectadoT[0]&&g_ConectadoT[1]&&!g_Cual&&gaso==g0+1&&gup&&ocs==1&&g_Puerto==3);
    ULONG k;const UCHAR*q=gasof+28,*b;assert(EsWps(q,gason-28)==!v&&!!Ie(q,gason-28,48,&k)==v&&LlevaWfa(q,gason-28,9)&&LlevaWfa(q,gason-28,10)&&(gasof[24]&0x10));UCHAR cc[200];k=CampoWfa(q,gason-28,9,cc,200);ULONG o=0;while(o<k)o+=3+(cc[o+1]|cc[o+2]<<8);assert(o==k);
    if(v){tn();ULONG id=0;for(int g=0;g<2;g++){c=WAbre(&tt,0x52);WPon(&tt,0x4c,GO,6);id=g;WPon(&tt,0x4d,&id,4);ULONG a=WAbre(&tt,0x4e);W32b(&tt,4);W32b(&tt,3);W8b(&tt,0);W32b(&tt,g?2:1);WCierra(&tt,a);UCHAR kk[16];memset(kk,0x44,16);WPon(&tt,0x50,kk,16);WCierra(&tt,c);}Orden_(Q_CLAVES,0,(void*)1,tr,tt.N);eq[eb-1]->Puerto=10;volt(1);assert(!ultreq&&gclaves==2&&g_ClaveParT[1]);}
    /* datos por las dos a la vez, cada uno a su tarjeta */
    memset(gtx,0,24);gtx[0]=8;gtx[1]=1;memcpy(gtx+4,GO,6);memcpy(gtx+10,YO2,6);for(int j=0;j<90;j++)gtx[24+j]=j*3;gtxn=114;manda(100);volt(3);assert(grx==x0+1&&rxc==r1+1&&!memcmp(grxu+4,YO2,6)&&!memcmp(grxu+24,gtx+24,90)&&!memcmp(rxu+4,YOM,6)&&!g_TxVan[0]&&!g_TxVan[1]);
    /* el dueno nos echa: la de casa sigue */
    UCHAR y[26]={0xc0};memcpy(y+4,YO2,6);memcpy(y+10,GO,6);memcpy(y+16,GO,6);y[24]=3;if(!v){Gest(y,26,6);volt(2);i=busca(A_DESASOCIADO,m0);assert(i>0&&!memcmp(av[i].d+4,GO,6));}
    else{Orden_(Q_DESCONECTAR,330,0,tr,0);eq[eb-1]->Puerto=10;volt(1);}assert(!g_ConectadoT[1]&&g_ConectadoT[0]&&!gcanal&&!gpeer&&!g_Cual);
   }
   g_PPapel=SIN_PUERTO;volt(1);assert(!gvdev&&!g_PapelAlta);g_PPapel=10;puts("   entrar en el grupo de una pantalla, con la red de casa puesta: bien");}
  /* ---- llevar un grupo ---- */
  for(int v=0;v<2;v++){memcpy(g_DirPapel,YO2,6);d=avn;tn();WPon(&tt,0x3b,"MI ZONA",7);{UCHAR m[13]={0};m[9]=1;m[10]=1;m[11]=v;WPon(&tt,0xab,m,13);}ULONG al=7,ci=4;WPon(&tt,0x3c,&al,4);WPon(&tt,0x3d,&ci,4);WPon(&tt,0x3e,&ci,4);
   if(v){ULONG a=WAbre(&tt,0x127),b2=1,ch[3]={1,6,11};WPon(&tt,0x39,&b2,4);WPon(&tt,0x41,ch,12);WCierra(&tt,a);}
   Orden_(Q_GRUPO,500+v,0,tr,tt.N);eq[eb-1]->Puerto=10;volt(1);int i=busca(A_FIN,d),j=busca(A_CANAL,d);assert(i>0&&av[i].q==Q_GRUPO&&!av[i].st&&j>=0&&j<i&&g_PtoVa&&apup&&!gvdev&&g_ConectadoT[0]&&!g_Cual);
   assert(v?apcanal==2412||apcanal==2437||apcanal==2462:apcanal==5180);   /* sin lista, el de casa */
   {ULONG o=36;while(o<tbaln){assert(o+2<=tbaln);o+=2+tbal[o+1];}assert(o==tbaln&&tbal[tim]==5);ULONG k;assert(Ie(tbal+36,tbaln-36,48,&k)&&k==20&&Ie(tbal+36,tbaln-36,45,&k)&&Ie(tbal+36,tbaln-36,61,&k)&&(!!Ie(tbal+36,tbaln-36,192,&k)==!v)&&!LlevaWfa(tbal+36,tbaln-36,9));o=36;while(o<tprbn)o+=2+tprb[o+1];assert(o==tprbn&&LlevaWfa(tprb+36,tprbn-36,9)&&!Ie(tprb+36,tprbn-36,5,&k));}
   for(int c=0;c<2;c++){UCHAR f[300]={0xb0};memcpy(f+4,YO2,6);memcpy(f+10,CL[c],6);memcpy(f+16,YO2,6);f[26]=1;int ca=v?6:36;Gest(f,30,ca);volt(1);assert(clauth[c]==1);
    static const UCHAR ie[]={0x11,4,10,0,0,7,'M','I',' ','Z','O','N','A',1,8,0x8c,0x12,0x98,0x24,0xb0,0x48,0x60,0x6c,48,20,1,0,0,0xf,0xac,4,1,0,0,0xf,0xac,4,1,0,0,0xf,0xac,2,0,0,45,26,0x2f,0,0x17,0xff};
    memset(f+24,0,200);f[0]=0;memcpy(f+24,ie,sizeof ie);ULONG z=24+sizeof(ie)+22;if(c&&!v){static const UCHAR vh[]={191,12,0xb2,0xf1,0x80,0x33,0xfa,0xff,0x0c,3,0xfa,0xff,0x0c,0x23};memcpy(f+z,vh,14);z+=14;}d=avn;Gest(f,z,ca);volt(1);i=busca(A_PIDE_ENTRAR,d);assert(i>=0);int i2=busca(A_PIDE_ENTRAR,i+1);assert(i2<0);ULONG n1,n2;const UCHAR*q=WTlv(av[i].d,av[i].n,0x8f,0,&n1);assert(q&&!memcmp(WTlv(q,n1,0x7d,0,&n2),CL[c],6)&&n2==7);q=WTlv(q,n1,0x2e,0,&n2);assert(n2==z-24&&!memcmp(q,ie,20));
    static UCHAR cop[1000];ULONG cn=av[i].n;memcpy(cop,av[i].d,cn);tn();UCHAR si[3]={1,0,0};WPon(&tt,0x97,si,3);memcpy(tt.B+tt.N,cop,cn);tt.N+=cn;d=avn;Orden_(Q_DEJAR_ENTRAR,510+c,0,tr,tt.N);eq[eb-1]->Puerto=10;volt(1);i=busca(A_FIN,d);{ULONG bn,bk;const UCHAR*be=WTlv(av[i].d,av[i].n,0x78,0,&bn);assert(be&&bn>12&&bn==tbaln-24&&Ie(be+12,bn-12,48,&bk)&&bk==20);}assert(i>=0&&av[i].q==Q_DEJAR_ENTRAR&&!av[i].st&&av[i].tx==510+c&&clpeer[c]==2&&clresp[c]&&arespn>40&&L16(aresp+26)==0&&L16(aresp+28)==(0xC000|(c+1)));{ULONG o=30;while(o<arespn)o+=2+aresp[o+1];assert(o==arespn);}
    /* sin clave, sus datos no pasan; el saludo si */{UCHAR h[120]={8,1};memcpy(h+4,YO2,6);memcpy(h+10,CL[c],6);memcpy(h+16,AP,6);h[30]=8;int x0=grx;DatoRx(h,120);volt(1);assert(grx==x0);h[30]=0x88;h[31]=0x8e;DatoRx(h,120);volt(1);assert(grx==x0+1);}
    /* claves */tn();for(int g=0;g<2;g++){ULONG a=WAbre(&tt,0x52),id=g;if(!g)WPon(&tt,0x4c,CL[c],6);WPon(&tt,0x4d,&id,4);ULONG b=WAbre(&tt,0x4e);W32b(&tt,4);W32b(&tt,3);W8b(&tt,0);W32b(&tt,g?2:1);WCierra(&tt,b);UCHAR kk[16];memset(kk,0x55+c,16);WPon(&tt,0x50,kk,16);WCierra(&tt,a);}
    Orden_(Q_CLAVES,0,(void*)1,tr,tt.N);eq[eb-1]->Puerto=10;volt(1);assert(!ultreq&&clkey[c]&&gtk>=1&&g_Cli[c].Clave&&g_Pto.Clave);}
   /* del cliente a Windows, de Windows al cliente y a todos; y la de casa a la vez */
   {UCHAR f[200]={8,1};memcpy(f+4,YO2,6);memcpy(f+10,CL[1],6);memcpy(f+16,AP,6);for(int j2=24;j2<120;j2++)f[j2]=j2;int x0=grx,r1=rxc;DatoRx(f,120);manda(100);volt(2);assert(grx==x0+1&&rxc==r1+1&&!memcmp(grxu+24,f+24,96)&&!memcmp(grxu+10,CL[1],6));
    for(int como=0;como<3;como++){memset(gtx,0,24);gtx[0]=8;gtx[1]=como;const UCHAR SA[6]={2,7,7,7,7,7};memcpy(gtx+(como==1?16:4),CL[0],6);memcpy(gtx+(como==1?4:como==2?10:16),YO2,6);memcpy(gtx+(como==2?16:10),SA,6);gtx[30]=8;gtx[31]=0;gtx[32]=0x45;gtx[33]=0xb8;gtxn=114;volt(1);assert(!gtxn&&apdatn==114&&(apdat[1]&3)==2&&!memcmp(apdat+4,CL[0],6)&&!memcmp(apdat+10,YO2,6)&&!memcmp(apdat+16,SA,6)&&apcif);}
    memset(gtx+4,0xff,6);gtx[1]=2;gtxn=100;apdatn=0;volt(1);assert(apdatn==100&&apcif&&apdat[4]==0xff);assert(Prioridad(gtx,100,1)==5&&Prioridad(gtx,100,0)==16);
    memcpy(gtx+4,AP,6);gtxn=100;apdatn=0;volt(1);assert(!apdatn&&!gtxn);}
   /* uno se va, otro deja de contestar y Windows echa o cierra */
   {UCHAR z[26]={0xc0};memcpy(z+4,YO2,6);memcpy(z+10,CL[0],6);memcpy(z+16,YO2,6);z[24]=3;d=avn;Gest(z,26,6);volt(1);int i3=busca(A_DESASOCIADO,d);assert(i3>=0&&!memcmp(av[i3].d+4,CL[0],6)&&!clpeer[0]&&clpeer[1]&&g_ConectadoT[0]);}
   if(v){d=avn;E0(0x6001);memcpy(T(0x2b,16),CL[1],6);E1();volt(1);assert(busca(A_DESASOCIADO,d)>=0&&!clpeer[1]&&g_ConectadoT[0]);}
   else{d=avn;tn();UCHAR m[8]={0};memcpy(m,CL[1],6);m[6]=8;WPon(&tt,0x36,m,8);Orden_(Q_DESCONECTAR,520,0,tr,tt.N);eq[eb-1]->Puerto=10;volt(1);assert(busca(A_DESASOCIADO,d)>=0&&!clpeer[1]&&g_PtoVa);}
   d=avn;Orden_(Q_CERRAR,530,0,tr,0);eq[eb-1]->Puerto=10;volt(1);i=busca(A_FIN,d);assert(i>=0&&av[i].q==Q_CERRAR&&!g_PtoVa&&!apup&&!apcanal&&g_ConectadoT[0]&&!g_Cual);clresp[0]=clresp[1]=clauth[0]=clauth[1]=0;puts(v?"   llevar un grupo en 2,4 GHz: bien":"   llevar un grupo en el canal de casa: bien");}
  g_PPapel=SIN_PUERTO;volt(1);assert(!apv&&!apself&&!g_PapelAlta);g_PPapel=10;
  /* ---- acordar quien lo lleva: las cinco tramas ---- */
  {static const UCHAR tv[6]={0x6a,1,2,3,4,5};static UCHAR vf[300];ULONG vn=32;memset(vf,0,32);vf[0]=0xd0;memcpy(vf+4,YOM,6);memcpy(vf+10,tv,6);memcpy(vf+16,tv,6);static const UCHAR ac[6]={4,9,0x50,0x6f,0x9a,9};memcpy(vf+24,ac,6);vf[30]=0;vf[31]=9;
   static const UCHAR su[]={221,42,0x50,0x6f,0x9a,9,2,2,0,0x25,0,4,1,0,14,11,18,0,'E','S',4,81,13,1,2,3,4,5,6,7,8,9,10,11,12,13,17,5,0,'E','S',4,81,11};memcpy(vf+vn,su,sizeof su);vf[vn+1]=sizeof(su)-2;vn+=sizeof su;
   for(int ti=1;ti<=5;ti++){d=avn;Gest(vf,vn,6);volt(1);assert(busca(A_ACCION,d)>=0);tn();const int res=ti==2||ti==3||ti==5;ULONG a=WAbre(&tt,res?0xad:0x8b);W32b(&tt,ti);WMas(&tt,tv,6);W8b(&tt,9);W32b(&tt,200);W32b(&tt,100);WCierra(&tt,a);
    static const USHORT todo[6]={0,0x6d,0x6f,0x88,0x7b,0x7e},dat[6]={0,0x6e,0x71,0xaa,0x7c,0x80};a=WAbre(&tt,todo[ti]);UCHAR m[20]={0};ULONG mn=0;
    if(ti==2||ti==3||ti==5)m[mn++]=0;if(ti<=2){m[mn++]=14;m[mn++]=1;m[mn++]=0xe8;m[mn++]=3;m[mn++]=0xf4;m[mn++]=1;memcpy(m+mn,YO2,6);mn+=6;m[mn++]=0x29;m[mn++]=0;}else if(ti==3){m[mn++]=0x29;m[mn++]=0;}else{m[mn++]=0xe8;m[mn++]=3;m[mn++]=0xf4;m[mn++]=1;if(ti==4){m[mn++]=1;m[mn++]=1;}}
    WPon(&tt,dat[ti],m,mn);if(ti==1||ti==4){UCHAR c[8]={'E','S',4,81,6};WPon(&tt,0x82,c,8);}if(ti!=1&&ti!=5){ULONG b=WAbre(&tt,0x75);WPon(&tt,0x91,YOM,6);WPon(&tt,0x3b,"DIRECT-zz",9);WCierra(&tt,b);}WCierra(&tt,a);
    d=avn;int t0=tratos;Orden_(res?Q_RESPONDER:Q_PEDIR,600+ti,0,tr,tt.N);eq[eb-1]->Puerto=9;volt(1);int i=busca(A_FIN,d);assert(i>=0&&!av[i].st&&av[i].tx==600+ti&&tratos==t0+1&&trato[30]==ti-1&&trato[31]==9);
    UCHAR c9[400];ULONG w=CampoWfa(trato+32,traton-32,9,c9,400),o=0,l;printf("   trama %d: atributos",ti);while(o<w){printf(" %u(%u)",c9[o],L16(c9+o+1));o+=3+L16(c9+o+1);}puts("");assert(o==w&&w>10);const UCHAR*q=AtBusca(c9,w,17,&l);if(ti!=5)assert(q&&l==5&&(ti==1?q[4]==36:ti==4?q[4]==6:ti==2?q[4]==6:1));
    if(ti<=2){q=AtBusca(c9,w,4,&l);assert(l==1&&q[0]==29);q=AtBusca(c9,w,5,&l);assert(l==2&&q[0]==100&&q[1]==50);q=AtBusca(c9,w,9,&l);assert(!memcmp(q,YO2,6));}if(ti==2||ti==3){q=AtBusca(c9,w,15,&l);assert(l==15);}if(ti==2){q=AtBusca(c9,w,11,&l);assert(l==18);}}
   /* escuchar y contestar a quien llama */
   {tn();ULONG e24=24;WPon(&tt,0x81,&e24,4);Orden_(Q_ESCUCHAR,0,(void*)1,tr,tt.N);eq[eb-1]->Puerto=9;volt(1);usleep(120000);int r5=roc;volt(3);assert(roc==r5+1&&g_Escu.Va&&g_Buscando);E0(0x3001);((ULONG*)T(0x24,24))[0]=2;E1();volt(1);usleep(120000);volt(2);assert(roc==r5+2);
    e24=0;tn();WPon(&tt,0x81,&e24,4);Orden_(Q_ESCUCHAR,0,(void*)1,tr,tt.N);eq[eb-1]->Puerto=9;volt(1);assert(!g_Escu.Va&&!g_Buscando);}
   puts("   acordar, invitar y escuchar: bien");}
int r0=rxc;manda(100);volt(3);assert(rxc==r0+1);g_PAparato=g_PPapel=SIN_PUERTO;puts("   Wi-Fi Direct por Windows, bien");}
 // en 2,4 GHz, avisar de que esta la de 5
 {fuerza=45;int d=avn;ULONG z=g_En.R->Mhz;((RED*)g_En.R)->Mhz=2412;g_En.Entrada=0;g_En.Entrada=Ms()-31000;MirarCinco(FALSE);assert(!g_Esc.Va);MirarCinco(TRUE);assert(g_Esc.Va&&g_SoloN==3);solo=1;volt(4);solo=0;int i=busca(A_MEJOR,d);assert(i>0&&av[i].n==8&&L32(av[i].d+4)==10&&!g_Esc.Va&&!g_SoloN);((RED*)g_En.R)->Mhz=z;fuerza=20;puts("   aviso de 5 GHz, bien");}
 // la de 5 GHz con buena senal, la primera; las dos clases de trama a Windows
 {fuerza=45;int d=avn;tn();WPon(&tt,0x3b,"",0);Orden_(Q_BUSCAR,93,0,tr,tt.N);volt(3);int dos=0;for(int i=d;i<avn;i++)if(av[i].a==A_REDES){ULONG n,m;const UCHAR*p=WTlv(av[i].d,av[i].n,8,0,&n);if(WTlv(p,n,9,0,&m)&&WTlv(p,n,10,0,&m))dos++;}printf("   con las dos: %d\n",dos);
  d=avn;conecta(94,7,0,0);volt(3);int i=busca(A_ASOCIADO,d);ULONG n,m;const UCHAR*p=WTlv(av[i].d,av[i].n,0x35,0,&n);assert(L32(WTlv(p,n,0x2d,0,&m))==0&&g_Conectado);fuerza=20;tn();WPon(&tt,0x3b,"",0);Orden_(Q_BUSCAR,95,0,tr,tt.N);volt(3);
  static const UCHAR w[]={221,14,0,0x50,0xf2,4,0x10,0x4a,0,1,0x10,0x10,0x41,0,1,1};assert(WpsEstado(w,16)==3&&WpsEstado(w,11)==0);}
 // nos echan
 {int d=avn;UCHAR z[26]={0xc0};memcpy(z+4,YOM,6);memcpy(z+10,AP,6);memcpy(z+16,AP,6);z[24]=6;Gest(z,26,36);volt(3);int i=busca(A_DESASOCIADO,d);assert(i>0&&!g_Conectado&&L32(av[i].d+10)==13&&!memcmp(av[i].d+4,AP,6));}
 akm=8;for(int i=0;i<80;i++)g_Red[i].Hay=0;{Orden_(Q_BUSCAR,79,0,tr,0);volt(3);}
 ciclo(101,9,1,0);assert(g_Mfp);
 {UCHAR z[26]={0xc0};memcpy(z+4,YOM,6);memcpy(z+10,AP,6);memcpy(z+16,AP,6);z[24]=6;Gest(z,26,36);volt(3);assert(g_Conectado);} // sin proteger: no cuela
 {UCHAR z[36]={0xd0,0x40};memcpy(z+4,YOM,6);memcpy(z+10,AP,6);memcpy(z+16,AP,6);z[32]=8;z[34]=0x12;z[35]=0x34;Gest(z,36,36);volt(2);}
 ciclo(102,9,1,1);
 {int d=avn;Orden_(Q_DESCONECTAR,103,0,tr,0);volt(2);assert(busca(A_DESASOCIADO,d)>0&&av[busca(A_FIN,d)].q==Q_DESCONECTAR&&!g_Conectado);}
 akm=0;for(int i=0;i<80;i++)g_Red[i].Hay=0;{Orden_(Q_BUSCAR,104,0,tr,0);volt(3);}
 ciclo(105,1,0,0);
 // clave que no toca y red que no contesta
 {int d=avn;conecta(106,7,0,0);volt(2);int f=busca(A_FIN,d);assert(f>0&&av[f].st&&!g_Conectado);}
 mudo=1;{int d=avn;conecta(107,1,0,0);volt(2);int f=busca(A_FIN,d);assert(f>0&&av[f].st);}
 {int d=avn;aborta=108;conecta(108,1,0,0);volt(2);assert(av[busca(A_FIN,d)].st);aborta=0;}
 mudo=0;{UCHAR on=0;int d=avn;tn();WPon(&tt,0xa0,&on,1);Orden_(Q_RADIO,109,0,tr,tt.N);volt(1);assert(busca(A_RADIO,d)>0);Orden_(Q_BUSCAR,110,0,tr,0);volt(2);assert(av[avn-1].a==A_FIN&&av[avn-1].tx==110);on=1;tn();WPon(&tt,0xa0,&on,1);Orden_(Q_RADIO,111,0,tr,tt.N);volt(1);}
 ciclo(112,1,0,0);
 // basura en las ordenes
 srand(1);for(int i=0;i<20000;i++){ULONG n=rand()%300;UCHAR b[300];for(ULONG k=0;k<n;k++)b[k]=rand()%3?rand()%8:rand();if(n>60){USHORT h[2]={0x33,20};memcpy(b,h,4);h[0]=0x34;h[1]=n-28;memcpy(b+24,h,4);h[0]=2;h[1]=6;memcpy(b+28,h,4);if(rand()%2)memcpy(b+32,AP,6);}static const UCHAR qs[]={Q_CLAVES,Q_RADIO,Q_BUSCAR,Q_DESCONECTAR,Q_CLAVES_FUERA};Orden_(i%50==0?Q_CONECTAR:qs[rand()%5],1000+i,0,b,n);if(i%7==0){volt(1);avn=0;}}
 volt(3);
 {UCHAR on=1;tn();WPon(&tt,0xa0,&on,1);Orden_(Q_RADIO,1,0,tr,tt.N);volt(1);akm=2;for(int i=0;i<80;i++)g_Red[i].Hay=0;avn=0;Orden_(Q_BUSCAR,900,0,of_buscar,sizeof of_buscar);volt(3);assert(g_LlamarN==1&&g_Llamar[0].N==7&&!g_Esc.Va&&busca(A_FIN,0)>0);
  avn=0;Orden_(Q_CONECTAR,901,0,of_conectar,sizeof of_conectar);volt(3);assert(g_Conectado&&!av[busca(A_FIN,0)].st&&g_En.ConPmkid&&g_En.MasN==4&&g_En.Pmkid[2]==3);
  // las claves de Microsoft: la de TKIP lleva sus mitades al reves
  extern int tkip;tkip=1;Orden_(Q_CLAVES,0,(void*)1,of_claves,sizeof of_claves);volt(2);assert(!ultreq&&tkip==3&&g_ClavePar);tkip=0;avn=0;}
 // la posicion: con el Wi-Fi en marcha
 {assert(GpsMil(0x41480000)==12500&&GpsMil(0xc1480000)==-12500&&!GpsMil(0)&&GpsMil(0x3a83126f)==1);double z[]={39.4913,-0.4627,0,179.9999999,-180};LONG w[]={394913000,-4627000,0,1799999999,-1800000000};for(int i=0;i<5;i++){LONG x=GpsGrados((void*)&z[i])-w[i];assert(x>=-1&&x<=1);}
  GpsAbrir();GpsVuelta(1);assert(!g_GpsDicho&&!avisos[0]);GpsEmpezar(600);assert(!g_Gps.Va&&*Par(L"GpsEstado")==9);g_Serv[g_ServN].Servicio=16;g_Serv[g_ServN++].Puerto=0x88;g_Serv[g_ServN].Servicio=2;g_Serv[g_ServN++].Puerto=0x99;
  for(int v=0;v<2;v++){gpsmal=v;gpsn=0;GpsEmpezar(600);assert(g_Gps.Va);for(int i=0;i<20;i++){GpsVuelta(1);volt(2);if(v&&g_Gps.Orden==0x4a&&g_Gps.Espera)g_Gps.Mando-=3001;}
   static const ULONG es[]={0x21,0x2d,0x3b,0x3a,0x4a,0x38,0x22};assert(gpsn==7&&!memcmp(gpsord,es,28)&&g_Gps.Paso==GPS_EN_MARCHA);
   GpsSat(9);volt(2);assert(*Par(L"GpsVistos")==9&&*Par(L"GpsSats")==3&&*Par(L"GpsFuerza")==32);GpsDa(1,0);volt(2);assert(*Par(L"GpsEstado")==1);GpsDa(0,1);volt(2);assert(*Par(L"GpsEstado")==2&&*Par(L"GpsDuda")==12&&*Par(L"GpsUsados")==5&&(LONG)*Par(L"GpsLon")<0);
   {UCHAR a[7];Manda(0x88,gport,a,gav(a,0x28,7));volt(2);assert(gpsn==8&&gpsord[7]==0x38);a[0]=4;Manda(0x88,gport,a,3);GpsSat(0);UCHAR b[40]={0};ULONG o=tl(b,7,0x10,"\x09xx",3);Manda(0x88,gport,b,gav(b,0x25,o));volt(3);}
   g_Gps.Dura=0;usleep(2000);GpsVuelta(1);volt(2);assert(!g_Gps.Va&&gpsn==9&&gpsord[8]==0x23&&*Par(L"GpsEstado")==3);GpsDa(0,1);volt(2);}
  // y pedida por Windows
  assert(avisos[0]==1&&!avisos[2]);cbo.f(0,(void*)3,0);GpsVuelta(1);assert(avisos[0]==2);gpsmal=0;gpsn=0;*Par(L"GpsLat")=0;*Par(L"GpsEstado")=0;cbo.f(0,(void*)1,0);for(int i=0;i<20;i++){GpsVuelta(1);volt(2);}assert(g_Gps.Va&&!g_Gps.Prueba&&gpsn==7&&g_Gps.Paso==GPS_EN_MARCHA);
  GpsSat(9);volt(1);GpsDa(0,1);volt(2);assert(avisos[2]==1&&avd&&avsat==9&&avus==3&&!*Par(L"GpsLat")&&!*Par(L"GpsEstado"));GpsDa(1,1);volt(2);assert(avisos[2]==2&&!avd);GpsDa(1,0);volt(2);assert(avisos[2]==2);
  GpsEmpezar(60);assert(g_Gps.Prueba&&gpsn==7);GpsDa(0,1);volt(2);assert(*Par(L"GpsEstado")==2&&*Par(L"GpsLat")&&avisos[2]==3);g_Gps.Dura=0;usleep(2000);GpsVuelta(1);assert(g_Gps.Va&&!g_Gps.Prueba&&*Par(L"GpsEstado")==3);
  cbo.f(0,(void*)2,0);GpsVuelta(1);assert(g_Gps.Va&&g_GpsSobra);cbo.f(0,(void*)1,0);GpsVuelta(1);assert(!g_GpsSobra);cbo.f(0,(void*)2,0);GpsVuelta(1);g_GpsSobra=Ms()-5001;GpsVuelta(1);volt(2);assert(!g_Gps.Va&&gpsn==8&&gpsord[7]==0x23);
  cbo.f(0,(void*)1,0);GpsVuelta(1);assert(g_Gps.Va);GpsVuelta(0);assert(!g_Gps.Va&&avisos[1]==1);GpsVuelta(0);assert(avisos[1]==1);GpsVuelta(1);assert(avisos[0]==3&&!g_Gps.Va);g_GpsOtra=Ms()-10001;GpsVuelta(1);assert(g_Gps.Va);volt(3);GpsFin(4);volt(3);
  // la ayuda de internet
  assert(AyFloat(1)==0x3f800000&&AyFloat(200000)==0x48435000&&AyFloat(300)==0x43960000&&AyFloat(16777217)==0x4b800000&&!AyFloat(0));
  {static UCHAR orb[2500];for(int i=0;i<2500;i++)orb[i]=i*13+i/256;T500GPS_AYUDAS A={sizeof A};
#define VUELTAS(n) for(int i=0;i<n;i++){GpsVuelta(1);volt(1);}
#define EMPIEZA g_GpsOtra=0;gpsn=0;ayn=0;cbo.f(0,(void*)1,0);VUELTAS(30)
#define ACABA cbo.f(0,(void*)2,0);GpsVuelta(1);g_GpsSobra=Ms()-5001;GpsVuelta(1);volt(2);assert(!g_Gps.Va);
   A.Clase=7;cbo.f(0,(void*)4,&A);A.Clase=2;cbo.f(0,(void*)4,&A);cbo.f(0,(void*)4,0);for(int i=0;i<3;i++)assert(!g_AyNueva[i]);
   A.N=2500;A.Orbitas=orb;cbo.f(0,(void*)4,&A);cbo.f(0,(void*)4,&A);A.N=0;A.Orbitas=0;A.Clase=1;memcpy(&A.Lat,&glat,8);memcpy(&A.Lon,&glon,8);A.Duda=10000;cbo.f(0,(void*)4,&A);
   A.Clase=0;LARGE_INTEGER h9;KeQuerySystemTime(&h9);A.Hora=h9.QuadPart-(LONG64)KeQueryInterruptTime();cbo.f(0,(void*)4,&A);
   EMPIEZA{static const ULONG es[]={0x21,0x2d,0x3b,0x3a,0x4a,0x38,0x39,0x22,0x35,0x35,0x35};assert(gpsn==11&&!memcmp(gpsord,es,44)&&ayn==2500&&!memcmp(ayb,orb,2500)&&!g_AyVa&&g_AyPuestas&&!g_AyFalta);}
   {UCHAR a[200];ULONG z[2]={100000,600},o;ayp=0;o=tl(a,7,1,z,8);o=tl(a,o,0x10,"\x02\x05""a.com\x04""b.es",12);Manda(0x88,gport,a,gav(a,0x29,o));VUELTAS(5)assert(ayp==1&&gpsn==11&&g_AyCabe==600);g_AyPuestas=Ms()-600001;ayn=0;aycabe=600;Manda(0x88,gport,a,gav(a,0x29,o));VUELTAS(20)assert(gpsn==16&&ayn==2500&&!memcmp(ayb,orb,2500));
    o=tl(a,7,0x10,"\x09\x05""a",3);Manda(0x88,gport,a,gav(a,0x29,o));Manda(0x88,gport,a,gav(a,0x2a,7));VUELTAS(5)assert(gpsn==17&&gpsord[16]==0x39);}
   ACABA EMPIEZA assert(gpsn==7);ACABA
   for(aymal=1;aymal<3;aymal++){g_AyOrden=0x35;A.Clase=2;A.N=2500;A.Orbitas=orb;cbo.f(0,(void*)4,&A);EMPIEZA assert(gpsn==13&&gpsord[7]==0x35&&gpsord[8]==0xa7&&ayn==2500&&!memcmp(ayb,orb,2500)&&g_AyOrden==0xa7);ACABA}
   aymal=0;g_AyOrden=0x35;cbo.f(0,(void*)4,&A);g_GpsOtra=0;ayn=0;cbo.f(0,(void*)1,0);for(int i=0;i<60&&!g_AyVa;i++){GpsVuelta(1);volt(1);}assert(g_AyVa);GpsVuelta(0);assert(!g_AyVa&&g_AyFalta&4);volt(3);EMPIEZA assert(ayn==2500);GpsFin(4);cbo.f(0,(void*)4,&A);puts("   ayuda de internet, bien");}
  {int a1=avisos[1];GpsCerrar();assert(avisos[1]==a1+1&&!g_GpsQuiere&&!g_AyOrb&&!g_AyNueva[2]);}volt(3);
  assert(g_Conectado);int r0=rxc;manda(100);volt(3);assert(rxc==r0+1);puts("   posicion, bien");}
 // otro driver recoge la radio en marcha: aqui, todo lo suyo a basura y a seguir
 {UCHAR on=1;tn();WPon(&tt,0xa0,&on,1);Orden_(Q_RADIO,1,0,tr,tt.N);volt(1);akm=2;for(int i=0;i<80;i++)g_Red[i].Hay=0;Orden_(Q_BUSCAR,2,0,tr,0);volt(3);ciclo(400,7,0,0);
  for(int v=0;v<3;v++){static UCHAR cop[64][20000];g_Cerrando=1;assert(RelevoRecoger());RelevoDejar();g_Cerrando=0;assert(relevo_&&!g_Conectado&&!arr);for(ULONG k=0;k<ARRAYSIZE(g_Cosas);k++)memset(g_Cosas[k].Donde,0xA5,g_Cosas[k].Tam);RtlZeroMemory(g_Red,sizeof(g_Red));
   if(v==2){((UCHAR*)relevo_)[200]^=1;ULONG64 z=relevo_;RELEVO*q=(void*)z;ULONG n=q->Tam;UCHAR*c=malloc(n);memcpy(c,(void*)z,n);assert(!RelevoCoger()&&!relevo_);c[200]^=1;((RELEVO*)c)->Yo=c;relevo_=(ULONG64)c;vivos++;}
   assert(RelevoCoger()&&!relevo_);g_Lista=TRUE;BusquedaNuestra();volt(3);ciclo(401+v,7,0,0);}
  puts("   relevo, bien");}
 // la radio se muere
 {UCHAR on=1;tn();WPon(&tt,0xa0,&on,1);Orden_(Q_RADIO,1,0,tr,tt.N);volt(1);akm=0;for(int i=0;i<80;i++)g_Red[i].Hay=0;avn=0;Orden_(Q_BUSCAR,2,0,tr,0);volt(3);ciclo(3,1,0,0);avn=0;g_Can.Roto=1;volt(2);assert(busca(A_DESASOCIADO,0)>=0&&!g_Lista);}
 printf("TODO BIEN, %d paquetes\n",rxc);}
