// T500Recuadro - al cambiar de tamano una ventana, solo el recuadro de puntos; al moverla, la ventana entera.
// Windows tiene una sola opcion para las dos cosas (SPI_SETDRAGFULLWINDOWS) y la mira justo al empezar a arrastrar.  En segundo plano y sin ventana:
// cuando se pulsa (raton o dedo: el dedo tambien pasa por el gancho del raton, medido el 30-dic), se pregunta a la ventana de debajo que hay en ese punto
// (WM_NCHITTEST).  Si es un borde o una esquina, se apaga la opcion hasta soltar.  No se guarda nada en el registro.
//   T500Recuadro.exe /fuera   lo cierra
// Compilar: zig c++ -target aarch64-windows-gnu -Os -s -Wl,--subsystem,windows T500Recuadro.cpp -luser32
#include <windows.h>
#include <cwchar>
static LONG Menor(LONG a, LONG b) { return a < b ? a : b; }
static bool g_apagada;
static void Entera(bool si) { if (SystemParametersInfoW(SPI_SETDRAGFULLWINDOWS, si, nullptr, 0)) g_apagada = !si; }
static bool Borde(POINT p)
{
    HWND w = WindowFromPoint(p); if (!w) return false;
    w = GetAncestor(w, GA_ROOT); if (!w || !(GetWindowLongW(w, GWL_STYLE) & WS_THICKFRAME) || IsZoomed(w)) return false;
    // casi todos los toques caen lejos del borde: a esos no se les hace esperar
    RECT r; if (!GetWindowRect(w, &r)) return false;
    const UINT d = GetDpiForWindow(w) ? GetDpiForWindow(w) : 96; const int marco = GetSystemMetricsForDpi(SM_CXSIZEFRAME, d) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, d), cerca = MulDiv(24, d, 96);
    const LONG x = Menor(p.x - r.left, r.right - 1 - p.x), y = Menor(p.y - r.top, r.bottom - 1 - p.y), m = Menor(x, y);
    if (m > cerca) return false;
    POINT q = p; PhysicalToLogicalPointForPerMonitorDPI(w, &q);          // programas antiguos, que Windows agranda
    DWORD_PTR z = 0;
    if (!SendMessageTimeoutW(w, WM_NCHITTEST, 0, MAKELPARAM(q.x, q.y), SMTO_ABORTIFHUNG | SMTO_BLOCK, 60, &z)) return m >= 0 && m < marco;     // esta ocupada: a ojo, por la distancia al borde
    return z >= HTLEFT && z <= HTBOTTOMRIGHT;
}
static LRESULT CALLBACK Gancho(int n, WPARAM m, LPARAM l)
{
    if (n == HC_ACTION) {
        if (m == WM_LBUTTONDOWN) { const bool b = Borde(((MSLLHOOKSTRUCT *)l)->pt); if (b || g_apagada) Entera(!b); }
        else if (m == WM_LBUTTONUP && g_apagada) Entera(true);
    }
    return CallNextHookEx(nullptr, n, m, l);
}
int WINAPI wWinMain(HINSTANCE yo, HINSTANCE, wchar_t *o, int)
{
    HANDLE fuera = CreateEventW(nullptr, TRUE, FALSE, L"Local\\T500RecuadroFuera"); const bool ya = GetLastError() == ERROR_ALREADY_EXISTS;
    if (!fuera) return 1;
    if (wcsstr(o, L"/fuera")) { SetEvent(fuera); return 0; }
    if (ya) return 0;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);         // el raton espera a que conteste el gancho
    HHOOK g = nullptr; MSG q; DWORD puesto = 0; Entera(true);
    for (;;) {
        // Windows quita el gancho sin avisar si alguna vez tarda: se vuelve a poner cada minuto, nunca a mitad de un arrastre
        if (!g_apagada && (!g || GetTickCount() - puesto > 55000)) { HHOOK otro = SetWindowsHookExW(WH_MOUSE_LL, Gancho, yo, 0); if (otro) { if (g) UnhookWindowsHookEx(g); g = otro; } puesto = GetTickCount(); }
        const DWORD e = MsgWaitForMultipleObjects(1, &fuera, FALSE, 60000, QS_ALLINPUT);
        if (e == WAIT_OBJECT_0) break;
        while (PeekMessageW(&q, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&q);
    }
    if (g) UnhookWindowsHookEx(g);
    Entera(true);
    return 0;
}
