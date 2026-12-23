// prueba.exe - pruebas por fases del video en la capa de la DPU.  Como administrador.
//   cargar    pone los drivers de prueba (T500Venus.sys y T500Display.sys de esta carpeta) SOLO hasta reiniciar
//   volver    pone otra vez los instalados, sin reiniciar
//   imagen    fase 1: una imagen fija en la capa de video, girada por la CPU
//   rotador   fase 2: la misma por el rotador, y luego el escritorio
//   anotar T  apunta T en resultado.txt;   juntar  anade los registros de los drivers
// Los drivers de prueba no se instalan: se cambia la ruta del servicio, se reinicia el dispositivo y el propio driver, nada mas empezar, deja
// la ruta como estaba (drivers/common/t500prueba.h).
#include <windows.h>
#include <setupapi.h>
#include <dwmapi.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }        // con NOMINMAX, gdiplus.h los busca aqui
#include <gdiplus.h>
#include <cstdio>
#include <cstdarg>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include "../../drivers/T500Venus/mft/venus_cliente.h"
using namespace Gdiplus;

static void Di(const char *f, ...)
{
    char b[800]; va_list a; va_start(a, f); vsnprintf(b, sizeof(b), f, a); va_end(a);
    puts(b);
    if (FILE *r = _wfopen(L"resultado.txt", L"a")) { fprintf(r, "%s\n", b); fclose(r); }
}

// ---- cargar ----
static bool Dispositivo(const wchar_t *id, bool reiniciar, DWORD *problema)     // por su identificador de hardware
{
    HDEVINFO s = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES | DIGCF_PRESENT); SP_DEVINFO_DATA d = { sizeof(d) }; bool ok = false;
    if (s == INVALID_HANDLE_VALUE) return false;
    for (DWORD i = 0; SetupDiEnumDeviceInfo(s, i, &d); i++) {
        wchar_t h[1000] = L""; bool es = false;
        if (!SetupDiGetDeviceRegistryPropertyW(s, &d, SPDRP_HARDWAREID, nullptr, (BYTE *)h, sizeof(h) - 4, nullptr)) continue;
        for (wchar_t *p = h; *p; p += wcslen(p) + 1) es |= !_wcsicmp(p, id);
        if (!es) continue;
        ok = true;
        if (reiniciar) {
            SP_PROPCHANGE_PARAMS c = {}; SP_DEVINSTALL_PARAMS_W q = { sizeof(q) };
            c.ClassInstallHeader.cbSize = sizeof(c.ClassInstallHeader); c.ClassInstallHeader.InstallFunction = DIF_PROPERTYCHANGE; c.StateChange = DICS_PROPCHANGE; c.Scope = DICS_FLAG_CONFIGSPECIFIC;
            ok = SetupDiSetClassInstallParamsW(s, &d, &c.ClassInstallHeader, sizeof(c)) && SetupDiCallClassInstaller(DIF_PROPERTYCHANGE, s, &d);
            if (!ok) Di("  no se puede reiniciar %ls: error %u", id, (unsigned)GetLastError());
            if (SetupDiGetDeviceInstallParamsW(s, &d, &q) && (q.Flags & (DI_NEEDREBOOT | DI_NEEDRESTART))) { Di("  %ls esta en uso: Windows pide reiniciar", id); ok = false; }
        }
        if (problema) *problema = 0;
        break;
    }
    SetupDiDestroyDeviceInfoList(s);
    return ok;
}

static std::wstring Reg(const std::wstring &k, const wchar_t *n) { wchar_t b[1000]; DWORD t = sizeof(b); return RegGetValueW(HKEY_LOCAL_MACHINE, k.c_str(), n, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, b, &t) ? L"" : b; }
static bool RegPon(const std::wstring &k, const wchar_t *n, const std::wstring &v) { return !RegSetKeyValueW(HKEY_LOCAL_MACHINE, k.c_str(), n, REG_EXPAND_SZ, v.c_str(), (DWORD)(v.size() + 1) * 2); }

static bool Cambia(const wchar_t *serv, const wchar_t *id)
{
    const std::wstring k = std::wstring(L"SYSTEM\\CurrentControlSet\\Services\\") + serv, p = k + L"\\Parameters"; wchar_t dir[MAX_PATH]; WIN32_FIND_DATAW w;
    std::wstring bueno = Reg(p, L"Bueno"), img = Reg(k, L"ImagePath");
    if (!Dispositivo(id, false, nullptr) || img.empty()) { Di("  falta %ls: no esta instalado en esta tablet", serv); return false; }
    if (bueno.empty()) bueno = img;                     // si quedo de un intento cortado, ese es el de verdad
    GetWindowsDirectoryW(dir, MAX_PATH - 80); wcscat(dir, L"\\T500Prueba"); CreateDirectoryW(dir, nullptr);
    const std::wstring base = std::wstring(dir) + L"\\";
    HANDLE f = FindFirstFileW((base + serv + L"-*.sys").c_str(), &w);
    if (f != INVALID_HANDLE_VALUE) { do DeleteFileW((base + w.cFileName).c_str()); while (FindNextFileW(f, &w)); FindClose(f); }
    const std::wstring sys = base + serv + L"-" + std::to_wstring(GetTickCount64()) + L".sys";
    if (!CopyFileW((std::wstring(serv) + L".sys").c_str(), sys.c_str(), FALSE)) { Di("  no se puede copiar %ls.sys: %u", serv, (unsigned)GetLastError()); return false; }
    if (!RegPon(p, L"Bueno", bueno) || !RegPon(k, L"ImagePath", L"\\??\\" + sys)) { Di("  no se puede escribir en el registro"); RegPon(k, L"ImagePath", bueno); return false; }
    const bool ok = Dispositivo(id, true, nullptr);
    Sleep(1500);
    if (!Reg(p, L"Bueno").empty()) {                    // no ha llegado a cargarse: dejarlo todo como estaba
        RegPon(k, L"ImagePath", bueno); RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, p.c_str(), L"Bueno");
        Di("  %ls de prueba no se ha cargado", serv);
        return false;
    }
    return ok;
}

static std::string Lee(const std::wstring &n)
{
    std::string s; char b[65536]; size_t k; FILE *f = _wfopen(n.c_str(), L"rb");
    if (f) { while ((k = fread(b, 1, sizeof(b), f)) > 0) s.append(b, k); fclose(f); }
    return s;
}

// Los cargados son los de esta carpeta?  Al cargar se borran las copias viejas: la que no se puede borrar es la que esta en uso.
static bool Mismos()
{
    wchar_t d[MAX_PATH]; GetWindowsDirectoryW(d, MAX_PATH - 80); wcscat(d, L"\\T500Prueba\\");
    for (auto s : { L"T500Venus", L"T500Display" }) {
        const std::string mio = Lee(std::wstring(s) + L".sys"); bool hay = false; WIN32_FIND_DATAW w;
        HANDLE f = FindFirstFileW((std::wstring(d) + s + L"-*.sys").c_str(), &w);
        if (f != INVALID_HANDLE_VALUE) { do hay |= !mio.empty() && Lee(std::wstring(d) + w.cFileName) == mio; while (FindNextFileW(f, &w)); FindClose(f); }
        if (!hay) return false;
    }
    return true;
}

static bool Estado(VIDEO_ESTADO *e, DWORD *err = nullptr) { Venus v; const DWORD x = v.Estado(e); if (err) *err = x; return !x; }
static void DiEstado(const VIDEO_ESTADO &e) { Di("  escritorio %ux%u, giro %u; rotador %u a %u MHz (1 escritorio, 2 video, 4 avisa), fallos %u", e.EscAncho, e.EscAlto, e.Giro, e.Rotador, e.RotMhz, e.RotFallos); }

static int Cargar()
{
    VIDEO_ESTADO e; DWORD err = 0;
    if (Estado(&e) && Mismos()) { puts("Los drivers de prueba ya estan cargados."); return 0; }
    SYSTEMTIME t; GetLocalTime(&t);
    Di("==== %02d/%02d %02d:%02d cargar los drivers de prueba", t.wDay, t.wMonth, t.wHour, t.wMinute);
    for (; GetTickCount64() < 90000; Sleep(1000)) printf("\rRecien encendida: espero %u s  ", (unsigned)((90000 - GetTickCount64()) / 1000));
    puts("La pantalla parpadeara un par de veces.");
    wchar_t w[MAX_PATH]; GetWindowsDirectoryW(w, MAX_PATH - 30); wcscat(w, L"\\T500Display.log");
    { WIN32_FILE_ATTRIBUTE_DATA a; if (GetFileAttributesExW(w, GetFileExInfoStandard, &a) && a.nFileSizeLow > 300000) DeleteFileW(w); }
    if (!Cambia(L"T500Venus", L"ROOT\\T500Venus") || !Cambia(L"T500Display", L"ACPI\\SMTA0007")) { Di("NO SE HAN CARGADO.  Al reiniciar vuelve todo a lo de siempre."); return 1; }
    for (int i = 0; i < 60 && !Estado(&e, &err); i++) { if (i == 5) InvalidateRect(nullptr, nullptr, TRUE); Sleep(250); }
    if (!Estado(&e, &err)) { Di("NO CONTESTAN (error %u).  Al reiniciar vuelve todo a lo de siempre.", (unsigned)err); return 1; }
    for (int i = 0; i < 20 && !e.Lista; i++) { InvalidateRect(nullptr, nullptr, TRUE); Sleep(250); Estado(&e); }
    Di("Cargados."); DiEstado(e);
    return 0;
}

// ---- la imagen de prueba ----
struct Nv12 { UINT an, al, paso; std::vector<BYTE> v; BYTE *p() { return (BYTE *)(((uintptr_t)v.data() + 63) & ~(uintptr_t)63); } ULONG tam() const { return paso * al * 3 / 2; } };

static Nv12 Dibuja(const wchar_t *texto)
{
    const int W = 1920, H = 1080; Nv12 r; std::vector<UINT32> s((size_t)W * H);
    Bitmap b(W, H, W * 4, PixelFormat32bppRGB, (BYTE *)s.data());
    {
        Graphics g(&b); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        static const Color c[8] = { Color(255, 255, 255), Color(255, 255, 0), Color(0, 255, 255), Color(0, 255, 0), Color(255, 0, 255), Color(255, 0, 0), Color(0, 0, 255), Color(0, 0, 0) };
        static const wchar_t *const n[8] = { L"BLANCO", L"AMARILLO", L"CELESTE", L"VERDE", L"ROSA", L"ROJO", L"AZUL", L"NEGRO" };
        Font f(L"Segoe UI", 34, FontStyleBold, UnitPixel), fg(L"Segoe UI", 64, FontStyleBold, UnitPixel); StringFormat m; m.SetAlignment(StringAlignmentCenter); m.SetLineAlignment(StringAlignmentCenter);
        SolidBrush gris(Color(60, 60, 66)), bl(Color(255, 255, 255)), ne(Color(0, 0, 0)); g.FillRectangle(&gris, 0, 0, W, H);
        for (int i = 0; i < 8; i++) { SolidBrush q(c[i]); g.FillRectangle(&q, 240 * i, 150, 240, 300); g.DrawString(n[i], -1, &f, RectF(240.f * i, 370, 240, 60), &m, i == 7 || i == 6 || i == 5 ? &bl : &ne); }
        for (int x = 0; x < W; x += 4) { const BYTE k = (BYTE)(x * 255 / W); SolidBrush q(Color(k, k, k)); g.FillRectangle(&q, x, 470, 4, 60); }
        g.DrawString(texto, -1, &fg, RectF(300, 560, 1320, 180), &m, &bl);
        Pen p(Color(255, 255, 255), 5), rj(Color(255, 60, 60), 6); g.DrawEllipse(&p, 810, 760, 300, 300); g.DrawRectangle(&rj, 3, 3, W - 7, H - 7);
        g.DrawString(L"redondo", -1, &f, RectF(810, 860, 300, 100), &m, &bl);
        static const wchar_t *const q[4] = { L"1 arriba izq.", L"2 arriba dcha.", L"3 abajo izq.", L"4 abajo dcha." };
        for (int i = 0; i < 4; i++) g.DrawString(q[i], -1, &fg, RectF(i & 1 ? W - 560.f : 20.f, i & 2 ? H - 130.f : 20.f, 540, 110), &m, &bl);
        for (int i = 0; i < 200; i++) if (i & 1) { g.FillRectangle(&bl, 320 + i, 800, 1, 200); g.FillRectangle(&bl, 1300, 800 + i, 200, 1); }      // rayas de un punto
    }
    r.an = W; r.al = H; r.paso = 1920; r.v.assign(r.tam() + 64, 0);
    BYTE *y = r.p(), *uv = y + r.paso * H;
    auto T = [](double v) { return (BYTE)std::max(0.0, std::min(255.0, v + .5)); };
    for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) { const UINT32 k = s[(size_t)W * j + i]; y[r.paso * j + i] = T(16 + ((k >> 16 & 255) * .2126 + (k >> 8 & 255) * .7152 + (k & 255) * .0722) * 219 / 255); }
    for (int j = 0; j < H; j += 2) for (int i = 0; i < W; i += 2) {
        double R = 0, G = 0, B = 0; for (int q = 0; q < 4; q++) { const UINT32 k = s[(size_t)W * (j + (q >> 1)) + i + (q & 1)]; R += k >> 16 & 255; G += k >> 8 & 255; B += k & 255; }
        const double Y = (R * .2126 + G * .7152 + B * .0722) / 4; uv[r.paso * (j / 2) + i] = T(128 + (B / 4 - Y) / 1.8556 * 224 / 255); uv[r.paso * (j / 2) + i + 1] = T(128 + (R / 4 - Y) / 1.5748 * 224 / 255);
    }
    return r;
}

static VIDEO_MOSTRAR Orden(const Nv12 &i, double parte)        // centrada, ocupando esa parte de la pantalla
{
    const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN); VIDEO_MOSTRAR m = {};
    double w = sw, h = w * i.al / i.an; if (h > sh) { h = sh; w = h * i.an / i.al; }
    m.Version = T500VIDEO_VERSION; m.Flags = VID_SOLO; m.Ancho = i.an; m.Alto = i.al; m.Paso = i.paso;
    m.An = (LONG)(w * parte); m.Al = (LONG)(h * parte); m.X = (sw - m.An) / 2; m.Y = (sh - m.Al) / 2;
    return m;
}

static bool Fija(const wchar_t *texto, ULONG flags, int seg)
{
    Nv12 i = Dibuja(texto); Venus v; VIDEO_MOSTRAR m = Orden(i, 1); VIDEO_ESTADO e = {}; DWORD r;
    m.Flags |= flags;
    r = v.Mostrar(m, i.p(), i.tam());
    if (r) { Di("  no se puede ensenar: error %u", (unsigned)r); return false; }
    for (int k = 0; k < seg * 4; k++) { Sleep(250); v.Estado(&e); }
    Di("  imagen entera %d s: girada en %u us; sin datos %u veces", seg, (unsigned)e.UsGiro, (unsigned)e.Cortes);
    ULONG c0 = e.Cortes;                                // cambiando de tamano y de sitio
    for (int k = 0; k < 300; k++) {
        VIDEO_MOSTRAR q = Orden(i, .65 + .35 * cos(k * .05)); q.Flags |= flags; q.X += (LONG)(sin(k * .03) * 300); q.Y += (LONG)(sin(k * .041) * 150);
        if ((r = v.Sitio(q)) != 0) { Di("  al moverla: error %u", (unsigned)r); break; }
        Sleep(16);
    }
    v.Estado(&e); Di("  moviendola y cambiandola de tamano: sin datos %u veces", (unsigned)(e.Cortes - c0));
    LARGE_INTEGER f, a, z; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); const ULONG n0 = e.Imagenes, u0 = e.UsTotal, x0 = e.Cortes;
    for (int k = 0; k < 120 && !r; k++) r = v.Mostrar(m, i.p(), i.tam());
    QueryPerformanceCounter(&z); v.Estado(&e);
    if (e.Imagenes > n0) Di("  120 seguidas: %.0f por segundo, %u us en girar cada una, %u la peor; sin datos %u veces", 120.0 * f.QuadPart / (z.QuadPart - a.QuadPart), (unsigned)((e.UsTotal - u0) / (e.Imagenes - n0)), (unsigned)e.UsGiroPeor, (unsigned)(e.Cortes - x0));
    r = v.Quitar();
    Di("  vuelta al escritorio: %s", r ? "NO" : "bien");
    return !r;
}

// ---- el escritorio por el rotador ----
static const wchar_t *g_titulo = L""; static int g_paso;
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT) {
        PAINTSTRUCT p; HDC d = BeginPaint(h, &p); RECT c; GetClientRect(h, &c);
        HDC q = CreateCompatibleDC(d); HBITMAP b = CreateCompatibleBitmap(d, c.right, c.bottom); HGDIOBJ o = SelectObject(q, b);
        HBRUSH f = CreateSolidBrush(RGB(245, 245, 248)); FillRect(q, &c, f); DeleteObject(f);
        for (int i = 0; i < 12; i++) { RECT r = { (g_paso * (4 + i) + i * 90) % (c.right + 100) - 100, 110 + i * 40, 0, 140 + i * 40 }; r.right = r.left + 90; HBRUSH k = CreateSolidBrush(RGB(40 + i * 17, 200 - i * 13, (i * 60) & 255)); FillRect(q, &r, k); DeleteObject(k); }
        HFONT t = CreateFontW(-34, 0, 0, 0, FW_BOLD, 0, 0, 0, 0, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); HGDIOBJ t0 = SelectObject(q, t); SetBkMode(q, TRANSPARENT); c.top = 20; DrawTextW(q, g_titulo, -1, &c, DT_CENTER); SelectObject(q, t0); DeleteObject(t);
        BitBlt(d, 0, 0, c.right, c.bottom, q, 0, 0, SRCCOPY); SelectObject(q, o); DeleteObject(b); DeleteDC(q); EndPaint(h, &p); return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, m, w, l);
}
static ULONGLONG Cpu() { FILETIME i, k, u; GetSystemTimes(&i, &k, &u); auto q = [](FILETIME f) { return (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime; }; return q(k) + q(u) - q(i); }

static int Rotador()
{
    VIDEO_ESTADO e = {}; HANDLE h; DWORD n, cual = 1; WNDCLASSW c = {};
    static const wchar_t *const nom[3] = { L"1 de 3: gira la CPU (como siempre)", L"2 de 3: la CPU copia y gira el rotador", L"3 de 3: el rotador, directamente" };
    Di("== FASE 2: rotador");
    if (!Estado(&e)) { Di("  los drivers no contestan"); return 1; }
    DiEstado(e);
    if (!(e.Rotador & 1)) { Di("  EL ROTADOR NO HA PASADO SU PRUEBA: el motivo esta en el registro.  Todo sigue con la CPU."); return 1; }
    if (e.Rotador & 2) Fija(L"FASE 2\ngirada por el ROTADOR", 0, 4); else Di("  el rotador no gira bien el video (NV12)");
    h = CreateFileW(L"\\\\.\\T500Venus", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { Di("  no se puede abrir T500Venus: %u", (unsigned)GetLastError()); return 1; }
    c.lpfnWndProc = Proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"T500PruebaRot"; RegisterClassW(&c);
    HWND w = CreateWindowExW(WS_EX_TOPMOST, c.lpszClassName, L"Prueba del rotador", WS_CAPTION | WS_VISIBLE, 100, 60, 1100, 700, nullptr, nullptr, c.hInstance, nullptr);
    for (DWORD v = 0; v < 6; v++) {                     // dos vueltas, para no fiarse de una sola medida
        DWORD m = v % 3;
        g_titulo = nom[m];
        if (!DeviceIoControl(h, IOCTL_VIDEO_ROTADOR, &m, sizeof(m), nullptr, 0, &n, nullptr)) { Di("  modo %u: error %u", (unsigned)m, (unsigned)GetLastError()); continue; }
        LARGE_INTEGER f, a, z; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); const ULONGLONG k = Cpu(); int cuadros = 0; double s;
        do {
            MSG q; while (PeekMessageW(&q, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&q);
            g_paso++; cuadros++; InvalidateRect(w, nullptr, FALSE); UpdateWindow(w);
            SetWindowPos(w, nullptr, 100 + (int)(80 * sin(g_paso * .03)), 60, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            DwmFlush(); QueryPerformanceCounter(&z); s = (double)(z.QuadPart - a.QuadPart) / f.QuadPart;
        } while (s < 9);
        Estado(&e);
        const double us = e.EscN ? (double)e.EscUs / e.EscN : 1e9;
        Di("  modo %u: %.0f pasos por segundo; %u imagenes, %.0f us cada una, %u la peor, %.2f millones de puntos; CPU %.0f %% de 800; fallos %u", (unsigned)m, cuadros / s, (unsigned)e.EscN, us, (unsigned)e.EscPeor,
           e.EscN ? (double)e.EscMpix / e.EscN : 0, (Cpu() - k) / 1e7 / s * 100, (unsigned)e.RotFallos);
    }
    DestroyWindow(w);
    DeviceIoControl(h, IOCTL_VIDEO_ROTADOR, &cual, sizeof(cual), nullptr, 0, &n, nullptr); CloseHandle(h);
    Di("  se queda el modo %u", (unsigned)cual);
    return 0;
}

// ---- codecs: archivo .t5v = 'T5V1', codec, ancho, alto, imagenes, CRC de todas en NV12; y por paquete: tamano, marca de tiempo (us), datos
static int Codec(const wchar_t *ruta)
{
    const std::string f = Lee(ruta); const BYTE *p = (const BYTE *)f.data(); const ULONG *c = (const ULONG *)p; static const char *const nom[] = { "?", "H.264", "HEVC", "VP9" };
    static ULONG tab[256]; ULONG malas = 0; bool igual = false;
    for (ULONG i = 0; i < 256; i++) { ULONG x = i; for (int k = 0; k < 8; k++) x = x >> 1 ^ (0xEDB88320 & (0 - (x & 1))); tab[i] = x; }
    if (f.size() < 24 || memcmp(p, "T5V1", 4) || c[1] > 3) { Di("  %ls no vale", ruta); return 1; }
    const ULONG an = c[2], al = c[3], tam = an * al * 3 / 2;
    for (int pasada = 0; pasada < 2; pasada++) {            // la primera, velocidad; la segunda, comprobar punto a punto
        Venus v; size_t i = 24; bool fin = false; ULONG n = 0, crc = ~0u; ULONG64 ult = 0; std::vector<BYTE> b, im(tam); LARGE_INTEGER q, a, z; DWORD e = v.Abrir(c[1], an, al); int nada = 0;
        if (e) { Di("  %s: no se abre (error %u)", nom[c[1]], (unsigned)e); return 1; }
        QueryPerformanceFrequency(&q); QueryPerformanceCounter(&a);
        for (;;) {
            while (!fin) {
                VENUS_DATOS d = { 0, VENUS_FIN, 0 };
                if (i + 12 <= f.size()) { d.Flags = 0; memcpy(&d.Tam, p + i, 4); memcpy(&d.Ts, p + i + 4, 8); }
                b.resize(sizeof(d) + d.Tam); memcpy(b.data(), &d, sizeof(d)); if (d.Tam) memcpy(b.data() + sizeof(d), p + i + 12, d.Tam);
                if ((e = v.Datos(b.data(), (ULONG)b.size())) != 0) break;
                if (d.Flags) fin = true; else i += 12 + d.Tam;
            }
            if (e && e != ERROR_BUSY) { Di("  %s: error %u al dar datos, tras %u imagenes", nom[c[1]], (unsigned)e, (unsigned)n); return 1; }
            VENUS_AVISO s; e = v.Esperar(100, &s);
            if (e) { Di("  %s: error %u tras %u imagenes", nom[c[1]], (unsigned)e, (unsigned)n); return 1; }
            if (s.Que == VENUS_ACABADO) break;
            if (s.Que != VENUS_LISTA) { if (++nada > 50) { Di("  %s: Venus no contesta tras %u imagenes", nom[c[1]], (unsigned)n); return 1; } continue; }
            nada = 0;
            if (n && s.Ts <= ult) malas++;
            ult = s.Ts;
            if (pasada) { if (v.Imagen(s.Indice, an, im.data(), tam)) break; for (BYTE k : im) crc = tab[(crc ^ k) & 255] ^ crc >> 8; } else v.Imagen(s.Indice, 0, nullptr, 0);
            n++;
        }
        QueryPerformanceCounter(&z); const double seg = (double)(z.QuadPart - a.QuadPart) / q.QuadPart;
        if (!pasada) Di("  %s %ux%u: %u imagenes de %u en %.2f s = %.0f por segundo", nom[c[1]], (unsigned)an, (unsigned)al, (unsigned)n, (unsigned)c[4], seg, n / seg);
        else igual = ~crc == c[5] && n == c[4] && !malas, Di("  %s: %s (%u imagenes, %08X, %u fuera de orden)", nom[c[1]], ~crc == c[5] && n == c[4] ? "IDENTICAS A LAS DE FFMPEG" : "DISTINTAS DE LAS DE FFMPEG", (unsigned)n, (unsigned)~crc, (unsigned)malas);
    }
    return !igual;
}

static void Juntar()
{
    for (auto n : { L"T500Display.log", L"T500Venus.log" }) {
        wchar_t w[MAX_PATH]; GetWindowsDirectoryW(w, MAX_PATH - 30); wcscat(w, L"\\"); wcscat(w, n);
        FILE *f = _wfopen(w, L"rb"); std::string s; char b[4096]; size_t k;
        if (!f) continue;
        while ((k = fread(b, 1, sizeof(b), f)) > 0) s.append(b, k);
        fclose(f);
        const size_t p = s.rfind("DE PRUEBA"); size_t i = p == std::string::npos ? 0 : s.rfind('\n', p); i = i == std::string::npos ? 0 : i;
        if (s.size() - i > 60000) i = s.size() - 60000;
        s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
        if (FILE *r = _wfopen(L"resultado.txt", L"a")) { fprintf(r, "---- %ls\n%s\n", n, s.c_str() + std::min(i, s.size())); fclose(r); }
    }
}

int wmain(int c, wchar_t **v)
{
    ULONG_PTR g; GdiplusStartupInput gi; const std::wstring q = c > 1 ? v[1] : L""; int r = 0; VIDEO_ESTADO e;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); GdiplusStartup(&g, &gi, nullptr);
    if (q == L"cargar") r = Cargar();
    else if (q == L"volver") { const bool a = Dispositivo(L"ACPI\\SMTA0007", true, nullptr), b = Dispositivo(L"ROOT\\T500Venus", true, nullptr); puts(a && b ? "Otra vez los drivers instalados." : "No se ha podido: reinicia la tablet."); r = !(a && b); }
    else if (q == L"imagen") { Di("== FASE 1: imagen fija, girada por la CPU"); if (Estado(&e)) DiEstado(e); r = !Fija(L"FASE 1\ngirada por la CPU", VID_CPU, 6); }
    else if (q == L"rotador") r = Rotador();
    else if (q == L"anotar" && c > 2) { char b[500]; WideCharToMultiByte(CP_UTF8, 0, v[2], -1, b, 500, nullptr, nullptr); Di("%s", b); }
    else if (q == L"codec" && c > 2) r = Codec(v[2]);
    else if (q == L"juntar") Juntar();
    else puts("prueba cargar | volver | imagen | rotador | anotar texto | juntar");
    return r;
}
