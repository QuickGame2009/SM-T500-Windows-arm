// arrastra.h - coge una ventana por la barra del titulo, como una persona (con raton o con el dedo), la pasea y mide cuanto se retrasa.  Lo incluye T500CuboD3D.cpp.
// /arrastra "trozo del titulo" segundos [dedo | raton] [turno] [esquina]     esquina: en vez de moverla, le cambia el tamano
// turno: como T500Ventanas con el tactil de verdad: el toque siguiente, solo cuando el programa ha acabado con el anterior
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
static HANDLE g_Echa; static volatile LONG g_Libre = 1;
static DWORD WINAPI Turnos(void *) { for (;;) { WaitForSingleObject(g_Echa, INFINITE); DWORD_PTR r; SendMessageTimeoutA(g_Busca, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 1000, &r); InterlockedExchange(&g_Libre, 1); } }
static int Programas(T500GPU_PROGRAMA *p)
{
    DWORD n = 0; HANDLE h = CreateFileA("\\\\.\\T500Gpu", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (!DeviceIoControl(h, IOCTL_T500GPU_PROGRAMAS, nullptr, 0, p, sizeof(*p) * T500GPU_N_PROGRAMAS, &n, nullptr)) n = 0;
    CloseHandle(h); return (int)(n / sizeof(*p));
}
static int Arrastra(const char *trozo, int seg, bool dedo, bool esq, bool turno)
{
    if (turno) { g_Echa = CreateEventA(nullptr, FALSE, FALSE, nullptr); CloseHandle(CreateThread(nullptr, 0, Turnos, nullptr, 0, nullptr)); }
    double echado = 0;
    SetProcessDPIAware(); g_Trozo = trozo; EnumWindows(Busca, 0); if (!g_Busca) { Apunta("no encuentro la ventana \"%s\"", trozo); return 1; }
    if (dedo) {
        HMODULE u = GetModuleHandleA("user32.dll"); *(FARPROC *)&pIni = GetProcAddress(u, "InitializeTouchInjection"); *(FARPROC *)&pToca = GetProcAddress(u, "InjectTouchInput");
        if (!pIni || !pToca || !pIni(1, 3 /* sin dibujar el toque */)) { Apunta("no puedo hacer de dedo: %lu", GetLastError()); return 1; }
    }
    HWND w = g_Busca; ShowWindow(w, SW_RESTORE); Sleep(700); SetWindowPos(w, nullptr, 300, 150, 1100, 760, SWP_NOZORDER); SetForegroundWindow(w); Sleep(1500);
    RECT r0, r; GetWindowRect(w, &r0); const int ox = (r0.right - r0.left) / 2, oy = 14, x0 = esq ? r0.right - 3 : r0.left + ox, y0 = esq ? r0.bottom - 3 : r0.top + oy;
    static T500GPU_PROGRAMA a[T500GPU_N_PROGRAMAS], b[T500GPU_N_PROGRAMAS]; const int na = Programas(a);
    if (!Punta(x0, y0, 0, dedo)) { Apunta("no puedo apoyar: %lu", GetLastError()); return 1; }
    typedef UINT(WINAPI *PER)(UINT); HMODULE mm = LoadLibraryA("winmm.dll"); PER pon = mm ? (PER)GetProcAddress(mm, "timeBeginPeriod") : nullptr; if (pon) pon(1);      // para que Sleep(8) sean 8
    const double t0 = Hora(); double t = 0, suma = 0, peor = 0, ult = 0, parada = 0; int n = 0, sitios = 0, x = x0, y = y0; RECT ant = r0;
    double px[256] = {}, py[256] = {}, pt[256] = {}; int k = 0; double tarde = 0, tpeor = 0; int nt = 0;     // por donde ha pasado la punta: para saber de hace cuanto es el sitio de la ventana
    while ((t = Hora() - t0) < seg) {
        x = x0 + (int)(280 * sin(t * 2.2)); y = y0 + 90 + (int)(-90 * cos(t * 1.7)); if (esq) { x = x0 - 200 + (int)(200 * cos(t * 2.2)); y = y0 - 130 + (int)(130 * cos(t * 1.7)); }
        if (!turno || InterlockedExchange(&g_Libre, 0)) { Punta(x, y, 1, dedo); echado = t; if (turno) SetEvent(g_Echa); }
        else if (t - echado > .09) { Punta(x, y, 1, dedo); echado = t; }           // si no, Windows da el dedo por levantado
        px[k & 255] = x; py[k & 255] = y; pt[k++ & 255] = t;
        Sleep(8); GetWindowRect(w, &r);
        if (memcmp(&r, &ant, sizeof(r))) { sitios++; if (ult && t - ult > parada) parada = t - ult; ult = t; ant = r; }
        if (t > .5) {
            const double cx = esq ? r.right - 3 : r.left + ox, cy = esq ? r.bottom - 3 : r.top + oy, d = hypot(x - cx, y - cy); suma += d; if (d > peor) peor = d; n++;
            double mejor = 1e9, cuando = t; for (int i = 1; i < 256 && k - i >= 0; i++) { const int j = (k - i) & 255; const double e = hypot(px[j] - cx, py[j] - cy); if (e < mejor - .5) { mejor = e; cuando = pt[j]; } }
            const double l = t - cuando; tarde += l; nt++; if (l > tpeor) tpeor = l;
        }
    }
    Punta(x, y, 2, dedo); const double fin = Hora(); double sigue = 0;
    while (Hora() - fin < 3) { Sleep(4); GetWindowRect(w, &r); if (memcmp(&r, &ant, sizeof(r))) { ant = r; sigue = Hora() - fin; } }
    Apunta("%s (%s): %.1f sitios por segundo, el paron mas largo %.0f ms; va %.0f puntos por detras (peor %.0f), %.0f ms de retraso (peor %.0f); al soltar sigue moviendose %.0f ms", esq ? "CAMBIAR DE TAMANO" : "ARRASTRAR", dedo ? "dedo" : "raton",
           sitios / (double)seg, parada * 1000, n ? suma / n : 0, peor, nt ? tarde * 1000 / nt : 0, tpeor * 1000, sigue * 1000);
    const int nb = Programas(b); const double s = seg + 3;
    for (int i = 0; i < nb; i++) {
        unsigned long long us = b[i].Us; unsigned tr = b[i].Trabajos;
        for (int j = 0; j < na; j++) if (a[j].Pid == b[i].Pid) { us -= a[j].Us; tr -= a[j].Trabajos; }
        if (us > 1000) Apunta("  GPU: %-15.15s %5u: %4.1f %% del tiempo, %.0f trabajos por segundo, %.1f ms cada uno", b[i].Nombre, b[i].Pid, us / s / 1e4, tr / s, tr ? us / 1000.0 / tr : 0);
    }
    return 0;
}
