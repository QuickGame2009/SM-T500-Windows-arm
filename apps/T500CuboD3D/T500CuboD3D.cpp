// T500CuboD3D - cubos girando con Direct3D 11 (nivel 10_0), para probar libgallium_d3d10.dll: el Direct3D 10 de Mesa sobre la GPU de la tablet.
// T500CuboD3D [N] [/warp] [/compara] [/tarjeta] [/compartir] [/adreno] [/2d] [/prueba archivo.txt]     sin /warp usa libgallium_d3d10.dll, que tiene que estar al lado; /warp, el de Windows por CPU.
// Se le pasa a Windows como "dibujante por software" (D3D_DRIVER_TYPE_SOFTWARE), asi que no hace falta un driver de pantalla nuevo.
#include <windows.h>
#include <dbghelp.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

static const char HLSL[] =
    "cbuffer C : register(b0) { row_major float4x4 m, r; float4 c; };\n"
    "Texture2D t : register(t0); SamplerState s : register(s0);\n"
    "struct V { float4 p : SV_Position; float3 n : N; float2 u : U; };\n"
    "V vs(float3 p : POSITION, float3 n : NORMAL, float2 u : TEXCOORD) { V o; o.p = mul(float4(p, 1), m); o.n = mul(float4(n, 0), r).xyz; o.u = u; return o; }\n"
    "float4 ps(V i) : SV_Target { float l = .25 + .75 * max(dot(normalize(i.n), normalize(float3(.4, .7, -.6))), 0); return float4(t.Sample(s, i.u).rgb * c.rgb * l, 1); }\n";
struct Cte { float m[16], r[16], c[4]; };
static char g_Sal[MAX_PATH]; static bool g_Fin;
static const bool g_Once = getenv("T500_DDI11") && atoi(getenv("T500_DDI11")) >= 2;       // con nivel 11_0 y shaders 5.0
static const D3D_FEATURE_LEVEL g_Nivel = g_Once ? D3D_FEATURE_LEVEL_11_0 : D3D_FEATURE_LEVEL_10_1;
static const char *Perfil(const char *p) { return !g_Once ? p : *p == 'v' ? "vs_5_0" : *p == 'p' ? "ps_5_0" : "gs_5_0"; }
#define PERFIL(p) Perfil(p)

static void Apunta(const char *f, ...)
{
    char b[600]; va_list a; va_start(a, f); vsnprintf(b, sizeof(b), f, a); va_end(a);
    puts(b);
    if (g_Sal[0]) { if (FILE *q = fopen(g_Sal, "a")) { fprintf(q, "%s\n", b); fclose(q); } }
}
static int Mal(const char *q, HRESULT h) { Apunta("NO SE PUEDE: %s (%08lX)", q, (unsigned long)h); if (!g_Sal[0]) MessageBoxA(nullptr, q, "T500CuboD3D", MB_ICONERROR); return 1; }
static void ApuntaDir(void *d)
{
    const HANDLE y = GetCurrentProcess(); HMODULE m = nullptr; char n[MAX_PATH] = "?"; alignas(SYMBOL_INFO) char b[sizeof(SYMBOL_INFO) + 200] = {}; SYMBOL_INFO *s = (SYMBOL_INFO *)b; s->SizeOfStruct = sizeof(*s); s->MaxNameLen = 199; DWORD64 q = 0; IMAGEHLP_LINE64 l = { sizeof(l) }; DWORD w = 0;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)d, &m); if (m) GetModuleFileNameA(m, n, MAX_PATH);
    const char *f = strrchr(n, '\\'); const bool sy = SymFromAddr(y, (DWORD64)d, &q, s), li = SymGetLineFromAddr64(y, (DWORD64)d, &w, &l);
    Apunta("  %s+%llX %s %s:%lu", f ? f + 1 : n, (unsigned long long)((char *)d - (char *)m), sy ? s->Name : "", li ? l.FileName : "", li ? (unsigned long)l.LineNumber : 0ul);
}
// si algo revienta, apunta por donde iba (con nombres, si estan los .pdb al lado)
static LONG CALLBACK Revienta(EXCEPTION_POINTERS *e)
{
    static bool ya; const DWORD c = e->ExceptionRecord->ExceptionCode;
    if (ya || (c != EXCEPTION_ACCESS_VIOLATION && c != EXCEPTION_BREAKPOINT && c != EXCEPTION_ILLEGAL_INSTRUCTION && c != EXCEPTION_STACK_OVERFLOW && c != 0xC0000409)) return EXCEPTION_CONTINUE_SEARCH;
    ya = true; Apunta("FALLO %08lX", (unsigned long)c);
    void *p[48]; const int k = CaptureStackBackTrace(0, 48, p, nullptr); SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES); SymInitialize(GetCurrentProcess(), ".", TRUE);
    ApuntaDir(e->ExceptionRecord->ExceptionAddress); for (int i = 0; i < k; i++) ApuntaDir(p[i]);
    HMODULE de = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)e->ExceptionRecord->ExceptionAddress, &de)) {     // llamada a donde no hay nada: quien la hacia
        Apunta("  acceso %llu a %llX", (unsigned long long)e->ExceptionRecord->ExceptionInformation[0], (unsigned long long)e->ExceptionRecord->ExceptionInformation[1]);
#if defined(_M_X64) || defined(__x86_64__)
        void **q = (void **)e->ContextRecord->Rsp; Apunta("  llamada vacia desde (cx %llX, dx %llX):", e->ContextRecord->Rcx, e->ContextRecord->Rdx);
#elif defined(_M_IX86) || defined(__i386__)
        void **q = (void **)e->ContextRecord->Esp; Apunta("  llamada vacia desde:");
#else
        void **q = (void **)e->ContextRecord->Sp; Apunta("  llamada vacia desde:"); ApuntaDir((void *)e->ContextRecord->Lr);
#endif
        for (int i = 0, z = 0; i < 400 && z < 30; i++) { HMODULE m; if (q[i] && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)q[i], &m)) { ApuntaDir(q[i]); z++; } }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void Mul(float *r, const float *a, const float *b) { float t[16]; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { t[i * 4 + j] = 0; for (int k = 0; k < 4; k++) t[i * 4 + j] += a[i * 4 + k] * b[k * 4 + j]; } memcpy(r, t, 64); }
static double Hora() { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return (double)c.QuadPart / f.QuadPart; }
static LRESULT CALLBACK Ventana(HWND h, UINT m, WPARAM w, LPARAM l) { if (m == WM_DESTROY) { g_Fin = true; PostQuitMessage(0); return 0; } if (m == WM_KEYDOWN && w == VK_ESCAPE) DestroyWindow(h); return DefWindowProcA(h, m, w, l); }
#include "pruebas.h"
#include "diezuno.h"
// Busca la Adreno entre las tarjetas de Windows, sin decir que DLL usar: la elige Windows.
static int CreaTarjeta(ID3D11Device **d, ID3D11DeviceContext **c, bool lista, IDXGIAdapter1 **sola = nullptr)
{
    IDXGIFactory1 *f; IDXGIAdapter1 *ad, *es = nullptr; HRESULT h = CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&f); if (FAILED(h)) return Mal("CreateDXGIFactory1", h);
    for (UINT i = 0; SUCCEEDED(f->EnumAdapters1(i, &ad)); i++) {
        DXGI_ADAPTER_DESC1 d; ad->GetDesc1(&d); IDXGIOutput *o; int n = 0; while (SUCCEEDED(ad->EnumOutputs(n, &o))) { n++; o->Release(); }
        if (lista) Apunta("tarjeta %u: %ls, avisos %X, %d pantallas, memoria %llu/%llu/%llu MB", i, d.Description, d.Flags, n, (unsigned long long)d.DedicatedVideoMemory >> 20, (unsigned long long)d.DedicatedSystemMemory >> 20, (unsigned long long)d.SharedSystemMemory >> 20);
        if (!es && (wcsstr(d.Description, L"Adreno") || wcsstr(d.Description, L"SM-T500"))) es = ad; else ad->Release();
    }
    if (!es) { Apunta("LA ADRENO NO SALE ENTRE LAS TARJETAS"); return 2; }
    if (sola) { *sola = es; return 0; }
    const D3D_FEATURE_LEVEL fl[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3 }; D3D_FEATURE_LEVEL sale = (D3D_FEATURE_LEVEL)0;
    h = D3D11CreateDevice(es, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, fl, 4, D3D11_SDK_VERSION, d, &sale, c); if (FAILED(h)) return Mal("crear el dispositivo Direct3D en la Adreno", h);
    if (lista) Apunta("DIRECT3D EN LA ADRENO: nivel %X", (unsigned)sale);
    return 0;
}
// /mueve N: una ventana normal que no para de moverse N segundos; cuenta las veces que Windows recompone el escritorio
#include <dwmapi.h>
static int Mueve(int seg)
{
    WNDCLASSA wc = {}; wc.lpfnWndProc = Ventana; wc.lpszClassName = "T500Mueve"; wc.hInstance = GetModuleHandleA(nullptr); wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); RegisterClassA(&wc);
    HWND w = CreateWindowA("T500Mueve", "Midiendo la fluidez...", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 1100, 700, nullptr, nullptr, wc.hInstance, nullptr);
    CreateWindowA("STATIC", "Esta ventana se mueve sola unos segundos.", WS_CHILD | WS_VISIBLE, 40, 40, 600, 60, w, nullptr, wc.hInstance, nullptr);
    SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); const double t0 = Hora() + 1; int n = 0, lentas = 0; double antes = t0, peor = 0; MSG m; HRESULT h = S_OK;
    for (;;) {
        while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        const double t = Hora(); if (t - t0 > seg || g_Fin) break;
        if (t > t0) { const double d = t - antes; if (n) { if (d > .025) lentas++; if (d > peor) peor = d; } n++; antes = t; }
        SetWindowPos(w, nullptr, 450 + (int)(400 * sin(t * 3)), 200 + (int)(150 * cos(t * 2)), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        h = DwmFlush(); if (FAILED(h)) break;
    }
    Apunta("MOVER UNA VENTANA: %.1f imagenes por segundo, %d de %d a tirones, la peor %.0f ms (%08lX)", n / (double)seg, lentas, n, peor * 1000, (unsigned long)h); DestroyWindow(w); return 0;
}
#include "arrastra.h"
#include "compartir.h"
#include "dosd.h"
#include "cambia.h"
#include "video.h"
#include "bufers.h"
#include "calculo.h"
#include "teselado.h"
#define VA(x) do { h = (x); if (FAILED(h)) return Mal(#x, h); } while (0)

int main(int n, char **a)
{
    int cubos = 3; bool warp = false, compara = false, tarjeta = false, compartir = false, llave = false, adreno = false, dosd = false; IDXGIAdapter1 *ad = nullptr; unsigned long long abre = 0; HRESULT h; char tit[200];
    for (int i = 1; i < n; i++) { if (!strcmp(a[i], "/warp")) warp = true; else if (!strcmp(a[i], "/compara")) compara = true; else if (!strcmp(a[i], "/2d")) dosd = true; else if (!strcmp(a[i], "/tarjeta")) tarjeta = true; else if (!strcmp(a[i], "/compartir")) compartir = true; else if (!strcmp(a[i], "/adreno")) adreno = true; else if (!strcmp(a[i], "/llave")) llave = true; else if (!strcmp(a[i], "/abre") && i + 1 < n) abre = strtoull(a[++i], nullptr, 16); else if (!strcmp(a[i], "/hasta") && i + 1 < n) g_Hasta = atoi(a[++i]); else if (!strcmp(a[i], "/desde") && i + 1 < n) g_Desde = atoi(a[++i]); else if (!strcmp(a[i], "/prueba") && i + 1 < n) strncpy(g_Sal, a[++i], MAX_PATH - 1); else if (atoi(a[i]) > 0) cubos = std::min(400, atoi(a[i])); }
    for (int i = 1; i + 1 < n; i++) if (!strcmp(a[i], "/mueve")) return Mueve(std::max(1, atoi(a[i + 1])));
    for (int i = 1; i + 4 < n; i++) if (!strcmp(a[i], "/frena")) return Frena(a[i + 1], atoi(a[i + 2]), atoi(a[i + 3]), atoi(a[i + 4]));
    for (int i = 1; i + 2 < n; i++) if (!strcmp(a[i], "/lenta")) return VentanaLenta(atoi(a[i + 1]), std::max(1, atoi(a[i + 2])));
    for (int i = 1; i + 2 < n; i++) if (!strcmp(a[i], "/arrastra")) return Arrastra(a[i + 1], std::max(1, atoi(a[i + 2])), i + 3 < n && !strcmp(a[i + 3], "dedo"), !strcmp(a[n - 1], "esquina") || !strcmp(a[n - 1], "lado"), i + 4 < n && !strcmp(a[i + 4], "turno"), !strcmp(a[n - 1], "lado"));
    AddVectoredExceptionHandler(1, Revienta);
    if (abre) return Abre(abre, llave);
    if (tarjeta || compartir) { ID3D11Device *d; ID3D11DeviceContext *c; if (int r = CreaTarjeta(&d, &c, true)) return r; int m = compartir ? Compartir(d, c) : 0; return tarjeta ? m + Compara(d, c) : m; }
    if (adreno && CreaTarjeta(nullptr, nullptr, true, &ad)) return 2;
    for (int i = 1; i < n; i++) if (!strcmp(a[i], "/cambia")) return Cambia(ad);
    for (int i = 1; i < n; i++) if (!strcmp(a[i], "/video")) {
        ID3D11Device *d; ID3D11DeviceContext *c; const D3D_FEATURE_LEVEL f[] = { g_Nivel, D3D_FEATURE_LEVEL_10_0 }; D3D_FEATURE_LEVEL sale; HMODULE m = ad ? nullptr : LoadLibraryA("libgallium_d3d10.dll");
        h = D3D11CreateDevice(ad, ad ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_SOFTWARE, m, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT, f, 2, D3D11_SDK_VERSION, &d, &sale, &c);
        Apunta("dispositivo con video: %08lX", (unsigned long)h); if (FAILED(h)) h = D3D11CreateDevice(ad, ad ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_SOFTWARE, m, D3D11_CREATE_DEVICE_BGRA_SUPPORT, f, 2, D3D11_SDK_VERSION, &d, &sale, &c);
        if (FAILED(h)) return Mal("crear el dispositivo Direct3D", h); return VideoPrueba(d, c);
    }
    // /calculo: lo de Direct3D 11_0 contra WARP.  Con la DLL suelta hace falta T500_DDI11=2
    for (int i = 1; i < n; i++) if (const bool tes = !strcmp(a[i], "/teselado"); tes || !strcmp(a[i], "/calculo")) {
        ID3D11Device *d; ID3D11DeviceContext *c; const D3D_FEATURE_LEVEL f[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 }; if (ad) _putenv("T500_DDI11=2"); HMODULE m = ad ? nullptr : LoadLibraryA("libgallium_d3d10.dll");
        h = D3D11CreateDevice(ad, ad ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_SOFTWARE, m, D3D11_CREATE_DEVICE_BGRA_SUPPORT, f, 4, D3D11_SDK_VERSION, &d, nullptr, &c); if (FAILED(h)) return Mal("crear el dispositivo Direct3D", h);
        return (tes ? ComparaTes(d, c) : ComparaCalc(d, c));
    }
    for (int i = 1; i < n; i++) if (!strcmp(a[i], "/bufers")) {
        ID3D11Device *d; ID3D11DeviceContext *c; const D3D_FEATURE_LEVEL f[] = { g_Nivel, D3D_FEATURE_LEVEL_10_0 }; HMODULE m = ad ? nullptr : LoadLibraryA("libgallium_d3d10.dll");
        h = D3D11CreateDevice(ad, ad ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_SOFTWARE, m, D3D11_CREATE_DEVICE_BGRA_SUPPORT, f, 2, D3D11_SDK_VERSION, &d, nullptr, &c); if (FAILED(h)) return Mal("crear el dispositivo Direct3D", h);
        return Bufers(d, c);
    }
    // /tamanos: lo que hace una ventana al cambiar de tamano (dos imagenes nuevas de otro tamano cada vez).  Para ver cuanta memoria se queda
    for (int i = 1; i < n; i++) if (!strcmp(a[i], "/tamanos")) {
        ID3D11Device *d; ID3D11DeviceContext *c; const D3D_FEATURE_LEVEL f[] = { g_Nivel, D3D_FEATURE_LEVEL_10_0 }; HMODULE m = ad ? nullptr : LoadLibraryA("libgallium_d3d10.dll"); int mal = 0;
        h = D3D11CreateDevice(ad, ad ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_SOFTWARE, m, D3D11_CREATE_DEVICE_BGRA_SUPPORT, f, 2, D3D11_SDK_VERSION, &d, nullptr, &c); if (FAILED(h)) return Mal("crear el dispositivo Direct3D", h);
        for (int v = 0; v < 300; v++) {
            ID3D11Texture2D *t[3] = {}; for (int k = 0; k < 3; k++) {
                D3D11_TEXTURE2D_DESC q = {}; q.Width = 850 + (int)(550 * sin(v * .13)); q.Height = 550 + (int)(300 * cos(v * .1)); q.MipLevels = q.ArraySize = q.SampleDesc.Count = 1; q.Format = DXGI_FORMAT_B8G8R8A8_UNORM; q.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
                ID3D11RenderTargetView *r; const float co[] = { 0, .5f, 1, 1 }; if (FAILED(d->CreateTexture2D(&q, nullptr, &t[k]))) { mal++; continue; } if (SUCCEEDED(d->CreateRenderTargetView(t[k], nullptr, &r))) { c->ClearRenderTargetView(r, co); r->Release(); }
            }
            if (t[0] && t[1]) c->CopyResource(t[1], t[0]);
            c->Flush(); for (auto x : t) if (x) x->Release(); Sleep(8);
        }
        Sleep(3000); c->Flush(); Apunta("300 tamanos, %d fallos", mal); return mal != 0;
    }
    if (dosd) {     // con la Adreno (/adreno), con WARP (/warp) o con la DLL de al lado
        ID3D11Device *d; ID3D11DeviceContext *c; const D3D_FEATURE_LEVEL f[] = { g_Nivel, D3D_FEATURE_LEVEL_10_0 }; D3D_FEATURE_LEVEL sale; HMODULE m = ad || warp ? nullptr : LoadLibraryA("libgallium_d3d10.dll");
        h = D3D11CreateDevice(ad, ad ? D3D_DRIVER_TYPE_UNKNOWN : warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_SOFTWARE, m, D3D11_CREATE_DEVICE_BGRA_SUPPORT, f, 2, D3D11_SDK_VERSION, &d, &sale, &c); if (FAILED(h)) return Mal("crear el dispositivo Direct3D", h);
        Apunta("nivel %X", (unsigned)sale); DosD(d, c); ComparaUno(d, c); return 0;
    }
    WNDCLASSA wc = {}; wc.lpfnWndProc = Ventana; wc.lpszClassName = "T500CuboD3D"; wc.hInstance = GetModuleHandleA(nullptr); wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassA(&wc);
    RECT rc = { 0, 0, 944, 661 }; AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
    HWND w = CreateWindowA("T500CuboD3D", "T500CuboD3D", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 80, 60, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, wc.hInstance, nullptr);
    HMODULE sw = nullptr;
    if (!warp && !adreno && !(sw = LoadLibraryA("libgallium_d3d10.dll"))) return Mal("cargar libgallium_d3d10.dll", HRESULT_FROM_WIN32(GetLastError()));
    DXGI_SWAP_CHAIN_DESC sd = {}; const D3D_FEATURE_LEVEL fl[] = { g_Nivel, D3D_FEATURE_LEVEL_10_0 }; D3D_FEATURE_LEVEL sale;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = w; sd.Windowed = TRUE;
    ID3D11Device *d; ID3D11DeviceContext *c; IDXGISwapChain *sc; ID3D11Texture2D *bb, *z, *tx; ID3D11RenderTargetView *rt; ID3D11DepthStencilView *dv; ID3DBlob *vb, *pb, *er = nullptr; ID3D11VertexShader *vs; ID3D11PixelShader *ps; ID3D11InputLayout *il;
    ID3D11Buffer *v, *cb; ID3D11ShaderResourceView *sv; ID3D11SamplerState *ss; ID3D11RasterizerState *rs;
    h = D3D11CreateDeviceAndSwapChain(ad, ad ? D3D_DRIVER_TYPE_UNKNOWN : warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_SOFTWARE, sw, 0, fl, 2, D3D11_SDK_VERSION, &sd, &sc, &d, &sale, &c);
    if (FAILED(h)) { sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; Apunta("con BGRA no (%08lX): pruebo con RGBA", (unsigned long)h); h = D3D11CreateDeviceAndSwapChain(ad, ad ? D3D_DRIVER_TYPE_UNKNOWN : warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_SOFTWARE, sw, 0, fl, 2, D3D11_SDK_VERSION, &sd, &sc, &d, &sale, &c); }
    if (FAILED(h)) return Mal("crear el dispositivo Direct3D", h);
    Apunta("dispositivo creado: nivel %X, %s", (unsigned)sale, adreno ? "la tarjeta Adreno" : warp ? "WARP (CPU)" : "libgallium_d3d10");
    if (compara) return Compara(d, c);
    VA(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb)); D3D11_TEXTURE2D_DESC bd; bb->GetDesc(&bd);
    VA(d->CreateRenderTargetView(bb, nullptr, &rt));
    D3D11_TEXTURE2D_DESC zd = bd; zd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; zd.BindFlags = D3D11_BIND_DEPTH_STENCIL; zd.MipLevels = zd.ArraySize = 1; zd.MiscFlags = 0; zd.Usage = D3D11_USAGE_DEFAULT; zd.CPUAccessFlags = 0;
    VA(d->CreateTexture2D(&zd, nullptr, &z)); VA(d->CreateDepthStencilView(z, nullptr, &dv));
    h = D3DCompile(HLSL, sizeof(HLSL) - 1, nullptr, nullptr, nullptr, "vs", PERFIL("vs_4_0"), 0, 0, &vb, &er); if (FAILED(h)) return Mal(er ? (char *)er->GetBufferPointer() : "vs", h);
    h = D3DCompile(HLSL, sizeof(HLSL) - 1, nullptr, nullptr, nullptr, "ps", PERFIL("ps_4_0"), 0, 0, &pb, &er); if (FAILED(h)) return Mal(er ? (char *)er->GetBufferPointer() : "ps", h);
    VA(d->CreateVertexShader(vb->GetBufferPointer(), vb->GetBufferSize(), nullptr, &vs)); VA(d->CreatePixelShader(pb->GetBufferPointer(), pb->GetBufferSize(), nullptr, &ps));
    const D3D11_INPUT_ELEMENT_DESC ie[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }, { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 }, { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
    VA(d->CreateInputLayout(ie, 3, vb->GetBufferPointer(), vb->GetBufferSize(), &il));
    static float g[36 * 8]; int k = 0; static const float q[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    for (int f = 0; f < 6; f++) for (int i = 0; i < 6; i++) { float s = f & 1 ? -1.f : 1.f, p[3], m[3] = {}; int e = f / 2; p[e] = s; m[e] = s; p[(e + 1) % 3] = q[i][0] * s; p[(e + 2) % 3] = q[i][1]; for (float x : p) g[k++] = x; for (float x : m) g[k++] = x; g[k++] = q[i][0] * .5f + .5f; g[k++] = q[i][1] * .5f + .5f; }
    D3D11_BUFFER_DESC bu = { sizeof(g), D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER }; D3D11_SUBRESOURCE_DATA da = { g }; VA(d->CreateBuffer(&bu, &da, &v));
    bu = { sizeof(Cte), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE }; VA(d->CreateBuffer(&bu, nullptr, &cb));
    static unsigned char px[64][64][4]; for (int y = 0; y < 64; y++) for (int i = 0; i < 64; i++) { bool o = ((i >> 3) ^ (y >> 3)) & 1; px[y][i][0] = o ? 255 : 30; px[y][i][1] = (unsigned char)(o ? 200 : 110 + y); px[y][i][2] = o ? 60 : 200; px[y][i][3] = 255; }
    D3D11_TEXTURE2D_DESC td = { 64, 64, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE }; da = { px, 256 }; VA(d->CreateTexture2D(&td, &da, &tx)); VA(d->CreateShaderResourceView(tx, nullptr, &sv));
    D3D11_SAMPLER_DESC sa = {}; sa.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sa.AddressU = sa.AddressV = sa.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; sa.MaxLOD = D3D11_FLOAT32_MAX; sa.ComparisonFunc = D3D11_COMPARISON_NEVER; VA(d->CreateSamplerState(&sa, &ss));
    D3D11_RASTERIZER_DESC ra = {}; ra.FillMode = D3D11_FILL_SOLID; ra.CullMode = D3D11_CULL_NONE; ra.DepthClipEnable = TRUE; VA(d->CreateRasterizerState(&ra, &rs));
    const D3D11_VIEWPORT vp = { 0, 0, (float)bd.Width, (float)bd.Height, 0, 1 }; const float fondo[4] = { .125f, .125f, .1875f, 1 }; const UINT paso = 32, cero = 0;
    MSG m; int total = 0, fotos = 0; const double ini = Hora(); double t0 = ini;
    while (!g_Fin) {
        while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        if (g_Fin) break;
        const double s = g_Sal[0] ? total / 60. : Hora() - ini; const int lado = (int)ceil(sqrt((double)cubos)); const float zn = 1, zf = 60, dist = lado * 2.6f + 2;
        const float P[16] = { 2.f * bd.Height / bd.Width, 0, 0, 0, 0, 2, 0, 0, 0, 0, zf / (zf - zn), 1, 0, 0, -zn * zf / (zf - zn), 0 };
        c->OMSetRenderTargets(1, &rt, dv); c->ClearRenderTargetView(rt, fondo); c->ClearDepthStencilView(dv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0);
        c->RSSetViewports(1, &vp); c->RSSetState(rs); c->IASetInputLayout(il); c->IASetVertexBuffers(0, 1, &v, &paso, &cero); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(vs, nullptr, 0); c->PSSetShader(ps, nullptr, 0); c->VSSetConstantBuffers(0, 1, &cb); c->PSSetConstantBuffers(0, 1, &cb); c->PSSetShaderResources(0, 1, &sv); c->PSSetSamplers(0, 1, &ss);
        for (int i = 0; i < cubos; i++) {
            const float A = (float)(s * (1 + i % 5 * .2) + i), B = (float)(s * .7 + i * .6), ca = cosf(A), sn = sinf(A), cc = cosf(B), sb = sinf(B);
            const float ry[16] = { ca, 0, -sn, 0, 0, 1, 0, 0, sn, 0, ca, 0, 0, 0, 0, 1 }, rx[16] = { 1, 0, 0, 0, 0, cc, sb, 0, 0, -sb, cc, 0, 0, 0, 0, 1 }, T[16] = { .8f, 0, 0, 0, 0, .8f, 0, 0, 0, 0, .8f, 0, (i % lado - (lado - 1) * .5f) * 2.7f, ((lado - 1) * .5f - i / lado) * 2.7f, dist, 1 };
            D3D11_MAPPED_SUBRESOURCE mp; Cte t = {}; Mul(t.r, ry, rx); Mul(t.m, t.r, T); Mul(t.m, t.m, P); t.c[0] = i % 3 == 1 ? .6f : 1; t.c[1] = i % 3 == 2 ? .7f : 1; t.c[2] = i % 2 ? 1 : .8f; t.c[3] = 1;
            VA(c->Map(cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mp)); memcpy(mp.pData, &t, sizeof(t)); c->Unmap(cb, 0);
            c->Draw(36, 0);
        }
        if (g_Sal[0] && total == 299) {         // la ultima imagen, a un BMP
            ID3D11Texture2D *le; D3D11_TEXTURE2D_DESC ld = bd; D3D11_MAPPED_SUBRESOURCE mp; ld.Usage = D3D11_USAGE_STAGING; ld.BindFlags = 0; ld.MiscFlags = 0; ld.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            VA(d->CreateTexture2D(&ld, nullptr, &le)); c->CopyResource(le, bb); VA(c->Map(le, 0, D3D11_MAP_READ, 0, &mp));
            char nm[MAX_PATH + 8]; snprintf(nm, sizeof(nm), "%s.bmp", g_Sal);
            if (FILE *f = fopen(nm, "wb")) {
                BITMAPFILEHEADER fh = { 0x4D42, 54 + bd.Width * bd.Height * 4, 0, 0, 54 }; BITMAPINFOHEADER bh = { 40, (LONG)bd.Width, -(LONG)bd.Height, 1, 32 }; fwrite(&fh, 14, 1, f); fwrite(&bh, 40, 1, f);
                for (UINT y = 0; y < bd.Height; y++) for (UINT i = 0; i < bd.Width; i++) { unsigned char *o = (unsigned char *)mp.pData + y * mp.RowPitch + i * 4, b[4] = { o[0], o[1], o[2], 255 }; if (sd.BufferDesc.Format == DXGI_FORMAT_R8G8B8A8_UNORM) std::swap(b[0], b[2]); fwrite(b, 1, 4, f); }
                fclose(f);
            }
            c->Unmap(le, 0); le->Release();
        }
        VA(sc->Present(0, 0));
        total++; fotos++;
        if (g_Sal[0] && total == 300) { Apunta("%d cubos, %ux%u: %.1f imagenes por segundo", cubos, bd.Width, bd.Height, 300 / (Hora() - ini)); break; }
        const double t = Hora(); if (!g_Sal[0] && t - t0 >= 1) { snprintf(tit, sizeof(tit), "Direct3D 10 %s - %d cubos - %.0f imagenes por segundo", warp ? "por CPU (WARP)" : "por la GPU (Adreno 610)", cubos, fotos / (t - t0)); SetWindowTextA(w, tit); fotos = 0; t0 = t; }
    }
    return 0;
}
