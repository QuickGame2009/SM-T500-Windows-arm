// Lo que Direct3D 10.1 anade a 10.0, tambien contra WARP: gather, nivel de detalle, listas de cubos, 4 muestras por punto y mezcla distinta en cada imagen.
#pragma once
#define C1 "struct V { float4 p : SV_Position; float2 u : U; }; SamplerState s : register(s0); Texture2D t : register(t0); TextureCubeArray ca : register(t1); Texture2DArray ta : register(t2); Texture2DMS<float4> tm : register(t3); Texture2DMS<float> tz : register(t4);\n"
#define LEE C1 "float4 main(V i) : SV_Target { int2 p = i.p.xy; return tm.Load(p / 2, (p.x & 1) + (p.y & 1) * 2); }"
struct Uno { const char *nombre, *ps, *tri; };     // tri: con que se pinta el triangulo en la imagen de 4 muestras; nullptr: no hace falta
static const Uno UNOS[] = {
    { "gather", C1 "float4 main(V i) : SV_Target { return i.u.y < .5 ? t.Gather(s, i.u * 1.3) : t.Gather(s, i.u, int2(1, -2)).wzyx; }", nullptr },
    { "nivel de detalle", C1 "float4 main(V i) : SV_Target { float2 u = i.u * i.u * 6; return float4(t.CalculateLevelOfDetail(s, u) / 8, t.CalculateLevelOfDetailUnclamped(s, u) / 16 + .5, 0, 1); }", nullptr },
    { "lista de cubos", C1 "float4 main(V i) : SV_Target { return ca.Sample(s, float4(i.u * 2 - 1, i.u.x * 3 - 1, i.u.y < .5 ? 0 : 1)); }", nullptr },
    { "cubo como lista", C1 "float4 main(V i) : SV_Target { return ta.Sample(s, float3(i.u, floor(i.u.x * 6))); }", nullptr },
    { "4 muestras juntas", nullptr, C1 "float4 main(V i) : SV_Target { return float4(i.u, .5, 1); }" },
    { "4 muestras sueltas", LEE, C1 "float4 main(V i) : SV_Target { return float4(i.u, .5, 1); }" },
    { "una vez por muestra", LEE, C1 "float4 main(V i, uint n : SV_SampleIndex) : SV_Target { return float4(n / 3.0, frac(i.p.xy), 1); }" },
    { "valor en cada muestra", LEE, C1 "float4 main(float4 p : SV_Position, sample float2 u : U) : SV_Target { return float4(frac(u * 32), 0, 1); }" },
    { "mascara de muestras", LEE, C1 "float4 main(V i, out uint m : SV_Coverage) : SV_Target { m = ((uint)i.p.x / 4) & 15; return float4(1, i.u, 1); }" },
    { "profundidad por muestra", C1 "float4 main(V i) : SV_Target { int2 p = i.p.xy; uint w, h, n; tz.GetDimensions(w, h, n); return float4(tz.Load(p / 2, (p.x & 1) + (p.y & 1) * 2), n / 8.0, tm.GetSamplePosition(p.x & 3) + .5); }", C1 "float4 main(V i) : SV_Target { return 1; }" },
    { "mezcla en cada imagen", C1 "struct O { float4 a : SV_Target0, b : SV_Target1; }; O main(V i) { O o; o.a = float4(i.u, 1, .5); o.b = float4(i.u.yx, .3, .25); return o; }", nullptr },
};
static const int N1 = sizeof(UNOS) / sizeof(*UNOS);
static bool PintaUno(ID3D11Device *d, ID3D11DeviceContext *c, int k, unsigned char *out)
{
    const Uno &e = UNOS[k]; HRESULT h; ID3DBlob *b; ID3D11VertexShader *vs, *vt; ID3D11PixelShader *ps = nullptr, *pt; const bool dos = k == N1 - 1;
    c->ClearState();
    VP(Shader(VS_TODO, PERFIL("vs_4_1"), &b)); VP(d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs));
    if (e.ps) { VP(Shader(e.ps, PERFIL("ps_4_1"), &b)); VP(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps)); }
    ID3D11Texture2D *rt[2], *le, *tx, *cu, *ms, *mz; ID3D11RenderTargetView *rv[2], *mv; ID3D11DepthStencilView *zv; ID3D11ShaderResourceView *sv[5] = {};
    D3D11_TEXTURE2D_DESC td = { (UINT)LE, (UINT)LE, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET };
    for (int i = 0; i < 2; i++) { VP(d->CreateTexture2D(&td, nullptr, &rt[i])); VP(d->CreateRenderTargetView(rt[i], nullptr, &rv[i])); }
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; VP(d->CreateTexture2D(&td, nullptr, &le));
    static unsigned char px[64][64][4], cb[12][16][16][4]; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { px[y][x][0] = (unsigned char)(x * 4); px[y][x][1] = (unsigned char)(y * 4); px[y][x][2] = (x ^ y) & 8 ? 255 : 0; px[y][x][3] = 255; }
    for (int f = 0; f < 12; f++) for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) { cb[f][y][x][0] = (unsigned char)(f * 20); cb[f][y][x][1] = (unsigned char)(x * 16); cb[f][y][x][2] = (unsigned char)(y * 16); cb[f][y][x][3] = 255; }
    D3D11_TEXTURE2D_DESC t = { 64, 64, 0, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, D3D11_RESOURCE_MISC_GENERATE_MIPS }; VP(d->CreateTexture2D(&t, nullptr, &tx)); VP(d->CreateShaderResourceView(tx, nullptr, &sv[0])); c->UpdateSubresource(tx, 0, nullptr, px, 256, 0); c->GenerateMips(sv[0]);
    t = { 16, 16, 1, 12, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_TEXTURECUBE }; D3D11_SUBRESOURCE_DATA da[12]; for (int f = 0; f < 12; f++) da[f] = { cb[f], 64 }; VP(d->CreateTexture2D(&t, da, &cu));
    D3D11_SHADER_RESOURCE_VIEW_DESC vd = {}; vd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY; vd.TextureCubeArray.MipLevels = 1; vd.TextureCubeArray.NumCubes = 2; VP(d->CreateShaderResourceView(cu, &vd, &sv[1]));
    vd = {}; vd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY; vd.Texture2DArray.MipLevels = 1; vd.Texture2DArray.FirstArraySlice = 3; vd.Texture2DArray.ArraySize = 6; VP(d->CreateShaderResourceView(cu, &vd, &sv[2]));
    ID3D11SamplerState *ss; D3D11_SAMPLER_DESC sa = {}; sa.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sa.AddressU = sa.AddressV = sa.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; sa.MaxLOD = D3D11_FLOAT32_MAX; sa.ComparisonFunc = D3D11_COMPARISON_NEVER; VP(d->CreateSamplerState(&sa, &ss));
    ID3D11RasterizerState *rs; D3D11_RASTERIZER_DESC ra = {}; ra.FillMode = D3D11_FILL_SOLID; ra.CullMode = D3D11_CULL_NONE; ra.DepthClipEnable = TRUE; VP(d->CreateRasterizerState(&ra, &rs)); c->RSSetState(rs);
    const float neg[4] = { .1f, .1f, .2f, 1 }; c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->VSSetShader(vs, nullptr, 0); c->PSSetSamplers(0, 1, &ss);
    if (e.tri) {
        UINT q = 0; d->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM, 4, &q); if (!q) { Apunta("  sin 4 muestras"); return false; }
        const UINT L = e.ps ? LE / 2 : LE; const D3D11_VIEWPORT vm = { 0, 0, (float)L, (float)L, 0, 1 };
        VP(Shader(C1 "V main(uint i : SV_VertexID) { V o; o.u = float2(i & 1, i >> 1); o.p = float4(i == 0 ? -.9 : i == 1 ? .8 : -.3, i == 0 ? -.7 : i == 1 ? -.4 : .95, .2 + i * .3, 1); return o; }", PERFIL("vs_4_1"), &b)); VP(d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vt));
        VP(Shader(e.tri, PERFIL("ps_4_1"), &b)); VP(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &pt));
        t = { L, L, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 4, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE }; VP(d->CreateTexture2D(&t, nullptr, &ms)); VP(d->CreateRenderTargetView(ms, nullptr, &mv)); VP(d->CreateShaderResourceView(ms, nullptr, &sv[3]));
        t.Format = DXGI_FORMAT_R24G8_TYPELESS; t.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE; VP(d->CreateTexture2D(&t, nullptr, &mz));
        D3D11_DEPTH_STENCIL_VIEW_DESC dz = {}; dz.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; dz.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS; VP(d->CreateDepthStencilView(mz, &dz, &zv)); vd = {}; vd.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS; vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS; VP(d->CreateShaderResourceView(mz, &vd, &sv[4]));
        c->ClearRenderTargetView(mv, neg); c->ClearDepthStencilView(zv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0); c->OMSetRenderTargets(1, &mv, zv); c->RSSetViewports(1, &vm); c->VSSetShader(vt, nullptr, 0); c->PSSetShader(pt, nullptr, 0); c->Draw(3, 0); c->OMSetRenderTargets(0, nullptr, nullptr);
        if (!e.ps) c->ResolveSubresource(rt[0], 0, ms, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
    }
    if (e.ps) {
        const D3D11_VIEWPORT vp = { 0, 0, (float)LE, (float)LE, 0, 1 }; c->ClearRenderTargetView(rv[0], neg); c->ClearRenderTargetView(rv[1], neg); c->OMSetRenderTargets(dos ? 2 : 1, rv, nullptr); c->RSSetViewports(1, &vp); c->PSSetShaderResources(0, 5, sv);
        if (dos) { ID3D11BlendState *bs; D3D11_BLEND_DESC bl = {}; bl.IndependentBlendEnable = TRUE; bl.RenderTarget[0] = { FALSE, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL }; bl.RenderTarget[1] = { TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD, 13 }; VP(d->CreateBlendState(&bl, &bs)); c->OMSetBlendState(bs, nullptr, ~0u); }
        c->VSSetShader(vs, nullptr, 0); c->PSSetShader(ps, nullptr, 0); c->Draw(3, 0);
    }
    D3D11_MAPPED_SUBRESOURCE mp; c->CopyResource(le, rt[dos]); VP(c->Map(le, 0, D3D11_MAP_READ, 0, &mp)); for (int y = 0; y < LE; y++) memcpy(out + y * LE * 4, (char *)mp.pData + y * mp.RowPitch, LE * 4); c->Unmap(le, 0);
    c->ClearState(); c->Flush(); return true;
}
static int ComparaUno(ID3D11Device *d, ID3D11DeviceContext *c)
{
    static unsigned char A[LE * LE * 4], B[LE * LE * 4]; static unsigned hoja[LE * 2][LE * N1]; ID3D11Device *wd; ID3D11DeviceContext *wc; const D3D_FEATURE_LEVEL fl = g_Nivel; int mal = 0;
    if (d->GetFeatureLevel() < fl) { Apunta("DIRECT3D 10.1: NO"); return 1; }
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &wd, nullptr, &wc))) { Apunta("no hay WARP"); return 1; }
    for (int k = 0; k < N1; k++) {
        g_Turno = g_Turno + 1; memset(A, 0, sizeof(A)); if (!PintaUno(wd, wc, k, B)) { Apunta("  WARP no puede: %s", UNOS[k].nombre); continue; }
        if (!PintaUno(d, c, k, A)) { mal++; Apunta("  10.1 %2d %-24s NO SE PUEDE", k, UNOS[k].nombre); continue; }
        int dis = 0, max = 0; for (int i = 0; i < LE * LE; i++) { int m = 0; for (int j = 0; j < 4; j++) m = std::max(m, abs(A[i * 4 + j] - B[i * 4 + j])); if (m > 3) dis++; max = std::max(max, m); }
        const bool ok = dis < LE * LE / 50; if (!ok) mal++; Apunta("  10.1 %2d %-24s %s: %d puntos distintos, como mucho %d", k, UNOS[k].nombre, ok ? "bien" : "MAL", dis, max);
        for (int y = 0; y < LE; y++) for (int x = 0; x < LE; x++) { const unsigned char *u = A + (y * LE + x) * 4, *v = B + (y * LE + x) * 4; hoja[y][k * LE + x] = u[0] << 16 | u[1] << 8 | u[2]; hoja[LE + y][k * LE + x] = v[0] << 16 | v[1] << 8 | v[2]; }
    }
    char nm[MAX_PATH + 12]; snprintf(nm, sizeof(nm), "%s.uno.bmp", g_Sal);
    if (FILE *f = fopen(nm, "wb")) { BITMAPFILEHEADER fh = { 0x4D42, 54 + (DWORD)sizeof(hoja), 0, 0, 54 }; BITMAPINFOHEADER bh = { 40, LE * N1, -LE * 2, 1, 32 }; fwrite(&fh, 14, 1, f); fwrite(&bh, 40, 1, f); fwrite(hoja, sizeof(hoja), 1, f); fclose(f); }
    Apunta("DIRECT3D 10.1: %d mal de %d", mal, N1); return mal;
}
