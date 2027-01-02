// Teselado (hull y domain shaders, Direct3D 11_0): se pinta lo mismo con la GPU y con WARP, y se comparan los puntos.
#pragma once
struct Tes { const char *nombre, *hs, *ds, *gs; int puntos, vertices; D3D11_CULL_MODE cara; const char *ps; };
#define TV "struct V { float3 p : P; float2 u : U; float4 pos : SV_Position; }; cbuffer c : register(b0) { float4 k; }; Texture2D tx : register(t0); SamplerState s : register(s0);" \
    "struct S { float4 pos : SV_Position; float4 c : C; };"
#define THS(dom, rep, forma, n, cuerpo) TV cuerpo "[domain(\"" dom "\")][partitioning(\"" rep "\")][outputtopology(\"" forma "\")][outputcontrolpoints(" n ")][patchconstantfunc(\"pc\")]"
#define PASA(m) "V main(InputPatch<V, " m "> i, uint n : SV_OutputControlPointID) { return i[n]; }"
#define PASA2(m) "V main(InputPatch<V, " m "> i, uint n : SV_OutputControlPointID) { V v = i[n]; v.p.xy = v.p.xy * .9; v.u = v.u.yx + n * .1; return v; }"
#define FT "struct F { float e[3] : SV_TessFactor; float d : SV_InsideTessFactor; };"
#define FQ "struct F { float e[4] : SV_TessFactor; float d[2] : SV_InsideTessFactor; };"
#define FL "struct F { float e[2] : SV_TessFactor; };"
#define DT "[domain(\"tri\")] S main(F f, float3 b : SV_DomainLocation, const OutputPatch<V, 3> o) { S r; float3 p = o[0].p * b.x + o[1].p * b.y + o[2].p * b.z; r.pos = float4(p, 1); r.c = float4(b, 1); return r; }"
#define DTC "[domain(\"tri\")] S main(F f, float3 b : SV_DomainLocation, const OutputPatch<V, 3> o) { S r; float3 p = o[0].p * b.x + o[1].p * b.y + o[2].p * b.z; p.xy *= 1.1 - .3 * dot(b, b); r.pos = float4(p, 1); r.c = float4(frac(b * 5), 1); return r; }"
#define DQ "[domain(\"quad\")] S main(F f, float2 b : SV_DomainLocation, const OutputPatch<V, 4> o) { S r; float3 p = lerp(lerp(o[0].p, o[1].p, b.x), lerp(o[3].p, o[2].p, b.x), b.y); p.xy *= 1 - .2 * sin(b.x * 6) * sin(b.y * 6); r.pos = float4(p, 1); r.c = float4(b, .3, 1); return r; }"
static const Tes TESELAS[] = {
    { "triangulo, enteros", THS("tri", "integer", "triangle_cw", "3", FT "F pc(InputPatch<V, 3> i) { F f; f.e[0] = 4; f.e[1] = 5; f.e[2] = 6; f.d = 3; return f; }") PASA("3"), TV FT DTC, nullptr, 3, 3, D3D11_CULL_NONE },
    { "triangulo, impares", THS("tri", "fractional_odd", "triangle_cw", "3", FT "F pc(InputPatch<V, 3> i) { F f; f.e[0] = 3.4; f.e[1] = 5.7; f.e[2] = 1; f.d = 4.2; return f; }") PASA("3"), TV FT DTC, nullptr, 3, 3, D3D11_CULL_NONE },
    { "cuadrado, enteros", THS("quad", "integer", "triangle_cw", "4", FQ "F pc(InputPatch<V, 4> i) { F f; f.e[0] = 3; f.e[1] = 7; f.e[2] = 12; f.e[3] = 5; f.d[0] = 6; f.d[1] = 9; return f; }") PASA("4"), TV FQ DQ, nullptr, 4, 4, D3D11_CULL_NONE },
    { "cuadrado, pares", THS("quad", "fractional_even", "triangle_ccw", "4", FQ "F pc(InputPatch<V, 4> i) { F f; f.e[0] = 3.3; f.e[1] = 7.1; f.e[2] = 12.6; f.e[3] = 5; f.d[0] = 6.4; f.d[1] = 9.9; return f; }") PASA("4"), TV FQ DQ, nullptr, 4, 4, D3D11_CULL_NONE },
    { "lado que se ve (cw)", THS("tri", "integer", "triangle_cw", "3", FT "F pc(InputPatch<V, 3> i) { F f; f.e[0] = f.e[1] = f.e[2] = 3; f.d = 3; return f; }") PASA("3"), TV FT DT, nullptr, 3, 6, D3D11_CULL_BACK },
    { "lado que se ve (ccw)", THS("quad", "integer", "triangle_ccw", "4", FQ "F pc(InputPatch<V, 4> i) { F f; f.e[0] = f.e[1] = f.e[2] = f.e[3] = f.d[0] = f.d[1] = 3; return f; }") PASA("4"), TV FQ DQ, nullptr, 4, 4, D3D11_CULL_BACK },
    { "el hull cambia los puntos", THS("tri", "integer", "triangle_cw", "3", FT "F pc(InputPatch<V, 3> i) { F f; f.e[0] = f.e[1] = f.e[2] = 6; f.d = 5; return f; }") PASA2("3"), TV FT "[domain(\"tri\")] S main(F f, float3 b : SV_DomainLocation, const OutputPatch<V, 3> o) { S r; r.pos = float4(o[0].p * b.x + o[1].p * b.y + o[2].p * b.z, 1); r.c = float4(o[0].u * b.x + o[1].u * b.y + o[2].u * b.z, 0, 1); return r; }", nullptr, 3, 3, D3D11_CULL_NONE },
    { "datos del parche", THS("quad", "integer", "triangle_cw", "4", "struct F { float e[4] : SV_TessFactor; float d[2] : SV_InsideTessFactor; float3 col : COL; float2 q[2] : Q; };"
        "F pc(InputPatch<V, 4> i, const OutputPatch<V, 4> o, uint id : SV_PrimitiveID) { F f; [unroll] for (int j = 0; j < 4; j++) f.e[j] = 2 + j + id + length(o[j].u); f.d[0] = f.d[1] = k.w; f.col = float3(id * .3, o[2].u); f.q[0] = i[1].u; f.q[1] = o[3].p.xy; return f; }") PASA2("4"),
        TV "struct F { float e[4] : SV_TessFactor; float d[2] : SV_InsideTessFactor; float3 col : COL; float2 q[2] : Q; }; [domain(\"quad\")] S main(F f, float2 b : SV_DomainLocation, uint id : SV_PrimitiveID, const OutputPatch<V, 4> o) { S r; float3 p = lerp(lerp(o[0].p, o[1].p, b.x), lerp(o[3].p, o[2].p, b.x), b.y);"
        "r.pos = float4(p, 1); r.c = float4(f.col.x + f.e[1] * .05, f.q[(int)(k.x + b.x)].y, f.q[0].x * b.y + id * .2, 1); return r; }", nullptr, 4, 8, D3D11_CULL_NONE },
    { "textura en el domain", THS("quad", "fractional_odd", "triangle_cw", "4", FQ "F pc(InputPatch<V, 4> i) { F f; float n = 4 + 8 * tx.SampleLevel(s, i[2].u, 0).y; f.e[0] = f.e[1] = f.e[2] = f.e[3] = f.d[0] = f.d[1] = n; return f; }") PASA("4"),
        TV FQ "[domain(\"quad\")] S main(F f, float2 b : SV_DomainLocation, const OutputPatch<V, 4> o) { S r; float4 t = tx.SampleLevel(s, b, 0); float3 p = lerp(lerp(o[0].p, o[1].p, b.x), lerp(o[3].p, o[2].p, b.x), b.y); p.xy += (t.xy - .5) * .1; r.pos = float4(p, 1); r.c = float4(t.xyz, 1); return r; }", nullptr, 4, 4, D3D11_CULL_NONE },
    { "lineas (sus puntos)", THS("isoline", "integer", "point", "4", FL "F pc(InputPatch<V, 4> i) { F f; f.e[0] = 9; f.e[1] = 6; return f; }") PASA("4"), TV FL "[domain(\"isoline\")] S main(F f, float2 b : SV_DomainLocation, const OutputPatch<V, 4> o) { S r; r.pos = float4(b.x * 1.8 - .9, b.y * 1.8 - .9 + .15 * sin(b.x * 5), .5, 1); r.c = float4(b, 1, 1); return r; }", nullptr, 4, 4, D3D11_CULL_NONE },
    { "puntos", THS("tri", "integer", "point", "3", FT "F pc(InputPatch<V, 3> i) { F f; f.e[0] = 9; f.e[1] = 7; f.e[2] = 5; f.d = 8; return f; }") PASA("3"), TV FT DT, nullptr, 3, 3, D3D11_CULL_NONE },
    { "16 puntos (Bezier)", THS("quad", "integer", "triangle_cw", "16", FQ "F pc(InputPatch<V, 16> i) { F f; f.e[0] = f.e[1] = f.e[2] = f.e[3] = f.d[0] = f.d[1] = 16; return f; }") PASA("16"),
        TV FQ "float4 B(float t) { float q = 1 - t; return float4(q * q * q, 3 * t * q * q, 3 * t * t * q, t * t * t); } [domain(\"quad\")] S main(F f, float2 b : SV_DomainLocation, const OutputPatch<V, 16> o) { S r; float4 x = B(b.x), y = B(b.y); float3 p = 0; for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) p += o[j * 4 + i].p * x[i] * y[j]; r.pos = float4(p.xy, .5, 1); r.c = float4(b, frac(p.x * 4), 1); return r; }", nullptr, 16, 16, D3D11_CULL_NONE },
    { "de 1 punto a 4", THS("quad", "integer", "triangle_cw", "4", FQ "F pc(InputPatch<V, 1> i) { F f; f.e[0] = f.e[1] = f.e[2] = f.e[3] = f.d[0] = f.d[1] = 5; return f; }") "V main(InputPatch<V, 1> i, uint n : SV_OutputControlPointID) { V v = i[0]; v.p.x += (n == 1 || n == 2) ? .5 : 0; v.p.y += n > 1 ? .5 : 0; return v; }", TV FQ "[domain(\"quad\")] S main(F f, float2 b : SV_DomainLocation, const OutputPatch<V, 4> o) { S r; r.pos = float4(lerp(lerp(o[0].p, o[1].p, b.x), lerp(o[3].p, o[2].p, b.x), b.y), 1); r.c = float4(b, .3, 1); return r; }", nullptr, 1, 4, D3D11_CULL_NONE },
    { "tope y parches quitados", "" THS("tri", "integer", "triangle_cw", "3", FT "F pc(InputPatch<V, 3> i, uint id : SV_PrimitiveID) { F f; f.e[0] = f.e[1] = f.e[2] = id ? 20 : 0; f.d = 20; return f; }") "[maxtessfactor(4.0)]" PASA("3"), TV FT DTC, nullptr, 3, 6, D3D11_CULL_NONE },
    { "con geometria detras", THS("tri", "integer", "triangle_cw", "3", FT "F pc(InputPatch<V, 3> i) { F f; f.e[0] = f.e[1] = f.e[2] = 4; f.d = 4; return f; }") PASA("3"), TV FT DT,
        TV "[maxvertexcount(3)] void main(triangle S i[3], inout TriangleStream<S> o) { float2 m = (i[0].pos.xy + i[1].pos.xy + i[2].pos.xy) / 3; for (int j = 0; j < 3; j++) { S r = i[j]; r.pos.xy = lerp(m, r.pos.xy, .7); o.Append(r); } }", 3, 3, D3D11_CULL_NONE },
    { "calcular en otro sitio", THS("quad", "integer", "triangle_cw", "4", FQ "F pc(InputPatch<V, 4> i) { F f; f.e[0] = f.e[1] = f.e[2] = f.e[3] = f.d[0] = f.d[1] = 1; return f; }") PASA("4"), TV FQ "[domain(\"quad\")] S main(F f, float2 b : SV_DomainLocation, const OutputPatch<V, 4> o) { S r; r.pos = float4(b * 1.6 - .8, .5, 1); r.c = float4(b * 20, b.x, 1); return r; }", nullptr, 4, 4, D3D11_CULL_NONE,
        "struct S { float4 pos : SV_Position; float4 c : C; }; float4 main(S s) : SV_Target { float4 a = EvaluateAttributeSnapped(s.c, int2(7, -8)), b = EvaluateAttributeCentroid(s.c), d = EvaluateAttributeAtSample(s.c, 0); return float4((a.xy - s.c.xy) * 2 + .5, b.z + d.z * .1, 1); }" },
};
static const int NTES = sizeof(TESELAS) / sizeof(*TESELAS);
static bool PintaTes(ID3D11Device *d, ID3D11DeviceContext *c, int k, std::vector<unsigned> &out)
{
    const Tes &e = TESELAS[k]; HRESULT h; ID3DBlob *b; ID3D11VertexShader *vs; ID3D11HullShader *hs; ID3D11DomainShader *ds; ID3D11GeometryShader *gs; ID3D11PixelShader *ps; c->ClearState(); out.clear();
    const char *V16 = "V main(uint i : SV_VertexID) { V v; float2 u = float2(i & 3, i >> 2) / 3; v.p = float3(u * 1.8 - .9 + .2 * float2(sin(i * 3.0), cos(i * 2.0)), .5); v.u = u; v.pos = 0; return v; }";
    const char *V4 = "V main(uint i : SV_VertexID) { uint n = i & 3; V v; v.u = float2(n == 1 || n == 2, n > 1); v.p = float3(v.u * 1.6 - .8, .5); if (i > 3) v.p.xy = v.p.xy * .4 + .1; v.pos = float4(v.p, 1); return v; }";
    const char *V3 = "V main(uint i : SV_VertexID) { uint n = i % 3; V v; v.u = float2(n == 1 ? 1 : n == 2 ? .5 : 0, n == 2); v.p = float3(v.u * 1.7 - .85, .5); if (i > 2) { v.p = v.p.yxz; v.p.xy = v.p.xy * .5 + float2(.4, -.3); } v.pos = float4(v.p, 1); return v; }";
    const std::string tv = std::string(TV) + (e.puntos == 16 ? V16 : e.puntos == 3 ? V3 : V4);
    VP(Shader(tv.c_str(), "vs_5_0", &b)); VP(d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs)); c->VSSetShader(vs, nullptr, 0);
    VP(Shader(e.hs, "hs_5_0", &b)); VP(d->CreateHullShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &hs)); c->HSSetShader(hs, nullptr, 0);
    VP(Shader(e.ds, "ds_5_0", &b)); VP(d->CreateDomainShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ds)); c->DSSetShader(ds, nullptr, 0);
    if (e.gs) { VP(Shader(e.gs, "gs_5_0", &b)); VP(d->CreateGeometryShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &gs)); c->GSSetShader(gs, nullptr, 0); }
    VP(Shader(e.ps ? e.ps : "struct S { float4 pos : SV_Position; float4 c : C; }; float4 main(S s) : SV_Target { return s.c; }", "ps_5_0", &b)); VP(d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps)); c->PSSetShader(ps, nullptr, 0);
    std::vector<unsigned> px(256); for (int i = 0; i < 256; i++) px[i] = (i * 16 & 255) | ((i / 16 * 13) & 255) << 8 | (i * 7 & 255) << 16 | 0xff000000u;
    ID3D11Texture2D *tx, *rt, *lee; ID3D11ShaderResourceView *sx; ID3D11RenderTargetView *rv; D3D11_SUBRESOURCE_DATA da = { px.data(), 64, 0 }; D3D11_TEXTURE2D_DESC t = { 16, 16, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE };
    VP(d->CreateTexture2D(&t, &da, &tx)); VP(d->CreateShaderResourceView(tx, nullptr, &sx)); t.Width = t.Height = 128; t.BindFlags = D3D11_BIND_RENDER_TARGET; VP(d->CreateTexture2D(&t, nullptr, &rt)); VP(d->CreateRenderTargetView(rt, nullptr, &rv));
    ID3D11SamplerState *ss; D3D11_SAMPLER_DESC sa = {}; sa.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sa.AddressU = sa.AddressV = sa.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sa.MaxLOD = D3D11_FLOAT32_MAX; sa.ComparisonFunc = D3D11_COMPARISON_NEVER; VP(d->CreateSamplerState(&sa, &ss));
    const float kc[4] = { .5f, 0, 0, 5 }; ID3D11Buffer *cb; D3D11_BUFFER_DESC bd = { 16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 }; D3D11_SUBRESOURCE_DATA di = { kc, 0, 0 }; VP(d->CreateBuffer(&bd, &di, &cb));
    c->HSSetConstantBuffers(0, 1, &cb); c->DSSetConstantBuffers(0, 1, &cb); c->HSSetShaderResources(0, 1, &sx); c->DSSetShaderResources(0, 1, &sx); c->HSSetSamplers(0, 1, &ss); c->DSSetSamplers(0, 1, &ss);
    ID3D11RasterizerState *rs; D3D11_RASTERIZER_DESC ra = {}; ra.FillMode = D3D11_FILL_SOLID; ra.CullMode = e.cara; ra.DepthClipEnable = TRUE; VP(d->CreateRasterizerState(&ra, &rs)); c->RSSetState(rs);
    const D3D11_VIEWPORT vp = { 0, 0, 128, 128, 0, 1 }; const float neg[4] = { 0, 0, 0, 1 }; c->ClearRenderTargetView(rv, neg); c->RSSetViewports(1, &vp); c->OMSetRenderTargets(1, &rv, nullptr);
    c->IASetPrimitiveTopology((D3D11_PRIMITIVE_TOPOLOGY)(D3D11_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST + e.puntos - 1)); c->Draw(e.vertices, 0);
    // y despues un dibujo sin teselado, para ver que se quita
    c->HSSetShader(nullptr, nullptr, 0); c->DSSetShader(nullptr, nullptr, 0); c->GSSetShader(nullptr, nullptr, 0); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    VP(Shader("struct S { float4 pos : SV_Position; float4 c : C; }; S main(uint i : SV_VertexID) { S s; s.pos = float4(i == 1 ? -.8 : -1, i == 2 ? .8 : 1, .5, 1); s.c = float4(1, 1, 0, 1); return s; }", "vs_5_0", &b)); VP(d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs)); c->VSSetShader(vs, nullptr, 0); c->Draw(3, 0);
    t.Usage = D3D11_USAGE_STAGING; t.BindFlags = 0; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ; VP(d->CreateTexture2D(&t, nullptr, &lee)); c->CopyResource(lee, rt); D3D11_MAPPED_SUBRESOURCE m; VP(c->Map(lee, 0, D3D11_MAP_READ, 0, &m));
    for (int y = 0; y < 128; y++) { const unsigned *f = (const unsigned *)((const char *)m.pData + y * m.RowPitch); out.insert(out.end(), f, f + 128); } c->Unmap(lee, 0); lee->Release();
    c->ClearState(); c->Flush(); hs->Release(); ds->Release(); vs->Release(); ps->Release(); return true;
}
static int ComparaTes(ID3D11Device *d, ID3D11DeviceContext *c)
{
    ID3D11Device *wd; ID3D11DeviceContext *wc; const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0; int mal = 0; std::vector<unsigned> A, B, foto(128 * NTES * 256, 0xff800080u);
    if (d->GetFeatureLevel() < fl) { Apunta("TESELADO: NO (nivel %x)", d->GetFeatureLevel()); return 1; }
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &wd, nullptr, &wc))) { Apunta("no hay WARP"); return 1; }
    for (int k = 0; k < NTES; k++) {
        g_Turno = g_Turno + 1; if (!PintaTes(wd, wc, k, B)) { Apunta("  WARP no puede: %s", TESELAS[k].nombre); mal++; continue; }
        fprintf(stderr, "== %s\n", TESELAS[k].nombre); fflush(stderr); if (!PintaTes(d, c, k, A) || A.size() != B.size()) { mal++; Apunta("  teselado %2d %-28s NO SE PUEDE", k, TESELAS[k].nombre); continue; }
        int dis = 0, pint = 0, mios = 0; for (size_t i = 0; i < A.size(); i++) { pint += B[i] != 0xff000000u; mios += A[i] != 0xff000000u; for (int q = 0; q < 24; q += 8) if (abs((int)(A[i] >> q & 255) - (int)(B[i] >> q & 255)) > 6) { dis++; break; } }
        for (int y = 0; y < 128; y++) for (int x = 0; x < 128; x++) { foto[y * 128 * NTES + k * 128 + x] = A[y * 128 + x]; foto[(y + 128) * 128 * NTES + k * 128 + x] = B[y * 128 + x]; }      // arriba la GPU, abajo WARP
        const bool ok = dis * 50 <= pint && pint; if (!ok) mal++;       // en los bordes puede cambiar algun punto
        Apunta("  teselado %2d %-28s %s: %d distintos; pintados %d, con WARP %d", k, TESELAS[k].nombre, ok ? "bien" : "MAL", dis, mios, pint);
    }
    char nm[MAX_PATH + 8]; snprintf(nm, sizeof nm, "%s.bmp", g_Sal);
    if (g_Sal[0]) if (FILE *f = fopen(nm, "wb")) {
        BITMAPFILEHEADER fh = {}; BITMAPINFOHEADER ih = {}; fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (DWORD)foto.size() * 4; ih.biSize = sizeof ih; ih.biWidth = 128 * NTES; ih.biHeight = -256; ih.biPlanes = 1; ih.biBitCount = 32;
        for (unsigned &v : foto) v = (v & 0xff00ff00u) | (v & 255) << 16 | (v >> 16 & 255); fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f); fwrite(foto.data(), 4, foto.size(), f); fclose(f);
    }
    Apunta("TESELADO: %d mal de %d", mal, NTES); return mal;
}
