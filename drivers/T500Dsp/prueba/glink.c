/* Prueba de glink.h con sus tres canales contra un ADSP fingido (sin SMEM: las dos colas, en memoria).  Lo compila corre.sh */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <time.h>
#include <unistd.h>
#include <stdarg.h>
typedef void VOID,*PVOID;typedef unsigned char UCHAR,*PUCHAR,BOOLEAN;typedef char CHAR;typedef const char*PCSTR;typedef uint32_t ULONG;typedef int32_t LONG;typedef struct{long long QuadPart;}LARGE_INTEGER;
#define TRUE 1
#define FALSE 0
#define min(a,b) ((a)<(b)?(a):(b))
#define ARRAYSIZE(a) (sizeof(a)/sizeof((a)[0]))
#define RtlCopyMemory memcpy
#define RtlZeroMemory(a,n) memset(a,0,n)
#define ExAllocatePool2(f,n,t) calloc(1,n)
#define Dsb()
#define B_FATAL 1
static LARGE_INTEGER KeQueryPerformanceCounter(LARGE_INTEGER*f){static long long t;LARGE_INTEGER r={t+=50};if(f)f->QuadPart=1000000;return r;}
static void Log(PCSTR f,...){va_list a;va_start(a,f);printf("  ");vprintf(f,a);va_end(a);puts("");}
static PUCHAR g_Apcs;static ULONG Smp2pEstado(){return 2;}
static ULONG desc[8];static UCHAR tx[0x4000],rx[0x4000];static int hayrx;
static PVOID SmemCrear(ULONG i,ULONG p,ULONG*t){*t=i==478?32:0x4000;return i==478?(void*)desc:tx;}static PVOID SmemBuscar(ULONG i,ULONG*t){*t=0x4000;return hayrx?rx:0;}
static void otro();static void W32(PUCHAR b,ULONG o,ULONG v){assert(v==1u<<8);}static void Espera(ULONG n){otro();}
#include "../src/glink.h"
static VOID Entretanto(VOID){}
static ULONG nl[3];
static VOID mira(int c,const UCHAR*d,ULONG n){nl[c]++;for(ULONG i=0;i<n;i++)assert(d[i]==(UCHAR)(n*7+i*3+c));}
static VOID Llega(const UCHAR*D,ULONG N){mira(0,D,N);}static VOID RpcLlega(const UCHAR*D,ULONG N){mira(1,D,N);}static VOID QrtrLlega(const UCHAR*D,ULONG N){mira(2,D,N);}
/* el otro lado */
static const char*nom[5]={"glink_ssr","fastrpcglink-apps-dsp","LOOPBACK_CTL_LPASS","apr_audio_svc","IPCRTR"};static int mio[5];/* su canal i+1 -> nuestro numero */
static struct{ULONG id,tam;int usa;}hu[5][100];static int nh[5];static int dados[5],reusa=1,rec[5];
static void wr(const void*a,ULONG n){ULONG k=(n+7)&~7u;ULONG h=desc[3];while((desc[2]-h-1+0x4000)%0x4000<k+8){RxTodo();h=desc[3];}for(ULONG i=0;i<n;i++)rx[(h+i)%0x4000]=((UCHAR*)a)[i];desc[3]=(h+k)%0x4000;}
static void o2(ULONG c,ULONG p,ULONG q){ULONG m[2]={c|p<<16,q};wr(m,8);}
static int canal(int l){for(int i=0;i<5;i++)if(mio[i]==l)return i;return-1;}
static void otro(){for(;;){ULONG h=desc[1],c=desc[0],hay=(h-c+0x4000)%0x4000;if(hay<8)return;static UCHAR b[0x4000];for(ULONG i=0;i<hay;i++)b[i]=tx[(c+i)%0x4000];ULONG*m=(void*)b,cmd=m[0]&0xffff,p=m[0]>>16,k=8;
 switch(cmd){case 0:o2(1,1,reusa);o2(0,1,reusa);for(int i=0;i<5;i++){struct{ULONG a,b;char n[32];}o={2|(i+1)<<16,strlen(nom[i])+1};strcpy(o.n,nom[i]);wr(&o,8+strlen(nom[i])+1);}break;case 1:break;
 case 2:{int q=-1;for(int i=0;i<5;i++)if(!strcmp(nom[i],(char*)b+8))q=i;assert(q>=0&&m[1]==strlen(nom[q])+1);mio[q]=p;k=8+m[1];o2(4,p,0);ULONG w[2+2*20]={5|(q+1)<<16,20};for(int i=0;i<20;i++){w[2+2*i]=i<10?64:1200;w[3+2*i]=100+i;}wr(w,8+160);break;}
 case 4:break;case 5:{int q=canal(p);assert(q>=0&&m[1]==1);int i=0;while(i<nh[q]&&hu[q][i].usa!=2)i++;assert(i<100);if(i==nh[q])nh[q]++;hu[q][i].tam=m[2];hu[q][i].id=m[3];hu[q][i].usa=0;k=16;break;}
 case 6:case 14:{int q=canal(p);for(int i=0;i<nh[q];i++)if(hu[q][i].id==m[1]&&hu[q][i].usa==1){hu[q][i].usa=cmd==14?0:2;break;}break;}
 case 7:{int q=canal(p);assert(q>=0);ULONG w[4]={5|(q+1)<<16,1,m[1],500+dados[q]++};wr(w,16);o2(8,q+1,1);break;}case 8:break;
 case 9:{int q=canal(p);assert(q>=0&&!m[3]);k=16+m[2];for(ULONG i=0;i<m[2];i++)assert(b[16+i]==(UCHAR)(m[2]*7+i*3+p));rec[q]++;o2(m[1]>=500?6:14,q+1,m[1]);break;}
 case 11:break;default:printf("orden %u\n",cmd);assert(0);}
 desc[0]=(c+((k+7)&~7u))%0x4000;}}
static void daselo(int q,ULONG n){int c=mio[q]-1;for(int t=0;t<1000;t++){for(int i=0;i<nh[q];i++)if(!hu[q][i].usa&&hu[q][i].tam>=n){static UCHAR b[0x5000];ULONG*m=(void*)b;hu[q][i].usa=1;ULONG v=0;while(v<n||!v){ULONG k=min(n-v,q==4?0x2000:24);m[0]=(v?12:9)|(q+1)<<16;m[1]=hu[q][i].id;m[2]=k;m[3]=n-v-k;for(ULONG j=0;j<k;j++)b[16+j]=(UCHAR)(n*7+(v+j)*3+c);wr(b,16+k);v+=k;if(!n)break;}return;}RxTodo();otro();}assert(!"sin hueco");}
int main(){setvbuf(stdout,0,_IONBF,0);for(reusa=1;reusa>=0;reusa--){memset(desc,0,sizeof desc);memset(nh,0,sizeof nh);memset(mio,0,sizeof mio);memset(nl,0,sizeof nl);memset(rec,0,sizeof rec);hayrx=0;g_Quiero=7;assert(GlinkPreparar());assert(TxOrden(G_VER,1,g_Fun));hayrx=1;otro();
 assert(Hasta(&g_Ca[0].Abierto,15000)&&Hasta(&g_Ca[1].Abierto,15000)&&Hasta(&g_Ca[2].Abierto,15000));otro();assert(nh[3]==20&&nh[1]==64&&nh[4]==10&&!nh[0]);int man[3]={0},dad[3]={0};static const int de[3]={3,1,4};
 for(int i=0;i<60000;i++){int c=rand()%3;static UCHAR b[2000];if(rand()%2){ULONG n=rand()%(c==2&&rand()%9==0?1900:c==1?41:500);for(ULONG j=0;j<n;j++)b[j]=(UCHAR)(n*7+j*3+c+1);assert(CanalMandar(c,b,n));man[c]++;}else{daselo(de[c],c==0?rand()%512:c==1?rand()%100:rand()%0x4400);dad[c]++;}if(rand()%3==0){RxTodo();otro();}assert(!g_Can.Roto);}
 for(int i=0;i<50;i++){RxTodo();otro();}for(int c=0;c<3;c++){assert(nl[c]==dad[c]&&rec[de[c]]==man[c]);printf("canal %d: %d de ida, %d de vuelta\n",c,man[c],dad[c]);}}
 g_Quiero=1;memset(desc,0,sizeof desc);memset(nh,0,sizeof nh);memset(mio,0,sizeof mio);GlinkPreparar();TxOrden(G_VER,1,1);otro();assert(Hasta(&g_Ca[0].Abierto,1000));assert(!g_Ca[1].Suyo&&!g_Ca[2].Suyo);puts("GLINK BIEN");}
