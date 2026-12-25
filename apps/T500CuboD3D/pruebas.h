// Escenas pequeñas de 128x128, cada una con algo distinto de Direct3D 10: se pintan con la GPU y con WARP y se comparan punto a punto.
#pragma once
struct Escena { const char *nombre, *vs, *gs, *ps; };
#define COMUN "Texture2D t : register(t0); Texture2D<uint4> tu : register(t1); Texture2DArray ta : register(t2); Texture2D tz : register(t5); SamplerState s : register(s0); SamplerState sp : register(s1); SamplerComparisonState sc : register(s2);\n" \
    "cbuffer A : register(b0) { float4 a[4]; int n; }; cbuffer B : register(b1) { float4 b[8]; }; cbuffer D : register(b3) { float4 d; };\n" \
    "struct V { float4 p : SV_Position; float2 u : U; };\n"
#define VS_TODO COMUN "V main(uint i : SV_VertexID) { V o; o.u = float2((i << 1) & 2, i & 2); o.p = float4(o.u * float2(2, -2) + float2(-1, 1), .5, 1); return o; }"
static const Escena ESCENAS[] = {
    { "colores", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return float4(i.u, i.p.x / 128, 1) * d; }" },
    { "switch y bucles", VS_TODO, nullptr, COMUN
      "float4 main(V i) : SV_Target { int k = (int)(i.u.x * 6), q = (int)(i.u.y * 8); float4 r = 0;\n"
      "[loop] for (int j = 0; j < q; j++) { if (k == 5 && j == 2) continue; switch (k) { case 0: r.x += .1; break; case 1: if (j & 1) break; r.y += .2; break; case 2: case 3: r.z += .1; break; default: r.xy += .05; break; } if (j > 5) break; r.w += .1; } return r; }" },
    { "texturas", VS_TODO, nullptr, COMUN
      "float4 main(V i) : SV_Target { float2 u = i.u * 3; if (i.u.y < .25) return t.Sample(s, u); if (i.u.y < .5) return t.SampleLevel(sp, u, 1).bgra; if (i.u.y < .75) return t.SampleGrad(s, u, float2(.05, 0), float2(0, .05)); return t.SampleBias(sp, u, 1.0) + ta.Sample(sp, float3(i.u, 1)) * .3; }" },
    { "comparar profundidad", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return float4(tz.SampleCmpLevelZero(sc, i.u, .5), tz.SampleCmp(sc, i.u, i.u.x), tz.Sample(sp, i.u).x, 1); }" },
    { "Load y GetDimensions", VS_TODO, nullptr, COMUN
      "float4 main(V i) : SV_Target { uint w, h, l, x, y, z, m; t.GetDimensions(0, w, h, l); ta.GetDimensions(1, x, y, z, m); float4 r = t.Load(int3(i.p.xy, 0) % int3(64, 64, 1)); r += tu.Load(int3((int2)i.p.xy & 15, 0)) / 512.0; if (i.u.y > .8) r = float4(w / 256.0, l / 16.0, (x + z) / 128.0, m / 16.0); return r; }" },
    { "listas con indice", VS_TODO, nullptr, COMUN
      "static const float4 k[5] = { { 1, 0, 0, 1 }, { 0, 1, 0, 1 }, { 0, 0, 1, 1 }, { 1, 1, 0, 1 }, { .2, .4, .6, 1 } };\n"
      "float4 main(V i) : SV_Target { float4 v[6]; for (int j = 0; j < 6; j++) v[j] = b[j] * i.u.x; int q = (int)(i.u.x * 5), w = (int)(i.u.y * 4); v[q] += .2; return i.u.y < .5 ? k[q] * a[w] : v[(q + w) % 6] + a[n]; }" },
    { "enteros", VS_TODO, nullptr, COMUN
      "float4 main(V i) : SV_Target { uint x = (uint)i.p.x, y = (uint)i.p.y; int z = (int)x - 64; return float4(((x * 7 + y) % 13) / 13.0, ((x ^ y) >> 2) / 32.0, (z / 5) / 13.0 + .5, (asuint(i.p.x) >> 20 & 15) / 15.0); }" },
    { "matematicas", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { float2 u = i.u * 4; float q, r; sincos(u.x, q, r); return float4(q * .5 + .5, frac(sqrt(u.y) + r), exp2(-u.x) * log2(u.y + 1), saturate(pow(i.u.x, 2.2))) + ddx(i.u.x) * 8; }" },
    { "discard y cara", VS_TODO, nullptr, COMUN "float4 main(V i, bool f : SV_IsFrontFace) : SV_Target { if (((uint)i.p.x / 8 + (uint)i.p.y / 8) & 1) discard; return f ? float4(0, 1, 0, 1) : float4(1, 0, 0, 1); }" },
    { "geometria", COMUN "V main(uint i : SV_VertexID) { V o; o.p = float4((i & 3) * .5 - .75, (i >> 2) * .5 - .75, .5, 1); o.u = float2(i / 16.0, 1); return o; }",
      COMUN "[maxvertexcount(4)] void main(point V p[1], uint id : SV_PrimitiveID, inout TriangleStream<V> o) { V v; for (int j = 0; j < 4; j++) { v.p = p[0].p + float4((j & 1) * .4 - .2, (j >> 1) * .4 - .2, 0, 0); v.u = float2(p[0].u.x, (id & 3) / 3.0); o.Append(v); } o.RestartStrip(); }",
      COMUN "float4 main(V i) : SV_Target { return float4(i.u, .5, 1); }" },
    { "a[] fijo", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return i.u.x < .5 ? a[0] + a[1] * i.u.y : a[2] + a[3] * i.u.y; }" },
    { "a[] con indice", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return a[(int)(i.u.y * 4)] + i.u.x * .1; }" },
    { "a[n], n fijo", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return a[n] + i.u.x * .1; }" },
    { "b[] con indice", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return b[(int)(i.u.y * 8)] + i.u.x * .1; }" },
    { "lista del shader", VS_TODO, nullptr, COMUN "static const float4 k[5] = { { 1, 0, 0, 1 }, { 0, 1, 0, 1 }, { 0, 0, 1, 1 }, { 1, 1, 0, 1 }, { .2, .4, .6, 1 } }; float4 main(V i) : SV_Target { return k[(int)(i.u.x * 5)] * i.u.y; }" },
    { "solo Load", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return t.Load(int3((int2)i.p.xy & 63, 0)); }" },
    { "Load de enteros", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return tu.Load(int3((int2)i.p.xy & 15, 0)) / 15.0; }" },
    { "tamano de textura", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { uint w, h, l, x, y, z, m; t.GetDimensions(0, w, h, l); ta.GetDimensions(1, x, y, z, m); return i.u.x < .5 ? float4(w / 256.0, h / 128.0, l / 16.0, 1) : float4(x / 64.0, z / 4.0, m / 4.0, 1); }" },
    { "matriz de texturas", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return ta.Sample(sp, float3(i.u, i.u.x * 1.9)); }" },
    { "solo comparar", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return i.u.x < .5 ? tz.SampleCmpLevelZero(sc, i.u, .5) : tz.Sample(sp, i.u).xxxx; }" },
};
// solo con nivel 11_0
static const Escena ESCENAS11[] = {
    { "bits", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { uint x = (uint)i.p.x * 2657 + (uint)i.p.y * 40503; int z = (int)x - 2000000; return float4(countbits(x) / 32.0, firstbithigh(x) / 32.0, firstbitlow(x) / 32.0, 1) * .5 + float4((reversebits(x) >> 24) / 255.0, firstbithigh(z) / 32.0, ((x >> 5) & 63) / 63.0, 0) * .5; }" },
    { "campos y medias", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { uint x = (uint)i.p.x * 77 + (uint)i.p.y; int s = (int)(x << 20) >> 26; uint h = f32tof16(i.u.x * 3.7); return float4((x >> 3 & 31) / 31.0, s / 64.0 + .5, f16tof32(h) / 4, (h & 255) / 255.0); }" },
    { "derivadas y 1/x", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { float v = i.u.x * i.u.x + i.u.y; return float4(ddx_fine(v) * 40, ddy_coarse(i.u.y) * 60, rcp(i.u.x + 1.5), abs(ddx_coarse(i.u.x)) * 60); }" },
    { "gather 5.0", VS_TODO, nullptr, COMUN "float4 main(V i) : SV_Target { return i.u.y < .5 ? t.GatherGreen(sp, i.u) : t.GatherBlue(sp, i.u, int2(i.u.x * 3, 1)); }" },
};
static const int LE = 128;

template <class T> static void Suelta(T *&p) { if (p) p->Release(); p = nullptr; }
static HRESULT Shader(const char *f, const char *perfil, ID3DBlob **b)
{
    ID3DBlob *e = nullptr; const HRESULT h = D3DCompile(f, strlen(f), nullptr, nullptr, nullptr, "main", perfil, 0, 0, b, &e);
    if (FAILED(h)) Apunta("  HLSL: %s", e ? (char *)e->GetBufferPointer() : "?");
    return h;
}
#define VP(x) do { h = (x); if (FAILED(h)) { Apunta("  no va: %s (%08lX)", #x, (unsigned long)h); return false; } } while (0)

// Pinta la escena k en out (RGBA).  k == numero de escenas: mezcla, profundidad, plantilla, recorte, indices y repeticiones
static volatile int g_Turno; static int g_Desde;
static bool PintaEscena(ID3D11Device *d, ID3D11DeviceContext *c, int k, unsigned char *out)
{
    HRESULT h; const int N = sizeof(ESCENAS) / sizeof(*ESCENAS); const bool mez = k == N;
    static const Escena M = { "mezcla y profundidad", COMUN "cbuffer Q : register(b2) { float4 q; }; V main(uint i : SV_VertexID, uint n : SV_InstanceID, float3 p : P) { V o; o.p = float4(p.xy * .5 + float2(n * .4 - .5, n * .2 - .3), .2 + n * .2 + p.z * .1, 1); o.u = float2(n / 4.0, i / 4.0); return o; }", nullptr, COMUN "float4 main(V i) : SV_Target { return float4(i.u, .5, .6); }" };
    const Escena &e = mez ? M : k > N ? ESCENAS11[k - N - 1] : ESCENAS[k];
    c->ClearState();
    ID3D11Texture2D *rt, *le, *zt; ID3D11RenderTargetView *rv; ID3D11DepthStencilView *zv; ID3DBlob *b, *vb; ID3D11VertexShader *vs; ID3D11PixelShader *ps; ID3D11GeometryShader *gs = nullptr;
    D3D11_TEXTURE2D_DESC td = { (UINT)LE, (UINT)LE, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET }; VP(d->CreateTexture2D(&td, nullptr, &rt)); VP(d->CreateRenderTargetView(rt, nullptr, &rv));
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; VP(d->CreateTexture2D(&td, nullptr, &le));
    td.Usage = D3D11_USAGE_DEFAULT; td.CPUAccessFlags = 0; td.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; td.BindFlags = D3D11_BIND_DEPTH_STENCIL; VP(d->CreateTexture2D(&td, nullptr, &zt)); VP(d->CreateDepthStencilView(zt, nullptr, &zv));
    VP(Shader(e.vs, PERFIL("vs_4_0"), &vb)); VP(d->CreateVertexShader(vb->GetBufferPointer(), vb->GetBufferSize(), nullptr, &vs));
    VP(Shader(e.ps, PERFIL("ps_4_0"), &b)); VP(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps));
    if (e.gs) { VP(Shader(e.gs, PERFIL("gs_4_0"), &b)); VP(d->CreateGeometryShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &gs)); }
    // texturas
    static unsigned char px[64][64][4], ar[2][32][32][4]; static unsigned pu[16][16][4]; static float pz[64][64]; static bool he;
    if (!he) { he = true; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { px[y][x][0] = (unsigned char)(x * 4); px[y][x][1] = (unsigned char)(y * 4); px[y][x][2] = (unsigned char)((x ^ y) & 8 ? 255 : 0); px[y][x][3] = 255; pz[y][x] = (x + y) / 128.f; pu[y & 15][x & 15][0] = x & 15; pu[y & 15][x & 15][1] = y & 15; pu[y & 15][x & 15][2] = (x * y) & 15; ar[y & 1][y >> 1][x >> 1][x & 1] = (unsigned char)(x * y); } }
    ID3D11Texture2D *tx[4]; ID3D11ShaderResourceView *sv[6] = {}, *v4[4];
    D3D11_TEXTURE2D_DESC t = { 64, 64, 0, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, D3D11_RESOURCE_MISC_GENERATE_MIPS }; VP(d->CreateTexture2D(&t, nullptr, &tx[0]));
    VP(d->CreateShaderResourceView(tx[0], nullptr, &v4[0])); c->UpdateSubresource(tx[0], 0, nullptr, px, 256, 0); c->GenerateMips(v4[0]);
    t = { 16, 16, 1, 1, DXGI_FORMAT_R32G32B32A32_UINT, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE }; D3D11_SUBRESOURCE_DATA da[2] = { { pu, 256 } }; VP(d->CreateTexture2D(&t, da, &tx[1])); VP(d->CreateShaderResourceView(tx[1], nullptr, &v4[1]));
    t = { 32, 32, 1, 2, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE }; da[0] = { ar[0], 128 }; da[1] = { ar[1], 128 }; VP(d->CreateTexture2D(&t, da, &tx[2])); VP(d->CreateShaderResourceView(tx[2], nullptr, &v4[2]));
    t = { 64, 64, 1, 1, DXGI_FORMAT_R32_TYPELESS, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE }; da[0] = { pz, 256 }; VP(d->CreateTexture2D(&t, da, &tx[3])); D3D11_SHADER_RESOURCE_VIEW_DESC vd = {}; vd.Format = DXGI_FORMAT_R32_FLOAT; vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; vd.Texture2D.MipLevels = 1; VP(d->CreateShaderResourceView(tx[3], &vd, &v4[3]));
    sv[0] = v4[0]; sv[1] = v4[1]; sv[2] = v4[2]; sv[5] = v4[3]; c->PSSetShaderResources(0, 6, sv);
    ID3D11SamplerState *ss[3]; D3D11_SAMPLER_DESC sa = {}; sa.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sa.AddressU = sa.AddressV = sa.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; sa.MaxLOD = D3D11_FLOAT32_MAX; sa.ComparisonFunc = D3D11_COMPARISON_NEVER; VP(d->CreateSamplerState(&sa, &ss[0]));
    sa.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT; sa.AddressU = D3D11_TEXTURE_ADDRESS_MIRROR; VP(d->CreateSamplerState(&sa, &ss[1])); sa.AddressU = sa.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP; sa.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_MIP_POINT; sa.ComparisonFunc = D3D11_COMPARISON_LESS; VP(d->CreateSamplerState(&sa, &ss[2])); c->PSSetSamplers(0, 3, ss);
    static float ca[20], cb[32], cd[4] = { 1, .8f, .9f, 1 }; for (int i = 0; i < 32; i++) { cb[i] = (i * 7 % 11) / 11.f; if (i < 16) ca[i] = (i * 5 % 9) / 9.f; } *(int *)&ca[16] = 2;
    ID3D11Buffer *bu[4] = {}, *vx, *ix; D3D11_BUFFER_DESC bd = { sizeof(ca), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER }; da[0] = { ca }; VP(d->CreateBuffer(&bd, da, &bu[0])); bd.ByteWidth = sizeof(cb); da[0] = { cb }; VP(d->CreateBuffer(&bd, da, &bu[1])); bd.ByteWidth = sizeof(cd); da[0] = { cd }; VP(d->CreateBuffer(&bd, da, &bu[3])); c->PSSetConstantBuffers(0, 4, bu);
    const float neg[4] = { .1f, .1f, .2f, 1 }; const D3D11_VIEWPORT vp = { 0, 0, (float)LE, (float)LE, 0, 1 }; const D3D11_RECT rec = { 10, 5, 120, 110 };
    c->ClearRenderTargetView(rv, neg); c->ClearDepthStencilView(zv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0); c->OMSetRenderTargets(1, &rv, mez ? zv : nullptr); c->RSSetViewports(1, &vp);
    ID3D11RasterizerState *rs; D3D11_RASTERIZER_DESC ra = {}; ra.FillMode = D3D11_FILL_SOLID; ra.CullMode = D3D11_CULL_NONE; ra.DepthClipEnable = TRUE; ra.ScissorEnable = mez; VP(d->CreateRasterizerState(&ra, &rs)); c->RSSetState(rs); c->RSSetScissorRects(1, &rec);
    c->VSSetShader(vs, nullptr, 0); c->GSSetShader(gs, nullptr, 0); c->PSSetShader(ps, nullptr, 0);
    if (mez) {
        const float qu[4][3] = { { -.5f, -.5f, 0 }, { .5f, -.5f, 1 }, { -.5f, .5f, 0 }, { .5f, .5f, 1 } }; const unsigned short in[6] = { 0, 1, 2, 2, 1, 3 }; const UINT st = 12, z0 = 0; const D3D11_INPUT_ELEMENT_DESC ie = { "P", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 };
        ID3D11InputLayout *il; ID3D11BlendState *bs; ID3D11DepthStencilState *ds; D3D11_BLEND_DESC bl = {}; bl.RenderTarget[0] = { TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL }; VP(d->CreateBlendState(&bl, &bs)); c->OMSetBlendState(bs, nullptr, ~0u);
        D3D11_DEPTH_STENCIL_DESC dd = { TRUE, D3D11_DEPTH_WRITE_MASK_ALL, D3D11_COMPARISON_LESS, TRUE, 0xff, 0xff, { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_INCR, D3D11_COMPARISON_GREATER_EQUAL }, { D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_INCR, D3D11_COMPARISON_GREATER_EQUAL } }; VP(d->CreateDepthStencilState(&dd, &ds)); c->OMSetDepthStencilState(ds, 1);
        VP(d->CreateInputLayout(&ie, 1, vb->GetBufferPointer(), vb->GetBufferSize(), &il)); c->IASetInputLayout(il);
        bd = { sizeof(qu), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER }; da[0] = { qu }; VP(d->CreateBuffer(&bd, da, &vx)); bd = { sizeof(in), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER }; da[0] = { in }; VP(d->CreateBuffer(&bd, da, &ix));
        c->IASetVertexBuffers(0, 1, &vx, &st, &z0); c->IASetIndexBuffer(ix, DXGI_FORMAT_R16_UINT, 0); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->DrawIndexedInstanced(6, 4, 0, 0, 0);
    } else if (gs) { c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST); c->Draw(16, 0); }
    else { c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->Draw(3, 0); }
    D3D11_MAPPED_SUBRESOURCE mp; c->CopyResource(le, rt); VP(c->Map(le, 0, D3D11_MAP_READ, 0, &mp)); for (int y = 0; y < LE; y++) memcpy(out + y * LE * 4, (char *)mp.pData + y * mp.RowPitch, LE * 4); c->Unmap(le, 0);
    c->ClearState(); c->Flush();
    return true;            // no se suelta nada: son unas pocas escenas y el programa acaba enseguida
}

// si una escena no acaba en 40 s, apunta donde esta parado el programa y termina
static DWORD WINAPI Vigila(void *yo)
{
    for (int v = g_Turno, n = 0;; n++) { Sleep(1000); if (v != g_Turno) { v = g_Turno; n = 0; } if (n >= 40) break; }
    Apunta("ESTA ESCENA NO ACABA:"); const HANDLE y = GetCurrentProcess(); SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES); SymInitialize(y, ".", TRUE);
    for (int vez = 0; vez < 2; vez++, Sleep(500)) {
        CONTEXT c = {}; c.ContextFlags = CONTEXT_FULL; SuspendThread(yo); GetThreadContext(yo, &c); STACKFRAME64 f = {}; f.AddrPC.Mode = f.AddrStack.Mode = f.AddrFrame.Mode = AddrModeFlat;
#ifdef _M_ARM64
        const DWORD maq = IMAGE_FILE_MACHINE_ARM64; f.AddrPC.Offset = c.Pc; f.AddrStack.Offset = c.Sp; f.AddrFrame.Offset = c.Fp;
#elif defined(_M_IX86)
        const DWORD maq = IMAGE_FILE_MACHINE_I386; f.AddrPC.Offset = c.Eip; f.AddrStack.Offset = c.Esp; f.AddrFrame.Offset = c.Ebp;
#else
        const DWORD maq = IMAGE_FILE_MACHINE_AMD64; f.AddrPC.Offset = c.Rip; f.AddrStack.Offset = c.Rsp; f.AddrFrame.Offset = c.Rbp;
#endif
        Apunta(" ----");
        for (int i = 0; i < 14 && StackWalk64(maq, y, yo, &f, &c, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr) && f.AddrPC.Offset; i++) ApuntaDir((void *)f.AddrPC.Offset);
        ResumeThread(yo);
    }
    ExitProcess(3);
}
static int Compara(ID3D11Device *d, ID3D11DeviceContext *c)
{
    const int N = sizeof(ESCENAS) / sizeof(*ESCENAS); ID3D11Device *wd; ID3D11DeviceContext *wc; const D3D_FEATURE_LEVEL fl = g_Once ? D3D_FEATURE_LEVEL_11_0 : D3D_FEATURE_LEVEL_10_0; int mal = 0; const int T = g_Once ? N + (int)(sizeof(ESCENAS11) / sizeof(*ESCENAS11)) : N;
    static unsigned char A[LE * LE * 4], B[LE * LE * 4]; static unsigned hoja[LE * 2][LE * (N + 1 + sizeof(ESCENAS11) / sizeof(*ESCENAS11))];
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &wd, nullptr, &wc))) { Apunta("no hay WARP"); return 1; }
    HANDLE yo; DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &yo, 0, FALSE, DUPLICATE_SAME_ACCESS); CreateThread(nullptr, 0, Vigila, yo, 0, nullptr);
    for (int k = g_Desde; k <= T; k++) {
        g_Turno = g_Turno + 1;
        const char *q = k < N ? ESCENAS[k].nombre : k > N ? ESCENAS11[k - N - 1].nombre : "mezcla y profundidad"; Apunta("escena %d: %s", k, q);
        memset(A, 0, sizeof(A)); if (!PintaEscena(wd, wc, k, B)) { Apunta("  WARP no puede"); continue; }
        if (!PintaEscena(d, c, k, A)) { mal++; continue; }
        int dis = 0, max = 0; for (int i = 0; i < LE * LE; i++) { int m = 0; for (int j = 0; j < 4; j++) m = std::max(m, abs(A[i * 4 + j] - B[i * 4 + j])); if (m > 3) dis++; max = std::max(max, m); }
        Apunta("  %s: %d puntos distintos de %d (diferencia maxima %d)", dis == 0 ? "IGUAL" : dis < LE * LE / 50 ? "casi igual" : "DISTINTA", dis, LE * LE, max); if (dis >= LE * LE / 50) mal++;
        for (int y = 0; y < LE; y++) for (int x = 0; x < LE; x++) { const unsigned char *u = A + (y * LE + x) * 4, *v = B + (y * LE + x) * 4; hoja[y][k * LE + x] = u[0] << 16 | u[1] << 8 | u[2]; hoja[LE + y][k * LE + x] = v[0] << 16 | v[1] << 8 | v[2]; }
    }
    char nm[MAX_PATH + 8]; snprintf(nm, sizeof(nm), "%s.bmp", g_Sal);
    if (FILE *f = fopen(nm, "wb")) { BITMAPFILEHEADER fh = { 0x4D42, 54 + (DWORD)sizeof(hoja), 0, 0, 54 }; BITMAPINFOHEADER bh = { 40, (LONG)(sizeof(hoja) / 4 / (LE * 2)), -LE * 2, 1, 32 }; fwrite(&fh, 14, 1, f); fwrite(&bh, 40, 1, f); fwrite(hoja, sizeof(hoja), 1, f); fclose(f); }
    Apunta("%d escenas mal de %d", mal, T + 1);
    return 0;
}
