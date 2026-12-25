// /video: imagenes NV12 y el procesador de video (ID3D11VideoDevice) de la tarjeta: copiar, pasar a RGB, ampliar, recortar, girar y cuanto tarda.
#pragma once
#include <d3d11_1.h>
enum { VA_ = 640, VL_ = 384, BX = 8, BY = 6 };         // cuadros de 80x64, cada uno de un color YUV
static void Yuv(int bx, int by, int *y, int *u, int *v) { const int i = by * BX + bx; *y = 30 + i * 37 % 190; *u = 60 + i * 53 % 140; *v = 60 + i * 71 % 140; }
static int Mete(double x) { return x < 0 ? 0 : x > 255 ? 255 : (int)(x + .5); }
static void Rgb(int bx, int by, bool m709, int *c)      // B, G, R
{
    int y, u, v; Yuv(bx, by, &y, &u, &v);
    const double Y = (y - 16) * 255 / 219., U = (u - 128) * 255 / 224., V = (v - 128) * 255 / 224., kr = m709 ? .2126 : .299, kb = m709 ? .0722 : .114, kg = 1 - kr - kb;
    c[2] = Mete(Y + 2 * (1 - kr) * V); c[0] = Mete(Y + 2 * (1 - kb) * U); c[1] = Mete(Y - 2 * kb * (1 - kb) / kg * U - 2 * kr * (1 - kr) / kg * V);
}
static int VideoPrueba(ID3D11Device *d, ID3D11DeviceContext *c)
{
    int mal = 0; HRESULT h; UINT n = 0; ID3D11VideoDevice *vd = nullptr; ID3D11VideoContext *vc = nullptr;
#define PV(x) do { h = (x); if (FAILED(h)) { Apunta("  MAL %s: %08lX (motivo %08lX)", #x, (unsigned long)h, (unsigned long)d->GetDeviceRemovedReason()); Apunta("VIDEO: MAL"); return 1; } } while (0)
    h = d->CheckFormatSupport(DXGI_FORMAT_NV12, &n); Apunta("NV12: %08lX, sirve para %08X", (unsigned long)h, n);
    PV(d->QueryInterface(__uuidof(ID3D11VideoDevice), (void **)&vd)); PV(c->QueryInterface(__uuidof(ID3D11VideoContext), (void **)&vc));
    Apunta("ID3D11VideoDevice: si; codecs que descodifica: %u", vd->GetVideoDecoderProfileCount());
    // la imagen de prueba
    static unsigned char img[VA_ * VL_ * 3 / 2];
    for (int y = 0; y < VL_; y++) for (int x = 0; x < VA_; x++) { int Y, U, V; Yuv(x * BX / VA_, y * BY / VL_, &Y, &U, &V); img[y * VA_ + x] = (unsigned char)Y; if (!(x & 1) && !(y & 1)) { unsigned char *p = img + VA_ * VL_ + y / 2 * VA_ + x; p[0] = (unsigned char)U; p[1] = (unsigned char)V; } }
    D3D11_TEXTURE2D_DESC t = { VA_, VL_, 1, 2, DXGI_FORMAT_NV12, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET }; ID3D11Texture2D *in, *le, *rgb, *lergb, *nv2, *le2, *sube;
    PV(d->CreateTexture2D(&t, nullptr, &in)); c->UpdateSubresource(in, 1, nullptr, img, VA_, VA_ * VL_ * 3 / 2);
    t.ArraySize = 1; t.BindFlags = 0; t.Usage = D3D11_USAGE_STAGING; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE; PV(d->CreateTexture2D(&t, nullptr, &le));
    D3D11_MAPPED_SUBRESOURCE m;
    auto igual = [&](const char *q) { PV(c->Map(le, 0, D3D11_MAP_READ, 0, &m)); int k = 0; for (int y = 0; y < VL_ * 3 / 2; y++) for (int x = 0; x < VA_; x++) k += ((unsigned char *)m.pData)[y * m.RowPitch + x] != img[y * VA_ + x]; c->Unmap(le, 0); Apunta("  %-34s %s (%d puntos distintos)", q, k ? "MAL" : "bien", k); if (k) mal++; return 0; };
    c->CopySubresourceRegion(le, 0, 0, 0, 0, in, 1, nullptr); if (igual("subir, copiar y leer NV12")) return 1;
    PV(c->Map(le, 0, D3D11_MAP_WRITE, 0, &m)); for (int y = 0; y < VL_ * 3 / 2; y++) memcpy((char *)m.pData + y * m.RowPitch, img + y * VA_, VA_); c->Unmap(le, 0);
    c->CopySubresourceRegion(in, 0, 0, 0, 0, le, 0, nullptr); c->CopySubresourceRegion(le, 0, 0, 0, 0, in, 0, nullptr); if (igual("escribir desde la CPU")) return 1;
    t.Usage = D3D11_USAGE_DYNAMIC; t.BindFlags = D3D11_BIND_SHADER_RESOURCE; t.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE; PV(d->CreateTexture2D(&t, nullptr, &sube));
    PV(c->Map(sube, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)); for (int y = 0; y < VL_ * 3 / 2; y++) memcpy((char *)m.pData + y * m.RowPitch, img + y * VA_, VA_); c->Unmap(sube, 0); c->CopyResource(le, sube); if (igual("imagen dinamica")) return 1;
    for (int p = 0; p < 2; p++) {       // cada plano, como lo lee un navegador
        D3D11_SHADER_RESOURCE_VIEW_DESC s = {}; ID3D11ShaderResourceView *v; s.Format = p ? DXGI_FORMAT_R8G8_UNORM : DXGI_FORMAT_R8_UNORM; s.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY; s.Texture2DArray.MipLevels = 1; s.Texture2DArray.ArraySize = 1; s.Texture2DArray.FirstArraySlice = 1;
        h = d->CreateShaderResourceView(in, &s, &v); Apunta("  vista del plano %d: %s %08lX", p, FAILED(h) ? "MAL" : "bien", (unsigned long)h); if (FAILED(h)) mal++; else v->Release();
    }
    // procesador
    D3D11_VIDEO_PROCESSOR_CONTENT_DESC cd = {}; cd.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE; cd.InputFrameRate = cd.OutputFrameRate = { 30, 1 }; cd.InputWidth = VA_; cd.InputHeight = VL_; cd.OutputWidth = 1280; cd.OutputHeight = 768; cd.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
    ID3D11VideoProcessorEnumerator *en; ID3D11VideoProcessor *vp; ID3D11VideoProcessorInputView *vi; ID3D11VideoProcessorOutputView *vo, *vo2; D3D11_VIDEO_PROCESSOR_CAPS k;
    PV(vd->CreateVideoProcessorEnumerator(&cd, &en)); PV(en->GetVideoProcessorCaps(&k)); Apunta("  procesador: aparato %X, funciones %X, canales %u", k.DeviceCaps, k.FeatureCaps, k.MaxInputStreams);
    UINT f1 = 0, f2 = 0; en->CheckVideoProcessorFormat(DXGI_FORMAT_NV12, &f1); en->CheckVideoProcessorFormat(DXGI_FORMAT_B8G8R8A8_UNORM, &f2); Apunta("  formatos: NV12 %u, BGRA %u", f1, f2);
    PV(vd->CreateVideoProcessor(en, 0, &vp));
    D3D11_TEXTURE2D_DESC r = { 1280, 768, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE }; PV(d->CreateTexture2D(&r, nullptr, &rgb));
    r.BindFlags = 0; r.Usage = D3D11_USAGE_STAGING; r.CPUAccessFlags = D3D11_CPU_ACCESS_READ; PV(d->CreateTexture2D(&r, nullptr, &lergb));
    D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC id = {}; id.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D; id.Texture2D.ArraySlice = 1; PV(vd->CreateVideoProcessorInputView(in, en, &id, &vi));
    D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC od = {}; od.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D; PV(vd->CreateVideoProcessorOutputView(rgb, en, &od, &vo));
    D3D11_VIDEO_PROCESSOR_STREAM st = {}; st.Enable = TRUE; st.pInputSurface = vi; D3D11_VIDEO_PROCESSOR_COLOR_SPACE cs = {}, sal = {};
    // compara el centro de cada cuadro: el origen "o" (en puntos del video) sale en "q" con giro g
    auto mira = [&](const char *que, RECT o, RECT q, int g, bool m709, int fx, int fy, const int *fondo) {
        c->CopyResource(lergb, rgb); PV(c->Map(lergb, 0, D3D11_MAP_READ, 0, &m)); int peor = 0, k = 0;
        for (int by = 0; by < BY; by++) for (int bx = 0; bx < BX; bx++) {
            const double cx = (bx + .5) * VA_ / BX, cy = (by + .5) * VL_ / BY; if (cx < o.left || cx >= o.right || cy < o.top || cy >= o.bottom) continue;
            double u = (cx - o.left) / (o.right - o.left), v = (cy - o.top) / (o.bottom - o.top), a = u, b = v; if (g == 1) { a = 1 - v; b = u; } else if (g == 2) { a = 1 - u; b = 1 - v; } else if (g == 3) { a = v; b = 1 - u; }
            const unsigned char *p = (unsigned char *)m.pData + (int)(q.top + b * (q.bottom - q.top)) * m.RowPitch + (int)(q.left + a * (q.right - q.left)) * 4; int e[3]; Rgb(bx, by, m709, e); int z = 0; for (int i = 0; i < 3; i++) z = std::max(z, abs(p[i] - e[i])); peor = std::max(peor, z); if (z > 4 && !k++) Apunta("    cuadro %d,%d: sale %d %d %d y era %d %d %d", bx, by, p[2], p[1], p[0], e[2], e[1], e[0]);
        }
        if (fondo) { const unsigned char *p = (unsigned char *)m.pData + fy * m.RowPitch + fx * 4; for (int i = 0; i < 3; i++) if (abs(p[i] - fondo[i]) > 2) { Apunta("    fondo: sale %d %d %d", p[2], p[1], p[0]); k++; break; } }
        c->Unmap(lergb, 0); Apunta("  %-34s %s (diferencia mayor %d)", que, k ? "MAL" : "bien", peor); if (k) mal++; return 0; };
    const RECT ent = { 0, 0, VA_, VL_ }, tod = { 0, 0, 1280, 768 }, rec = { 80, 64, 560, 320 }, cen = { 200, 100, 1000, 700 };
    vc->VideoProcessorSetStreamColorSpace(vp, 0, &cs); vc->VideoProcessorSetOutputColorSpace(vp, &sal);      // sin esto Windows pide RGB de 16 a 235
    PV(vc->VideoProcessorBlt(vp, vo, 0, 1, &st)); if (mira("a RGB, al doble (601)", ent, tod, 0, false, 0, 0, nullptr)) return 1;
    cs.YCbCr_Matrix = 1; vc->VideoProcessorSetStreamColorSpace(vp, 0, &cs); vc->VideoProcessorSetOutputColorSpace(vp, &sal);
    PV(vc->VideoProcessorBlt(vp, vo, 0, 1, &st)); if (mira("a RGB, al doble (709)", ent, tod, 0, true, 0, 0, nullptr)) return 1;
    D3D11_VIDEO_COLOR bg = {}; bg.RGBA = { 1.f, .5f, 0.f, 1.f }; const int fo[3] = { 0, 128, 255 }; vc->VideoProcessorSetOutputBackgroundColor(vp, FALSE, &bg);
    vc->VideoProcessorSetStreamSourceRect(vp, 0, TRUE, &rec); vc->VideoProcessorSetStreamDestRect(vp, 0, TRUE, &cen);
    PV(vc->VideoProcessorBlt(vp, vo, 0, 1, &st)); if (mira("un trozo, con fondo", rec, cen, 0, true, 20, 20, fo)) return 1;
    vc->VideoProcessorSetStreamSourceRect(vp, 0, FALSE, nullptr);
    for (int g = 1; g < 4; g++) { char q[40]; snprintf(q, sizeof(q), "girado %d grados", g * 90); vc->VideoProcessorSetStreamRotation(vp, 0, TRUE, (D3D11_VIDEO_PROCESSOR_ROTATION)g); PV(vc->VideoProcessorBlt(vp, vo, 0, 1, &st)); if (mira(q, ent, cen, g, true, 20, 20, fo)) return 1; }
    vc->VideoProcessorSetStreamRotation(vp, 0, FALSE, D3D11_VIDEO_PROCESSOR_ROTATION_IDENTITY); vc->VideoProcessorSetStreamDestRect(vp, 0, FALSE, nullptr);
    // NV12 a NV12 a la mitad
    t.Width = VA_ / 2; t.Height = VL_ / 2; t.Usage = D3D11_USAGE_DEFAULT; t.CPUAccessFlags = 0; t.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE; PV(d->CreateTexture2D(&t, nullptr, &nv2)); t.Usage = D3D11_USAGE_STAGING; t.BindFlags = 0; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ; PV(d->CreateTexture2D(&t, nullptr, &le2));
    PV(vd->CreateVideoProcessorOutputView(nv2, en, &od, &vo2)); vc->VideoProcessorSetOutputColorSpace(vp, &cs); PV(vc->VideoProcessorBlt(vp, vo2, 0, 1, &st)); c->CopyResource(le2, nv2); PV(c->Map(le2, 0, D3D11_MAP_READ, 0, &m));
    { int kk = 0, peor = 0; for (int by = 0; by < BY; by++) for (int bx = 0; bx < BX; bx++) { int Y, U, V, x = bx * 40 + 20, y = by * 32 + 16; Yuv(bx, by, &Y, &U, &V); const unsigned char *p = (unsigned char *)m.pData, *q = p + m.RowPitch * (VL_ / 2 + y / 2) + (x & ~1); const int z = std::max(abs(p[y * m.RowPitch + x] - Y), std::max(abs(q[0] - U), abs(q[1] - V))); peor = std::max(peor, z); if (z > 2) kk++; } c->Unmap(le2, 0); Apunta("  %-34s %s (diferencia mayor %d)", "NV12 a la mitad", kk ? "MAL" : "bien", peor); if (kk) mal++; }
    vc->VideoProcessorSetOutputColorSpace(vp, &sal);
    { double t0 = Hora(); const int N = 120; for (int i = 0; i < N; i++) { c->Map(sube, 0, D3D11_MAP_WRITE_DISCARD, 0, &m); for (int y = 0; y < VL_ * 3 / 2; y++) memcpy((char *)m.pData + y * m.RowPitch, img + y * VA_, VA_); c->Unmap(sube, 0); c->CopySubresourceRegion(in, 1, 0, 0, 0, sube, 0, nullptr); vc->VideoProcessorBlt(vp, vo, 0, 1, &st); } c->CopyResource(lergb, rgb); c->Map(lergb, 0, D3D11_MAP_READ, 0, &m); c->Unmap(lergb, 0); Apunta("  subir y pasar a RGB: %.1f ms por imagen", (Hora() - t0) * 1000 / N); }
    Apunta("VIDEO: %s", mal ? "MAL" : "TODO BIEN"); vd->Release(); vc->Release(); return mal;
#undef PV
}
