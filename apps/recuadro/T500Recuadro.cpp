// T500Recuadro - al cambiar de tamano una ventana, solo el recuadro de puntos; al moverla, la ventana entera.
// Windows tiene una sola opcion para las dos cosas (SPI_SETDRAGFULLWINDOWS) y la mira justo al empezar a arrastrar.  En segundo plano y sin ventana:
// cuando se pulsa (raton o dedo: el dedo tambien pasa por el gancho del raton, medido el 30-dic), se pregunta a la ventana de debajo que hay en ese punto
// (WM_NCHITTEST).  Si es un borde o una esquina, se apaga la opcion hasta soltar.  No se guarda nada en el registro.
// Al girar la pantalla Windows puede quitar el gancho sin avisar, o cortar el toque sin que llegue el "soltar": al cambiar la pantalla se empieza de cero.
// El recuadro lo dibuja este programa (cuatro barras finas de puntos): despues de girar la pantalla, el de Windows no se ve en la tablet (31-dic).
//   T500Recuadro.exe /fuera    lo cierra
//   T500Recuadro.exe /estado   apunta los ultimos toques en estado.txt, junto al programa (posiciones y tipo de ventana, sin titulos)
// Compilar: zig c++ -target aarch64-windows-gnu -Os -s -Wl,--subsystem,windows T500Recuadro.cpp -luser32 -lgdi32 -ldwmapi
#include <windows.h>
#include <dwmapi.h>
#include <cwchar>
#include <cstdio>
static LONG Menor(LONG a, LONG b) { return a < b ? a : b; }
static bool g_apagada; static DWORD g_cuando;
static HHOOK g_gancho; static DWORD g_puesto; static HINSTANCE g_yo;
struct Toque { DWORD t; LONG x, y; RECT r; int ht, lado, opcion, mueve, vivos, ms; bool dedo, borde, solto, enArrastre; wchar_t k[28]; };
static Toque g_toques[32]; static unsigned g_nt, g_giros, g_puestas, g_colgadas;
static int Lado() { DEVMODEW d = {}; d.dmSize = sizeof(d); return EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &d) ? (int)d.dmDisplayOrientation : -1; }
static int g_lado;
// el arrastre de ahora
static HWND g_aviso, g_barra[4], g_w; static RECT g_r0, g_dentro; static POINT g_p0, g_p; static int g_ht; static bool g_mira, g_visto, g_pedido; static SIZE g_min; static Toque *g_a;
static void Entera(bool si) { if (SystemParametersInfoW(SPI_SETDRAGFULLWINDOWS, si, nullptr, 0)) { g_apagada = !si; g_cuando = GetTickCount(); } }
static bool Borde(POINT p, Toque &a)
{
    HWND w = WindowFromPoint(p); if (!w) return false;
    w = GetAncestor(w, GA_ROOT); if (!w || !(GetWindowLongW(w, GWL_STYLE) & WS_THICKFRAME) || IsZoomed(w)) return false;
    // casi todos los toques caen lejos del borde: a esos no se les hace esperar
    RECT r; if (!GetWindowRect(w, &r)) return false;
    g_w = w; a.r = r; GetClassNameW(w, a.k, 28); a.ht = -1;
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
            a.t = GetTickCount(); a.x = h->pt.x; a.y = h->pt.y; a.lado = g_lado; a.dedo = (h->dwExtraInfo & 0xFFFFFF00) == 0xFF515700; const bool b = a.borde = Borde(h->pt, a); if (b || g_apagada) Entera(!b);
            g_mira = false; if (b) { BOOL o = 9; SystemParametersInfoW(SPI_GETDRAGFULLWINDOWS, 0, &o, 0); a.opcion = o; }
            if (b && a.ht > 0) { g_a = &a; g_r0 = a.r; g_p0 = g_p = h->pt; g_ht = a.ht; g_visto = false; g_mira = true; }
        }
        else if (m == WM_MOUSEMOVE && g_mira) { g_p = ((MSLLHOOKSTRUCT *)l)->pt; g_a->mueve++; if (!g_pedido) g_pedido = PostMessageW(g_aviso, WM_APP, 0, 0); }
        else if (m == WM_LBUTTONUP) { if (g_mira) { g_mira = false; g_a->solto = true; g_a->ms = GetTickCount() - g_a->t; PostMessageW(g_aviso, WM_APP + 1, 0, 0); } if (g_apagada) Entera(true); }
    }
    return CallNextHookEx(nullptr, n, m, l);
}
static void Esconde() { g_mira = false; if (g_visto) for (HWND b : g_barra) ShowWindow(b, SW_HIDE); g_visto = false; }
static void Dibuja()
{
    g_pedido = false; if (!g_mira) return;
    const LONG dx = g_p.x - g_p0.x, dy = g_p.y - g_p0.y; const UINT d = GetDpiForWindow(g_w) ? GetDpiForWindow(g_w) : 96;
    RECT v; if (!GetWindowRect(g_w, &v)) { Esconde(); return; }
    if (!EqualRect(&v, &g_r0)) { g_a->vivos++; Esconde(); return; }          // la ventana ya cambia sola: sobra el recuadro
    if (!g_visto) {
        if (dx * dx + dy * dy < 36) return;
        GUITHREADINFO t = {}; t.cbSize = sizeof(t); g_a->enArrastre = GetGUIThreadInfo(GetWindowThreadProcessId(g_w, nullptr), &t) && (t.flags & GUI_INMOVESIZE);
        // el borde que se ve va por dentro del de verdad
        RECT e; g_dentro = {}; if (!DwmGetWindowAttribute(g_w, DWMWA_EXTENDED_FRAME_BOUNDS, &e, sizeof(e))) g_dentro = { e.left - g_r0.left, e.top - g_r0.top, g_r0.right - e.right, g_r0.bottom - e.bottom };
        MINMAXINFO mm = {}; mm.ptMinTrackSize = { GetSystemMetricsForDpi(SM_CXMINTRACK, d), GetSystemMetricsForDpi(SM_CYMINTRACK, d) }; DWORD_PTR z; SendMessageTimeoutW(g_w, WM_GETMINMAXINFO, 0, (LPARAM)&mm, SMTO_ABORTIFHUNG | SMTO_BLOCK, 60, &z);
        g_min = { mm.ptMinTrackSize.x, mm.ptMinTrackSize.y };
    }
    RECT r = g_r0; const bool iz = g_ht == HTLEFT || g_ht == HTTOPLEFT || g_ht == HTBOTTOMLEFT, de = g_ht == HTRIGHT || g_ht == HTTOPRIGHT || g_ht == HTBOTTOMRIGHT;
    const bool ar = g_ht == HTTOP || g_ht == HTTOPLEFT || g_ht == HTTOPRIGHT, ab = g_ht == HTBOTTOM || g_ht == HTBOTTOMLEFT || g_ht == HTBOTTOMRIGHT;
    if (iz) r.left = Menor(r.left + dx, r.right - g_min.cx);
    if (de) r.right = -Menor(-(r.right + dx), -(r.left + g_min.cx));
    if (ar) r.top = Menor(r.top + dy, r.bottom - g_min.cy);
    if (ab) r.bottom = -Menor(-(r.bottom + dy), -(r.top + g_min.cy));
    r = { r.left + g_dentro.left, r.top + g_dentro.top, r.right - g_dentro.right, r.bottom - g_dentro.bottom };
    const int g = GetSystemMetricsForDpi(SM_CXSIZEFRAME, d), an = r.right - r.left, al = r.bottom - r.top;
    const RECT q[4] = { { r.left, r.top, an, g }, { r.left, r.bottom - g, an, g }, { r.left, r.top + g, g, al - 2 * g }, { r.right - g, r.top + g, g, al - 2 * g } };
    for (int i = 0; i < 4; i++) {
        SetWindowPos(g_barra[i], HWND_TOPMOST, q[i].left, q[i].top, q[i].right, q[i].bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOCOPYBITS);
        RedrawWindow(g_barra[i], nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
    }
    g_visto = true;
}
// Como el de Windows: un punto si y uno no, contando desde la esquina de la pantalla.  Windows invierte lo que hay debajo y pinta siempre por encima de
// todas las ventanas: el gris medio, invertido, queda igual, asi que se ve lo mismo salga o no el suyo.
#define HUECO RGB(1, 0, 1)
static HBRUSH g_puntos;
static LRESULT CALLBACK Barra(HWND w, UINT m, WPARAM p, LPARAM l)
{
    if (m == WM_ERASEBKGND) {
        RECT v, r; GetWindowRect(w, &v); GetClientRect(w, &r); HDC d = (HDC)p;
        SetTextColor(d, HUECO); SetBkColor(d, RGB(128, 128, 128)); SetBrushOrgEx(d, -(v.left & 7), -(v.top & 7), nullptr); FillRect(d, &r, g_puntos); return 1;
    }
    return DefWindowProcW(w, m, p, l);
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
    if (m == WM_APP) { Dibuja(); return 0; }
    if (m == WM_APP + 1) { if (!g_mira) Esconde(); return 0; }
    if (m == WM_DISPLAYCHANGE) { Esconde(); g_giros++; g_lado = Lado(); Entera(true); Poner(); SetTimer(w, 1, 1000, nullptr); SetTimer(w, 2, 4000, nullptr); }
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
        fprintf(o, "hace %lu s, lado %d, %s %ld,%ld -> %ls [%ld,%ld %ld,%ld] ht %d %s\n", (GetTickCount() - a.t) / 1000, a.lado, a.dedo ? "dedo" : "raton", a.x, a.y, a.k, a.r.left, a.r.top, a.r.right, a.r.bottom, a.ht, a.borde ? "BORDE" : "");
        if (a.borde) fprintf(o, "      opcion %d, movimientos %d, arrastrando %d, cambios en vivo %d, %s %d ms\n", a.opcion, a.mueve, a.enArrastre, a.vivos, a.solto ? "soltado a los" : "SIN SOLTAR", a.ms); }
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
    WNDCLASSW cb = {}; cb.lpfnWndProc = Barra; cb.hInstance = yo; cb.lpszClassName = L"T500RecuadroBarra"; RegisterClassW(&cb);
    const WORD puntos[8] = { 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA }; g_puntos = CreatePatternBrush(CreateBitmap(8, 8, 1, 1, puntos));
    for (HWND &b : g_barra) {
        b = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, L"T500RecuadroBarra", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, yo, nullptr);
        SetLayeredWindowAttributes(b, HUECO, 0, LWA_COLORKEY);
        DWORD no = 1; DwmSetWindowAttribute(b, DWMWA_TRANSITIONS_FORCEDISABLED, &no, sizeof(no));
    }
    g_aviso = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"T500Recuadro", L"T500Recuadro", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, yo, nullptr);
    HANDLE h[2] = { fuera, estado }; MSG q; g_lado = Lado(); Entera(true);
    for (;;) {
        // sin el "soltar" en 10 segundos y sin estar arrastrando: se ha perdido
        if (g_apagada && GetTickCount() - g_cuando > 10000) {
            GUITHREADINFO t = {}; t.cbSize = sizeof(t);
            if (!GetGUIThreadInfo(0, &t) || !(t.flags & GUI_INMOVESIZE)) { g_colgadas++; Esconde(); Entera(true); } else g_cuando = GetTickCount();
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
