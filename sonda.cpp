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
static void Prueba(){for(int v=0;v<2;v++){Otra(L"Notepad",true,v==0);Otra(L"CabinetWClass",true,v==0);}Arrastra(true,true);Arrastra(true,false);}
int main(){InitializeCriticalSection(&g_c);SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);HMODULE u=GetModuleHandleA("user32");auto I=(TI)(void*)GetProcAddress(u,"InitializeTouchInjection");J=(TJ)(void*)GetProcAddress(u,"InjectTouchInput");I(1,1);
  CloseHandle(CreateThread(0,0,Ventana,0,0,0));Sleep(800);Info("1 al principio");Prueba();
  Cambia(1);Sleep(3000);Info("2 con la pantalla cambiada");Prueba();Cambia(0);Sleep(3000);Info("3 de vuelta");Prueba();
  // el giro corta el toque: dedo en la esquina, cambia la pantalla y el dedo no se levanta nunca
  SetWindowPos(g_w,HWND_TOPMOST,100,100,400,300,SWP_SHOWWINDOW);Sleep(500);Dedo(497,397,0);Sleep(60);Dedo(500,400,1);Sleep(100);Info("4 dedo puesto en la esquina");Cambia(1);Sleep(500);Info("5 cambiada sin soltar");Sleep(3000);Cambia(0);Sleep(2500);Info("6 de vuelta, toque perdido");Prueba();Info("7 final");return 0;}
