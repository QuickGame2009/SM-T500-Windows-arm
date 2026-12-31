#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <assert.h>
#include <stddef.h>
typedef unsigned char UCHAR,BOOLEAN,*PUCHAR;typedef unsigned short USHORT;typedef short SHORT;typedef unsigned int ULONG,NTSTATUS;typedef int LONG;typedef unsigned long long ULONG64;typedef long long LONGLONG;typedef void VOID,*PVOID,*HANDLE;typedef const char*PCSTR;
#define TRUE 1
#define FALSE 0
typedef union{LONGLONG QuadPart;}PHYSICAL_ADDRESS;typedef struct{int a;}UNICODE_STRING,OBJECT_ATTRIBUTES,IO_STATUS_BLOCK;typedef struct{ULONG Id,On,Uv,Ma;}T500RPM_LDO;
#define min(a,b) ((a)<(b)?(a):(b))
#define SVC_AFE 4
#define SVC_ASM 7
#define SVC_ADM 8
#define FICHA_TROZO 0x80000000u
#define FICHA_MIC 0x40000000u
#define FLUJO_SID 0x1C1u
#define B_FATAL 1
#define PAGE_NOCACHE 0
typedef struct{USHORT Campo,Tam;UCHAR a,b;USHORT c;UCHAR d,e;USHORT f;ULONG Ficha,Orden;}APR;
ULONG R32(PUCHAR,ULONG);void W32(PUCHAR,ULONG,ULONG);void Dsb(void);void Log(PCSTR,...)__attribute__((format(printf,1,2)));LONGLONG Ahora(void);LONGLONG g_Frec;BOOLEAN RxTodo(void);ULONG Smp2pEstado(void);BOOLEAN SensAtender(void);void Espera(ULONG);static LONG g_Entre;static long nGra;static int picoG,picoD,usa;void MicEntre(void);static void Entretanto(void){MicEntre();}static void ClienteGraba(const UCHAR*d){const SHORT*s=(const void*)d;nGra++;for(int i=0;i<480;i++){if(s[2*i]>picoG)picoG=s[2*i];if(s[2*i+1]>picoD)picoD=s[2*i+1];}}static ULONG ParamLee(const void*n,ULONG d){return *(const int*)n=='M'&&((const int*)n)[3]=='U'?usa:d;}static BOOLEAN g_Callado;static volatile BOOLEAN g_MicVa;typedef unsigned char UC;
#define VOTA_MICRO 2
#define TRUE 1
void ClienteFinge(void){}void KeStallExecutionProcessor(ULONG);
struct{ULONG Orden,N;ULONG D[124];}g_Res;BOOLEAN AprManda(ULONG,ULONG,USHORT,USHORT,ULONG,const void*,ULONG);BOOLEAN AprPide(ULONG,ULONG,USHORT,const void*,ULONG,PCSTR);BOOLEAN AprHaz(ULONG,ULONG,USHORT,const void*,ULONG,PCSTR);BOOLEAN AprHaz2(ULONG,ULONG,USHORT,USHORT,const void*,ULONG,PCSTR);
void*MmAllocateContiguousMemorySpecifyCache(size_t,PHYSICAL_ADDRESS,PHYSICAL_ADDRESS,PHYSICAL_ADDRESS,int);PHYSICAL_ADDRESS MmGetPhysicalAddress(void*);
#define MmNonCached 0
#define RtlZeroMemory(a,b) __builtin_memset(a,0,b)
#define RtlCopyMemory __builtin_memcpy
#define NT_SUCCESS(x) ((LONG)(x)>=0)
#define RTL_CONSTANT_STRING(x) {0}
#define InitializeObjectAttributes(a,b,c,d,e)
static int guardado;
#define ZwCreateFile(...) (guardado=1,0)
#define ZwWriteFile(...) 0
#define ZwClose(h) (void)0
void*ExAllocatePool2(int,size_t,ULONG);void ExFreePoolWithTag(void*,ULONG);
#define POOL_FLAG_NON_PAGED 0
#define IOCTL_T500RPM_LDO 0
NTSTATUS RpmEnviar(ULONG,void*,ULONG);BOOLEAN Voto(ULONG);void VotoFuera(ULONG);PUCHAR Mapa(ULONG64,ULONG,ULONG);
#include "../src/micro.h"


static uint32_t mem[8][0x13000/4]; static uint8_t cod[0x4000]; static uint32_t cola[64],ini,rdn;static int malvados; static long long us; static int cmds,sinclk; static int fallo;
static uint64_t base[]={0x0A620000,0x0A730000,0x0A740000,0x0A7EC000,0x0A7C0000,0x0A95A000,0x0055C000};
PUCHAR Mapa(ULONG64 f,ULONG t,ULONG c){for(int i=0;i<7;i++)if(base[i]==f)return (PUCHAR)mem[i];abort();}
static int relojes,voto,ldo; static int cual(PUCHAR b){return ((uint8_t*)b-(uint8_t*)mem)/sizeof mem[0];}
static void mira(int k){ if(k<6)assert(voto); if(k<3)assert(relojes==2); }
ULONG R32(PUCHAR b,ULONG r){int k=cual(b);mira(k);assert(r%4==0);us++;
 if(k==2){ if(r==0)return 0x01060000; if(r==0x100)return (8<<10)|(8<<15); if(r==0x14)return mem[2][0x1044/4]==2; if(r==0x30C)return rdn<<16; if(r==0x318){uint32_t q=cola[ini%64];if(rdn){rdn--;ini++;}return q;}
  if(r==0x1090)return (mem[0][2]&1)&&(mem[6][1]&2)&&(ldo==3)&&(mem[4][0]&0x3C)==4?1<<2:0; if(r==0x538)return 0x23021700; if(r==0x53C)return 0x0a01; }
 return mem[k][r/4];}
void W32(PUCHAR b,ULONG r,ULONG v){int k=cual(b);mira(k);us++;
 if(k==2&&(r==0x300||r==0x304)){ULONG reg=v&0xFFFF,id=(v>>16)&15,dev=(v>>20)&15,d=v>>24;cmds++;assert(dev==1||dev==15);assert(reg<0x4000);
   if(r==0x300){cod[reg]=d;if(dev==15){assert(reg==0x60||reg==0x70);assert(d==0x0F);mem[2][0x200/4]|=1<<10;mem[2][0x104C/4]=reg==0x70;}}
   else{cola[(ini+rdn)%64]=(malvados?0xEE:cod[reg])|(id<<8);if(!malvados)rdn++;} return;}
 if(k==2&&r==0x208){mem[2][0x200/4]&=~v;return;}
 mem[k][r/4]=v;}
void Dsb(void){} void Log(PCSTR f,...){va_list a;va_start(a,f);printf("  ");vprintf(f,a);puts("");va_end(a);}
LONGLONG Ahora(void){return us;} void Espera(ULONG m){us+=m*1000;} void KeStallExecutionProcessor(ULONG u){us+=u;} ULONG Smp2pEstado(void){return 0;} BOOLEAN SensAtender(void){return 0;}
void MicEntre(void){}
BOOLEAN Voto(ULONG q){voto=1;return 1;} void VotoFuera(ULONG q){assert(!relojes);voto=0;}
NTSTATUS RpmEnviar(ULONG c,void*p,ULONG n){T500RPM_LDO*l=p;ldo|=l->Id==9?1:2;return 0;}
static struct{int id;LONGLONG t;}col[16];static int nc,corre,abierto,puerto,ruta;static LONGLONG sig;static double fase;
BOOLEAN AprHaz(ULONG s,ULONG o,USHORT p,const void*d,ULONG n,PCSTR q){const ULONG*x=d;us+=300;
 if(o==fallo){Log("(falla %s)",q);return 0;}
 if(o==0x100F3){relojes+=x[9]?1:-1;if(!relojes){rdn=8;for(int i=0;i<8;i++)cola[(ini+i)%64]=0xAA|((i*3%15)<<8);}assert(x[8]==0x30C||x[8]==0x30D);assert((x[0])==n-16);} if(o==0x100EF){assert((x[0]>>16)==n-16&&(x[0]&0xFFFF)==0xB037);assert(x[6]==n-28);} if(o==0x100E5)puerto=1; if(o==0x100E6)puerto=0;
 if(o==0x10DB4)abierto=1; if(o==0x10C10)assert(x[1]==n-8&&x[3]==n-16); if(o==0x10DAA){assert(puerto&&abierto&&ruta);corre=1;sig=us;} if(o==0x10BCD){abierto=corre=0;nc=0;} return 1;}
BOOLEAN AprHaz2(ULONG s,ULONG o,USHORT p,USHORT a,const void*d,ULONG n,PCSTR q){us+=300;ruta=0;return 1;}
BOOLEAN AprPide(ULONG s,ULONG o,USHORT p,const void*d,ULONG n,PCSTR q){if(o==0x10D92){g_Res.Orden=0x10D93;g_Res.D[0]=0x77;}if(o==0x10326){g_Res.Orden=0x10329;g_Res.D[0]=0;g_Res.D[1]=3;ruta=1;}return 1;}
BOOLEAN AprManda(ULONG s,ULONG o,USHORT a,USHORT b,ULONG f,const void*d,ULONG n){assert(o==0x10DAC&&nc<8);col[nc++].id=f;return 1;}
BOOLEAN RxTodo(void){while(corre&&nc&&us>=sig){APR h={0};ULONG d[4]={0};int i=col[0].id&0xFF;h.Ficha=col[0].id;h.Orden=0x10D9A;SHORT*p=(void*)(g_Mic+i*1920);
  int va=(mem[2][(0x1124+0x100+0x40*mem[2][0x104C/4])/4]>>24)==1&&cod[0x300F]&0x80&&!(mem[0][0x100]&0x10)&&mem[0][0x40]==5;
  for(int k=0;k<480;k++){fase+=6.28318*440/48000;p[2*k]=va?(SHORT)(8000*sin(fase)):0;p[2*k+1]=va?(SHORT)(1000*sin(fase)):0;}memmove(col,col+1,--nc*sizeof*col);sig+=10000;MicLlega(&h,d);}return 1;}
void*MmAllocateContiguousMemorySpecifyCache(size_t n,PHYSICAL_ADDRESS a,PHYSICAL_ADDRESS b,PHYSICAL_ADDRESS c,int t){return calloc(1,n);}PHYSICAL_ADDRESS MmGetPhysicalAddress(void*p){PHYSICAL_ADDRESS a={0x90000000};return a;}
void*ExAllocatePool2(int f,size_t n,ULONG t){return calloc(1,n);}void ExFreePoolWithTag(void*p,ULONG t){free(p);}
int main(){g_Frec=1000000;cod[0x34CD]=5;ULONG r=MicPrueba();printf("resultado %u, %d ordenes, %lld ms, guardado %d\n",r,cmds,us/1000,guardado);assert(r==1&&!relojes&&!voto&&!puerto&&!abierto&&!ruta);
 ULONG f[]={0x100EF,0x100E5,0x10DB4,0x10DAA};for(int i=0;i<4;i++){fallo=f[i];r=MicPrueba();assert(r==18&&!g_MicSi&&!relojes&&!voto&&!puerto&&!abierto&&!ruta);}fallo=0;r=MicPrueba();assert(r==1);
 for(int v=0;v<3;v++){g_Callado=v>0;nGra=0;picoG=picoD=0;usa=v==2?3:v;LONGLONG t=us;assert(MicAbrir()==1);printf("abierto en %lld ms\n",(us-t)/1000);g_MicVa=1;t=us;while(us-t<1000000){Espera(2);RxTodo();assert(MicAtender());}printf("%ld trozos en 1 s, pico %d\n",nGra,picoG);assert(nGra>=98&&nGra<=108&&(v==2?picoG>7000:picoG<1100&&picoG>900)&&(v==1?picoD<1100&&picoD>900:picoD>7000));MicCerrar();assert(!relojes&&!voto&&!puerto&&!abierto&&!ruta&&!g_MicSi);}
 g_Callado=0;malvados=1;{ULONG m=g_MicModo;for(int i=0;i<3;i++){assert(MicAbrir()==16);assert(!relojes&&!voto&&!g_MicSi);}assert(g_MicModo==m);}malvados=0;for(int m=0;m<3;m++){g_MicModo=m;assert(MicAbrir()==1);MicCerrar();}
 assert(MicAbrir()==1);corre=0;nc=0;{LONGLONG t=us;while(MicAtender())Espera(2);assert(us-t>900000&&us-t<1200000);}MicCerrar();assert(!relojes&&!voto);puts("TODO BIEN");}
