// T500Mide9.cpp - lo que tarda la GPU en llenar la pantalla con Direct3D 9, quitando una cosa cada vez.  Para saber que frena a un juego.  SPDX-License-Identifier: MIT
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef HRESULT (WINAPI *COMP)(LPCVOID, SIZE_T, LPCSTR, const void *, void *, LPCSTR, LPCSTR, UINT, UINT, IUnknown **, IUnknown **);
struct Blob : IUnknown { virtual void *STDMETHODCALLTYPE P() = 0; virtual SIZE_T STDMETHODCALLTYPE N() = 0; };
static IDirect3DDevice9 *D; static IDirect3DQuery9 *Q; static LARGE_INTEGER F;
#define T(x) do { HRESULT h_ = (x); if (FAILED(h_)) printf("  linea %d: %08lX  %s\n", __LINE__, (unsigned long)h_, #x); } while (0)
static const DWORD *Compila(const char *s, const char *perfil)
{
    static COMP c = (COMP)GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"), "D3DCompile"); IUnknown *b = nullptr, *e = nullptr;
    if (!c || FAILED(c(s, strlen(s), "x", nullptr, nullptr, "main", perfil, 0, 0, &b, &e))) { printf("  shader: %s\n", e ? (char *)((Blob *)e)->P() : "?"); return nullptr; }
    return (const DWORD *)((Blob *)b)->P();
}
static IDirect3DPixelShader9 *Ps(const char *s) { IDirect3DPixelShader9 *p = nullptr; const DWORD *k = Compila(s, "ps_3_0"); if (k) T(D->CreatePixelShader(k, &p)); return p; }
static IDirect3DTexture9 *Tex(UINT s, D3DFORMAT f, UINT n)
{
    IDirect3DTexture9 *t = nullptr; T(D->CreateTexture(s, s, n, 0, f, D3DPOOL_MANAGED, &t, nullptr)); if (!t) return nullptr;
    DWORD a = 12345;
    for (UINT i = 0; i < n; i++) { D3DLOCKED_RECT r; const UINT l = s >> i; if (FAILED(t->LockRect(i, &r, nullptr, 0))) { printf("  no se puede escribir la textura\n"); continue; }
        for (UINT y = 0; y < l; y++) for (UINT x = 0; x < l; x++) { a = a * 1664525 + 1013904223; const DWORD v = (x * 255 / l + (a >> 29)) & 255, w = 128 + (y * 100 / l); if (f == D3DFMT_A8L8) ((WORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = (WORD)(w << 8 | v); else ((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = w << 24 | v * 0x10101; }
        t->UnlockRect(i); }
    return t;
}
static double Espera() { LARGE_INTEGER t; Q->Issue(D3DISSUE_END); while (Q->GetData(nullptr, 0, D3DGETDATA_FLUSH) == S_FALSE) Sleep(0); QueryPerformanceCounter(&t); return t.QuadPart * 1000.0 / F.QuadPart; }
struct V { float x, y, z, u, v, uz, uw, c[4]; };
static IDirect3DVertexBuffer9 *Vb;
static void Capas(UINT n) { for (UINT i = 0; i < n; i++) D->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2); }
struct Caso { const char *q; IDirect3DPixelShader9 *p; IDirect3DTexture9 *t; IDirect3DSurface9 *d, *z; bool mezcla, alfa, tri; float bias, escala; };
static void Mide(const Caso &c)
{
    D3DSURFACE_DESC s; c.d->GetDesc(&s); IDirect3DTexture9 *t = c.t; D3DSURFACE_DESC g = {}; if (t) t->GetLevelDesc(0, &g);
    T(D->SetRenderTarget(0, c.d)); T(D->SetDepthStencilSurface(c.z)); D3DVIEWPORT9 w = { 0, 0, s.Width, s.Height, 0, 1 }; T(D->SetViewport(&w));
    V *v; const float U = t ? s.Width * c.escala / g.Width : 1, X = t ? s.Height * c.escala / g.Height : 1;
    if (FAILED(Vb->Lock(0, 0, (void **)&v, 0))) return;
    for (int i = 0; i < 4; i++) { const V k = { i & 1 ? 1.f : -1.f, i & 2 ? -1.f : 1.f, .5f, i & 1 ? U : 0, i & 2 ? X : 0, 0, 0, { 1, 1, .5f, 1 } }; v[i] = k; }
    Vb->Unlock();
    T(D->SetPixelShader(c.p)); T(D->SetTexture(0, t)); const float k[4] = { 1, .9f, .8f, c.bias }; D->SetPixelShaderConstantF(0, k, 1);
    D->SetSamplerState(0, D3DSAMP_MIPFILTER, c.tri ? D3DTEXF_LINEAR : D3DTEXF_POINT); D->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); D->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    D->SetRenderState(D3DRS_ALPHABLENDENABLE, c.mezcla); D->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); D->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    D->SetRenderState(D3DRS_ALPHATESTENABLE, c.alfa); D->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER); D->SetRenderState(D3DRS_ALPHAREF, 0);
    D->SetRenderState(D3DRS_ZENABLE, c.z != nullptr); D->SetRenderState(D3DRS_ZWRITEENABLE, 0); D->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL); D->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    double m[2] = { 1e9, 1e9 };
    for (int j = 0; j < 2; j++) for (int i = 0; i < 4; i++) {     /* 10 y 40 capas: la diferencia quita lo fijo; la mejor de 4 */
        D->BeginScene(); if (c.z) D->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1, 0); const double a = Espera(); Capas(j ? 40 : 10); const double b = Espera() - a; D->EndScene(); if (b < m[j]) m[j] = b; }
    const double una = (m[1] - m[0]) / 30; printf("%-46s %7.3f ms por capa, %6.0f millones de puntos/s, fijo %.2f ms\n", c.q, una, s.Width * s.Height / (una > 0 ? una : 1) / 1000, m[0] - una * 10); fflush(stdout);
}
// /carga N: cada trabajo, N segundos seguidos, para que el driver mida la GPU trabajando
static void Carga(const Caso &c, int seg)
{
    LARGE_INTEGER a, b; SYSTEMTIME h; double ms = 0; UINT n = 0; Mide(c); D3DSURFACE_DESC s; c.d->GetDesc(&s); GetLocalTime(&h); QueryPerformanceCounter(&a);
    do { D->BeginScene(); if (c.z) D->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1, 0); Capas(40); D->EndScene(); Espera(); n += 40; QueryPerformanceCounter(&b); ms = (b.QuadPart - a.QuadPart) * 1000.0 / F.QuadPart; } while (ms < seg * 1000);
    printf("%02d:%02d:%02d carga: %s, %d s: %.3f ms por capa, %.0f millones de puntos/s\n", h.wHour, h.wMinute, h.wSecond, c.q, seg, ms / n, s.Width * (double)s.Height * n / ms / 1000); fflush(stdout);
}
int main(int n, char **v)
{
    QueryPerformanceFrequency(&F);
    HWND h = CreateWindowA("STATIC", "T500Mide9", WS_POPUP | WS_VISIBLE, 0, 0, 320, 200, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9 *d = Direct3DCreate9(D3D_SDK_VERSION); if (!d) { printf("sin Direct3D 9\n"); return 1; }
    D3DADAPTER_IDENTIFIER9 id = {}; d->GetAdapterIdentifier(0, 0, &id); printf("%s, %s\n", id.Description, id.Driver);
    D3DPRESENT_PARAMETERS p = {}; p.BackBufferWidth = 2000; p.BackBufferHeight = 1200; p.BackBufferFormat = D3DFMT_X8R8G8B8; p.BackBufferCount = 1; p.SwapEffect = D3DSWAPEFFECT_DISCARD; p.hDeviceWindow = h; p.Windowed = TRUE; p.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    HRESULT r = d->CreateDevice(0, D3DDEVTYPE_HAL, h, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, &D); if (FAILED(r)) { printf("sin dispositivo: %08lX\n", (unsigned long)r); return 1; }
    T(D->CreateQuery(D3DQUERYTYPE_EVENT, &Q)); if (!Q) return 1;
    T(D->CreateVertexBuffer(4 * sizeof(V), D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &Vb, nullptr));
    static const D3DVERTEXELEMENT9 e[] = { { 0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0 }, { 0, 12, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 0 }, { 0, 28, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 1 }, D3DDECL_END() };
    IDirect3DVertexDeclaration9 *vd = nullptr; T(D->CreateVertexDeclaration(e, &vd)); T(D->SetVertexDeclaration(vd)); T(D->SetStreamSource(0, Vb, 0, sizeof(V)));
    IDirect3DVertexShader9 *vs = nullptr; const DWORD *k = Compila("struct O { float4 p:POSITION; float4 t:TEXCOORD0; float4 c:TEXCOORD1; }; O main(float3 p:POSITION, float4 t:TEXCOORD0, float4 c:TEXCOORD1) { O o; o.p = float4(p, 1); o.t = t; o.c = c; return o; }", "vs_3_0"); if (k) T(D->CreateVertexShader(k, &vs)); T(D->SetVertexShader(vs));
    /* el mismo trabajo que un dibujo de sprites normal: niebla, brillo por vertice y afinado del nivel */
    IDirect3DPixelShader9 *spr = Ps("sampler2D s:register(s0); float4 k:register(c0); float4 main(float4 t:TEXCOORD0, float4 c:TEXCOORD1):COLOR { float4 x = tex2Dbias(s, float4(t.xy, 0, t.w + k.w)); float2 m = c.z * 2 - 1 > 0 ? float2(2 - 2 * c.z, 2 * c.z - 1) : float2(2 * c.z, 0); float l = lerp(x.x * c.x * m.x + m.y, k.x, t.z); return float4(l, l * c.w, 0, x.w * c.y); }");
    IDirect3DPixelShader9 *una = Ps("sampler2D s:register(s0); float4 main(float4 t:TEXCOORD0):COLOR { return tex2D(s, t.xy); }"), *nada = Ps("float4 main(float4 c:TEXCOORD1):COLOR { return c; }");
    IDirect3DSurface9 *a = nullptr, *b = nullptr, *z = nullptr, *g = nullptr, *bb = nullptr, *a2 = nullptr;
    T(D->CreateRenderTarget(1280, 720, D3DFMT_A2R10G10B10, D3DMULTISAMPLE_NONE, 0, FALSE, &a, nullptr)); T(D->CreateRenderTarget(1280, 720, D3DFMT_A2R10G10B10, D3DMULTISAMPLE_NONE, 0, FALSE, &a2, nullptr)); T(D->CreateRenderTarget(1280, 720, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &b, nullptr));
    T(D->CreateRenderTarget(2000, 1200, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &g, nullptr)); T(D->CreateDepthStencilSurface(1280, 720, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE, &z, nullptr)); T(D->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb));
    IDirect3DTexture9 *t4 = Tex(4096, D3DFMT_A8L8, 6), *t5 = Tex(512, D3DFMT_A8L8, 6), *t8 = Tex(2048, D3DFMT_A8R8G8B8, 6);
    if (!a || !b || !z || !g || !bb || !a2 || !t4 || !t5 || !t8 || !spr || !una || !nada || !vs) { printf("falta algo\n"); return 1; }
    const float B = -.585f;
    /* que cuesta: las entradas, las cuentas o la textura */
    auto Cuentas = [](int n, bool suelta) { static char b[9000]; char *q = b + sprintf(b, "float4 k:register(c0); float4 main(float4 t:TEXCOORD0, float4 c:TEXCOORD1):COLOR { float4 a = c; "); for (int i = 0; i < n; i++) q += suelta ? sprintf(q, "a = a * k.x + c.yzwx * %d.37; ", i + 1) : sprintf(q, "a.x = a.x * k.y + c.z * %d.37; ", i + 1); sprintf(q, "return a; }"); return Ps(b); };
    const Caso c[] = {
        { "como el juego", spr, t4, a, z, true, true, true, B, 1.5f },
        { "solo 4 entradas", nada, nullptr, a, nullptr, false, false, true, 0, 1 },
        { "8 entradas y una suma", Ps("float4 main(float4 t:TEXCOORD0, float4 c:TEXCOORD1):COLOR { return t + c; }"), nullptr, a, nullptr, false, false, true, 0, 1 },
        { "4 entradas y 10 cuentas seguidas", Cuentas(10, false), nullptr, a, nullptr, false, false, true, 0, 1 }, { "4 entradas y 20 cuentas seguidas", Cuentas(20, false), nullptr, a, nullptr, false, false, true, 0, 1 }, { "4 entradas y 40 cuentas seguidas", Cuentas(40, false), nullptr, a, nullptr, false, false, true, 0, 1 },
        { "4 entradas y 40 cuentas sueltas", Cuentas(10, true), nullptr, a, nullptr, false, false, true, 0, 1 }, { "4 entradas y 80 cuentas sueltas", Cuentas(20, true), nullptr, a, nullptr, false, false, true, 0, 1 },
        { "textura al doble de tamano, sin mezclar niveles", una, t4, a, nullptr, false, false, false, 0, .5f }, { "textura x1,5, mezclando niveles", una, t4, a, nullptr, false, false, true, 0, 1.5f }, { "textura x1,5, sin mezclar niveles", una, t4, a, nullptr, false, false, false, 0, 1.5f },
        { "textura x1,5, afinando el nivel", Ps("sampler2D s:register(s0); float4 k:register(c0); float4 main(float4 t:TEXCOORD0):COLOR { return tex2Dbias(s, float4(t.xy, 0, k.w)); }"), t4, a, nullptr, false, false, true, B, 1.5f },
        { "4 texturas sueltas", Ps("sampler2D s:register(s0); float4 main(float4 t:TEXCOORD0):COLOR { return tex2D(s, t.xy) + tex2D(s, t.xy + .1) + tex2D(s, t.xy + .2) + tex2D(s, t.xy + .3); }"), t5, a, nullptr, false, false, false, 0, .5f },
        { "como el juego, otra vez", spr, t4, a, z, true, true, true, B, 1.5f } };
    if (n > 2 && !strcmp(v[1], "/carga")) { static const int que[] = { 1, 6, 8, 0 }; for (int q : que) Carga(c[q], atoi(v[2])); return 0; }
    for (const Caso &x : c) Mide(x);
    double m = 1e9; for (int i = 0; i < 4; i++) { const double y = Espera(); for (int j = 0; j < 10; j++) D->StretchRect(j & 1 ? a : a2, nullptr, j & 1 ? a2 : a, nullptr, D3DTEXF_NONE); const double w = Espera() - y; if (w < m) m = w; }
    printf("%-46s %7.3f ms\n", "copia de 1280x720", m / 10); return 0;
}
