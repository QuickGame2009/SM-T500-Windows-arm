// Lo que Direct3D 11_0 anade: shaders de calculo, memorias de escritura (UAV) y de grupo.  Cada prueba deja numeros en una memoria y se comparan con los de WARP.
#pragma once
#include <d3d11_1.h>
#define K1 "RWByteAddressBuffer sal : register(u0); RWStructuredBuffer<P> pz : register(u1); RWTexture2D<float4> im : register(u2); RWBuffer<uint> lb : register(u3); RWTexture2D<uint> iu : register(u4);" \
    "ByteAddressBuffer en : register(t0); StructuredBuffer<P> ep : register(t1); Texture2D tx : register(t2); Texture2D<float> tz : register(t3); SamplerState s : register(s0); SamplerComparisonState sc : register(s1); cbuffer c : register(b0) { uint4 k; };\n"
#define KP "struct P { float3 a; uint b; float2 c; };\n" K1
struct Calc { const char *nombre, *cs; UINT x, y, z; float tol; };
#define G "uint3 h : SV_DispatchThreadID, uint3 g : SV_GroupID, uint3 l : SV_GroupThreadID, uint n : SV_GroupIndex"
static const Calc CALCS[] = {
    { "numeros de cada hilo", KP "[numthreads(4,2,2)] void main(" G ") { uint i = ((h.z * 8 + h.y) * 16 + h.x) * 16; sal.Store4(i, uint4(h, n)); }", 4, 4, 2, 0 },
    { "numeros del grupo", KP "[numthreads(3,5,1)] void main(" G ") { uint i = (g.y * 4 + g.x) * 15 + n; sal.Store4(i * 16, uint4(g, l.x | l.y << 8)); }", 4, 4, 1, 0 },
    { "leer cruda", KP "[numthreads(16,1,1)] void main(" G ") { uint4 v = en.Load4(h.x * 16); sal.Store3(h.x * 16, v.zyx + k.x); sal.Store(h.x * 16 + 12, en.Load(h.x * 4 + 8)); }", 8, 1, 1, 0 },
    { "leer por piezas", KP "[numthreads(16,1,1)] void main(" G ") { P p = ep[h.x]; sal.Store4(h.x * 16, uint4(asuint(p.c.y), p.b, asuint(p.a.x * 2 + p.a.z), asuint(p.c.x))); }", 4, 1, 1, 0 },
    { "escribir por piezas", KP "[numthreads(16,1,1)] void main(" G ") { P p; p.a = float3(h.x, h.x * .5, -1); p.b = h.x * 7; p.c = p.a.yx; pz[h.x] = p; pz[h.x].c.x = 9; }", 4, 1, 1, 0 },
    { "leer y escribir la misma", KP "[numthreads(16,1,1)] void main(" G ") { P p = pz[h.x]; p.a += 1; p.b ^= 0x55; pz[h.x] = p; }", 4, 1, 1, 0 },
    { "sumas atomicas", KP "[numthreads(64,1,1)] void main(" G ") { uint v; sal.InterlockedAdd(0, h.x); sal.InterlockedMax(4, h.x * 3); sal.InterlockedMin(8, h.x + 5); sal.InterlockedOr(12, 1u << (h.x & 31)); sal.InterlockedXor(16, h.x); sal.InterlockedAnd(20, ~(1u << (h.x & 15))); sal.InterlockedAdd(24, 1, v); sal.Store(64 + v * 4, 1); }", 4, 1, 1, 0 },
    { "atomicas con signo", KP "[numthreads(64,1,1)] void main(" G ") { int v = (int)h.x - 90, q; sal.InterlockedMax(0, v); sal.InterlockedMin(4, v); sal.InterlockedCompareExchange(8, 0, 77, q); sal.InterlockedCompareStore(12, 5, 6); sal.InterlockedExchange(16 + h.x * 4, h.x + 3, q); }", 2, 1, 1, 0 },
    { "atomicas en una pieza", KP "[numthreads(32,1,1)] void main(" G ") { InterlockedAdd(pz[h.x & 7].b, h.x); }", 4, 1, 1, 0 },
    { "memoria de grupo", KP "groupshared uint q[64]; [numthreads(64,1,1)] void main(" G ") { q[n] = h.x * h.x; GroupMemoryBarrierWithGroupSync(); sal.Store(h.x * 4, q[63 - n] + q[(n + 7) & 63]); }", 4, 1, 1, 0 },
    { "atomicas de grupo", KP "groupshared uint q[4]; groupshared int m; [numthreads(64,1,1)] void main(" G ") { if (n < 4) q[n] = 0; if (!n) m = -5; GroupMemoryBarrierWithGroupSync(); uint v; InterlockedAdd(q[n & 3], h.x); InterlockedMax(m, (int)n - 40); InterlockedAdd(q[3], 1, v); GroupMemoryBarrierWithGroupSync(); if (n < 5) sal.Store((g.x * 8 + n) * 4, n < 4 ? q[n] : (uint)m); }", 3, 1, 1, 0 },
    { "piezas de grupo", KP "groupshared P q[32]; [numthreads(32,1,1)] void main(" G ") { P p; p.a = h; p.b = n; p.c = .25 * n; q[n] = p; GroupMemoryBarrierWithGroupSync(); P r = q[n ^ 5]; sal.Store4(h.x * 16, uint4(asuint(r.a.x + r.c.y), r.b, asuint(r.c.x), asuint(r.a.y))); }", 4, 1, 1, 0 },
    { "24 KB de memoria de grupo", KP "groupshared uint q[6144]; [numthreads(64,2,1)] void main(" G ") { for (uint i = n; i < 6144; i += 128) q[i] = i * 3 + g.x + g.y * 100; GroupMemoryBarrierWithGroupSync(); uint t = 0; for (uint j = 127 - n; j < 6144; j += 128) t += q[j] ^ j; sal.Store(((g.y * 3 + g.x) * 128 + n) * 4, t); }", 3, 2, 1, 0 },
    { "32 KB y atomicas", KP "groupshared uint q[8191]; groupshared uint m; [numthreads(256,1,1)] void main(" G ") { if (!n) m = 0; q[8190 - n] = h.x; GroupMemoryBarrierWithGroupSync(); InterlockedAdd(m, q[7935 + n]); InterlockedMax(q[0], h.x); GroupMemoryBarrierWithGroupSync(); if (!n) sal.Store3(g.x * 16 + g.y * 64, uint3(m, g.x, h.y)); }", 4, 3, 1, 0 },
    { "imagen con formato", KP "[numthreads(8,8,1)] void main(" G ") { im[h.xy] = float4(h.x / 32.0, h.y / 32.0, .5, 1); iu[h.xy] = h.x * 100 + h.y; }", 4, 4, 1, 0 },
    { "atomicas en una imagen", KP "[numthreads(8,8,1)] void main(" G ") { uint v; InterlockedAdd(iu[uint2(h.x & 3, h.y & 3)], h.x + 1); InterlockedMax(iu[uint2(5, 5)], h.x * h.y, v); }", 4, 4, 1, 0 },
    { "leer una imagen", KP "[numthreads(8,8,1)] void main(" G ") { iu[h.xy] = iu[h.xy] * 2 + 1; }", 4, 4, 1, 0 },
    { "lista con formato", KP "[numthreads(16,1,1)] void main(" G ") { lb[h.x] = lb[h.x] + h.x * 2; uint d; lb.GetDimensions(d); lb[100] = d; }", 4, 1, 1, 0 },
    { "medidas", KP "[numthreads(1,1,1)] void main(" G ") { uint a, b, c, d, e; sal.GetDimensions(a); pz.GetDimensions(b, c); im.GetDimensions(d, e); sal.Store4(0, uint4(a, b, c, d)); en.GetDimensions(a); ep.GetDimensions(b, c); sal.Store4(16, uint4(a, b, c, e)); }", 1, 1, 1, 0 },
    { "texturas en calculo", KP "[numthreads(8,8,1)] void main(" G ") { float2 u = (h.xy + .5) / 32; float4 v = tx.SampleLevel(s, u * 1.7, 0) + tx.Load(int3(h.xy, 0)); sal.Store4((h.y * 32 + h.x) * 16, asuint(v)); }", 4, 4, 1, .02f },
    { "texturas de la 32 a la 127", KP "Texture2D a1 : register(t40); Texture2D a2 : register(t127); ByteAddressBuffer a3 : register(t99); [numthreads(8,8,1)] void main(" G ") { sal.Store4((h.y * 32 + h.x) * 16, uint4(asuint(a1.Load(int3(h.xy, 0)).xy + tx.Load(int3(h.yx, 0)).y), asuint(a2.Load(int3(h.yx, 0)).x), a3.Load(h.x * 4))); }", 4, 4, 1, .001f },
    { "gather que compara", KP "[numthreads(8,8,1)] void main(" G ") { float2 u = (h.xy + .3) / 32; float4 v = tz.GatherCmp(sc, u, .5) + 2 * tz.GatherCmp(sc, u, .3, int2(1, -1)); sal.Store4((h.y * 32 + h.x) * 16, asuint(v)); }", 4, 4, 1, 0 },
    { "bits de 5.0", KP "[numthreads(16,1,1)] void main(" G ") { uint x = h.x * 0x9E3779B1; sal.Store4(h.x * 32, uint4(countbits(x), firstbithigh(x), firstbitlow(x), reversebits(x))); sal.Store4(h.x * 32 + 16, uint4(f32tof16(h.x * .375), asuint(f16tof32(x & 0x3fff)), firstbithigh((int)x), x / (h.x + 1))); }", 4, 1, 1, 0 },
    { "bucles y saltos", KP "[numthreads(16,1,1)] void main(" G ") { uint t = 0; [loop] for (uint i = 0; i < h.x + 3; i++) { if ((i & 3) == 2) continue; if (i > 40) break; switch (i % 3) { case 0: t += i; break; case 1: t ^= i << 2; break; default: t += 1; break; } } sal.Store(h.x * 4, t); }", 4, 1, 1, 0 },
    { "anadir y sacar", nullptr, 0, 0, 0, 0 }, { "llamada indirecta", nullptr, 0, 0, 0, 0 }, { "borrar", nullptr, 0, 0, 0, 0 }, { "escribir desde el pixel", nullptr, 0, 0, 0, 0 }, { "dibujo indirecto", nullptr, 0, 0, 0, 0 }, { "operaciones logicas", nullptr, 0, 0, 0, 0 }, { "escribir desde el vertice (11.1)", nullptr, 0, 0, 0, 0 }, { "leer lo recien escrito", nullptr, 0, 0, 0, 0 },
};
static const int NC = sizeof(CALCS) / sizeof(*CALCS);
struct Mem { ID3D11Buffer *b = nullptr; ID3D11UnorderedAccessView *u = nullptr; ID3D11ShaderResourceView *s = nullptr; };
static Mem Memoria(ID3D11Device *d, UINT n, UINT paso, UINT marcas, DXGI_FORMAT f, UINT uf, const void *dato, UINT otras = 0)
{
    Mem m; D3D11_BUFFER_DESC q = { n, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE | otras, 0, marcas, paso }; D3D11_SUBRESOURCE_DATA i = { dato, 0, 0 };
    HRESULT h = d->CreateBuffer(&q, dato ? &i : nullptr, &m.b); if (FAILED(h)) { Apunta("    memoria: %08lX", (unsigned long)h); return m; }
    const UINT e = marcas == D3D11_RESOURCE_MISC_BUFFER_STRUCTURED ? paso : 4; D3D11_UNORDERED_ACCESS_VIEW_DESC u = {}; u.Format = f; u.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; u.Buffer.NumElements = n / e; u.Buffer.Flags = uf;
    h = d->CreateUnorderedAccessView(m.b, &u, &m.u); if (FAILED(h)) Apunta("    UAV: %08lX", (unsigned long)h);
    D3D11_SHADER_RESOURCE_VIEW_DESC v = {}; v.Format = f; v.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX; v.BufferEx.NumElements = n / e; v.BufferEx.Flags = uf == D3D11_BUFFER_UAV_FLAG_RAW ? D3D11_BUFFEREX_SRV_FLAG_RAW : 0; h = d->CreateShaderResourceView(m.b, &v, &m.s); if (FAILED(h)) Apunta("    SRV: %08lX", (unsigned long)h);
    return m;
}
static bool PintaCalc(ID3D11Device *d, ID3D11DeviceContext *c, int k, std::vector<unsigned> &out)
{
    const Calc &e = CALCS[k]; HRESULT h; ID3DBlob *b; ID3D11ComputeShader *cs, *cs2; c->ClearState(); out.clear(); const char *q = e.nombre;
    std::vector<unsigned> ini(4096); for (size_t i = 0; i < ini.size(); i++) ini[i] = (unsigned)(i * 2654435761u); std::vector<float> fl(4096); for (size_t i = 0; i < fl.size(); i++) fl[i] = (float)(i % 97) * .25f;
    std::vector<unsigned> cero(4096); if (!strcmp(q, "sumas atomicas")) { cero[2] = 1000; cero[5] = ~0u; } if (!strcmp(q, "atomicas con signo")) cero[3] = 5; if (!strcmp(q, "piezas de grupo") || !strcmp(q, "24 KB de memoria de grupo")) cero[0] = 1;
    Mem sal = Memoria(d, 16384, 0, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS | D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS, DXGI_FORMAT_R32_TYPELESS, D3D11_BUFFER_UAV_FLAG_RAW, cero.data()), en = Memoria(d, 16384, 0, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, DXGI_FORMAT_R32_TYPELESS, D3D11_BUFFER_UAV_FLAG_RAW, ini.data());
    Mem pz = Memoria(d, 24 * 128, 24, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, DXGI_FORMAT_UNKNOWN, D3D11_BUFFER_UAV_FLAG_COUNTER, fl.data()), ep = Memoria(d, 24 * 128, 24, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, DXGI_FORMAT_UNKNOWN, 0, fl.data() + 11), lb = Memoria(d, 1024, 0, 0, DXGI_FORMAT_R32_UINT, 0, ini.data());
    ID3D11Texture2D *ti[2], *tx, *tz, *lee; ID3D11UnorderedAccessView *ui[2]; ID3D11ShaderResourceView *sx, *sz; std::vector<unsigned> px(1024); for (int i = 0; i < 1024; i++) px[i] = (i * 8 & 255) | (i / 32 * 8) << 8 | ((i ^ i >> 5) & 4 ? 0xff0000u : 0) | 0xff000000u; D3D11_SUBRESOURCE_DATA da = { px.data(), 128, 0 };
    D3D11_TEXTURE2D_DESC t = { 32, 32, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE }; VP(d->CreateTexture2D(&t, &da, &ti[0])); VP(d->CreateUnorderedAccessView(ti[0], nullptr, &ui[0])); t.Format = DXGI_FORMAT_R32_UINT; for (auto &v : px) v = 3; VP(d->CreateTexture2D(&t, &da, &ti[1])); VP(d->CreateUnorderedAccessView(ti[1], nullptr, &ui[1]));
    for (int i = 0; i < 1024; i++) px[i] = (i * 8 & 255) | (i / 32 * 8) << 8 | ((i ^ i >> 5) & 4 ? 0xff0000u : 0) | 0xff000000u; t.Format = DXGI_FORMAT_R8G8B8A8_UNORM; t.BindFlags = D3D11_BIND_SHADER_RESOURCE; VP(d->CreateTexture2D(&t, &da, &tx)); VP(d->CreateShaderResourceView(tx, nullptr, &sx));
    t.Format = DXGI_FORMAT_R32_FLOAT; da.pSysMem = fl.data(); for (int i = 0; i < 1024; i++) fl[i] = (i * 37 % 101) / 101.f; VP(d->CreateTexture2D(&t, &da, &tz)); VP(d->CreateShaderResourceView(tz, nullptr, &sz));
    ID3D11SamplerState *ss[2]; D3D11_SAMPLER_DESC sa = {}; sa.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sa.AddressU = sa.AddressV = sa.AddressW = D3D11_TEXTURE_ADDRESS_WRAP; sa.MaxLOD = D3D11_FLOAT32_MAX; sa.ComparisonFunc = D3D11_COMPARISON_NEVER; sa.MaxAnisotropy = 1; VP(d->CreateSamplerState(&sa, &ss[0])); sa.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT; sa.ComparisonFunc = D3D11_COMPARISON_LESS; VP(d->CreateSamplerState(&sa, &ss[1]));
    const UINT kc[4] = { 1234, 5, 6, 7 }; ID3D11Buffer *cb; D3D11_BUFFER_DESC bd = { 16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 }; D3D11_SUBRESOURCE_DATA di = { kc, 0, 0 }; VP(d->CreateBuffer(&bd, &di, &cb));
    ID3D11UnorderedAccessView *us[] = { sal.u, pz.u, ui[0], lb.u, ui[1] }; const UINT cu[] = { ~0u, 0, ~0u, ~0u, ~0u }; ID3D11ShaderResourceView *sv[] = { en.s, ep.s, sx, sz }; c->CSSetUnorderedAccessViews(0, 5, us, cu); c->CSSetShaderResources(0, 4, sv); c->CSSetSamplers(0, 2, ss); c->CSSetConstantBuffers(0, 1, &cb);
    c->CSSetShaderResources(40, 1, &sx); c->CSSetShaderResources(127, 1, &sx); c->CSSetShaderResources(99, 1, &en.s);
    auto CS = [&](const char *t, ID3D11ComputeShader **r) { HRESULT h = Shader(t, "cs_5_0", &b); return FAILED(h) ? h : d->CreateComputeShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, r); };
    if (e.cs) { VP(CS(e.cs, &cs)); c->CSSetShader(cs, nullptr, 0); c->Dispatch(e.x, e.y, e.z); }
    else if (!strcmp(q, "anadir y sacar")) {
        VP(CS("struct P { float3 a; uint b; float2 c; }; AppendStructuredBuffer<P> z : register(u1); [numthreads(16,1,1)] void main(uint3 h : SV_DispatchThreadID) { P p; p.a = 1; p.b = h.x; p.c = 2; if (h.x % 3) z.Append(p); }", &cs)); Mem an = Memoria(d, 24 * 128, 24, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, DXGI_FORMAT_UNKNOWN, D3D11_BUFFER_UAV_FLAG_APPEND, nullptr);
        const UINT z0 = 3; c->CSSetUnorderedAccessViews(1, 1, &an.u, &z0); c->CSSetShader(cs, nullptr, 0); c->Dispatch(4, 1, 1); c->CopyStructureCount(sal.b, 8, an.u);
        VP(CS(KP "ConsumeStructuredBuffer<P> z : register(u5); [numthreads(4,1,1)] void main(uint3 h : SV_DispatchThreadID) { P p = z.Consume(); sal.InterlockedAdd(0, 1); sal.InterlockedAdd(4, asuint(p.a.x) == 0x3f800000); }", &cs2)); c->CSSetUnorderedAccessViews(1, 1, &pz.u, nullptr); const UINT sigue = ~0u; c->CSSetUnorderedAccessViews(5, 1, &an.u, &sigue); c->CSSetShader(cs2, nullptr, 0); c->Dispatch(5, 1, 1); c->CopyStructureCount(sal.b, 12, an.u);
    } else if (!strcmp(q, "llamada indirecta")) {
        VP(CS(KP "[numthreads(1,1,1)] void main(uint3 h : SV_DispatchThreadID) { sal.Store3(32, uint3(3, 2, 1)); }", &cs)); VP(CS(KP "RWByteAddressBuffer o : register(u5); [numthreads(4,1,1)] void main(" G ") { o.Store((h.y * 16 + h.x) * 4 + 64, h.x * 10 + h.y + 1); }", &cs2));
        c->CSSetShader(cs, nullptr, 0); c->Dispatch(1, 1, 1); ID3D11UnorderedAccessView *nada = nullptr; c->CSSetUnorderedAccessViews(0, 1, &nada, nullptr); c->CSSetUnorderedAccessViews(5, 1, &en.u, nullptr); c->CSSetShaderResources(0, 1, (ID3D11ShaderResourceView *[]){ nullptr }); c->CSSetUnorderedAccessViews(5, 1, &en.u, nullptr); c->CSSetShader(cs2, nullptr, 0); c->DispatchIndirect(sal.b, 32); c->CopyResource(sal.b, en.b);
    } else if (!strcmp(q, "borrar")) {
        const UINT v[4] = { 0x11223344, 2, 3, 0x4 }; const float f[4] = { .25f, .5f, .75f, 1 }; c->ClearUnorderedAccessViewUint(sal.u, v); c->ClearUnorderedAccessViewUint(pz.u, v); c->ClearUnorderedAccessViewFloat(ui[0], f); c->ClearUnorderedAccessViewUint(ui[1], v); c->ClearUnorderedAccessViewUint(lb.u, v);
        ID3D11Texture2D *tb; ID3D11UnorderedAccessView *ub; t.Format = DXGI_FORMAT_R16G16_FLOAT; t.BindFlags = D3D11_BIND_UNORDERED_ACCESS; (void)tb; (void)ub;
    } else {
        ID3D11VertexShader *vs; ID3D11PixelShader *ps; ID3D11RenderTargetView *rv; ID3D11Texture2D *rt; const D3D11_VIEWPORT vp = { 0, 0, 32, 32, 0, 1 }; const float neg[4] = {}; ID3D11RasterizerState *rs; D3D11_RASTERIZER_DESC ra = {}; ra.FillMode = D3D11_FILL_SOLID; ra.ScissorEnable = !strcmp(q, "operaciones logicas"); ra.CullMode = D3D11_CULL_NONE; ra.DepthClipEnable = TRUE; VP(d->CreateRasterizerState(&ra, &rs)); c->RSSetState(rs);
        t.Format = DXGI_FORMAT_R8G8B8A8_UNORM; t.BindFlags = D3D11_BIND_RENDER_TARGET; VP(d->CreateTexture2D(&t, nullptr, &rt)); VP(d->CreateRenderTargetView(rt, nullptr, &rv)); c->ClearRenderTargetView(rv, neg); c->RSSetViewports(1, &vp); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        VP(Shader("float4 main(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, .5, 1); }", "vs_5_0", &b)); VP(d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs)); c->VSSetShader(vs, nullptr, 0); c->CSSetUnorderedAccessViews(0, 5, (ID3D11UnorderedAccessView *[5]){}, nullptr); c->CSSetShaderResources(0, 4, (ID3D11ShaderResourceView *[4]){});
        if (!strcmp(q, "escribir desde el pixel")) {
            VP(Shader("RWByteAddressBuffer sal : register(u1); RWTexture2D<uint> iu : register(u2); float4 main(float4 p : SV_Position) : SV_Target { uint2 q = p.xy; sal.InterlockedAdd(0, 1); sal.Store(16 + (q.y * 32 + q.x) * 4, q.x * 1000 + q.y); iu[q] = q.x ^ q.y; return 1; }", "ps_5_0", &b)); VP(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps)); c->PSSetShader(ps, nullptr, 0);
            c->OMSetRenderTargetsAndUnorderedAccessViews(1, &rv, nullptr, 1, 2, (ID3D11UnorderedAccessView *[]){ sal.u, ui[1] }, nullptr); c->Draw(3, 0);
        } else if (!strcmp(q, "dibujo indirecto")) {
            const UINT ar[] = { 0, 0, 3, 1, 0, 0 }; D3D11_BOX bx = { 0, 0, 0, sizeof ar, 1, 1 }; c->UpdateSubresource(en.b, 0, nullptr, ini.data(), 0, 0); c->UpdateSubresource(sal.b, 0, &bx, ar, 0, 0); VP(Shader("float4 main(float4 p : SV_Position) : SV_Target { return float4(p.xy / 32, 0, 1); }", "ps_5_0", &b)); VP(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps)); c->PSSetShader(ps, nullptr, 0); c->OMSetRenderTargets(1, &rv, nullptr); c->DrawInstancedIndirect(sal.b, 8);
        } else if (!strcmp(q, "operaciones logicas")) {
            ID3D11Device1 *d1; VP(d->QueryInterface(__uuidof(ID3D11Device1), (void **)&d1)); D3D11_FEATURE_DATA_D3D11_OPTIONS op = {}; d->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS, &op, sizeof op); if (!op.OutputMergerLogicOp) { Apunta("    dice que no hay operaciones logicas"); return false; }
            ID3D11Texture2D *re; ID3D11RenderTargetView *ve; t.Format = DXGI_FORMAT_R8G8B8A8_UINT; VP(d->CreateTexture2D(&t, nullptr, &re)); VP(d->CreateRenderTargetView(re, nullptr, &ve)); const float ini[4] = { 0x5a, 0x33, 0xf0, 0x81 }; c->ClearRenderTargetView(ve, ini); c->OMSetRenderTargets(1, &ve, nullptr);
            VP(Shader("uint4 main(float4 p : SV_Position) : SV_Target { uint2 q = p.xy; return uint4(q.x * 8 + 3, q.y * 7, q.x ^ q.y, 0x3c); }", "ps_5_0", &b)); VP(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps)); c->PSSetShader(ps, nullptr, 0);
            for (int o = 0; o < 16; o++) {      // cada operacion, en dos filas de puntos
                D3D11_BLEND_DESC1 m = {}; m.RenderTarget[0].LogicOpEnable = TRUE; m.RenderTarget[0].LogicOp = (D3D11_LOGIC_OP)o; m.RenderTarget[0].RenderTargetWriteMask = 15; m.RenderTarget[0].SrcBlend = m.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE; m.RenderTarget[0].DestBlend = m.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO; m.RenderTarget[0].BlendOp = m.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
                ID3D11BlendState1 *bs; VP(d1->CreateBlendState1(&m, &bs)); c->OMSetBlendState(bs, nullptr, ~0u); const D3D11_RECT z = { 0, o * 2, 32, o * 2 + 2 }; c->RSSetScissorRects(1, &z); c->Draw(3, 0); }
            c->OMSetRenderTargets(0, nullptr, nullptr); c->CopyResource(rt, re);
        } else if (!strcmp(q, "escribir desde el vertice (11.1)")) {
            VP(Shader("RWByteAddressBuffer sal : register(u1); RWTexture2D<uint> iu : register(u2); float4 main(uint i : SV_VertexID) : SV_Position { sal.InterlockedAdd(0, 1); sal.Store(16 + i * 4, i * 3 + 1); iu[uint2(i & 31, i >> 5)] = i + 7; return float4(i % 3 == 1 ? 3 : -1, i % 3 == 2 ? 3 : -1, .5, 1); }", "vs_5_0", &b)); VP(d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs)); c->VSSetShader(vs, nullptr, 0);
            VP(Shader("float4 main(float4 p : SV_Position) : SV_Target { return float4(p.xy / 32, 0, 1); }", "ps_5_0", &b)); VP(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps)); c->PSSetShader(ps, nullptr, 0);
            c->OMSetRenderTargetsAndUnorderedAccessViews(1, &rv, nullptr, 1, 2, (ID3D11UnorderedAccessView *[]){ sal.u, ui[1] }, nullptr); c->Draw(48, 0);
        } else {      // calculo -> dibujo -> calculo, sin nada en medio
            VP(CS(KP "[numthreads(16,1,1)] void main(" G ") { sal.Store(h.x * 4, h.x * 3 + 1); }", &cs)); c->CSSetUnorderedAccessViews(0, 1, &sal.u, nullptr); c->CSSetShader(cs, nullptr, 0); c->Dispatch(64, 1, 1); c->CSSetUnorderedAccessViews(0, 1, (ID3D11UnorderedAccessView *[1]){}, nullptr);
            VP(Shader("ByteAddressBuffer e : register(t0); float4 main(float4 p : SV_Position) : SV_Target { uint2 q = p.xy; return (e.Load((q.y * 32 + q.x) * 4) & 255) / 255.0; }", "ps_5_0", &b)); VP(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps)); c->PSSetShader(ps, nullptr, 0); c->PSSetShaderResources(0, 1, &sal.s); c->OMSetRenderTargets(1, &rv, nullptr); c->Draw(3, 0);
        }
        c->OMSetRenderTargets(0, nullptr, nullptr); c->CopyResource(ti[0], rt);
    }
    // todo lo que ha podido cambiar, seguido
    D3D11_MAPPED_SUBRESOURCE m; for (ID3D11Buffer *o : { sal.b, pz.b, lb.b }) { D3D11_BUFFER_DESC z; o->GetDesc(&z); z.Usage = D3D11_USAGE_STAGING; z.BindFlags = 0; z.MiscFlags = 0; z.CPUAccessFlags = D3D11_CPU_ACCESS_READ; z.StructureByteStride = 0; ID3D11Buffer *l; VP(d->CreateBuffer(&z, nullptr, &l)); c->CopyResource(l, o); VP(c->Map(l, 0, D3D11_MAP_READ, 0, &m)); out.insert(out.end(), (unsigned *)m.pData, (unsigned *)m.pData + z.ByteWidth / 4); c->Unmap(l, 0); l->Release(); }
    for (int i = 0; i < 2; i++) { ti[i]->GetDesc(&t); t.Usage = D3D11_USAGE_STAGING; t.BindFlags = 0; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ; VP(d->CreateTexture2D(&t, nullptr, &lee)); c->CopyResource(lee, ti[i]); VP(c->Map(lee, 0, D3D11_MAP_READ, 0, &m)); for (int y = 0; y < 32; y++) out.insert(out.end(), (unsigned *)((char *)m.pData + y * m.RowPitch), (unsigned *)((char *)m.pData + y * m.RowPitch) + 32); c->Unmap(lee, 0); }
    c->ClearState(); c->Flush(); return true;
}
static int ComparaCalc(ID3D11Device *d, ID3D11DeviceContext *c)
{
    ID3D11Device *wd; ID3D11DeviceContext *wc; const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0, fls[] = { D3D_FEATURE_LEVEL_11_1, fl }; int mal = 0; std::vector<unsigned> A, B; static const char *Z[] = { "salida", "piezas", "lista", "imagen", "imagen de enteros" };
    if (d->GetFeatureLevel() < fl) { Apunta("DIRECT3D 11_0: NO (nivel %x)", d->GetFeatureLevel()); return 1; }
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, fls, 2, D3D11_SDK_VERSION, &wd, nullptr, &wc))) { Apunta("no hay WARP"); return 1; }
    for (int k = 0; k < NC; k++) {
        if (strstr(CALCS[k].nombre, "(11.1)") && d->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_1) { Apunta("  11.0 %2d %-28s no toca (nivel 11_0)", k, CALCS[k].nombre); continue; }
        g_Turno = g_Turno + 1; if (!PintaCalc(wd, wc, k, B)) { Apunta("  WARP no puede: %s", CALCS[k].nombre); mal++; continue; }
        fprintf(stderr, "== %s\n", CALCS[k].nombre); fflush(stderr); if (!PintaCalc(d, c, k, A) || A.size() != B.size()) { mal++; Apunta("  11.0 %2d %-28s NO SE PUEDE", k, CALCS[k].nombre); continue; }
        size_t dis = 0, pri = 0; for (size_t i = 0; i < A.size(); i++) { bool x = A[i] != B[i]; if (x && CALCS[k].tol) { float u, v; memcpy(&u, &A[i], 4); memcpy(&v, &B[i], 4); x = !(fabsf(u - v) <= CALCS[k].tol); } if (x && i >= 4096 + 768 + 256 && i < 4096 + 768 + 256 + 1024) { x = false; for (int j = 0; j < 32; j += 8) x |= abs((int)(A[i] >> j & 255) - (int)(B[i] >> j & 255)) > 1; } if (x && !dis++) pri = i; }
        const int z = pri < 4096 ? 0 : pri < 4864 ? 1 : pri < 5120 ? 2 : pri < 6144 ? 3 : 4; static const size_t D[] = { 0, 4096, 4864, 5120, 6144 }; if (dis) mal++;
        if (dis) Apunta("  11.0 %2d %-28s MAL: %u distintos; el primero, %s[%u]: %08X y tenia que ser %08X", k, CALCS[k].nombre, (unsigned)dis, Z[z], (unsigned)(pri - D[z]), A[pri], B[pri]); else Apunta("  11.0 %2d %-28s bien", k, CALCS[k].nombre);
    }
    Apunta("DIRECT3D 11_0: %d mal de %d", mal, NC); return mal;
}
