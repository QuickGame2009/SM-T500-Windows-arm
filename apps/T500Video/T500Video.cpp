// T500Video.exe - reproductor de video del SM-T500.  El video va por hardware en su propia capa de la pantalla (common/t500video.h):
// esta ventana solo pinta un color clave donde va, y encima los controles y los subtitulos.
//
//   T500Video.exe [archivo o http(s)://...] [opciones]        T500Video.exe "t500video:abrir?url=...&t=30&pantalla=1"
//     /pantalla  a pantalla completa      /repetir       /t:SEG  empezar ahi      /velocidad:1.5      /sub:archivo.srt
//     /lugar:x,y,ancho,alto  sin marco y en ese sitio (para una extension de navegador)      /cerrar  /pausa  /seguir  /ir:SEG
//     /prueba:SEG  se cierra solo y apunta como ha ido en /registro:archivo      /cpu  que gire la CPU      /sincapa  /sinvenus
//     /mueve  (pruebas) mueve la ventana y saca menus y controles      /registrar  /borrar   "Abrir con" y t500video: en Windows
// Si ya hay una ventana abierta, las ordenes van a ella.
#include "motor.h"
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <timeapi.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }        // con NOMINMAX, gdiplus.h los busca aqui
#include <gdiplus.h>
#include <cstdio>
#include <memory>
using namespace Gdiplus;

static const COLORREF CLAVE = RGB(T500VIDEO_CLAVE >> 16 & 255, T500VIDEO_CLAVE >> 8 & 255, T500VIDEO_CLAVE & 255);
static const wchar_t CLASE[] = L"T500Video";
static const wchar_t *const EXT[] = { L".mp4", L".m4v", L".mov", L".mkv", L".webm", L".avi", L".wmv", L".ts", L".3gp" };

struct Opciones {
    std::wstring abrir, sub, registro; double t = 0, vel = 0, prueba = 0, ir = -1; bool pantalla = false, repetir = false, cerrar = false, pausa = false, seguir = false, cpu = false, sinCapa = false, sinVenus = false, codecs = false, mueve = false, solo = false, mal = false;
    bool lugar = false; int lx = 0, ly = 0, la = 0, ll = 0; wchar_t accion = 0;
};

static Opciones Lee(int n, wchar_t **a)
{
    Opciones o;
    for (int i = 1; i < n; i++) {
        std::wstring s = a[i]; size_t d = s.find(L':'); std::wstring k = s.substr(0, d), x = d == std::wstring::npos ? L"" : s.substr(d + 1);
        if (!_wcsnicmp(s.c_str(), L"t500video:", 10)) {         // viene de una pagina web: solo lo que LeeEnlace deja pasar
            std::string u; for (wchar_t c : s) u += c < 128 ? (char)c : '?';
            Enlace e = LeeEnlace(u); o = Opciones();
            if (!e.vale) o.mal = true; else { o.abrir = Utf8(e.url.data(), e.url.size()); o.t = e.t; o.pantalla = e.pantalla; }
            return o;
        }
        if (s.empty() || s[0] != '/') { o.abrir = s; if (s.find(L"://") == std::wstring::npos && !s.empty()) { wchar_t b[2000]; if (GetFullPathNameW(s.c_str(), 2000, b, nullptr)) o.abrir = b; } }
        else if (k == L"/pantalla") o.pantalla = true;
        else if (k == L"/solo") o.solo = o.pantalla = true;
        else if (k == L"/repetir") o.repetir = true;
        else if (k == L"/t") o.t = _wtof(x.c_str());
        else if (k == L"/velocidad") o.vel = _wtof(x.c_str());
        else if (k == L"/sub") o.sub = x;
        else if (k == L"/lugar") o.lugar = swscanf(x.c_str(), L"%d,%d,%d,%d", &o.lx, &o.ly, &o.la, &o.ll) == 4 && o.la > 60 && o.ll > 40;
        else if (k == L"/cerrar") o.cerrar = true; else if (k == L"/pausa") o.pausa = true; else if (k == L"/seguir") o.seguir = true;
        else if (k == L"/ir") o.ir = _wtof(x.c_str());
        else if (k == L"/prueba") o.prueba = _wtof(x.c_str()); else if (k == L"/registro") o.registro = x;
        else if (k == L"/cpu") o.cpu = true; else if (k == L"/sincapa") o.sinCapa = true; else if (k == L"/sinvenus") o.sinVenus = true; else if (k == L"/codecs") o.codecs = true; else if (k == L"/mueve") o.mueve = true;
        else if (k == L"/registrar") o.accion = 'r'; else if (k == L"/borrar") o.accion = 'b';
    }
    return o;
}

// ---- "Abrir con" y t500video: ----
static void Clave(const std::wstring &k, const wchar_t *n, const std::wstring &v) { RegSetKeyValueW(HKEY_LOCAL_MACHINE, (L"SOFTWARE\\Classes\\" + k).c_str(), n, REG_SZ, v.c_str(), (DWORD)(v.size() + 1) * 2); }
static int Registrar(bool si)
{
    wchar_t yo[MAX_PATH]; GetModuleFileNameW(nullptr, yo, MAX_PATH);
    const std::wstring q = L"\"" + std::wstring(yo) + L"\" \"%1\"";
    if (si) {
        Clave(L"Applications\\T500Video.exe", L"FriendlyAppName", L"T500 Video (hardware)");
        Clave(L"Applications\\T500Video.exe\\shell\\open\\command", nullptr, q);
        Clave(L"T500Video.Video", nullptr, L"Video"); Clave(L"T500Video.Video", L"FriendlyTypeName", L"Video");
        Clave(L"T500Video.Video\\DefaultIcon", nullptr, std::wstring(yo) + L",0");
        Clave(L"T500Video.Video\\shell\\open\\command", nullptr, q);
        for (auto e : EXT) { Clave(L"Applications\\T500Video.exe\\SupportedTypes", e, L""); Clave(std::wstring(e) + L"\\OpenWithProgids", L"T500Video.Video", L""); }
        Clave(L"t500video", nullptr, L"URL:T500 Video"); Clave(L"t500video", L"URL Protocol", L"");
        Clave(L"t500video\\shell\\open\\command", nullptr, q);
    } else {
        for (auto e : EXT) RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, (std::wstring(L"SOFTWARE\\Classes\\") + e + L"\\OpenWithProgids").c_str(), L"T500Video.Video");
        for (auto k : { L"Applications\\T500Video.exe", L"T500Video.Video", L"t500video" }) RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"SOFTWARE\\Classes\\") + k).c_str());
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return 0;
}

// ---- la ventana ----
enum Boton { B_NADA, B_ABRIR, B_PAUSA, B_LINEA, B_ATRAS, B_ALANTE, B_VOL, B_VEL, B_SUB, B_REP, B_PANT };
struct Zona { Boton b; RECT r; };

static HWND g_w; static Motor g_m; static Opciones g_o; static Motor::Vista g_v;
static std::vector<Zona> g_z; static std::vector<Sub> g_sub; static std::wstring g_subTxt, g_subRuta; static bool g_subSi = true;
static bool g_barra = true, g_pant, g_arrastra, g_menu, g_mudo; static double g_vistaBarra, g_vol = 1, g_linea = -1, g_aviso; static std::wstring g_avisoTxt;
static WINDOWPLACEMENT g_antes = { sizeof(g_antes) }; static LONG g_estilo; static ULONG g_tamVisto; static POINT g_raton;
static double g_finPrueba, g_iniPrueba, g_ultLin; static std::vector<std::string> g_lineas; static ULONG g_vistas0, g_perd0; static ULONGLONG g_cpu0; static int g_ms;

static float Esc() { return GetDpiForWindow(g_w) / 96.f; }
static bool Dentro(const RECT &r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

static RECT RVideo()                                    // en la ventana, con su forma
{
    RECT c; GetClientRect(g_w, &c);
    const int w = c.right, h = c.bottom; const double a = g_v.aspecto > 0 ? g_v.aspecto : 16.0 / 9;
    int x = w, y = (int)(w / a + .5);
    if (y > h) { y = h; x = (int)(h * a + .5); }
    return { (w - x) / 2, (h - y) / 2, (w - x) / 2 + x, (h - y) / 2 + y };
}

static bool ConBarra() { return g_barra || !g_v.abierto || g_v.pausa; }

static void DiSitio()
{
    RECT r = RVideo(), c; POINT p = { 0, 0 }; MONITORINFO mi = { sizeof(mi) };
    ClientToScreen(g_w, &p); GetClientRect(g_w, &c);
    OffsetRect(&r, p.x, p.y); OffsetRect(&c, p.x, p.y);
    GetMonitorInfoW(MonitorFromWindow(g_w, MONITOR_DEFAULTTONEAREST), &mi);
    // sin escritorio solo si de verdad no hay nada que ver encima
    const bool solo = g_o.solo || (g_pant && EqualRect(&c, &mi.rcMonitor) && GetForegroundWindow() == g_w && !ConBarra() && g_subTxt.empty() && !g_menu && Ahora() > g_aviso);
    g_m.Sitio(r, IsWindowVisible(g_w) && !IsIconic(g_w), solo);
}

static void Avisa(const std::wstring &t) { g_avisoTxt = t; g_aviso = Ahora() + 1.5; InvalidateRect(g_w, nullptr, FALSE); }
static void Despierta() { g_vistaBarra = Ahora(); if (!g_barra) { g_barra = true; InvalidateRect(g_w, nullptr, FALSE); DiSitio(); } }
static std::wstring Reloj(double t) { wchar_t b[40]; int s = (int)std::max(0.0, t); if (s >= 3600) swprintf(b, 40, L"%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else swprintf(b, 40, L"%d:%02d", s / 60, s % 60); return b; }

static void PonSub(const std::wstring &ruta)
{
    FILE *f = _wfopen(ruta.c_str(), L"rb"); std::vector<char> d; char b[4096]; size_t n;
    if (!f) return;
    while ((n = fread(b, 1, sizeof(b), f)) > 0 && d.size() < 20000000) d.insert(d.end(), b, b + n);
    fclose(f);
    g_sub = LeeSrt(Texto(d)); g_subRuta = ruta; g_subSi = true;
}

static void Abre(const std::wstring &ruta, double t = 0)
{
    g_sub.clear(); g_subTxt.clear(); g_subRuta.clear();
    if (ruta.find(L"://") == std::wstring::npos) {      // pelicula.srt o pelicula.es.srt al lado
        const size_t p = ruta.find_last_of(L'.'), b = ruta.find_last_of(L"\\/"); const std::wstring base = ruta.substr(0, p);
        PonSub(base + L".srt");
        if (g_sub.empty()) { WIN32_FIND_DATAW w; HANDLE h = FindFirstFileW((base + L".*.srt").c_str(), &w); if (h != INVALID_HANDLE_VALUE) { PonSub((b == std::wstring::npos ? L"" : ruta.substr(0, b + 1)) + w.cFileName); FindClose(h); } }
    }
    g_m.Manda(Orden::Abrir, t, ruta);
    Despierta();
}

static std::wstring Elige(const wchar_t *titulo, const wchar_t *filtro)
{
    wchar_t b[2000] = L""; OPENFILENAMEW o = { sizeof(o) };
    o.hwndOwner = g_w; o.lpstrFilter = filtro; o.lpstrFile = b; o.nMaxFile = 2000; o.lpstrTitle = titulo; o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    g_menu = true; DiSitio();
    const bool si = GetOpenFileNameW(&o);
    g_menu = false; Despierta();
    return si ? b : L"";
}

static void Pantalla(bool si)
{
    if (si == g_pant) return;
    g_pant = si;
    if (si) {
        MONITORINFO mi = { sizeof(mi) };
        g_estilo = GetWindowLongW(g_w, GWL_STYLE); GetWindowPlacement(g_w, &g_antes);
        GetMonitorInfoW(MonitorFromWindow(g_w, MONITOR_DEFAULTTONEAREST), &mi);
        SetWindowLongW(g_w, GWL_STYLE, (g_estilo & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
        SetWindowPos(g_w, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
    } else {
        SetWindowLongW(g_w, GWL_STYLE, g_estilo); SetWindowPlacement(g_w, &g_antes);
        SetWindowPos(g_w, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    Despierta(); DiSitio();
}

static void Menu(Boton b, const RECT &r)
{
    static const double vel[] = { 0.5, 0.75, 1, 1.25, 1.5, 1.75, 2 }; HMENU m = CreatePopupMenu(); POINT p = { r.left, r.top }; wchar_t t[40]; int k;
    if (b == B_VEL) for (int i = 0; i < 7; i++) { if (vel[i] == 1) wcscpy(t, L"Normal"); else swprintf(t, 40, L"%gx", vel[i]); AppendMenuW(m, MF_STRING | (g_v.vel == vel[i] ? MF_CHECKED : 0), 100 + i, t); }
    else {
        AppendMenuW(m, MF_STRING | (g_sub.empty() ? MF_GRAYED : 0) | (g_subSi && !g_sub.empty() ? MF_CHECKED : 0), 1, L"Mostrar subt\u00edtulos");
        AppendMenuW(m, MF_STRING, 2, L"Elegir archivo .srt...");
    }
    ClientToScreen(g_w, &p);
    g_menu = true; DiSitio();
    k = TrackPopupMenu(m, TPM_RETURNCMD | TPM_BOTTOMALIGN | TPM_NONOTIFY, p.x, p.y, 0, g_w, nullptr);
    g_menu = false; DestroyMenu(m); Despierta();
    if (k >= 100) g_m.Manda(Orden::Velocidad, vel[k - 100]);
    if (k == 1) { g_subSi = !g_subSi; InvalidateRect(g_w, nullptr, FALSE); }
    if (k == 2) { std::wstring f = Elige(L"Subt\u00edtulos", L"Subt\u00edtulos (*.srt)\0*.srt\0Todos\0*.*\0"); if (!f.empty()) { PonSub(f); if (g_sub.empty()) Avisa(L"Ese archivo no tiene subt\u00edtulos .srt"); } }
}

static void Vol(double v) { g_vol = std::max(0.0, std::min(1.0, v)); g_mudo = false; g_m.Volumen((float)(g_vol * g_vol)); wchar_t b[40]; swprintf(b, 40, L"Volumen %d %%", (int)(g_vol * 100 + .5)); Avisa(b); }
static void Salta(double s) { if (g_v.abierto) { g_v.pos = std::max(0.0, std::min(g_v.dur, g_v.pos + s)); g_m.Manda(Orden::Ir, g_v.pos); Avisa((s > 0 ? L"+" : L"") + std::to_wstring((int)s) + L" s"); } }
static void Pausa() { if (g_v.abierto) { g_m.Manda(Orden::Pausa, !g_v.pausa); g_v.pausa = !g_v.pausa; Despierta(); InvalidateRect(g_w, nullptr, FALSE); } }

static void Hace(Boton b, const RECT &r, int x)
{
    switch (b) {
    case B_ABRIR: { std::wstring f = Elige(L"Abrir v\u00eddeo", L"V\u00eddeos\0*.mp4;*.m4v;*.mov;*.mkv;*.webm;*.avi;*.wmv;*.ts;*.3gp\0Todos\0*.*\0"); if (!f.empty()) Abre(f); break; }
    case B_PAUSA: Pausa(); break;
    case B_ATRAS: Salta(-10); break;
    case B_ALANTE: Salta(10); break;
    case B_VOL: Vol((x - r.left - (r.right - r.left) * .25) / ((r.right - r.left) * .72)); break;
    case B_VEL: case B_SUB: Menu(b, r); break;
    case B_REP: g_m.Manda(Orden::Repetir, !g_v.repetir); Avisa(g_v.repetir ? L"Repetir: no" : L"Repetir: s\u00ed"); break;
    case B_PANT: Pantalla(!g_pant); break;
    default: break;
    }
}

static void Letras(Graphics &g, const std::wstring &t, float tam, const RectF &r, Color c, const wchar_t *fuente = L"Segoe UI", StringAlignment al = StringAlignmentCenter)
{
    FontFamily q(fuente); Font f(q.IsAvailable() ? &q : FontFamily::GenericSansSerif(), tam, FontStyleRegular, UnitPixel); StringFormat s; SolidBrush b(c);
    s.SetAlignment(al); s.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(t.c_str(), -1, &f, r, &s, &b);
}

static void Borde(Graphics &g, const std::wstring &t, float tam, const RectF &r, StringAlignment v)      // subtitulos: blanco con borde negro
{
    FontFamily f(L"Segoe UI"); StringFormat s; GraphicsPath p; Pen n(Color(255, 0, 0, 0), tam / 6); SolidBrush b(Color(255, 255, 255, 255));
    s.SetAlignment(StringAlignmentCenter); s.SetLineAlignment(v);
    p.AddString(t.c_str(), -1, f.IsAvailable() ? &f : FontFamily::GenericSansSerif(), FontStyleBold, tam, r, &s);
    n.SetLineJoin(LineJoinRound); g.DrawPath(&n, &p); g.FillPath(&b, &p);
}

static RECT RBarra() { RECT c; GetClientRect(g_w, &c); c.top = std::max<LONG>(0, c.bottom - (LONG)(92 * Esc())); return c; }

static void Barra(Graphics &g, const RECT &r)
{
    const float e = Esc(), w = (float)(r.right - r.left), y0 = (float)r.top; SolidBrush fondo(Color(255, 28, 28, 32)), gris(Color(255, 90, 90, 98)), azul(Color(255, 90, 170, 255)), blanco(Color(255, 255, 255, 255));
    const Color ct(255, 235, 235, 240), apag(255, 120, 120, 128); const wchar_t *ico = L"Segoe MDL2 Assets";
    g_z.clear();
    g.FillRectangle(&fondo, 0.f, y0, w, (float)(r.bottom - r.top));
    // linea de tiempo
    const double pos = g_linea >= 0 ? g_linea : g_v.pos, fr = g_v.dur > 0 ? std::max(0.0, std::min(1.0, pos / g_v.dur)) : 0; const float lx = 74 * e, lw = std::max(10.f, w - 148 * e), ly = y0 + 22 * e;
    Letras(g, Reloj(pos), 14 * e, RectF(0, y0 + 8 * e, lx, 28 * e), ct); Letras(g, Reloj(g_v.dur), 14 * e, RectF(w - lx, y0 + 8 * e, lx, 28 * e), ct);
    g.FillRectangle(&gris, lx, ly - 2 * e, lw, 4 * e); g.FillRectangle(&azul, lx, ly - 2 * e, (float)(lw * fr), 4 * e); g.FillEllipse(&blanco, (float)(lx + lw * fr - 8 * e), ly - 8 * e, 16 * e, 16 * e);
    g_z.push_back({ B_LINEA, { (LONG)(lx - 10 * e), r.top, (LONG)(lx + lw + 10 * e), (LONG)(y0 + 42 * e) } });
    // botones
    float x = 8 * e; const float by = y0 + 42 * e, bh = 46 * e, bw = std::min(54 * e, (w - 20 * e) / 8);
    auto Boton_ = [&](Boton b, const wchar_t *t, float an, Color c, bool letra = false) { Letras(g, t, (letra ? 16 : 20) * e, RectF(x, by, an, bh), c, letra ? L"Segoe UI" : ico); g_z.push_back({ b, { (LONG)x, (LONG)by, (LONG)(x + an), (LONG)(by + bh) } }); x += an; };
    Boton_(B_PAUSA, g_v.pausa || !g_v.abierto ? L"\uE768" : L"\uE769", bw, ct);
    Boton_(B_ATRAS, L"\u221210", bw, ct, true);
    Boton_(B_ALANTE, L"+10", bw, ct, true);
    Boton_(B_ABRIR, L"\uE8E5", bw, ct);
    if (w > 8 * bw + 140 * e) {
        const float an = 118 * e, vx = x + an * .25f, vw = an * .72f; const double vv = g_mudo ? 0 : g_vol;
        Letras(g, vv > 0 ? L"\uE767" : L"\uE74F", 18 * e, RectF(x, by, an * .25f, bh), ct, ico);
        g.FillRectangle(&gris, vx, by + bh / 2 - 2 * e, vw, 4 * e); g.FillRectangle(&azul, vx, by + bh / 2 - 2 * e, (float)(vw * vv), 4 * e); g.FillEllipse(&blanco, (float)(vx + vw * vv - 6 * e), by + bh / 2 - 6 * e, 12 * e, 12 * e);
        g_z.push_back({ B_VOL, { (LONG)x, (LONG)by, (LONG)(x + an), (LONG)(by + bh) } });
        x += an;
    }
    x = w - 4 * bw - 8 * e;
    wchar_t t[20]; swprintf(t, 20, L"%gx", g_v.vel);
    Boton_(B_VEL, t, bw, g_v.vel == 1 ? ct : Color(255, 90, 170, 255), true);
    Boton_(B_SUB, L"\uE7F0", bw, g_sub.empty() || !g_subSi ? apag : ct);
    Boton_(B_REP, L"\uE8EE", bw, g_v.repetir ? Color(255, 90, 170, 255) : apag);
    Boton_(B_PANT, g_pant ? L"\uE73F" : L"\uE740", bw, ct);
}

static void Pinta(HDC dc, const RECT &sucio)
{
    RECT c; GetClientRect(g_w, &c);
    const int w = sucio.right - sucio.left, h = sucio.bottom - sucio.top;
    if (w <= 0 || h <= 0) return;
    BITMAPINFO bi = {}; void *p; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    HDC m = CreateCompatibleDC(dc); HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &p, nullptr, 0); HGDIOBJ antes = SelectObject(m, b);
    std::fill((uint32_t *)p, (uint32_t *)p + (size_t)w * h, g_v.abierto ? T500VIDEO_CLAVE : 0x101014u);
    SetViewportOrgEx(m, -sucio.left, -sucio.top, nullptr);
    g_m.ConDib([&](std::vector<uint32_t> &d, int an, int al) {
        if (!an || !g_v.abierto) return;
        BITMAPINFO q = bi; q.bmiHeader.biWidth = an; q.bmiHeader.biHeight = -al; RECT r = RVideo();
        FillRect(m, &c, (HBRUSH)GetStockObject(BLACK_BRUSH));
        StretchDIBits(m, r.left, r.top, r.right - r.left, r.bottom - r.top, 0, 0, an, al, d.data(), &q, DIB_RGB_COLORS, SRCCOPY);
    });
    {
        Graphics g(m); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        const float e = Esc(); const bool bar = ConBarra(); const RECT rb = RBarra(); const float abajo = (float)(bar ? rb.top : c.bottom);
        if (!g_v.error.empty()) Letras(g, g_v.error, 18 * e, RectF(0, 0, (float)c.right, abajo), Color(255, 255, 190, 120));
        else if (!g_v.abierto) Letras(g, L"Abre un v\u00eddeo con la carpeta de abajo\no su\u00e9ltalo aqu\u00ed", 20 * e, RectF(0, 0, (float)c.right, abajo), Color(255, 180, 180, 190));
        if (!g_subTxt.empty()) { const float t = std::max(16 * e, c.bottom * .055f); Borde(g, g_subTxt, t, RectF(c.right * .04f, 0, c.right * .92f, abajo - t * .5f), StringAlignmentFar); }
        if (Ahora() < g_aviso) Borde(g, g_avisoTxt, 24 * e, RectF(0, 16 * e, (float)c.right, 60 * e), StringAlignmentNear);
        if (bar) Barra(g, rb); else g_z.clear();
    }
    BitBlt(dc, sucio.left, sucio.top, w, h, m, sucio.left, sucio.top, SRCCOPY);
    SelectObject(m, antes); DeleteObject(b); DeleteDC(m);
}

// ---- pruebas ----
static ULONGLONG CpuTotal()                             // de todo el sistema, en 100 ns
{
    FILETIME i, k, u; GetSystemTimes(&i, &k, &u); auto q = [](FILETIME f) { return (ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime; };
    return q(k) + q(u) - q(i);
}
static void Prueba()
{
    const double t = Ahora(); char b[500]; VIDEO_ESTADO s = {}; Venus x; SYSTEM_INFO si; GetSystemInfo(&si);
    if (!g_finPrueba) {
        if (!g_v.vistas && g_v.error.empty() && t - g_iniPrueba < 15) return;
        g_finPrueba = t + g_o.prueba; g_ultLin = t; g_cpu0 = CpuTotal(); g_vistas0 = g_v.vistas; g_perd0 = g_v.perdidas;
    }
    if (g_o.mueve) {                                    // pasear la ventana y ensenar los controles, para ver el hueco y los tapados
        const double k = t - g_iniPrueba; const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        SetWindowPos(g_w, nullptr, (int)(sw * (.2 + .18 * sin(k * .9))), (int)(sh * (.15 + .1 * cos(k * .7))), (int)(sw * (.55 + .1 * sin(k * .5))), (int)(sh * .62), SWP_NOZORDER | SWP_NOACTIVATE);
        if (fmod(k, 8) < 4) Despierta(); else g_barra = false;
    }
    if (t - g_ultLin >= 1) {
        const ULONGLONG c = CpuTotal(); const DWORD e = x.Estado(&s);
        snprintf(b, sizeof(b), "%5.1f s  %2u img/s, %u perdidas, hueco %3.0f ms, CPU %3.0f %% de %u; %s, %s, sonido %s; estado %u/%u, girar %u us (peor %u), sin datos %u, refrescos %u; err %u %08X %u",
                 g_v.pos, g_v.vistas - g_vistas0, g_v.perdidas - g_perd0, g_v.hueco * 1000, (c - g_cpu0) / 1e7 / (t - g_ultLin) * 100, (unsigned)si.dwNumberOfProcessors * 100, g_v.venus ? "Venus" : "Windows", g_v.capa ? "capa" : "SIN CAPA",
                 g_v.sonido ? "si" : "no", (unsigned)s.Estado, (unsigned)s.Quiere, (unsigned)s.UsGiro, (unsigned)s.UsGiroPeor, (unsigned)s.Cortes, (unsigned)s.Refrescos, (unsigned)g_v.errCapa, (unsigned)g_v.errSonido, (unsigned)e);
        g_lineas.push_back(b); g_vistas0 = g_v.vistas; g_perd0 = g_v.perdidas; g_cpu0 = c; g_ultLin = t; g_m.QuitaHueco();
    }
    if (t < g_finPrueba && g_v.error.empty()) return;
    if (FILE *f = _wfopen(g_o.registro.empty() ? L"T500Video.txt" : g_o.registro.c_str(), L"a")) {
        fprintf(f, "== %s, %ux%u, pantalla %dx%d\n", g_o.solo ? "pantalla completa" : g_o.mueve ? "ventana" : "video", g_v.an, g_v.al, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
        if (!g_v.error.empty()) fprintf(f, "ERROR: %ls\n", g_v.error.c_str());
        for (auto &l : g_lineas) fprintf(f, "%s\n", l.c_str());
        fclose(f);
    }
    DestroyWindow(g_w);
}

static void Aplica(const Opciones &o)                   // lo que llega al abrir o de otra ventana
{
    if (o.cerrar) { PostMessageW(g_w, WM_CLOSE, 0, 0); return; }
    if (o.mal) { Avisa(L"Enlace no v\u00e1lido"); return; }
    if (o.lugar) {
        g_o.lugar = true;
        if (g_pant) Pantalla(false);
        SetWindowLongW(g_w, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN);
        SetWindowPos(g_w, HWND_TOPMOST, o.lx, o.ly, o.la, o.ll, SWP_FRAMECHANGED | SWP_NOACTIVATE);
    }
    if (!o.abrir.empty()) Abre(o.abrir, o.t);
    if (!o.sub.empty()) PonSub(o.sub);
    if (o.vel >= 0.25 && o.vel <= 4) g_m.Manda(Orden::Velocidad, o.vel);
    if (o.repetir) g_m.Manda(Orden::Repetir, 1);
    if (o.ir >= 0) g_m.Manda(Orden::Ir, o.ir);
    if (o.pausa || o.seguir) g_m.Manda(Orden::Pausa, o.pausa);
    if (o.pantalla) Pantalla(true);
}

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    const int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT p; HDC d = BeginPaint(h, &p); Pinta(d, p.rcPaint); EndPaint(h, &p); return 0; }
    case WM_APP: InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_SIZE: InvalidateRect(h, nullptr, FALSE); DiSitio(); return 0;
    case WM_MOVE: case WM_ACTIVATE: DiSitio(); return 0;
    case WM_DISPLAYCHANGE:
        if (g_pant) { MONITORINFO mi = { sizeof(mi) }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi); SetWindowPos(h, nullptr, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOZORDER); }
        if (g_v.pausa) g_m.Manda(Orden::Ir, g_v.pos, L"exacto");        // en pausa: que se gire otra vez la imagen que hay
        InvalidateRect(h, nullptr, FALSE); DiSitio(); return 0;
    case WM_DPICHANGED: { const RECT *r = (const RECT *)l; if (!g_pant) SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_GETMINMAXINFO: { MINMAXINFO *i = (MINMAXINFO *)l; const float e = GetDpiForWindow(h) / 96.f; if (!g_o.lugar) i->ptMinTrackSize = { (LONG)(380 * e), (LONG)(260 * e) }; return 0; }
    case WM_TIMER: {
        const Motor::Vista a = g_v; g_v = g_m.Mirar();
        if (g_v.cambioTam != g_tamVisto || a.abierto != g_v.abierto) { g_tamVisto = g_v.cambioTam; InvalidateRect(h, nullptr, FALSE); SetWindowTextW(h, g_v.nombre.empty() ? L"T500 Video" : (g_v.nombre + L" - T500 Video").c_str()); }
        if (a.pausa != g_v.pausa || a.error != g_v.error || a.repetir != g_v.repetir || a.vel != g_v.vel) { InvalidateRect(h, nullptr, FALSE); if (g_v.acabado) Despierta(); }
        if (a.capa != g_v.capa || (a.vistas < 3 && g_v.vistas)) InvalidateRect(h, nullptr, FALSE);      // el hueco se abre cuando Windows vuelve a pintar
        const std::wstring s = g_subSi && g_v.abierto ? SubEn(g_sub, g_v.pos) : L"";
        if (s != g_subTxt) { g_subTxt = s; InvalidateRect(h, nullptr, FALSE); }
        if (g_avisoTxt.size() && Ahora() >= g_aviso) { g_avisoTxt.clear(); InvalidateRect(h, nullptr, FALSE); }
        if (g_barra && !g_arrastra && !g_menu && !g_v.pausa && g_v.abierto && Ahora() - g_vistaBarra > 3) { g_barra = false; InvalidateRect(h, nullptr, FALSE); if (g_pant) SetCursor(nullptr); }
        if (ConBarra() && (int)a.pos != (int)g_v.pos) { RECT r = RBarra(); r.bottom = r.top + (LONG)(42 * Esc()); InvalidateRect(h, &r, FALSE); }
        static bool despierto; const bool toca = g_v.abierto && !g_v.pausa;
        if (toca != despierto) { despierto = toca; SetThreadExecutionState(ES_CONTINUOUS | (toca ? ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : 0)); }
        DiSitio();
        if (g_o.prueba > 0) Prueba();
        return 0;
    }
    case WM_MOUSEMOVE:
        { POINT p; GetCursorPos(&p); if (p.x != g_raton.x || p.y != g_raton.y) { g_raton = p; Despierta(); } }     // en la pantalla: si lo que se mueve es la ventana, Windows tambien avisa
        if (g_arrastra) for (auto &z : g_z) if (z.b == B_LINEA && g_v.dur > 0) { const double e = Esc(); g_linea = g_v.dur * std::max(0.0, std::min(1.0, (x - z.r.left - 10 * e) / std::max(1.0, z.r.right - z.r.left - 20 * e))); InvalidateRect(h, nullptr, FALSE); }
        return 0;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { SetCursor(g_pant && !ConBarra() ? nullptr : LoadCursorW(nullptr, IDC_ARROW)); return TRUE; } break;
    case WM_LBUTTONDOWN: {
        const bool habia = ConBarra(); Boton b = B_NADA; RECT r = {};
        GetCursorPos(&g_raton);
        for (auto &z : g_z) if (Dentro(z.r, x, y)) { b = z.b; r = z.r; }
        Despierta();
        if (b == B_LINEA) { g_arrastra = true; SetCapture(h); SendMessageW(h, WM_MOUSEMOVE, w, l); }
        else if (b) Hace(b, r, x);
        else if (habia && !g_v.pausa && g_v.abierto) { g_barra = false; InvalidateRect(h, nullptr, FALSE); DiSitio(); }      // tocar fuera los quita
        return 0;
    }
    case WM_LBUTTONUP: if (g_arrastra) { const double a = g_linea; g_arrastra = false; g_linea = -1; ReleaseCapture(); if (a >= 0) { g_m.Manda(Orden::Ir, a); g_v.pos = a; } InvalidateRect(h, nullptr, FALSE); } return 0;     // ReleaseCapture llama a WM_CAPTURECHANGED
    case WM_CAPTURECHANGED: g_arrastra = false; g_linea = -1; return 0;
    case WM_LBUTTONDBLCLK: { for (auto &z : g_z) if (Dentro(z.r, x, y)) { SendMessageW(h, WM_LBUTTONDOWN, w, l); return 0; } if (ConBarra() && y >= RBarra().top) return 0; Pantalla(!g_pant); return 0; }
    case WM_MOUSEWHEEL: Vol(g_vol + (GET_WHEEL_DELTA_WPARAM(w) > 0 ? .05 : -.05)); return 0;
    case WM_KEYDOWN:
        switch (w) {
        case VK_SPACE: case 'K': case VK_MEDIA_PLAY_PAUSE: Pausa(); break;
        case VK_LEFT: Salta(-10); break; case VK_RIGHT: Salta(10); break;
        case VK_UP: Vol(g_vol + .05); break; case VK_DOWN: Vol(g_vol - .05); break;
        case 'M': g_mudo = !g_mudo; g_m.Volumen(g_mudo ? 0.f : (float)(g_vol * g_vol)); Avisa(g_mudo ? L"Sin sonido" : L"Con sonido"); break;
        case 'F': case VK_RETURN: Pantalla(!g_pant); break;
        case VK_ESCAPE: if (g_pant) Pantalla(false); else if (g_o.prueba > 0) g_finPrueba = 1; break;
        case 'S': if (!g_sub.empty()) { g_subSi = !g_subSi; Avisa(g_subSi ? L"Subt\u00edtulos: s\u00ed" : L"Subt\u00edtulos: no"); } break;
        case 'R': Hace(B_REP, {}, 0); break; case 'O': Hace(B_ABRIR, {}, 0); break;
        case VK_HOME: if (g_v.abierto) g_m.Manda(Orden::Ir, 0); break;
        }
        return 0;
    case WM_DROPFILES: { wchar_t b[2000]; if (DragQueryFileW((HDROP)w, 0, b, 2000)) { const size_t n = wcslen(b); if (n > 4 && !_wcsicmp(b + n - 4, L".srt")) PonSub(b); else Abre(b); } DragFinish((HDROP)w); return 0; }
    case WM_COPYDATA: {
        const COPYDATASTRUCT *c = (const COPYDATASTRUCT *)l; int n;
        if (c->dwData != 0x54355631 || c->cbData < 2 || c->cbData % 2 || ((const wchar_t *)c->lpData)[c->cbData / 2 - 1]) return FALSE;
        if (wchar_t **a = CommandLineToArgvW((const wchar_t *)c->lpData, &n)) { const Opciones o = Lee(n, a); LocalFree(a); Aplica(o); if (!o.lugar && !o.cerrar) { if (IsIconic(h)) ShowWindow(h, SW_RESTORE); SetForegroundWindow(h); } }
        return TRUE;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); g_m.Parar(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int)
{
    int n; wchar_t **a = CommandLineToArgvW(GetCommandLineW(), &n);
    g_o = Lee(n, a);
    if (g_o.accion) return Registrar(g_o.accion == 'r');
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (!g_o.prueba) if (HWND w = FindWindowW(CLASE, nullptr)) {
        const wchar_t *c = GetCommandLineW(); COPYDATASTRUCT d = { 0x54355631, (DWORD)(wcslen(c) + 1) * 2, (void *)c }; DWORD_PTR r = 0; DWORD pid;
        std::wstring abs;                               // los archivos, con la carpeta de esta ventana
        if (!g_o.abrir.empty() && n == 2) { abs = L"T500Video.exe \"" + g_o.abrir + L"\""; if (_wcsnicmp(a[1], L"t500video:", 10)) { d.cbData = (DWORD)(abs.size() + 1) * 2; d.lpData = (void *)abs.c_str(); } }
        GetWindowThreadProcessId(w, &pid); AllowSetForegroundWindow(pid);
        if (SendMessageTimeoutW(w, WM_COPYDATA, 0, (LPARAM)&d, SMTO_ABORTIFHUNG, 3000, &r) && r) return 0;
    }
    if (g_o.cerrar) return 0;
    ULONG_PTR gp; GdiplusStartupInput gi; GdiplusStartup(&gp, &gi, nullptr);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); timeBeginPeriod(1);
    WNDCLASSW c = {}; c.style = CS_DBLCLKS; c.lpfnWndProc = Proc; c.hInstance = hi; c.hCursor = LoadCursorW(nullptr, IDC_ARROW); c.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); c.lpszClassName = CLASE;
    RegisterClassW(&c);
    const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    g_w = CreateWindowExW(WS_EX_ACCEPTFILES, CLASE, L"T500 Video", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, sw / 8, sh / 10, sw * 3 / 4, sh * 3 / 4, nullptr, nullptr, hi, nullptr);
    if (!g_w) return 1;
    g_iniPrueba = Ahora(); g_vistaBarra = Ahora();
    g_m.cpuGira = g_o.cpu; g_m.sinCapa = g_o.sinCapa; g_m.sinVenus = g_o.sinVenus; { DWORD t = sizeof(g_m.codecs); if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\T500Video", L"Codecs", RRF_RT_REG_DWORD, nullptr, &g_m.codecs, &t)) g_m.codecs = 0; if (g_o.codecs) g_m.codecs = 3; }
    g_m.Empezar(g_w);
    ShowWindow(g_w, SW_SHOWNORMAL);
    Aplica(g_o);
    SetTimer(g_w, 1, g_o.mueve ? 16 : 100, nullptr);
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    timeEndPeriod(1);
    return 0;
}
