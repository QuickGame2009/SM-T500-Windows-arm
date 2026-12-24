// /cambia: ventanas que ensenan sus imagenes cambiandolas (flip), como hacen Edge y muchos juegos.  Dice que contesta Windows en cada forma y si se ve en la pantalla.
#pragma once
#include <dxgi1_5.h>
#include <dcomp.h>
struct Forma5 { const char *nombre; DXGI_SWAP_EFFECT ef; int n; UINT cada, avisos, marcas; bool compo; };
static int Cambia(IDXGIAdapter1 *ad)
{
    static const Forma5 F[] = {
        { "copiar, 1 imagen", DXGI_SWAP_EFFECT_DISCARD, 1, 1, 0, 0, false },
        { "cambiar, 2, cada refresco", DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2, 1, 0, 0, false },
        { "cambiar, 2, sin esperar", DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2, 0, 0, 0, false },
        { "cambiar, 3, tirando", DXGI_SWAP_EFFECT_FLIP_DISCARD, 3, 1, 0, 0, false },
        { "cambiar, con cortes", DXGI_SWAP_EFFECT_FLIP_DISCARD, 2, 0, DXGI_PRESENT_ALLOW_TEARING, DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING, false },
        { "como Edge", DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2, 1, 0, DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING | DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT, true },
        { "como Edge, sin esperar", DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, 2, 0, 0, DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING, true },
    };
    WNDCLASSA wc = {}; wc.lpfnWndProc = Ventana; wc.lpszClassName = "T500Cambia"; wc.hInstance = GetModuleHandleA(nullptr); RegisterClassA(&wc); int mal = 0;
    for (const Forma5 &f : F) {
        ID3D11Device *d; ID3D11DeviceContext *c; IDXGIFactory2 *fa; IDXGIDevice *dx; IDXGISwapChain1 *sc = nullptr; ID3D11Texture2D *bb; ID3D11RenderTargetView *rv = nullptr; HRESULT h; MSG m; const char *paso = "dispositivo";
        const D3D_FEATURE_LEVEL fl[] = { D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 }; int n = 0; double t0 = 0; COLORREF v = 0; IDCompositionDevice *cd = nullptr; IDCompositionTarget *ct = nullptr; IDCompositionVisual *cv = nullptr;
        HWND w = CreateWindowExA(WS_EX_TOPMOST | (f.compo ? WS_EX_NOREDIRECTIONBITMAP : 0), "T500Cambia", f.nombre, WS_POPUP | WS_VISIBLE, 300, 200, 800, 500, nullptr, nullptr, wc.hInstance, nullptr);
        h = D3D11CreateDevice(ad, ad ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, fl, 2, D3D11_SDK_VERSION, &d, nullptr, &c);
        if (SUCCEEDED(h)) {
            d->QueryInterface(__uuidof(IDXGIDevice), (void **)&dx); IDXGIAdapter *aa; dx->GetAdapter(&aa); aa->GetParent(__uuidof(IDXGIFactory2), (void **)&fa);
            DXGI_SWAP_CHAIN_DESC1 s = {}; s.Width = 800; s.Height = 500; s.Format = DXGI_FORMAT_B8G8R8A8_UNORM; s.SampleDesc.Count = 1; s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | (f.compo ? DXGI_USAGE_SHADER_INPUT : 0); s.BufferCount = f.n; s.SwapEffect = f.ef; s.Scaling = DXGI_SCALING_STRETCH; s.AlphaMode = f.compo ? DXGI_ALPHA_MODE_IGNORE : DXGI_ALPHA_MODE_UNSPECIFIED; s.Flags = f.marcas;
            paso = "imagenes"; h = f.compo ? fa->CreateSwapChainForComposition(d, &s, nullptr, &sc) : fa->CreateSwapChainForHwnd(d, w, &s, nullptr, nullptr, &sc);
            if (SUCCEEDED(h) && f.compo) {
                auto crea = (HRESULT(WINAPI *)(IDXGIDevice *, REFIID, void **))GetProcAddress(LoadLibraryA("dcomp.dll"), "DCompositionCreateDevice"); paso = "composicion"; h = crea(dx, __uuidof(IDCompositionDevice), (void **)&cd);
                if (SUCCEEDED(h)) { cd->CreateTargetForHwnd(w, TRUE, &ct); cd->CreateVisual(&cv); cv->SetContent(sc); ct->SetRoot(cv); h = cd->Commit(); }
            }
            if (SUCCEEDED(h)) {
                paso = "presentar"; t0 = Hora();
                for (; n < 90 && SUCCEEDED(h); n++) {
                    while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
                    sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb); d->CreateRenderTargetView(bb, nullptr, &rv); const float k[4] = { n < 80 ? n / 90.f : 1.f, .5f, 0, 1 }; c->ClearRenderTargetView(rv, k); rv->Release(); bb->Release();
                    DXGI_PRESENT_PARAMETERS p = {}; RECT r = { 0, 0, 800, 500 }; if (n && f.compo) { p.DirtyRectsCount = 1; p.pDirtyRects = &r; }
                    h = sc->Present1(n ? f.cada : 0, f.avisos, &p);
                }
                t0 = Hora() - t0; const HRESULT hf = h; Sleep(500); DwmFlush(); HDC dc = GetDC(nullptr); v = GetPixel(dc, 700, 450); ReleaseDC(nullptr, dc); h = hf;
            }
        }
        const bool ve = GetRValue(v) > 245 && abs(GetGValue(v) - 128) < 8 && GetBValue(v) < 8, ok = SUCCEEDED(h) && ve; if (!ok) mal++;
        Apunta("  %-26s %s: %s %08lX (motivo %08lX), %d imagenes, %.0f por segundo, se ve %06lX", f.nombre, ok ? "bien" : "MAL", paso, (unsigned long)h, (unsigned long)(d ? d->GetDeviceRemovedReason() : 0), n, t0 > 0 ? n / t0 : 0., (unsigned long)v);
        DestroyWindow(w); while (PeekMessageA(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&m); Sleep(100);
    }
    Apunta("CAMBIAR DE IMAGEN: %d mal de %d", mal, (int)(sizeof(F) / sizeof(*F))); return 0;
}
