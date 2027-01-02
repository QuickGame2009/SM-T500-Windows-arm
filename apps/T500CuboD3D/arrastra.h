// arrastra.h - coge una ventana por la barra del titulo, como una persona (con raton o con el dedo), la pasea y mide cuanto se retrasa.  Lo incluye T500CuboD3D.cpp.
// /arrastra "trozo del titulo" segundos [dedo | raton] [turno] [esquina]     esquina: en vez de moverla, le cambia el tamano
// turno: el toque siguiente, solo cuando lo pide T500Ventanas (tiene que estar abierto): con estos dos avisos hace de tactil
// /lenta ms segundos: una ventana que tarda ms en cada cambio de tamano, para probarlo sin Edge
#include <sddl.h>
#include "../../drivers/common/t500gpu_programas.h"
static HWND g_Busca; static const char *g_Trozo;
static BOOL CALLBACK Busca(HWND w, LPARAM) { char t[300]; if (IsWindowVisible(w) && GetWindowTextA(w, t, sizeof(t)) && strstr(t, g_Trozo)) { g_Busca = w; return FALSE; } return TRUE; }
static BOOL (WINAPI *pIni)(UINT32, DWORD); static BOOL (WINAPI *pToca)(UINT32, const POINTER_TOUCH_INFO *);
static bool Punta(int x, int y, int que, bool dedo)        // que: 0 apoyar, 1 mover, 2 levantar
{
    if (dedo) {
        POINTER_TOUCH_INFO c = {}; c.pointerInfo.pointerType = PT_TOUCH; c.pointerInfo.ptPixelLocation = { x, y };
        c.pointerInfo.pointerFlags = que == 0 ? POINTER_FLAG_DOWN | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT : que == 1 ? POINTER_FLAG_UPDATE | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT : POINTER_FLAG_UP;
        c.touchFlags = TOUCH_FLAG_NONE; c.touchMask = TOUCH_MASK_CONTACTAREA | TOUCH_MASK_ORIENTATION | TOUCH_MASK_PRESSURE; c.orientation = 90; c.pressure = 32000;
        c.rcContact = { x - 4, y - 4, x + 4, y + 4 };
        return pToca(1, &c);
    }
    INPUT i = {}; i.type = INPUT_MOUSE; i.mi.dx = MulDiv(x, 65535, GetSystemMetrics(SM_CXSCREEN) - 1); i.mi.dy = MulDiv(y, 65535, GetSystemMetrics(SM_CYSCREEN) - 1);
    i.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE; bool r = SendInput(1, &i, sizeof(i)) == 1;
    if (que != 1) { i.mi.dwFlags = que ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN; r = SendInput(1, &i, sizeof(i)) == 1 && r; }
    return r;
}
static int g_Tarda;
static LRESULT CALLBACK Lenta(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_SIZE) Sleep(g_Tarda); if (m == WM_DESTROY) PostQuitMessage(0); return DefWindowProcA(w, m, a, b); }
static int VentanaLenta(int ms, int seg)
{
    g_Tarda = ms; WNDCLASSA c = {}; c.lpfnWndProc = Lenta; c.lpszClassName = "T500Lenta"; c.hInstance = GetModuleHandleA(nullptr); c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); RegisterClassA(&c);
    CreateWindowA("T500Lenta", "Ventana lenta", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 900, 600, nullptr, nullptr, c.hInstance, nullptr);
    const double fin = Hora() + seg; SetTimer(nullptr, 0, 500, nullptr); MSG m; while (GetMessageA(&m, nullptr, 0, 0)) { if (Hora() > fin) break; TranslateMessage(&m); DispatchMessageA(&m); } return 0;
}
// /frena "titulo" parado andando segundos: para y suelta el hilo de esa ventana (ms), como si el procesador fuera mucho mas lento
static int Frena(const char *trozo, int parado, int anda, int seg)
{
    g_Trozo = trozo; EnumWindows(Busca, 0); if (!g_Busca) return 1;
    typedef UINT(WINAPI *PER)(UINT); if (PER p = (PER)GetProcAddress(LoadLibraryA("winmm.dll"), "timeBeginPeriod")) p(1);
    HANDLE t = OpenThread(THREAD_SUSPEND_RESUME, FALSE, GetWindowThreadProcessId(g_Busca, nullptr)); if (!t) return 2;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    for (const double f = Hora() + seg; Hora() < f;) { SuspendThread(t); Sleep(parado); ResumeThread(t); Sleep(anda); }
    return 0;
}
static HANDLE Aviso(const char *n) { SECURITY_ATTRIBUTES a = { sizeof(a) }; ConvertStringSecurityDescriptorToSecurityDescriptorA("D:(A;;GA;;;WD)S:(ML;;NW;;;LW)", 1, &a.lpSecurityDescriptor, nullptr); return CreateEventA(&a, FALSE, FALSE, n); }
static int Programas(T500GPU_PROGRAMA *p)
{
    DWORD n = 0; HANDLE h = CreateFileA("\\\\.\\T500Gpu", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (!DeviceIoControl(h, IOCTL_T500GPU_PROGRAMAS, nullptr, 0, p, sizeof(*p) * T500GPU_N_PROGRAMAS, &n, nullptr)) n = 0;
    CloseHandle(h); return (int)(n / sizeof(*p));
}
static int Arrastra(const char *trozo, int seg, bool dedo, bool esq, bool turno, bool lado)
{
    const HANDLE permiso = turno ? Aviso("Local\\T500Permiso") : nullptr, enviado = turno ? Aviso("Local\\T500Enviado") : nullptr; int pedidos = 0;
    double echado = 0;
    SetProcessDPIAware(); g_Trozo = trozo; EnumWindows(Busca, 0); if (!g_Busca) { Apunta("no encuentro la ventana \"%s\"", trozo); return 1; }
    if (dedo) {
        HMODULE u = GetModuleHandleA("user32.dll"); *(FARPROC *)&pIni = GetProcAddress(u, "InitializeTouchInjection"); *(FARPROC *)&pToca = GetProcAddress(u, "InjectTouchInput");
        if (!pIni || !pToca || !pIni(1, 3 /* sin dibujar el toque */)) { Apunta("no puedo hacer de dedo: %lu", GetLastError()); return 1; }
    }
    HWND w = g_Busca; ShowWindow(w, SW_RESTORE); Sleep(700); const int pa = GetSystemMetrics(SM_CXSCREEN); const bool chica = pa < 1400; if (chica) SetWindowPos(w, HWND_TOPMOST, 60, 40, 900, 640, 0); else SetWindowPos(w, nullptr, 300, 150, 1100, 760, SWP_NOZORDER); SetForegroundWindow(w); Sleep(1500);
    RECT r0, r; GetWindowRect(w, &r0); const int ox = (r0.right - r0.left) / 2, oy = 14, x0 = esq ? r0.right - 3 : r0.left + ox, y0 = lado ? (r0.top + r0.bottom) / 2 : esq ? r0.bottom - 3 : r0.top + oy;
    static T500GPU_PROGRAMA a[T500GPU_N_PROGRAMAS], b[T500GPU_N_PROGRAMAS]; const int na = Programas(a);
    { const HWND q = GetAncestor(WindowFromPoint({ x0, y0 }), GA_ROOT); if (q != w) { char c[100] = "", t[100] = ""; GetClassNameA(q, c, 100); GetWindowTextA(q, t, 100); Apunta("ojo: en %d,%d hay otra ventana: %s \"%s\"", x0, y0, c, t); } }
    if (!Punta(x0, y0, 0, dedo)) { Apunta("no puedo apoyar: %lu", GetLastError()); return 1; }
    typedef UINT(WINAPI *PER)(UINT); HMODULE mm = LoadLibraryA("winmm.dll"); PER pon = mm ? (PER)GetProcAddress(mm, "timeBeginPeriod") : nullptr; if (pon) pon(1);      // para que Sleep(8) sean 8
    const double t0 = Hora(); double t = 0, suma = 0, peor = 0, ult = 0, parada = 0; int n = 0, sitios = 0, x = x0, y = y0; RECT ant = r0;
    double px[256] = {}, py[256] = {}, pt[256] = {}; int k = 0; double tarde = 0, tpeor = 0; int nt = 0;     // por donde ha pasado la punta: para saber de hace cuanto es el sitio de la ventana
    while ((t = Hora() - t0) < seg) {
        x = x0 + (int)((chica ? 50 : 280) * sin(t * 2.2)); y = y0 + 90 + (int)(-90 * cos(t * 1.7)); if (esq) { x = x0 - 200 + (int)(200 * cos(t * 2.2)); y = y0 - 130 + (int)(130 * cos(t * 1.7)); }
        if (!turno || WaitForSingleObject(permiso, 0) == WAIT_OBJECT_0) { Punta(x, y, 1, dedo); echado = t; pedidos++; if (turno) SetEvent(enviado); }
        else if (t - echado > .09) { Punta(x, y, 1, dedo); echado = t; }           // si no, Windows da el dedo por levantado
        px[k & 255] = x; py[k & 255] = y; pt[k++ & 255] = t;
        Sleep(8); GetWindowRect(w, &r);
        if (memcmp(&r, &ant, sizeof(r))) { sitios++; if (ult && t - ult > parada) parada = t - ult; ult = t; ant = r; }
        if (t > .5) {
            const double cx = esq ? r.right - 3 : r.left + ox, cy = lado ? y : esq ? r.bottom - 3 : r.top + oy, d = hypot(x - cx, y - cy); suma += d; if (d > peor) peor = d; n++;
            double mejor = 1e9, cuando = t; for (int i = 1; i < 256 && k - i >= 0; i++) { const int j = (k - i) & 255; const double e = hypot(px[j] - cx, py[j] - cy); if (e < mejor - .5) { mejor = e; cuando = pt[j]; } }
            const double l = t - cuando; tarde += l; nt++; if (l > tpeor) tpeor = l;
        }
    }
    Punta(x, y, 2, dedo); const double fin = Hora(); double sigue = 0;
    while (Hora() - fin < 3) { Sleep(4); GetWindowRect(w, &r); if (memcmp(&r, &ant, sizeof(r))) { ant = r; sigue = Hora() - fin; } }
    Apunta("%s (%s): %.1f sitios por segundo, el paron mas largo %.0f ms; va %.0f puntos por detras (peor %.0f), %.0f ms de retraso (peor %.0f); al soltar sigue moviendose %.0f ms", lado ? "CAMBIAR POR UN LADO" : esq ? "CAMBIAR DE TAMANO" : "ARRASTRAR", dedo ? "dedo" : "raton",
           sitios / (double)seg, parada * 1000, n ? suma / n : 0, peor, nt ? tarde * 1000 / nt : 0, tpeor * 1000, sigue * 1000);
    if (turno) Apunta("  T500Ventanas ha pedido %d toques", pedidos);
    const int nb = Programas(b); const double s = seg + 3;
    for (int i = 0; i < nb; i++) {
        unsigned long long us = b[i].Us; unsigned tr = b[i].Trabajos;
        for (int j = 0; j < na; j++) if (a[j].Pid == b[i].Pid) { us -= a[j].Us; tr -= a[j].Trabajos; }
        if (us > 1000) Apunta("  GPU: %-15.15s %5u: %4.1f %% del tiempo, %.0f trabajos por segundo, %.1f ms cada uno", b[i].Nombre, b[i].Pid, us / s / 1e4, tr / s, tr ? us / 1000.0 / tr : 0);
    }
    return 0;
}
