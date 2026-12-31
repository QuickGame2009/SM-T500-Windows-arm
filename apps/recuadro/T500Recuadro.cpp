// T500Recuadro - al cambiar de tamano una ventana, solo el recuadro de puntos; al moverla, la ventana entera.
// Windows tiene una sola opcion para las dos cosas (SPI_SETDRAGFULLWINDOWS) y la mira justo al empezar a arrastrar.  En segundo plano y sin ventana:
// cuando se pulsa (raton o dedo: el dedo tambien pasa por el gancho del raton, medido el 30-dic), se pregunta a la ventana de debajo que hay en ese punto
// (WM_NCHITTEST).  Si es un borde o una esquina, se apaga la opcion hasta soltar.  No se guarda nada en el registro.
// Al girar la pantalla Windows puede quitar el gancho sin avisar, o cortar el toque sin que llegue el "soltar": al cambiar la pantalla se empieza de cero.
//   T500Recuadro.exe /fuera    lo cierra
//   T500Recuadro.exe /estado   apunta los ultimos toques en estado.txt, junto al programa (posiciones y tipo de ventana, sin titulos)
// Compilar: zig c++ -target aarch64-windows-gnu -Os -s -Wl,--subsystem,windows T500Recuadro.cpp -luser32
#include <windows.h>
#include <cwchar>
#include <cstdio>
static LONG Menor(LONG a, LONG b) { return a < b ? a : b; }
static bool g_apagada; static DWORD g_cuando;
static HHOOK g_gancho; static DWORD g_puesto; static HINSTANCE g_yo;
struct Toque { DWORD t; LONG x, y; RECT r; int ht, lado; bool dedo, borde; wchar_t k[28]; };
static Toque g_toques[32]; static unsigned g_nt, g_giros, g_puestas, g_colgadas;
static int Lado() { DEVMODEW d = {}; d.dmSize = sizeof(d); return EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &d) ? (int)d.dmDisplayOrientation : -1; }
static int g_lado;
static void Entera(bool si) { if (SystemParametersInfoW(SPI_SETDRAGFULLWINDOWS, si, nullptr, 0)) { g_apagada = !si; g_cuando = GetTickCount(); } }
static bool Borde(POINT p, Toque &a)
{
    HWND w = WindowFromPoint(p); if (!w) return false;
    w = GetAncestor(w, GA_ROOT); if (!w || !(GetWindowLongW(w, GWL_STYLE) & WS_THICKFRAME) || IsZoomed(w)) return false;
    // casi todos los toques caen lejos del borde: a esos no se les hace esperar
    RECT r; if (!GetWindowRect(w, &r)) return false;
    a.r = r; GetClassNameW(w, a.k, 28); a.ht = -1;
    const UINT d = GetDpiForWindow(w) ? GetDpiForWindow(w) : 96; const int marco = GetSystemMetricsForDpi(SM_CXSIZEFRAME, d) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, d), cerca = MulDiv(24, d, 96);
    const LONG x = Menor(p.x - r.left, r.right - 1 - p.x), y = Menor(p.y - r.top, r.bottom - 1 - p.y), m = Menor(x, y);
    if (m > cerca) return false;
    POINT q = p; PhysicalToLogicalPointForPerMonitorDPI(w, &q);          // programas antiguos, que Windows agranda
    DWORD_PTR z = 0;
    if (!SendMessageTimeoutW(w, WM_NCHITTEST, 0, MAKELPARAM(q.x, q.y), SMTO_ABORTIFHUNG | SMTO_BLOCK, 60, &z)) { a.ht = -2; return m >= 0 && m < marco; }     // esta ocupada: a ojo, por la distancia al borde
    a.ht = (int)z; return z >= HTLEFT && z <= HTBOTTOMRIGHT;
}
static LRESULT CALLBACK Gancho(int n, WPARAM m, LPARAM l)
{
    if (n == HC_ACTION) {
        if (m == WM_LBUTTONDOWN) { const MSLLHOOKSTRUCT *h = (MSLLHOOKSTRUCT *)l; Toque &a = g_toques[g_nt++ % 32]; a = {};
            a.t = GetTickCount(); a.x = h->pt.x; a.y = h->pt.y; a.lado = g_lado; a.dedo = (h->dwExtraInfo & 0xFFFFFF00) == 0xFF515700; const bool b = a.borde = Borde(h->pt, a); if (b || g_apagada) Entera(!b); }
        else if (m == WM_LBUTTONUP && g_apagada) Entera(true);
    }
    return CallNextHookEx(nullptr, n, m, l);
}
static void Poner()
{
    HHOOK otro = SetWindowsHookExW(WH_MOUSE_LL, Gancho, g_yo, 0);
    if (otro) { if (g_gancho) UnhookWindowsHookEx(g_gancho); g_gancho = otro; g_puestas++; }
    g_puesto = GetTickCount();
}
// Vale tambien a mitad de un arrastre: Windows ya ha mirado la opcion al empezarlo
static LRESULT CALLBACK Ventana(HWND w, UINT m, WPARAM p, LPARAM l)
{
    if (m == WM_DISPLAYCHANGE) { g_giros++; g_lado = Lado(); Entera(true); Poner(); SetTimer(w, 1, 1000, nullptr); SetTimer(w, 2, 4000, nullptr); }
    if (m == WM_TIMER) { KillTimer(w, p); g_lado = Lado(); if (!g_apagada) Poner(); return 0; }
    return DefWindowProcW(w, m, p, l);
}
static void Estado()
{
    wchar_t f[MAX_PATH]; if (!GetModuleFileNameW(nullptr, f, MAX_PATH)) return;
    wchar_t *b = wcsrchr(f, L'\\'); if (!b || b - f > MAX_PATH - 16) return; wcscpy(b + 1, L"estado.txt");
    FILE *o = _wfopen(f, L"w"); if (!o) return;
    BOOL s = 9; SystemParametersInfoW(SPI_GETDRAGFULLWINDOWS, 0, &s, 0);
    fprintf(o, "pantalla %dx%d, lado %d; giros %u; gancho puesto %u veces; atascos %u; opcion %d (apagada %d); toques %u\n", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), Lado(), g_giros, g_puestas, g_colgadas, s, g_apagada, g_nt);
    for (unsigned i = g_nt > 32 ? g_nt - 32 : 0; i < g_nt; i++) { const Toque &a = g_toques[i % 32];
        fprintf(o, "hace %lu s, lado %d, %s %ld,%ld -> %ls [%ld,%ld %ld,%ld] ht %d %s\n", (GetTickCount() - a.t) / 1000, a.lado, a.dedo ? "dedo" : "raton", a.x, a.y, a.k, a.r.left, a.r.top, a.r.right, a.r.bottom, a.ht, a.borde ? "BORDE" : ""); }
    fclose(o);
}
int WINAPI wWinMain(HINSTANCE yo, HINSTANCE, wchar_t *o, int)
{
    HANDLE estado = CreateEventW(nullptr, FALSE, FALSE, L"Local\\T500RecuadroEstado");
    HANDLE fuera = CreateEventW(nullptr, TRUE, FALSE, L"Local\\T500RecuadroFuera"); const bool ya = GetLastError() == ERROR_ALREADY_EXISTS;
    if (!fuera || !estado) return 1;
    if (wcsstr(o, L"/fuera")) { SetEvent(fuera); return 0; }
    if (wcsstr(o, L"/estado")) { SetEvent(estado); return 0; }
    if (ya) return 0;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);         // el raton espera a que conteste el gancho
    // ventana normal, sin ensenarla: a las de solo mensajes no les llega el aviso de que ha cambiado la pantalla
    WNDCLASSW c = {}; c.lpfnWndProc = Ventana; c.hInstance = g_yo = yo; c.lpszClassName = L"T500Recuadro"; RegisterClassW(&c);
    CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"T500Recuadro", L"T500Recuadro", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, yo, nullptr);
    HANDLE h[2] = { fuera, estado }; MSG q; g_lado = Lado(); Entera(true);
    for (;;) {
        // sin el "soltar" en 10 segundos y sin estar arrastrando: se ha perdido
        if (g_apagada && GetTickCount() - g_cuando > 10000) {
            GUITHREADINFO t = {}; t.cbSize = sizeof(t);
            if (!GetGUIThreadInfo(0, &t) || !(t.flags & GUI_INMOVESIZE)) { g_colgadas++; Entera(true); } else g_cuando = GetTickCount();
        }
        // Windows quita el gancho sin avisar si alguna vez tarda: se vuelve a poner cada minuto, nunca a mitad de un arrastre
        if (!g_apagada && (!g_gancho || GetTickCount() - g_puesto > 55000)) Poner();
        const DWORD e = MsgWaitForMultipleObjects(2, h, FALSE, g_apagada ? 2000 : 60000, QS_ALLINPUT);
        if (e == WAIT_OBJECT_0) break;
        if (e == WAIT_OBJECT_0 + 1) Estado();
        while (PeekMessageW(&q, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&q);
    }
    if (g_gancho) UnhookWindowsHookEx(g_gancho);
    Entera(true);
    return 0;
}
