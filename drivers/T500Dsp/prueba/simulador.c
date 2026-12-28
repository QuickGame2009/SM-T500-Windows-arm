/* Prueba de rpc.h, sens.h y giro.h en un PC con Linux contra un ADSP fingido:  sh corre.sh carpeta   (carpeta: copia de "sensores", con persist/ y vendor/) */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
typedef void VOID,*PVOID,*HANDLE;typedef unsigned char UCHAR,*PUCHAR,BOOLEAN;typedef char CHAR,*PSTR;typedef const char*PCSTR;typedef unsigned short USHORT;typedef short SHORT;typedef uint32_t ULONG;typedef int32_t LONG,NTSTATUS;typedef uint64_t ULONG64;typedef int64_t LONG64,LONGLONG;typedef uintptr_t ULONG_PTR;typedef size_t SIZE_T;typedef const uint16_t*PCWSTR;typedef union{LONGLONG QuadPart;}PHYSICAL_ADDRESS,LARGE_INTEGER;
#define TRUE 1
#define FALSE 0
#define min(a,b) ((a)<(b)?(a):(b))
#define max(a,b) ((a)>(b)?(a):(b))
#define ARRAYSIZE(a) (sizeof(a)/sizeof((a)[0]))
#define C_ASSERT(e) _Static_assert(e,"")
#define FIELD_OFFSET(t,f) offsetof(t,f)
#include <stddef.h>
#define RtlCopyMemory memcpy
#define RtlZeroMemory(a,n) memset(a,0,n)
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define NT_SUCCESS(s) ((s)>=0)
#define STATUS_SUCCESS 0
#define STATUS_INVALID_PARAMETER (-1)
#define RtlStringCbPrintfA(b,n,...) (snprintf(b,n,__VA_ARGS__)<(int)(n)?0:-1)
#define ExAllocatePool2(f,n,t) calloc(1,(n)+0)
#define ExFreePoolWithTag(p,t) free(p)
#define ZwClose(h) closedir(h)
#define Dsb()
#define Espera(n) usleep(100)
#define KeStallExecutionProcessor(n) usleep(n)
static void Log(const char*f,...){va_list a;__builtin_va_start(a,f);printf("  ");vprintf(f,a);printf("\n");__builtin_va_end(a);}
static LONGLONG g_Frec=1000000,salto;static LONGLONG Ahora(){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000LL+t.tv_nsec/1000+salto;}
static const char*raiz;static int ejes=1,medir=1,apunta;
static ULONG ParamLee(PCWSTR n,ULONG d){return n[0]=='E'?ejes:n[0]=='M'?medir:d;}static VOID ParamApunta(PCWSTR n,ULONG v){apunta++;}
static BOOLEAN DiscoLee(PCSTR r,PUCHAR*d,ULONG*n,ULONG*f){char b[400];struct stat s;snprintf(b,400,"%s/%s",raiz,r);if(stat(b,&s)||!S_ISREG(s.st_mode))return 0;FILE*h=fopen(b,"rb");*d=malloc(s.st_size+1);*n=fread(*d,1,s.st_size,h);fclose(h);*f=s.st_mtime;return 1;}
static HANDLE DiscoCarpeta(PCSTR r){char b[400];snprintf(b,400,"%s/%s",raiz,r);return opendir(b);}
static BOOLEAN DiscoSigue(HANDLE h,BOOLEAN p,PSTR n,ULONG c){struct dirent*e;if(p)rewinddir(h);while((e=readdir(h)))if(e->d_type==DT_REG){snprintf(n,c,"%s",e->d_name);return 1;}return 0;}
#define MmWriteCombined 0
static PVOID ultimo;static PVOID MmAllocateContiguousMemorySpecifyCache(SIZE_T n,PHYSICAL_ADDRESS a,PHYSICAL_ADDRESS b,PHYSICAL_ADDRESS c,int d){return ultimo=aligned_alloc(4096,n);}
static PHYSICAL_ADDRESS MmGetPhysicalAddress(PVOID p){PHYSICAL_ADDRESS a;a.QuadPart=0x80000000ll+((uintptr_t)p&0xfffffff);return a;}
static void*SmmuTurno(void){return 0;}static void SmmuFin(void*h){}
static int flujo;static BOOLEAN SmmuFlujo(ULONG s){assert(s==0x1C3);flujo=1;return 1;}
enum{C_APR,C_RPC,C_QRTR,CANALES};static struct{BOOLEAN Abierto;}g_Ca[3]={{1},{1},{1}};
static BOOLEAN CanalMandar(ULONG,const VOID*,ULONG);static BOOLEAN RxTodo();
static BOOLEAN Hasta(volatile BOOLEAN*q,ULONG ms){for(int i=0;i<1000;i++){RxTodo();if(*q)return 1;}return 0;}
/* giro.h: Windows fingido */
static int medidas;static SHORT mv[3];static int quiero=1;static ULONG cadaw=100;static VOID GiMedida(const SHORT*v){medidas++;memcpy(mv,v,6);}static BOOLEAN GiQuiere(ULONG*c){*c=cadaw;return quiero;}
static BOOLEAN g_Luz=1;static int lzq=1,lzn;static ULONG lzv;static VOID LuMedida(ULONG l){lzn++;lzv=l;}static BOOLEAN LuQuiere(VOID){return lzq;}
#include "rpc.h"
#include "sens.h"
/* ---------------- el ADSP ---------------- */
typedef struct{int can;ULONG n;UCHAR d[2000];}MSG;static MSG cola[256];static int cp,cu;
static void manda(int c,const void*d,ULONG n){MSG*m=&cola[cu++&255];m->can=c;m->n=n;assert(n<=2000&&cu-cp<256);memcpy(m->d,d,n);}
static BOOLEAN RxTodo(){while(cp!=cu){MSG m=cola[cp++&255];if(m.can==C_RPC)RpcLlega(m.d,m.n);else QrtrLlega(m.d,m.n);}return 1;}
static int fase,escribe,dadas;static ULONG64 pend;static UCHAR*basebuf;static ULONG pd;
static UCHAR*arg(int n,int i,ULONG*len){ULONG64*a=(void*)g_RpcB;ULONG64*pg=(void*)(g_RpcB+n*24);ULONG*l=(void*)(g_RpcB+n*16);*len=a[2*i+1];if(!*len){assert(!l[2*i]);return 0;}assert(l[2*i]==1&&l[2*i+1]==i);assert(((pg[2*i]>>32)==3)&&!(pg[2*i]&0xfff)&&pg[2*i+1]>=*len);ULONG64 f=g_RpcF+(a[2*i]-(uintptr_t)g_RpcB);assert((pg[2*i]&0xffffffff)==(f&~0xfffull)&&(a[2*i]&0xfff)==(f&0xfff)&&f+*len<=(pg[2*i]&0xffffffff)+pg[2*i+1]&&!(a[2*i]&127));return(UCHAR*)a[2*i];}
static void resp(ULONG64 c,LONG r){struct{ULONG64 c;LONG r,z;}m={c,r,0};manda(C_RPC,&m,16);}
/* una llamada del ADSP */
static UCHAR lin[RPC_ENTRA];static ULONG ln;static void bufe(const void*d,ULONG n){memcpy(lin+ln,&n,4);ln+=4;if(n){ln=(ln+7)&~7u;memcpy(lin+ln,d,n);ln+=n;}}
static UCHAR sal[RPC_SALE];static ULONG sn;static LONG sr;
static UCHAR*saca(ULONG*o,ULONG*n){memcpy(n,sal+*o,4);*o+=4;if(!*n)return 0;*o=(*o+7)&~7u;UCHAR*p=sal+*o;*o+=*n;assert(*o<=sn);return p;}
static ULONG turno;
static LONG llama(ULONG h,ULONG met,int in,int out){ /* entrega la llamada y espera el resultado */
  assert(pend);ULONG l;UCHAR*p=arg(4,2,&l);assert(l==16);ULONG v[4]={++turno,h,(min(met,31)<<24)|(in<<16)|(out<<8),ln};memcpy(p,v,16);p=arg(4,3,&l);assert(l==RPC_ENTRA&&ln<=l);memcpy(p,lin,ln);ln=0;ULONG64 c=pend;pend=0;resp(c,0);
  for(int i=0;i<1000&&!pend;i++){RxTodo();EscuchaAtender();}assert(pend);return sr;}
static BOOLEAN CanalMandar(ULONG c,const VOID*d,ULONG n){
  if(c==C_RPC){struct{LONG cl,h;ULONG64 ctx;ULONG ha,sc;ULONG64 dir,tam;}m;assert(n==40);memcpy(&m,d,40);assert((m.ctx&15)==2);int in=m.sc>>16&255,out=m.sc>>8&255,met=m.sc>>24&31;ULONG l;if(in+out)assert(m.dir==(g_RpcF|3ull<<32)&&!(m.tam&4095));
   if(m.ha==1&&met==0){assert(m.cl==0&&in==1&&!out&&*(ULONG*)arg(1,0,&l)==1&&l==4);pd=1;resp(m.ctx,0);}
   else if(m.ha==0&&met==0){assert(pd&&m.cl==1&&in==2&&out==2);ULONG*p=(void*)arg(4,0,&l);assert(l==8&&p[0]==22&&p[1]==256);assert(!strcmp((char*)arg(4,1,&l),"adsp_default_listener"));p=(void*)arg(4,2,&l);assert(l==8);p[0]=0x77;p[1]=0;resp(m.ctx,0);}
   else if(m.ha==0x77){assert(met==0&&!in&&!out&&!m.dir);resp(m.ctx,0);}
   else if(m.ha==0&&met==1){ULONG*p=(void*)arg(3,0,&l);assert(p[0]==0x77&&in==1&&out==2);resp(m.ctx,0);}
   else if(m.ha==3&&met==3){fase=1;resp(m.ctx,0);}
   else if(m.ha==3&&met==4){assert(in==2&&out==2);ULONG*p=(void*)arg(4,0,&l);assert(l==16&&p[0]==turno&&p[3]==RPC_ENTRA);sr=p[1];sn=p[2];UCHAR*b=arg(4,1,&l);assert(l==sn);if(l)memcpy(sal,b,l);pend=m.ctx;}
   else if(m.ha==1&&met==4){assert(in==2&&out==1);ULONG*p=(void*)arg(3,0,&l);assert(l==24&&p[0]==1&&p[1]==0x1000&&p[4]==16);*(ULONG64*)arg(3,2,&l)=0xD0000000;dadas++;resp(m.ctx,0);}
   else assert(0);
   return 1;}
  /* QRTR */
  QCAB q;memcpy(&q,d,32);const UCHAR*p=(const UCHAR*)d+32;assert(q.Version==1&&q.Tam<=n-32&&n%4==0);
  if(q.Tipo==Q_DATOS&&q.APuerto==0x55){ extern void sens_req(const UCHAR*,ULONG);sens_req(p,q.Tam);}
  if(q.Tipo==Q_DATOS&&q.APuerto==0x66){assert(p[0]==2&&L16(p+5)==q.Tam-7);ULONG o=7;int t=0;while(o<q.Tam){t++;o+=3+L16(p+o+1);}assert(o==q.Tam&&t==4);escribe|=8;}
  if(q.Tipo==Q_HOLA)escribe|=1;if(q.Tipo==Q_SERVICIO){assert(L32(p+4)==64);escribe|=2;}if(q.Tipo==Q_SIGUE)escribe|=4;
  return 1;}
static void qr(ULONG tipo,ULONG de,ULONG a,const void*d,ULONG n,int conf){UCHAR b[2000]={0};QCAB*c=(void*)b;*c=(QCAB){1,tipo,5,de,conf,n,1,a};memcpy(b+32,d,n);manda(C_QRTR,b,32+((n+3)&~3));}
static int pedidos,buscas,para;static ULONG hz;static int calla=1,lzhay,lzpara,lzped;static ULONG lzo;
static void evento(ULONG64 lo,ULONG64 hi,ULONG id,PB*c){PB e={0},s={0},m={0};PbFijo(&s,1,lo,8);PbFijo(&s,2,hi,8);PbTrozo(&m,1,s.B,s.N);PbFijo(&e,1,id,4);PbFijo(&e,2,123456,8);PbTrozo(&e,3,c->B,c->N);PbTrozo(&m,2,e.B,e.N);UCHAR q[600]={4,1,0,0x21,0};ULONG o=7;q[o]=1;q[o+1]=8;o+=11;q[o]=2;q[o+1]=m.N+2;q[o+2]=(m.N+2)>>8;q[o+3]=m.N;q[o+4]=m.N>>8;memcpy(q+o+5,m.B,m.N);o+=5+m.N;q[5]=o-7;q[6]=(o-7)>>8;qr(Q_DATOS,0x55,P_SENS,q,o,1);}
void sens_req(const UCHAR*d,ULONG n){assert(d[0]==0&&L16(d+3)==0x20&&L16(d+5)==n-7&&d[7]==1&&L16(d+8)==L16(d+10)+2&&L16(d+8)==n-10);UCHAR r[14]={2,d[1],d[2],0x20,0,7,0,2,4,0,0,0,0,0};qr(Q_DATOS,0x55,P_SENS,r,14,0);
  PL l=PlDe(d+12,n-12);ULONG64 id[2]={0};ULONG orden=0;const UCHAR*c=0;ULONG cn=0;int susp=0;while(PlSigue(&l)){PL s=PlDe(l.D,l.N);if(l.C==1)while(PlSigue(&s))id[s.C-1]=s.V;if(l.C==2){assert(l.T==5);orden=l.V;}if(l.C==3){susp=1;}if(l.C==4)while(PlSigue(&s))if(s.C==2){c=s.D;cn=s.N;}}assert(susp&&l.P==l.Fin);
  if(orden==512){assert(id[0]==0xABABABABABABABABull);l=PlDe(c,cn);PlSigue(&l);char t[40]={0};memcpy(t,l.D,l.N);buscas++;PB e={0};PbTrozo(&e,1,t,strlen(t));if(!strcmp(t,"accel")&&!calla){PB s={0};PbFijo(&s,1,0x1111,8);PbFijo(&s,2,0x2222,8);PbTrozo(&e,2,s.B,s.N);}if(!strcmp(t,"ambient_light")&&lzhay){PB s={0};PbFijo(&s,1,0x3333,8);PbFijo(&s,2,0x4444,8);PbTrozo(&e,2,s.B,s.N);}evento(id[0],id[1],768,&e);}
  else if(id[0]==0x3333){assert(id[1]==0x4444);if(orden==10)lzpara++;else{assert(orden==513||orden==514);lzped++;lzo=orden;if(orden==513){l=PlDe(c,cn);assert(PlSigue(&l)&&l.C==1);float f;ULONG u=l.V;memcpy(&f,&u,4);assert(f==5);}else assert(!cn);}}
  else if(orden==513){assert(id[0]==0x1111&&id[1]==0x2222);l=PlDe(c,cn);assert(PlSigue(&l)&&l.C==1&&l.T==5);hz=l.V;pedidos++;}
  else if(orden==10){para++;hz=0;}else assert(0);}
static void medida(float x,float y,float z,int pegada){PB e={0};float v[3]={x,y,z};if(pegada)PbTrozo(&e,1,v,12);else for(int i=0;i<3;i++){ULONG u;memcpy(&u,&v[i],4);PbFijo(&e,1,u,4);}PbNum(&e,2,3);evento(0x1111,0x2222,1025,&e);}
static void vueltas(int n){for(int i=0;i<n;i++){RxTodo();SensAtender();}}
static ULONG abre(const char*r,const char*m){ULONG l[4]={18,2,(ULONG)strlen(r)+1,2};bufe(l,16);bufe("ADSP_LIBRARY_PATH",18);bufe(";",2);bufe(r,l[2]);bufe(m,2);if(llama(1,19,5,1))return 0;ULONG o=0,n;return*(ULONG*)saca(&o,&n);}
static ULONG leetodo(const char*r,char*b,ULONG trozo){ULONG f=abre(r,"r"),t=0;if(!f)return-1u;for(;;){ULONG a[2]={f,trozo},o=0,n;bufe(a,8);assert(!llama(1,4,1,2));ULONG*v=(void*)saca(&o,&n);assert(n==8);UCHAR*d=saca(&o,&n);assert(n==trozo&&o==sn);memcpy(b+t,d,v[0]);t+=v[0];assert(v[1]==(v[0]<trozo));if(v[1])break;}bufe(&f,4);assert(!llama(1,3,1,0));return t;}
int main(int c,char**v){setvbuf(stdout,0,_IONBF,0);raiz=v[1];char a[400];static char b1[1<<20],b2[1<<20];
 SensEmpezar();assert(g_Sens&&flujo&&pd&&fase==1&&pend);
 {ULONG l[2]={9,256};bufe(l,8);bufe("apps_std",9);assert(!llama(0,0,2,2));ULONG o=0,n;ULONG*r=(void*)saca(&o,&n);assert(n==8&&r[0]==1&&!r[1]);saca(&o,&n);assert(n==256&&o==sn);l[0]=6;bufe(l,8);bufe("nadie",6);assert(llama(0,0,2,2)==-5&&!sn);}
 // listar la carpeta y leerlo todo
 int nf=0;{const char*car="/mnt/vendor/persist/sensors/registry/registry";ULONG l=strlen(car)+1;bufe(&l,4);bufe(car,l);assert(!llama(1,26,2,1));ULONG o=0,n;ULONG64 h=*(ULONG64*)saca(&o,&n);assert(n==8&&h);for(;;){bufe(&h,8);assert(!llama(1,28,1,1));o=0;UCHAR*r=saca(&o,&n);assert(n==264);if(*(ULONG*)(r+260))break;char nom[300];strcpy(nom,(char*)r+4);snprintf(a,400,"%s/%s",car,nom);ULONG k=leetodo(a,b1,nf%3?256:1000);snprintf(a,400,"%s/persist/registry/%s",raiz,nom);FILE*f=fopen(a,"rb");ULONG q=fread(b2,1,1<<20,f);fclose(f);assert(k==q&&!memcmp(b1,b2,k));nf++;}bufe(&h,8);assert(!llama(1,27,1,0));}
 printf("%d ficheros iguales\n",nf);assert(nf>150);
 assert(leetodo("/sys/devices/soc0/hw_platform",b1,64)==4&&!memcmp(b1,"QRD\n",4));assert(leetodo("/mnt/vendor/persist/sensors/registry/sns_reg_version",b1,64)==10&&leetodo("/mnt/vendor/persist/sensors/registry/registry/../sns_reg_version",b1,64)==10);
 assert(leetodo("/mnt/vendor/persist/sensors/registry/../../x",b1,64)==-1u&&leetodo("oemconfig.so",b1,64)==-1u&&leetodo("/etc/passwd",b1,64)==-1u);
 {const char*r="/mnt/vendor/persist/sensors/registry/registry/bmi26x_0";ULONG l[2]={31,(ULONG)strlen(r)+1};bufe(l,8);bufe(r,l[1]);assert(!llama(1,31,2,1));ULONG o=0,n;ULONG64*e=(void*)saca(&o,&n);struct stat s;snprintf(a,400,"%s/persist/registry/bmi26x_0",raiz);stat(a,&s);assert(n==96&&e[5]==s.st_size&&e[8]==s.st_mtime&&(ULONG)e[3]==0100644);}
 // escribir: se tira
 for(int i=0;i<210;i++){ULONG f=abre("/mnt/vendor/persist/sensors/registry/registry/temp.json","w");assert(f);ULONG x[2]={f,3000};bufe(x,8);bufe(b2,3000);assert(!llama(1,5,2,1));ULONG o=0,n;ULONG*r=(void*)saca(&o,&n);assert(n==8&&r[0]==3000);bufe(&f,4);assert(!llama(1,3,1,0));const char*p="/mnt/vendor/persist/sensors/registry/registry/temp.json",*q="/mnt/vendor/persist/sensors/registry/registry/bmi26x_0";ULONG y[3]={33,(ULONG)strlen(p)+1,(ULONG)strlen(q)+1};bufe(y,12);bufe(p,y[1]);bufe(q,y[2]);assert(!llama(1,33,3,0));}
 assert(!abre("/vendor/etc/sensors/config/x","w"));for(int i=0;i<FICHEROS;i++)assert(!g_Fi[i].Que);
 {ULONG x[10]={0,0,0x1000,0,0,0,0x10000,0};bufe(x,40);assert(!llama(2,2,1,1)&&dadas==1);ULONG o=0,n;ULONG64*r=(void*)saca(&o,&n);assert(n==16&&r[1]==0xD0000000);}
 // basura
 srand(1);for(int i=0;i<20000;i++){int in=rand()%6;ULONG x[8];for(int k=0;k<8;k++)x[k]=rand()%4?rand()%60:rand();for(int k=0;k<in;k++)if(!k)bufe(x,rand()%33);else bufe("/persist/sensors/registry/registry/bmi26x_0",rand()%60%44);if(rand()%9==0)lin[rand()%(ln+1)]=rand();LONG r=llama(rand()%4,rand()%32,in,rand()%3);if(r)assert(!sn);}
 for(ULONG i=1;i<FICHEROS;i++)if(g_Fi[i].Que)FiCerrar(&g_Fi[i]);puts("llamadas, bien");
 // servicios
 {ULONG m[5]={2};qr(Q_HOLA,Q_CONTROL,Q_CONTROL,m,20,0);ULONG s[5]={4,400,1,5,0x55};qr(Q_SERVICIO,Q_CONTROL,Q_CONTROL,s,20,0);UCHAR q[40]={0,1,0,0x21,0,14,0,1,11,0};memcpy(q+10,"tms/servreg",11);qr(Q_DATOS,0x66,P_REG,q,21,0);}
 vueltas(20);assert((escribe&11)==11&&g_Se.Hay&&buscas==1);salto+=2100000;vueltas(10);assert(buscas==2&&!g_Se.Si);salto+=2100000;vueltas(5);assert(buscas==7);calla=0;salto+=2100000;vueltas(10);assert(g_Se.Si&&pedidos==1);{float f;memcpy(&f,&hz,4);assert(f==10);}
 ejes=0;salto+=3100000;vueltas(3);medida(0,9.80665f,0,0);vueltas(3);printf("%d %d %d\n",mv[0],mv[1],mv[2]);assert(medidas==1&&mv[0]==0&&mv[1]==-1000&&mv[2]==0&&(escribe&4));
 medida(0.5f,-0.25f,9.80665f,1);vueltas(3);printf("%d %d %d\n",mv[0],mv[1],mv[2]);assert(mv[0]==-51&&mv[1]==25&&mv[2]==-1000);
 ejes=1;salto+=3100000;vueltas(3);medida(9.80665f,0,0,0);vueltas(3);assert(mv[0]==0&&mv[1]==-1000);ejes=3;salto+=3100000;vueltas(3);medida(-9.80665f,0,0,0);vueltas(3);assert(mv[0]==0&&mv[1]==-1000);
 {ejes=0;salto+=3100000;vueltas(3);static const struct{float x,y;ULONG q;}t[]={{0,9.8,0},{9.8,1,1},{1,2,1},{6,6,1},{0,-9.8,2},{-9.8,0,3},{0,9.8,0}};for(int i=0;i<7;i++){ULONG a=g_Arriba;medida(t[i].x,t[i].y,1,0);vueltas(2);if(i)assert(g_Arriba==a);salto+=600000;medida(t[i].x,t[i].y,1,0);vueltas(2);medida(t[i].x,t[i].y,1,0);vueltas(2);assert(g_Arriba==t[i].q);}}quiero=0;vueltas(3);assert(para==1);quiero=1;cadaw=50;salto+=1100000;vueltas(3);{float f;memcpy(&f,&hz,4);assert(pedidos==2&&f==20);}salto+=5100000;vueltas(3);assert(pedidos==3);assert(apunta);
 {int b=buscas;lzhay=0;quiero=1;salto+=2100000;vueltas(3);assert(!g_Lz.Si&&buscas>b);lzhay=1;salto+=2100000;vueltas(5);assert(g_Lz.Si&&lzped==1&&lzo==514);salto+=4100000;vueltas(5);assert(lzped==2&&lzo==513&&lzpara==1);
  float v[2]={123.46f,7};PB e={0};PbTrozo(&e,1,v,8);PbNum(&e,2,3);evento(0x3333,0x4444,1025,&e);vueltas(3);printf("luz %u\n",lzv);assert(lzn==1&&lzv==1234);
  struct{float f;ULONG q;}t[]={{0,0},{0.04f,0},{0.5f,5},{1,10},{65535,655350},{1e6,10000000},{1e9,0x7fffffff},{-3,0}};for(int i=0;i<8;i++){ULONG u;memcpy(&u,&t[i].f,4);assert(Decimas(u)==t[i].q);}
  salto+=9000000;vueltas(5);assert(lzped==2);lzq=0;vueltas(3);assert(lzpara==2);lzq=1;salto+=1100000;vueltas(3);assert(lzped==3&&lzo==513);}
 for(int i=0;i<50000;i++){UCHAR q[300];ULONG n=rand()%300;for(ULONG k=0;k<n;k++)q[k]=rand()%3?rand()%12:rand();if(n>12&&rand()%2){q[0]=4;q[3]=0x21;q[4]=0;}SnLlega(q,n);RegLlega(0x70,q,n);if(rand()%2)QrtrLlega(q,n);while(g_PriPaq){PAQ*p=g_PriPaq;g_PriPaq=p->Sig;free(p);}g_UltPaq=0;g_Paqs=0;}
 puts("TODO BIEN");}
