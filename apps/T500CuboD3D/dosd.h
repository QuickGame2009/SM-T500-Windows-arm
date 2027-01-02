// Direct2D (lo que usan el escritorio y los programas de Windows para iconos, formas y letras): cada dibujo se pinta con la GPU y con WARP y se compara.
#include <d2d1_2.h>
#include <d2d1_1helper.h>
#include <dwrite.h>
enum { D2_N = 21, D2_L = 192 };
static const char *const g_D2[D2_N] = { "circulo", "borde redondeado", "curvas", "hueco", "rayas", "sin suavizar", "letras", "foto", "capa con forma", "degradado", "giro y escala", "recorte", "borde fino", "forma preparada", "icono de 16", "muchas formas", "muestras 4", "muestras 4 forma", "letras en gris", "rectangulos", "100 imagenes" };
static int g_Hasta = 999;
#define D2(x) do { h = (x); if (FAILED(h)) { Apunta("  %s: %08lX", #x, (unsigned long)h); return false; } } while (0)

static bool Forma(ID2D1Factory1 *f, ID2D1PathGeometry1 **g, bool hueco)
{
    HRESULT h; ID2D1GeometrySink *s; D2(f->CreatePathGeometry(g)); D2((*g)->Open(&s)); s->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
    s->BeginFigure({ 96, 12 }, D2D1_FIGURE_BEGIN_FILLED);
    s->AddBezier({ { 190, 10 }, { 190, 120 }, { 120, 110 } }); s->AddLine({ 150, 180 }); s->AddBezier({ { 90, 120 }, { 60, 200 }, { 20, 160 } }); s->AddLine({ 70, 90 }); s->AddBezier({ { 0, 80 }, { 10, 20 }, { 96, 12 } }); s->EndFigure(D2D1_FIGURE_END_CLOSED);
    if (hueco) { s->BeginFigure({ 70, 50 }, D2D1_FIGURE_BEGIN_FILLED); s->AddLine({ 120, 50 }); s->AddLine({ 120, 85 }); s->AddLine({ 70, 85 }); s->EndFigure(D2D1_FIGURE_END_CLOSED); }
    D2(s->Close()); s->Release(); return true;
}
static bool Dibuja2D(ID3D11Device *d, ID3D11DeviceContext *c, int k, unsigned char *sal)
{
    HRESULT h; static ID2D1Factory1 *f; static IDWriteFactory *wf; IDXGIDevice *xd; ID2D1Device *dd; ID2D1DeviceContext *x; ID3D11Texture2D *t, *l, *m = nullptr; IDXGISurface *su; ID2D1Bitmap1 *b; const bool ms = k == 16 || k == 17;
    if (!f) D2(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, (void **)&f));
    if (!wf) D2(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown **)&wf));
    D2(d->QueryInterface(__uuidof(IDXGIDevice), (void **)&xd)); D2(f->CreateDevice(xd, &dd)); D2(dd->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &x));
    D3D11_TEXTURE2D_DESC td = { D2_L, D2_L, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE };
    D2(d->CreateTexture2D(&td, nullptr, &t)); if (ms) { td.SampleDesc.Count = 4; td.BindFlags = D3D11_BIND_RENDER_TARGET; D2(d->CreateTexture2D(&td, nullptr, &m)); }
    D2((ms ? m : t)->QueryInterface(__uuidof(IDXGISurface), (void **)&su));
    D2D1_BITMAP_PROPERTIES1 bp = {}; bp.pixelFormat = { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED }; bp.dpiX = bp.dpiY = 96; bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    D2(x->CreateBitmapFromDxgiSurface(su, &bp, &b)); x->SetTarget(b); x->BeginDraw(); D2D1_COLOR_F fo = { .9f, .92f, .97f, 1 }; x->Clear(&fo);
    ID2D1SolidColorBrush *n, *r; D2D1_COLOR_F cn = { .1f, .1f, .1f, 1 }, cr = { .8f, .1f, .2f, .6f }; D2(x->CreateSolidColorBrush(&cn, nullptr, &n)); D2(x->CreateSolidColorBrush(&cr, nullptr, &r));
    const D2D1_ELLIPSE el = { { 96, 96 }, 70, 50 }; const D2D1_ROUNDED_RECT rr = { { 20, 30, 170, 150 }, 18, 18 }; ID2D1PathGeometry1 *g;
    switch (k) {
    case 0: x->FillEllipse(&el, n); break;
    case 1: x->DrawRoundedRectangle(&rr, n, 6, nullptr); break;
    case 2: case 17: if (!Forma(f, &g, false)) return false; x->FillGeometry(g, n, nullptr); break;
    case 3: if (!Forma(f, &g, true)) return false; x->FillGeometry(g, r, nullptr); x->DrawGeometry(g, n, 2, nullptr); break;
    case 4: for (int i = 0; i < 12; i++) x->DrawLine({ 96, 96 }, { 96 + 90 * cosf(i * .5236f + .1f), 96 + 90 * sinf(i * .5236f + .1f) }, i & 1 ? n : r, 1 + i * .5f, nullptr); break;
    case 5: x->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED); if (!Forma(f, &g, true)) return false; x->FillGeometry(g, n, nullptr); break;
    case 6: case 18: { IDWriteTextFormat *tf; D2(wf->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 28, L"es", &tf)); const D2D1_RECT_F q = { 8, 8, 184, 184 }; x->SetTextAntialiasMode(k == 6 ? D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE : D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE); x->DrawText(L"Hola, tablet: \x00F1 123 \xE700", 24, tf, &q, n, D2D1_DRAW_TEXT_OPTIONS_NONE, DWRITE_MEASURING_MODE_NATURAL); break; }
    case 7: { static unsigned px[32 * 32]; for (int i = 0; i < 1024; i++) px[i] = 0xFF000000 | (i % 32 * 8) << 16 | (i / 32 * 8) << 8 | ((i ^ i / 32) & 4 ? 200 : 20); ID2D1Bitmap *q; D2D1_BITMAP_PROPERTIES p = { { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED }, 96, 96 }; D2(x->CreateBitmap({ 32, 32 }, px, 128, &p, &q)); const D2D1_RECT_F z = { 10, 20, 180, 170 }; x->DrawBitmap(q, &z, .8f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr); break; }
    case 8: { ID2D1EllipseGeometry *e; D2(f->CreateEllipseGeometry(&el, &e)); D2D1_LAYER_PARAMETERS lp = { { -1e6f, -1e6f, 1e6f, 1e6f }, e, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, { 1, 0, 0, 1, 0, 0 }, .7f, nullptr, D2D1_LAYER_OPTIONS_NONE }; x->PushLayer(&lp, nullptr); const D2D1_RECT_F q = { 0, 40, 192, 160 }; x->FillRectangle(&q, r); x->PopLayer(); break; }
    case 9: { const D2D1_GRADIENT_STOP gs[2] = { { 0, { 1, 0, 0, 1 } }, { 1, { 0, .2f, 1, 1 } } }; ID2D1GradientStopCollection *gc; ID2D1LinearGradientBrush *lb; ID2D1RenderTarget *rt = x; D2(rt->CreateGradientStopCollection(gs, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &gc)); const D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES lg = { { 20, 20 }, { 170, 150 } }; D2(x->CreateLinearGradientBrush(&lg, nullptr, gc, &lb)); x->FillRoundedRectangle(&rr, lb); break; }
    case 10: { if (!Forma(f, &g, true)) return false; const float co = cosf(.4f) * .7f, se = sinf(.4f) * .7f; const D2D1_MATRIX_3X2_F mt = { co, se, -se, co, 60, 0 }; x->SetTransform(&mt); x->FillGeometry(g, n, nullptr); break; }
    case 11: { const D2D1_RECT_F q = { 40.5f, 50.25f, 150.5f, 120.75f }; x->PushAxisAlignedClip(&q, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE); x->FillEllipse(&el, r); x->PopAxisAlignedClip(); break; }
    case 12: case 16: x->DrawEllipse(&el, n, 1, nullptr); x->DrawRoundedRectangle(&rr, r, 1.5f, nullptr); break;
    case 13: { if (!Forma(f, &g, true)) return false; ID2D1DeviceContext1 *x1 = nullptr; ID2D1GeometryRealization *gr; if (FAILED(x->QueryInterface(__uuidof(ID2D1DeviceContext1), (void **)&x1))) { Apunta("  sin ID2D1DeviceContext1"); break; } D2(x1->CreateFilledGeometryRealization(g, .25f, &gr)); x1->DrawGeometryRealization(gr, n); break; }
    case 14: { if (!Forma(f, &g, true)) return false; for (int i = 0; i < 9; i++) { const D2D1_MATRIX_3X2_F mt = { .09f + i * .02f, 0, 0, .09f + i * .02f, 8.f + i % 3 * 60, 8.f + i / 3 * 60 }; x->SetTransform(&mt); x->FillGeometry(g, i & 1 ? n : r, nullptr); } break; }
    case 15: for (int i = 0; i < 300; i++) { const D2D1_ELLIPSE e = { { 8.f + i % 20 * 9, 10.f + i / 20 * 12 }, 3 + i % 3 * 1.f, 4 }; x->FillEllipse(&e, i % 3 ? n : r); } break;
    case 20: for (int i = 0; i < 100; i++) {      // muchas subidas seguidas a la GPU: si se pierde un envio, faltan imagenes
        unsigned px[16 * 16]; for (int j = 0; j < 256; j++) px[j] = 0xFF000000 | (i * 2 + 40) << 16 | (j & 15) * 15 << 8 | (255 - i * 2);
        ID2D1Bitmap *q; D2D1_BITMAP_PROPERTIES p = { { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED }, 96, 96 }; D2(x->CreateBitmap({ 16, 16 }, px, 64, &p, &q));
        const D2D1_RECT_F z = { i % 10 * 19.f, i / 10 * 19.f, i % 10 * 19.f + 16, i / 10 * 19.f + 16 }; x->DrawBitmap(q, &z, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, nullptr); q->Release();
    } break;
    case 19: for (int i = 0; i < 40; i++) { const D2D1_RECT_F q = { i * 4.3f, i * 4.1f, i * 4.3f + 20, i * 4.1f + 7.5f }; x->FillRectangle(&q, i & 1 ? n : r); } break;
    }
    D2(x->EndDraw(nullptr, nullptr)); x->SetTarget(nullptr);
    if (ms) c->ResolveSubresource(t, 0, m, 0, DXGI_FORMAT_B8G8R8A8_UNORM);
    td.SampleDesc.Count = 1; td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; D3D11_MAPPED_SUBRESOURCE mp;
    D2(d->CreateTexture2D(&td, nullptr, &l)); c->CopyResource(l, t); D2(c->Map(l, 0, D3D11_MAP_READ, 0, &mp)); for (int y = 0; y < D2_L; y++) memcpy(sal + y * D2_L * 4, (char *)mp.pData + y * mp.RowPitch, D2_L * 4); c->Unmap(l, 0); l->Release();
    x->Release(); dd->Release(); return true;
}
// "Has acabado?": hay programas (el teclado tactil) que preguntan sin parar hasta que la GPU diga que si
static int Preguntas(ID3D11Device *d, ID3D11DeviceContext *c)
{
    ID3D11Query *q, *r, *t; D3D11_QUERY_DESC e = { D3D11_QUERY_EVENT, 0 }; int mal = 0; HRESULT h = d->CreateQuery(&e, &q); if (FAILED(h)) { Apunta("  sin D3D11_QUERY_EVENT: %08lX", (unsigned long)h); return 1; }
    for (int i = 0; i < 3; i++) {
        c->End(q); if (i == 1) c->Flush(); BOOL ya = FALSE; int n = 0; const double t0 = Hora(); while (Hora() - t0 < 2) { n++; h = c->GetData(q, &ya, sizeof(ya), i == 2 ? D3D11_ASYNC_GETDATA_DONOTFLUSH : 0); if (h == S_OK && ya) break; Sleep(0); }
        const bool bien = h == S_OK && ya; if (!bien) mal++; Apunta("  has acabado? %d: %s, %d veces, %.2f ms (%08lX, %d)", i, bien ? "bien" : "NO CONTESTA", n, (Hora() - t0) * 1000, (unsigned long)h, ya);
    }
    e.Query = D3D11_QUERY_TIMESTAMP_DISJOINT; if (SUCCEEDED(d->CreateQuery(&e, &r))) {
        e.Query = D3D11_QUERY_TIMESTAMP; d->CreateQuery(&e, &t); D3D11_QUERY_DATA_TIMESTAMP_DISJOINT j = {}; UINT64 v = 0; c->Begin(r); c->End(t); c->End(r); c->Flush();
        const double t0 = Hora(); while (c->GetData(r, &j, sizeof(j), 0) != S_OK && Hora() - t0 < 2) Sleep(1); while (c->GetData(t, &v, sizeof(v), 0) != S_OK && Hora() - t0 < 2) Sleep(1);
        if (!j.Frequency) mal++; Apunta("  reloj: %llu por segundo, ahora %llu", (unsigned long long)j.Frequency, (unsigned long long)v);
    }
    return mal;
}
// cada dibujo: arriba con la GPU, abajo con WARP (archivo.dosd.bmp)
static int DosD(ID3D11Device *d, ID3D11DeviceContext *c)
{
    ID3D11Device *wd; ID3D11DeviceContext *wc; const D3D_FEATURE_LEVEL fl = d->GetFeatureLevel(); const int col = 10, an = col * D2_L, al = (D2_N + col - 1) / col * 2 * D2_L; int mal = 0;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &fl, 1, D3D11_SDK_VERSION, &wd, nullptr, &wc))) { Apunta("no hay WARP"); return 1; }
    unsigned char *A = (unsigned char *)calloc(D2_L * D2_L, 4), *B = (unsigned char *)calloc(D2_L * D2_L, 4), *M = (unsigned char *)calloc(an * al, 4);
    for (int k = g_Desde; k < D2_N && k <= g_Hasta; k++) {
        memset(A, 0, D2_L * D2_L * 4); memset(B, 0, D2_L * D2_L * 4);
        const bool a = Dibuja2D(d, c, k, A), b = Dibuja2D(wd, wc, k, B); int nm = 0, mx = 0;
        for (int i = 0; i < D2_L * D2_L; i++) { int e = 0; for (int j = 0; j < 3; j++) e = std::max(e, abs(A[i * 4 + j] - B[i * 4 + j])); if (e > 24) nm++; mx = std::max(mx, e); }
        for (int y = 0; y < D2_L; y++) { memcpy(M + ((k / col * 2 * D2_L + y) * an + k % col * D2_L) * 4, A + y * D2_L * 4, D2_L * 4); memcpy(M + (((k / col * 2 + 1) * D2_L + y) * an + k % col * D2_L) * 4, B + y * D2_L * 4, D2_L * 4); }
        const bool bien = a && b && nm < 40; if (!bien) mal++;
        Apunta("  2D %2d %-18s %s: %d puntos distintos, como mucho %d", k, g_D2[k], !a ? "NO SE PUEDE" : bien ? "bien" : "MAL", nm, mx);
    }
    char nm[MAX_PATH + 16]; snprintf(nm, sizeof(nm), "%s.dosd.bmp", g_Sal[0] ? g_Sal : "T500");
    if (FILE *q = fopen(nm, "wb")) { BITMAPFILEHEADER fh = { 0x4D42, (DWORD)(54 + an * al * 4), 0, 0, 54 }; BITMAPINFOHEADER bh = { 40, an, -al, 1, 32 }; fwrite(&fh, 14, 1, q); fwrite(&bh, 40, 1, q); fwrite(M, 4, an * al, q); fclose(q); }
    Apunta("DIRECT2D: %d mal de %d", mal, D2_N); mal = Preguntas(d, c); Apunta("PREGUNTAS A LA GPU: %d mal", mal); return mal;
}
