#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <initializer_list>
static int g_modo; static HWND g_w; static LONGLONG g_t0; static volatile int g_n, g_cambios; static volatile bool g_ini; static CRITICAL_SECTION g_c;
static double Ms(){LARGE_INTEGER c,f;QueryPerformanceCounter(&c);QueryPerformanceFrequency(&f);return (c.QuadPart-g_t0)*1000.0/f.QuadPart;}
static void L(const char*f,...){va_list a;va_start(a,f);EnterCriticalSection(&g_c);printf("   %7.1f ",Ms());vprintf(f,a);printf("\n");fflush(stdout);LeaveCriticalSection(&g_c);va_end(a);}
static BOOL Lee(){BOOL b=9;SystemParametersInfoW(SPI_GETDRAGFULLWINDOWS,0,&b,0);return b;}
static void Pon(BOOL b){double a=Ms();BOOL r=SystemParametersInfoW(SPI_SETDRAGFULLWINDOWS,b,nullptr,0);L("pongo %d -> %d err %lu queda %d (%.2f ms)",b,r,r?0:GetLastError(),Lee(),Ms()-a);}
static LRESULT CALLBACK P(HWND w,UINT m,WPARAM p,LPARAM l){
  if(m==WM_ENTERSIZEMOVE)L("ventana: ENTERSIZEMOVE opcion %d",Lee()); if(m==WM_EXITSIZEMOVE)L("ventana: EXITSIZEMOVE");
  if(m==WM_NCPOINTERDOWN)L("ventana: NCPOINTERDOWN ht %d",HIWORD(p)); if(m==WM_NCLBUTTONDOWN)L("ventana: NCLBUTTONDOWN ht %d extra %llx",(int)p,(unsigned long long)GetMessageExtraInfo()); if(m==WM_SYSCOMMAND)L("ventana: SYSCOMMAND %x",(unsigned)p);
  if(m==WM_WINDOWPOSCHANGED)g_cambios++;
  return DefWindowProcW(w,m,p,l);}
static DWORD WINAPI Ventana(void*){WNDCLASSW c={};c.lpfnWndProc=P;c.lpszClassName=L"Sonda";c.hInstance=GetModuleHandleW(0);c.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);c.hCursor=LoadCursor(0,IDC_ARROW);RegisterClassW(&c);
  g_w=CreateWindowExW(WS_EX_TOPMOST,L"Sonda",L"Sonda",WS_OVERLAPPEDWINDOW|WS_VISIBLE,100,100,400,300,0,0,0,0);MSG m;while(GetMessageW(&m,0,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}return 0;}
static LRESULT CALLBACK Raton(int n,WPARAM p,LPARAM l){auto*h=(MSLLHOOKSTRUCT*)l;if(n==0&&(p==WM_LBUTTONDOWN||p==WM_LBUTTONUP)){L("gancho raton %s en %ld,%ld extra %llx marcas %lx",p==WM_LBUTTONDOWN?"ABAJO":"arriba",h->pt.x,h->pt.y,(unsigned long long)h->dwExtraInfo,h->flags);
  if(g_modo==3&&p==WM_LBUTTONDOWN)Pon(FALSE);if(g_modo==3&&p==WM_LBUTTONUP)Pon(TRUE);}return CallNextHookEx(0,n,p,l);}
static void CALLBACK Av(HWINEVENTHOOK,DWORD e,HWND w,LONG o,LONG,DWORD,DWORD){if(o)return;L("aviso %s",e==EVENT_SYSTEM_MOVESIZESTART?"MOVESIZESTART":"MOVESIZEEND");if(g_modo==2)Pon(e!=EVENT_SYSTEM_MOVESIZESTART);}
static LRESULT CALLBACK Q(HWND w,UINT m,WPARAM p,LPARAM l){if(m==WM_INPUT){UINT n=0;GetRawInputData((HRAWINPUT)l,RID_INPUT,0,&n,sizeof(RAWINPUTHEADER));static BYTE b[4096];if(n<=sizeof(b)&&GetRawInputData((HRAWINPUT)l,RID_INPUT,b,&n,sizeof(RAWINPUTHEADER))==n){static int v;if(v++<6)L("WM_INPUT tipo %lu",((RAWINPUT*)b)->header.dwType);}}return DefWindowProcW(w,m,p,l);}
static DWORD WINAPI Ayuda(void*){WNDCLASSW c={};c.lpfnWndProc=Q;c.lpszClassName=L"Ay";c.hInstance=GetModuleHandleW(0);RegisterClassW(&c);HWND h=CreateWindowW(L"Ay",0,0,0,0,0,0,HWND_MESSAGE,0,0,0);RAWINPUTDEVICE r={0x0D,4,RIDEV_INPUTSINK,h};printf("raw %d\n",RegisterRawInputDevices(&r,1,sizeof(r)));
  SetWindowsHookExW(WH_MOUSE_LL,Raton,GetModuleHandleW(0),0);SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART,EVENT_SYSTEM_MOVESIZEEND,0,Av,0,0,WINEVENT_OUTOFCONTEXT);g_ini=true;MSG m;while(GetMessageW(&m,0,0,0)>0)DispatchMessageW(&m);return 0;}
typedef BOOL(WINAPI*TI)(UINT32,DWORD);typedef BOOL(WINAPI*TJ)(UINT32,const POINTER_TOUCH_INFO*);static TJ J;
static BOOL Dedo(int x,int y,int q){POINTER_TOUCH_INFO t={};t.pointerInfo.pointerType=PT_TOUCH;t.pointerInfo.ptPixelLocation={x,y};t.touchMask=TOUCH_MASK_CONTACTAREA;t.rcContact={x-2,y-2,x+2,y+2};
  t.pointerInfo.pointerFlags=q==0?POINTER_FLAG_DOWN|POINTER_FLAG_INRANGE|POINTER_FLAG_INCONTACT:q==1?POINTER_FLAG_UPDATE|POINTER_FLAG_INRANGE|POINTER_FLAG_INCONTACT:POINTER_FLAG_UP;return J(1,&t);}
static void Rat(int x,int y,DWORD f){SetCursorPos(x,y);INPUT i={};i.type=INPUT_MOUSE;i.mi.dwFlags=f?f:MOUSEEVENTF_MOVE;SendInput(1,&i,sizeof(i));}
static void Arrastra(bool dedo,bool tam){SetWindowPos(g_w,HWND_TOPMOST,100,100,400,300,SWP_SHOWWINDOW);SetForegroundWindow(g_w);Sleep(400);RECT r;GetWindowRect(g_w,&r);int x=tam?r.right-3:r.left+150,y=tam?r.bottom-3:r.top+12;
  LRESULT ht=SendMessageW(g_w,WM_NCHITTEST,0,MAKELPARAM(x,y));printf("--- %s %s, modo %d, opcion %d, ht %lld\n",dedo?"DEDO":"RATON",tam?"tamano":"mover",g_modo,Lee(),(long long)ht);{POINT q={x,y};HWND e=WindowFromPoint(q);wchar_t k[90]=L"",t[90]=L"";GetClassNameW(e,k,90);GetWindowTextW(e,t,90);DWORD pid=0;GetWindowThreadProcessId(e,&pid);wprintf(L"   debajo: %s [%s] pid %lu%s\n",k,t,pid,e==g_w?L" (la nuestra)":L"");}LARGE_INTEGER c;QueryPerformanceCounter(&c);g_t0=c.QuadPart;g_cambios=0;
  if(dedo){if(!Dedo(x,y,0))printf("   no inyecta %lu\n",GetLastError());}else{Rat(x,y,0);Rat(x,y,MOUSEEVENTF_LEFTDOWN);}
  int vivos=0;RECT a;GetWindowRect(g_w,&a);for(int i=1;i<=40;i++){Sleep(15);if(dedo)Dedo(x+i*4,y+i*3,1);else Rat(x+i*4,y+i*3,0);RECT b;GetWindowRect(g_w,&b);if(memcmp(&a,&b,16))vivos++;a=b;}
  Sleep(100);if(dedo)Dedo(x+160,y+120,2);else Rat(x+160,y+120,MOUSEEVENTF_LEFTUP);Sleep(500);RECT f;GetWindowRect(g_w,&f);printf("   RESULTADO: cambios en vivo %d; final %ld,%ld %ldx%ld; opcion %d\n",vivos,f.left,f.top,f.right-f.left,f.bottom-f.top,Lee());}

static HWND g_h; struct B{const wchar_t*c;};
static BOOL CALLBACK Bu(HWND w,LPARAM l){wchar_t k[99]=L"";GetClassNameW(w,k,99);RECT r;GetWindowRect(w,&r);if(IsWindowVisible(w)&&!wcscmp(k,((B*)l)->c)&&r.right-r.left>200){g_h=w;return FALSE;}return TRUE;}
static void Otra(const wchar_t*clase,bool dedo,bool tam){g_h=0;B b={clase};EnumWindows(Bu,(LPARAM)&b);if(!g_h){wprintf(L"%s: no esta\n",clase);return;}ShowWindow(g_h,SW_RESTORE);SetWindowPos(g_h,HWND_TOPMOST,60,60,560,420,SWP_SHOWWINDOW);Sleep(900);RECT r;GetWindowRect(g_h,&r);
  int x=r.right-4,y=r.bottom-4;if(tam){for(int k=2;k<14;k++){DWORD_PTR q=0;SendMessageTimeoutW(g_h,WM_NCHITTEST,0,MAKELPARAM(r.right-k,r.bottom-k),2,500,&q);if(q==17){x=r.right-k-1;y=r.bottom-k-1;break;}}}else{x=(r.left+r.right)/2+60;y=r.top+14;}
  POINT p={x,y};HWND e=GetAncestor(WindowFromPoint(p),GA_ROOT);DWORD_PTR ht=0;SendMessageTimeoutW(g_h,WM_NCHITTEST,0,MAKELPARAM(x,y),2,500,&ht);
  if(dedo)Dedo(x,y,0);else{Rat(x,y,0);Rat(x,y,MOUSEEVENTF_LEFTDOWN);}int vivos=0;RECT a;GetWindowRect(g_h,&a);BOOL op=9;for(int i=1;i<=40;i++){Sleep(15);if(dedo)Dedo(x+i*4,y+i*3,1);else Rat(x+i*4,y+i*3,0);if(i==20)op=Lee();RECT c;GetWindowRect(g_h,&c);if(memcmp(&a,&c,16))vivos++;a=c;}
  Sleep(150);if(dedo)Dedo(x+160,y+120,2);else Rat(x+160,y+120,MOUSEEVENTF_LEFTUP);RECT f;int esp=0;do{Sleep(100);GetWindowRect(g_h,&f);}while(!memcmp(&f,&r,16)&&++esp<30);printf("[%4d ms] ",esp*100);bool llego=memcmp(&f,&r,16)!=0,bien=llego&&(tam?vivos<=1:vivos>5);
  wprintf(L"%-5s %-5s %-7s %-28s ht %2lld %s vivos %2d opcion %d->%d final %ldx%ld en %ld,%ld\n",bien?L"BIEN":L"MAL",dedo?L"dedo":L"raton",tam?L"tamano":L"mover",clase,(long long)ht,e==g_h?L"":L"(TAPADA)",vivos,op,Lee(),f.right-f.left,f.bottom-f.top,f.left,f.top);fflush(stdout);SetWindowPos(g_h,HWND_NOTOPMOST,700,500,300,250,0);}

static bool g_mitad;
static void Info(const char*q){DEVMODEW d={};d.dmSize=sizeof(d);EnumDisplaySettingsW(0,ENUM_CURRENT_SETTINGS,&d);printf("%s: %lux%lu lado %lu opcion %d\n",q,d.dmPelsWidth,d.dmPelsHeight,d.dmDisplayOrientation,Lee());fflush(stdout);}
static bool Cambia(int k){DEVMODEW d={};d.dmSize=sizeof(d);EnumDisplaySettingsW(0,ENUM_CURRENT_SETTINGS,&d);static DWORD w0,h0;if(!w0){w0=d.dmPelsWidth;h0=d.dmPelsHeight;}
  LONG r=-99;if(k){DEVMODEW e=d;e.dmDisplayOrientation=DMDO_90;e.dmPelsWidth=d.dmPelsHeight;e.dmPelsHeight=d.dmPelsWidth;e.dmFields=DM_DISPLAYORIENTATION|DM_PELSWIDTH|DM_PELSHEIGHT;r=ChangeDisplaySettingsExW(0,&e,0,0,0);printf("girar 90: %ld\n",r);
    if(r){for(int i=0;r&&EnumDisplaySettingsW(0,i,&e);i++)if(e.dmPelsWidth!=d.dmPelsWidth&&e.dmPelsWidth>=800){r=ChangeDisplaySettingsExW(0,&e,0,0,0);printf("resolucion %lux%lu: %ld\n",e.dmPelsWidth,e.dmPelsHeight,r);}}}
  else{d.dmDisplayOrientation=0;d.dmPelsWidth=w0;d.dmPelsHeight=h0;d.dmFields=DM_DISPLAYORIENTATION|DM_PELSWIDTH|DM_PELSHEIGHT;r=ChangeDisplaySettingsExW(0,&d,0,0,0);printf("volver: %ld\n",r);}fflush(stdout);return !r;}

static int g_bar;static BOOL CALLBACK CB(HWND w,LPARAM l){wchar_t k[60];GetClassNameW(w,k,60);if(!wcscmp(k,L"T500RecuadroBarra")&&IsWindowVisible(w)){RECT r;GetWindowRect(w,&r);printf("      barra %ld,%ld %ldx%ld\n",r.left,r.top,r.right-r.left,r.bottom-r.top);g_bar++;}return TRUE;}
static void Foto(const char*f){int w=GetSystemMetrics(0),h=GetSystemMetrics(1);HDC s=GetDC(0),m=CreateCompatibleDC(s);HBITMAP b=CreateCompatibleBitmap(s,w,h);SelectObject(m,b);BitBlt(m,0,0,w,h,s,0,0,SRCCOPY|CAPTUREBLT);BITMAPINFOHEADER i={sizeof(i),w,h,1,24};int n=((w*3+3)&~3)*h;BYTE*p=(BYTE*)malloc(n);GetDIBits(m,b,0,h,p,(BITMAPINFO*)&i,0);BITMAPFILEHEADER q={0x4D42,(DWORD)(54+n),0,0,54};FILE*o=fopen(f,"wb");fwrite(&q,14,1,o);fwrite(&i,40,1,o);fwrite(p,n,1,o);fclose(o);}

struct Im{int w,h;DWORD*p;};
static Im Lee2(){Im m;m.w=GetSystemMetrics(0);m.h=GetSystemMetrics(1);HDC s=GetDC(0),d=CreateCompatibleDC(s);BITMAPINFO b={};b.bmiHeader={sizeof(BITMAPINFOHEADER),m.w,-m.h,1,32};HBITMAP h=CreateDIBSection(s,&b,0,(void**)&m.p,0,0);SelectObject(d,h);BitBlt(d,0,0,m.w,m.h,s,0,0,SRCCOPY|CAPTUREBLT);GdiFlush();ReleaseDC(0,s);return m;}
static HWND g_fondo;static COLORREF g_col;static LRESULT CALLBACK FP(HWND w,UINT m,WPARAM p,LPARAM l){if(m==WM_ERASEBKGND){RECT r;GetClientRect(w,&r);HBRUSH b=CreateSolidBrush(g_col);FillRect((HDC)p,&r,b);DeleteObject(b);return 1;}return DefWindowProcW(w,m,p,l);}
static DWORD WINAPI Fondo(void*){WNDCLASSW c={};c.lpfnWndProc=FP;c.lpszClassName=L"Fondo";c.hInstance=GetModuleHandleW(0);RegisterClassW(&c);g_fondo=CreateWindowExW(WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"Fondo",L"",WS_POPUP|WS_VISIBLE,0,0,GetSystemMetrics(0),GetSystemMetrics(1),0,0,0,0);MSG m;while(GetMessageW(&m,0,0,0)>0)DispatchMessageW(&m);return 0;}
static void Mide(const wchar_t*clase,COLORREF col){g_col=col;InvalidateRect(g_fondo,0,1);SetWindowPos(g_fondo,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);g_h=0;B b={clase};EnumWindows(Bu,(LPARAM)&b);if(!g_h){wprintf(L"%s no esta\n",clase);return;}ShowWindow(g_h,SW_RESTORE);SetWindowPos(g_h,HWND_TOPMOST,150,120,500,360,SWP_SHOWWINDOW);SetForegroundWindow(g_h);Sleep(1200);
  RECT r;GetWindowRect(g_h,&r);int x=0,y=0;bool ok=false;for(int k=0;k<14&&!ok;k++){x=r.right-1-k;y=r.bottom-1-k;DWORD_PTR q=0;SendMessageTimeoutW(g_h,WM_NCHITTEST,0,MAKELPARAM(x,y),2,500,&q);ok=q==17;}
  Im a=Lee2();Dedo(x,y,0);for(int i=1;i<=25;i++){Sleep(15);Dedo(x+i*4,y+i*3,1);}Sleep(200);Im c=Lee2();
  int x0=9999,y0=9999,x1=-1,y1=-1,n=0;for(int v=0;v<a.h;v++)for(int u=0;u<a.w;u++)if((a.p[v*a.w+u]^c.p[v*a.w+u])&0xffffff){n++;if(u<x0)x0=u;if(u>x1)x1=u;if(v<y0)y0=v;if(v>y1)y1=v;}
  wprintf(L"#### %s fondo %06lx: cambian %d puntos, caja %d,%d a %d,%d (previsto ventana 150,120 a 750,555; paridad de la caja %d)\n",clase,col,n,x0,y0,x1,y1,(x0+y0)&1);
  if(n)for(int e=0;e<2;e++){int ux=e?x1-15:x0,vy=e?y1-11:y0;printf(" esquina %s desde %d,%d\n",e?"abajo derecha":"arriba izquierda",ux,vy);for(int v=vy;v<vy+12;v++){printf("  ");for(int u=ux;u<ux+16;u++)if(u>=0&&v>=0&&u<a.w&&v<a.h){DWORD o=a.p[v*a.w+u]&0xffffff,z=c.p[v*a.w+u]&0xffffff;if(o==z)printf("  .    ");else printf("%06lx ",z);}printf("\n");}}
  {int g=0,o=0,par=0,mal=0;for(int u=160;u<735;u++)for(int v=547;v<551;v++){DWORD z=c.p[v*c.w+u]&0xffffff;int k=z>>16;if(k>=0x7c&&k<=0x84&&((z>>8)&255)==k&&(z&255)==k){g++;if((u+v)&1)par++;else mal++;}else{o++;if(o<4)printf(" hueco %06lx",z);}}printf(" borde de abajo: grises %d (en su sitio %d, fuera %d), huecos %d\n",g,par,mal,o);}
  Dedo(x+100,y+75,2);Sleep(700);RECT f;GetWindowRect(g_h,&f);printf(" final %ld,%ld a %ld,%ld\n",f.left,f.top,f.right,f.bottom);fflush(stdout);SetWindowPos(g_h,HWND_NOTOPMOST,700,500,300,250,0);}
int main(int n,char**a){InitializeCriticalSection(&g_c);SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);HMODULE u=GetModuleHandleA("user32");auto I=(TI)(void*)GetProcAddress(u,"InitializeTouchInjection");J=(TJ)(void*)GetProcAddress(u,"InjectTouchInput");I(1,1);
  CloseHandle(CreateThread(0,0,Fondo,0,0,0));Sleep(500);if(n>1){SystemParametersInfoW(SPI_SETDRAGFULLWINDOWS,0,0,0);}
  Mide(L"Notepad",0);if(n>1)SystemParametersInfoW(SPI_SETDRAGFULLWINDOWS,1,0,0);return 0;}
