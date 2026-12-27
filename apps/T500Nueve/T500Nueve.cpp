// T500Nueve.cpp - pinta escenas con Direct3D 9 y las guarda.  Con /dll RUTA, la Direct3D 9 de Windows usa esa DLL como driver (solo en este programa), sin instalar nada: sirve para comparar con la de Windows en un PC.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
static const UINT W = 320, H = 240;
static WCHAR g_dll[MAX_PATH]; static FILE *g_f; static const char *g_que = "";
static void Di(const char *f, ...) { va_list v; va_start(v, f); char b[600]; vsnprintf(b, sizeof b, f, v); va_end(v); fprintf(stderr, "%s\n", b); if (g_f) { fprintf(g_f, "%s\n", b); fflush(g_f); } }
#define T(x) do { HRESULT h_ = (x); if (FAILED(h_)) Di("  %s: linea %d: %08lX  %s", g_que, __LINE__, (unsigned long)h_, #x); } while (0)

// ---- que Windows abra nuestra DLL: se cambia el principio de D3DKMTQueryAdapterInfo en este proceso
struct Pide { UINT Tarjeta, Tipo; void *Datos; UINT Tam; };
struct Nombre { UINT Version; WCHAR Ruta[MAX_PATH]; };
typedef LONG (WINAPI *FN)(Pide *);
static BYTE *g_fn, g_viejo[16], g_nuevo[16]; static UINT g_n; static CRITICAL_SECTION g_cs;
static void Escribe(const BYTE *b) { DWORD v; VirtualProtect(g_fn, g_n, PAGE_EXECUTE_READWRITE, &v); memcpy(g_fn, b, g_n); VirtualProtect(g_fn, g_n, v, &v); FlushInstructionCache(GetCurrentProcess(), g_fn, g_n); }
static LONG WINAPI Mia(Pide *p)
{
    EnterCriticalSection(&g_cs);
    Escribe(g_viejo); const LONG s = ((FN)g_fn)(p); Escribe(g_nuevo);
    LeaveCriticalSection(&g_cs);
    if (p->Tipo == 1 && p->Tam >= sizeof(Nombre)) { Nombre *n = (Nombre *)p->Datos; Di("  Windows pregunta el driver (version %u): %08lX, \"%ls\"", n->Version, (unsigned long)s, s >= 0 ? n->Ruta : L""); lstrcpynW(n->Ruta, g_dll, MAX_PATH); return 0; }
    return s;
}
static void Engancha()
{
    InitializeCriticalSection(&g_cs);
    HMODULE m = LoadLibraryA("win32u.dll"); g_fn = m ? (BYTE *)GetProcAddress(m, "NtGdiDdDDIQueryAdapterInfo") : nullptr;
    if (!g_fn) g_fn = (BYTE *)GetProcAddress(LoadLibraryA("gdi32.dll"), "D3DKMTQueryAdapterInfo");
#if defined(_M_ARM64) || defined(__aarch64__)
    static const DWORD j[2] = { 0x58000050, 0xD61F0200 }; void *q = (void *)Mia; memcpy(g_nuevo, j, 8); memcpy(g_nuevo + 8, &q, 8); g_n = 16;        /* ldr x16, #8; br x16 */
#elif defined(_M_X64) || defined(__x86_64__)
    static const BYTE j[6] = { 0xFF, 0x25, 0, 0, 0, 0 }; void *q = (void *)Mia; memcpy(g_nuevo, j, 6); memcpy(g_nuevo + 6, &q, 8); g_n = 14;
#else
    g_nuevo[0] = 0xE9; INT d = (INT)((BYTE *)Mia - (g_fn + 5)); memcpy(g_nuevo + 1, &d, 4); g_n = 5;
#endif
    memcpy(g_viejo, g_fn, g_n); Escribe(g_nuevo);
}

typedef HRESULT (WINAPI *COMP)(LPCVOID, SIZE_T, LPCSTR, const void *, void *, LPCSTR, LPCSTR, UINT, UINT, IUnknown **, IUnknown **);
struct Blob : IUnknown { virtual void *STDMETHODCALLTYPE P() = 0; virtual SIZE_T STDMETHODCALLTYPE N() = 0; };
static const DWORD *Compila(const char *s, const char *perfil)
{
    static COMP c = (COMP)GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"), "D3DCompile"); IUnknown *b = nullptr, *e = nullptr;
    if (!c || FAILED(c(s, strlen(s), "x", nullptr, nullptr, "main", perfil, 0, 0, &b, &e))) { Di("  shader %s: %s", perfil, e ? (char *)((Blob *)e)->P() : "?"); return nullptr; }
    return (const DWORD *)((Blob *)b)->P();
}
static IDirect3DDevice9 *D; static IDirect3DSurface9 *g_rt, *g_z;
struct VC { float x, y, z, w; DWORD c; }; struct VT { float x, y, z, u, v; }; struct VN { float x, y, z, nx, ny, nz; };
static void Matriz(D3DMATRIX *m, float a, float z) { memset(m, 0, sizeof *m); m->_11 = cosf(a); m->_13 = -sinf(a); m->_31 = sinf(a); m->_33 = cosf(a); m->_22 = m->_44 = 1; m->_43 = z; }
static void Persp(D3DMATRIX *m) { memset(m, 0, sizeof *m); const float h = 1.7f, n = .5f, f = 20; m->_11 = h * H / W; m->_22 = h; m->_33 = f / (f - n); m->_34 = 1; m->_43 = -n * f / (f - n); }
static IDirect3DTexture9 *Ajedrez(D3DFORMAT f, UINT niveles, D3DPOOL pool, DWORD uso = 0)
{
    IDirect3DTexture9 *t = nullptr; T(D->CreateTexture(64, 64, niveles, uso, f, pool, &t, nullptr)); if (!t) return nullptr;
    static const DWORD col[7] = { 0xFFFF4020, 0xFF20FF40, 0xFF4020FF, 0xFFFFFF00, 0xFF00FFFF, 0xFFFF00FF, 0xFFFFFFFF };
    for (UINT n = 0; n < t->GetLevelCount(); n++) { D3DLOCKED_RECT r; T(t->LockRect(n, &r, nullptr, 0)); const UINT s = 64 >> n ? 64 >> n : 1;
        if (f == D3DFMT_DXT1) for (UINT y = 0; y < (s + 3) / 4; y++) for (UINT x = 0; x < (s + 3) / 4; x++) { WORD *q = (WORD *)((BYTE *)r.pBits + y * r.Pitch + x * 8); q[0] = 0xF800; q[1] = 0x07FF; *(DWORD *)(q + 2) = (x + y) & 1 ? 0x55AA00FF : 0xE4E4E4E4; }
        else for (UINT y = 0; y < s; y++) for (UINT x = 0; x < s; x++) { const DWORD c = ((x * 8 / s + y * 8 / s) & 1) ? col[n] : 0xFF202020 | (x * 4 << 16) | (y * 4); if (f == D3DFMT_A8L8) ((WORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = (WORD)((c >> 8 & 0xFF) | ((x + y) * 128 / s) << 8); else if (f == D3DFMT_L8 || f == D3DFMT_A8) ((BYTE *)r.pBits + y * r.Pitch)[x] = (BYTE)(c >> 8); else if (f == D3DFMT_R5G6B5) ((WORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = (WORD)((c >> 8 & 0xF800) | (c >> 5 & 0x7E0) | (c >> 3 & 0x1F)); else ((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = c; }
        T(t->UnlockRect(n)); }
    return t;
}
static void Normal()
{
    static const D3DMATRIX id = { { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } } }; D3DVIEWPORT9 v = { 0, 0, W, H, 0, 1 };
    IDirect3DStateBlock9 *s = nullptr; (void)s;
    D->SetRenderTarget(0, g_rt); D->SetDepthStencilSurface(g_z); D->SetViewport(&v); D->SetVertexShader(nullptr); D->SetPixelShader(nullptr); for (UINT i = 0; i < 4; i++) D->SetTexture(i, nullptr);
    D->SetTransform(D3DTS_WORLD, &id); D->SetTransform(D3DTS_VIEW, &id); D->SetTransform(D3DTS_PROJECTION, &id);
    D->SetRenderState(D3DRS_LIGHTING, 0); D->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); D->SetRenderState(D3DRS_ZENABLE, 0); D->SetRenderState(D3DRS_ALPHABLENDENABLE, 0); D->SetRenderState(D3DRS_ALPHATESTENABLE, 0); D->SetRenderState(D3DRS_FOGENABLE, 0); D->SetRenderState(D3DRS_SCISSORTESTENABLE, 0);
    D->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE); D->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE); D->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE); D->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1); D->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE); D->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT); D->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    D->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF203050, 1, 0);
}
static void Tri(DWORD a = 0xFF) { a <<= 24; const VC v[3] = { { 160.5f, 20.5f, .5f, 1, a | 0xFF0000 }, { 300.5f, 220.5f, .5f, 1, a | 0x00FF00 }, { 20.5f, 220.5f, .5f, 1, a | 0x0000FF } }; T(D->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE)); T(D->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, v, sizeof(VC))); }
static void Suelo() // un plano que se aleja, con textura: prueba niveles, transformaciones y memorias MANAGED
{
    const VT v[4] = { { -4, -1, 1, 0, 0 }, { 4, -1, 1, 4, 0 }, { -4, -1, 15, 0, 8 }, { 4, -1, 15, 4, 8 } }; const WORD x[6] = { 0, 1, 2, 2, 1, 3 };
    IDirect3DVertexBuffer9 *vb; IDirect3DIndexBuffer9 *ib; void *p; D3DMATRIX m; Persp(&m); T(D->SetTransform(D3DTS_PROJECTION, &m));
    T(D->CreateVertexBuffer(sizeof v, 0, D3DFVF_XYZ | D3DFVF_TEX1, D3DPOOL_MANAGED, &vb, nullptr)); T(vb->Lock(0, 0, &p, 0)); memcpy(p, v, sizeof v); vb->Unlock(); T(D->CreateIndexBuffer(sizeof x, 0, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib, nullptr)); T(ib->Lock(0, 0, &p, 0)); memcpy(p, x, sizeof x); ib->Unlock();
    T(D->SetStreamSource(0, vb, 0, sizeof(VT))); T(D->SetIndices(ib)); T(D->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1)); T(D->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2)); D->SetStreamSource(0, nullptr, 0, 0); D->SetIndices(nullptr); vb->Release(); ib->Release();
}
static void Cuadro(float x0, float y0, float x1, float y1) { struct V { float x, y, z, w, u, v; } v[4] = { { x0, y0, 0, 1, 0, 0 }, { x1, y0, 0, 1, 1, 0 }, { x0, y1, 0, 1, 0, 1 }, { x1, y1, 0, 1, 1, 1 } }; T(D->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1)); T(D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof v[0])); }
static void Cubo(bool luz)
{
    VN v[36]; WORD n = 0; static const float c[6][3][3] = { { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } }, { { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } }, { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 } }, { { 0, 0, -1 }, { 0, 1, 0 }, { 1, 0, 0 } } };
    static const int q[6][2] = { { -1, -1 }, { 1, -1 }, { -1, 1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } };
    for (int f = 0; f < 6; f++) for (int i = 0; i < 6; i++, n++) { float *p = &v[n].x; for (int k = 0; k < 3; k++) { p[k] = c[f][0][k] + q[i][0] * c[f][1][k] + q[i][1] * c[f][2][k]; p[3 + k] = c[f][0][k]; } }
    D3DMATRIX m; Persp(&m); D->SetTransform(D3DTS_PROJECTION, &m); Matriz(&m, .6f, 5); D->SetTransform(D3DTS_WORLD, &m); D->SetRenderState(D3DRS_ZENABLE, 1); D->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL); D->SetRenderState(D3DRS_ZWRITEENABLE, 1);
    if (luz) { D3DLIGHT9 l = {}; l.Type = D3DLIGHT_DIRECTIONAL; l.Diffuse.r = l.Diffuse.g = 1; l.Diffuse.b = .5f; l.Direction.x = .5f; l.Direction.y = -.6f; l.Direction.z = .62f; D3DMATERIAL9 a = {}; a.Diffuse.r = a.Diffuse.g = a.Diffuse.b = a.Diffuse.a = a.Ambient.r = a.Ambient.g = a.Ambient.b = 1; T(D->SetLight(0, &l)); T(D->LightEnable(0, TRUE)); T(D->SetMaterial(&a)); D->SetRenderState(D3DRS_AMBIENT, 0xFF303030); D->SetRenderState(D3DRS_LIGHTING, 1); }
    T(D->SetFVF(D3DFVF_XYZ | D3DFVF_NORMAL)); T(D->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 12, v, sizeof(VN)));
}
static void Escena(int e)
{
    IDirect3DTexture9 *t = nullptr; Normal(); T(D->BeginScene());
    switch (e) {
    case 0: g_que = "triangulo"; Tri(); break;
    case 1: g_que = "textura"; t = Ajedrez(D3DFMT_A8R8G8B8, 1, D3DPOOL_MANAGED); D->SetTexture(0, t); Cuadro(20, 20, 300, 220); break;
    case 2: g_que = "niveles"; t = Ajedrez(D3DFMT_X8R8G8B8, 0, D3DPOOL_MANAGED); D->SetTexture(0, t); D->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT); Suelo(); break;
    case 3: g_que = "luces"; Cubo(true); break;
    case 4: g_que = "mezcla"; D->SetRenderState(D3DRS_ALPHABLENDENABLE, 1); D->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); D->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA); Tri(0x80); break;
    case 5: { g_que = "shaders"; const DWORD *a = Compila("float4x4 m : register(c0); struct S { float4 p : POSITION; float2 t : TEXCOORD0; }; S main(float3 p : POSITION, float2 t : TEXCOORD0) { S s; s.p = mul(float4(p, 1), m); s.t = t; return s; }", "vs_2_0"), *b = Compila("sampler s : register(s0); float4 k : register(c0); float4 main(float2 t : TEXCOORD0) : COLOR { float4 c = tex2D(s, t); return c * k + float4(frac(t * 2), 0, 0) * .3; }", "ps_2_0");
        IDirect3DVertexShader9 *vs = nullptr; IDirect3DPixelShader9 *ps = nullptr; if (!a || !b) break; T(D->CreateVertexShader(a, &vs)); T(D->CreatePixelShader(b, &ps)); D3DMATRIX p, q; Persp(&p); for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) q.m[i][j] = p.m[j][i]; T(D->SetVertexShaderConstantF(0, &q._11, 4)); const float k[4] = { .6f, .8f, 1, 1 }; T(D->SetPixelShaderConstantF(0, k, 1));
        t = Ajedrez(D3DFMT_A8R8G8B8, 1, D3DPOOL_MANAGED); D->SetTexture(0, t); T(D->SetVertexShader(vs)); T(D->SetPixelShader(ps)); Suelo(); D->SetVertexShader(nullptr); D->SetPixelShader(nullptr); if (vs) vs->Release(); if (ps) ps->Release(); break; }
    case 6: { g_que = "shaders 3"; const DWORD *a = Compila("struct S { float4 p : POSITION; float4 t : TEXCOORD0; }; S main(float4 p : POSITION) { S s; s.p = p; s.t = p; return s; }", "vs_3_0"), *b = Compila("float4 k[4] : register(c0); int n : register(i0); float4 main(float4 t : TEXCOORD0, float2 v : VPOS) : COLOR { float4 c = 0; [loop] for (int i = 0; i < 6; i++) { if (t.x * t.x + t.y * t.y < i * .2) break; c += k[i % 4] * .25; } return c + float4(0, 0, v.x / 640, 0); }", "ps_3_0");
        IDirect3DVertexShader9 *vs = nullptr; IDirect3DPixelShader9 *ps = nullptr; if (!a || !b) break; T(D->CreateVertexShader(a, &vs)); T(D->CreatePixelShader(b, &ps)); static const float k[16] = { 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1, 1, 1, 0, 1 }; T(D->SetPixelShaderConstantF(0, k, 4)); static const float v[4][3] = { { -.9f, .9f, .5f }, { .9f, .9f, .5f }, { -.9f, -.9f, .5f }, { .9f, -.9f, .5f } }; T(D->SetVertexShader(vs)); T(D->SetPixelShader(ps)); D->SetFVF(D3DFVF_XYZ); T(D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, 12)); D->SetVertexShader(nullptr); D->SetPixelShader(nullptr); if (vs) vs->Release(); if (ps) ps->Release(); break; }
    case 7: { g_que = "pintar en textura"; IDirect3DSurface9 *s = nullptr; T(D->CreateTexture(128, 128, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &t, nullptr)); if (!t) break; T(t->GetSurfaceLevel(0, &s)); T(D->SetDepthStencilSurface(nullptr)); T(D->SetRenderTarget(0, s)); T(D->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF00A040, 1, 0)); const D3DRECT r = { 10, 10, 60, 100 }; T(D->Clear(1, &r, D3DCLEAR_TARGET, 0xFFE0E000, 1, 0)); T(D->SetRenderTarget(0, g_rt)); D->SetDepthStencilSurface(g_z); const RECT q = { 200, 20, 300, 90 }; T(D->StretchRect(s, nullptr, g_rt, &q, D3DTEXF_NONE)); D->SetTexture(0, t); Cuadro(20, 60, 180, 220); s->Release(); break; }
    case 8: g_que = "DXT1"; t = Ajedrez(D3DFMT_DXT1, 1, D3DPOOL_MANAGED); D->SetTexture(0, t); Cuadro(20, 20, 300, 220); break;
    case 9: g_que = "565 dinamica"; t = Ajedrez(D3DFMT_R5G6B5, 1, D3DPOOL_DEFAULT, D3DUSAGE_DYNAMIC); D->SetTexture(0, t); Cuadro(20, 20, 300, 220); break;
    case 10: { g_que = "vertices dinamicos"; IDirect3DVertexBuffer9 *vb; T(D->CreateVertexBuffer(8 * 3 * sizeof(VC), D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &vb, nullptr)); T(D->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE)); T(D->SetStreamSource(0, vb, 0, sizeof(VC)));
        for (int i = 0; i < 20; i++) { VC *p; const UINT o = i % 8 * 3; T(vb->Lock(o * sizeof(VC), 3 * sizeof(VC), (void **)&p, o ? D3DLOCK_NOOVERWRITE : D3DLOCK_DISCARD)); const float x = 20.5f + i % 5 * 60, y = 20.5f + i / 5 * 50; const VC v[3] = { { x, y, 0, 1, 0xFF000000u | (DWORD)i * 0x0C0600 }, { x + 50, y, 0, 1, 0xFFFFFFFF }, { x, y + 40, 0, 1, 0xFF00FFFF } }; memcpy(p, v, sizeof v); vb->Unlock(); T(D->DrawPrimitive(D3DPT_TRIANGLELIST, o, 1)); } D->SetStreamSource(0, nullptr, 0, 0); vb->Release(); break; }
    case 11: { g_que = "tijera y niebla"; const RECT r = { 60, 40, 260, 200 }; D->SetScissorRect(&r); D->SetRenderState(D3DRS_SCISSORTESTENABLE, 1); D->SetRenderState(D3DRS_FOGENABLE, 1); D->SetRenderState(D3DRS_FOGCOLOR, 0xFFC0C0C0); D->SetRenderState(D3DRS_FOGTABLEMODE, D3DFOG_LINEAR); float a = 3, b = 7; D->SetRenderState(D3DRS_FOGSTART, *(DWORD *)&a); D->SetRenderState(D3DRS_FOGEND, *(DWORD *)&b); Cubo(true); break; }
    case 12: { g_que = "grises"; t = Ajedrez(D3DFMT_A8L8, 0, D3DPOOL_MANAGED); IDirect3DTexture9 *u = Ajedrez(D3DFMT_L8, 0, D3DPOOL_MANAGED), *w = Ajedrez(D3DFMT_A8, 1, D3DPOOL_MANAGED); D->SetRenderState(D3DRS_ALPHABLENDENABLE, 1); D->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); D->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA); D->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1); D->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE); D->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR); D->SetTexture(0, t); Cuadro(10, 10, 74, 74); Cuadro(90, 10, 122, 42); D->SetTexture(0, u); Cuadro(10, 90, 74, 154); Cuadro(90, 90, 106, 106); D->SetTexture(0, w); Cuadro(150, 10, 214, 74); D->SetTexture(0, nullptr); if (u) u->Release(); if (w) w->Release(); break; }
    case 13: { g_que = "cubo y volumen"; struct V { float x, y, z, w, a, b, c; }; const DWORD fvf = D3DFVF_XYZRHW | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0); IDirect3DCubeTexture9 *q = nullptr; T(D->CreateCubeTexture(16, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &q, nullptr)); static const DWORD col[6] = { 0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFFFFFF00, 0xFF00FFFF, 0xFFFF00FF };
        if (q) { for (int i = 0; i < 6; i++) { D3DLOCKED_RECT k; T(q->LockRect((D3DCUBEMAP_FACES)i, 0, &k, nullptr, 0)); for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) ((DWORD *)((BYTE *)k.pBits + y * k.Pitch))[x] = x < 8 ? col[i] : 0xFF000000 | (col[i] >> 1 & 0x7F7F7F); T(q->UnlockRect((D3DCUBEMAP_FACES)i, 0)); }
            const V v[4] = { { 10, 10, 0, 1, -2, 2, 1 }, { 150, 10, 0, 1, 2, 2, .2f }, { 10, 230, 0, 1, -2, -2, .2f }, { 150, 230, 0, 1, 2, -2, 1 } }; D->SetTexture(0, q); T(D->SetFVF(fvf)); T(D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(V))); D->SetTexture(0, nullptr); q->Release(); }
        IDirect3DVolumeTexture9 *z = nullptr; T(D->CreateVolumeTexture(8, 8, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &z, nullptr)); if (z) { D3DLOCKED_BOX k; T(z->LockBox(0, &k, nullptr, 0)); for (int c = 0; c < 4; c++) for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) ((DWORD *)((BYTE *)k.pBits + c * k.SlicePitch + y * k.RowPitch))[x] = 0xFF000000 | c * 80 << 16 | y * 32 << 8 | x * 32; T(z->UnlockBox(0));
            const V v[4] = { { 170, 10, 0, 1, 0, 0, 0 }, { 310, 10, 0, 1, 1, 0, .3f }, { 170, 230, 0, 1, 0, 1, .6f }, { 310, 230, 0, 1, 1, 1, .99f } }; D->SetTexture(0, z); T(D->SetFVF(fvf)); T(D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(V))); D->SetTexture(0, nullptr); z->Release(); } break; }
    case 14: g_que = "plantilla"; T(D->Clear(0, nullptr, D3DCLEAR_STENCIL, 0, 1, 0)); D->SetRenderState(D3DRS_STENCILENABLE, 1); D->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS); D->SetRenderState(D3DRS_STENCILREF, 3); D->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE); D->SetRenderState(D3DRS_COLORWRITEENABLE, 0); Tri(); D->SetRenderState(D3DRS_COLORWRITEENABLE, 15); D->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL); D->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP); t = Ajedrez(D3DFMT_A8R8G8B8, 1, D3DPOOL_MANAGED); D->SetTexture(0, t); Cuadro(0, 0, 320, 240); D->SetRenderState(D3DRS_STENCILENABLE, 0); break;
    case 15: { g_que = "dos destinos"; IDirect3DSurface9 *a = nullptr, *b = nullptr; T(D->CreateRenderTarget(128, 128, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &a, nullptr)); T(D->CreateRenderTarget(128, 128, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &b, nullptr)); const DWORD *c = Compila("struct S { float4 a : COLOR0; float4 b : COLOR1; }; S main(float4 c : COLOR0) { S s; s.a = c; s.b = 1 - c; return s; }", "ps_2_0"); IDirect3DPixelShader9 *ps = nullptr; if (a && b && c) { T(D->CreatePixelShader(c, &ps)); T(D->SetDepthStencilSurface(nullptr)); T(D->SetRenderTarget(0, a)); T(D->SetRenderTarget(1, b)); T(D->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF808080, 1, 0)); T(D->SetPixelShader(ps)); const VC v[3] = { { 64.5f, 5.5f, 0, 1, 0xFFFF0000 }, { 120.5f, 120.5f, 0, 1, 0xFF00FF00 }, { 5.5f, 120.5f, 0, 1, 0xFF0000FF } }; T(D->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE)); T(D->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, v, sizeof(VC))); T(D->SetPixelShader(nullptr)); T(D->SetRenderTarget(1, nullptr)); T(D->SetRenderTarget(0, g_rt)); D->SetDepthStencilSurface(g_z); const RECT x = { 10, 50, 138, 178 }, y = { 160, 50, 288, 178 }; T(D->StretchRect(a, nullptr, g_rt, &x, D3DTEXF_NONE)); T(D->StretchRect(b, nullptr, g_rt, &y, D3DTEXF_NONE)); }
        if (ps) ps->Release(); if (a) a->Release(); if (b) b->Release(); break; }
    case 16: { g_que = "puntos"; t = Ajedrez(D3DFMT_A8R8G8B8, 1, D3DPOOL_MANAGED); D->SetTexture(0, t); float g = 32; D->SetRenderState(D3DRS_POINTSIZE, *(DWORD *)&g); D->SetRenderState(D3DRS_POINTSPRITEENABLE, 1); VC v[12]; for (int i = 0; i < 12; i++) v[i] = { 40.f + i % 4 * 70, 50.f + i / 4 * 60, 0, 1, i & 1 ? 0xFFFFFFFF : 0xFF80FF80 }; T(D->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE)); T(D->DrawPrimitiveUP(D3DPT_POINTLIST, 12, v, sizeof(VC))); D->SetRenderState(D3DRS_POINTSPRITEENABLE, 0); break; }
    case 17: { g_que = "corte e indices"; D3DMATRIX m; Persp(&m); D->SetTransform(D3DTS_PROJECTION, &m); const float pl[4] = { 1, .5f, 0, .4f }; T(D->SetClipPlane(0, pl)); D->SetRenderState(D3DRS_CLIPPLANEENABLE, 1); struct V { float x, y, z; DWORD c; } v[4] = { { -2, 1.2f, 4, 0xFFFF4040 }, { 2, 1.2f, 4, 0xFF40FF40 }, { -2, -1.2f, 4, 0xFF4040FF }, { 2, -1.2f, 4, 0xFFFFFFFF } }; const WORD x[6] = { 0, 1, 2, 2, 1, 3 }; T(D->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE)); T(D->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, 4, 2, x, D3DFMT_INDEX16, v, sizeof v[0])); D->SetRenderState(D3DRS_CLIPPLANEENABLE, 0); break; }
    case 18: { g_que = "destino flotante"; IDirect3DSurface9 *s = nullptr; T(D->CreateTexture(W, H, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &t, nullptr)); if (!t) break; T(t->GetSurfaceLevel(0, &s)); T(D->SetRenderTarget(0, s)); T(D->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF101010, 1, 0)); D->SetRenderState(D3DRS_ALPHABLENDENABLE, 1); D->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE); D->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE); Tri(); Tri(); Tri(); D->SetRenderState(D3DRS_ALPHABLENDENABLE, 0); T(D->SetRenderTarget(0, g_rt)); s->Release(); D->SetTexture(0, t); D->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_TFACTOR); D->SetRenderState(D3DRS_TEXTUREFACTOR, 0xFF505050); Cuadro(-.5f, -.5f, 319.5f, 239.5f); break; }
    case 19: { g_que = "4 muestras"; IDirect3DSurface9 *a = nullptr; T(D->CreateRenderTarget(W, H, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_4_SAMPLES, 0, FALSE, &a, nullptr)); if (!a) break; T(D->SetDepthStencilSurface(nullptr)); T(D->SetRenderTarget(0, a)); T(D->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF203050, 1, 0)); Tri(); T(D->SetRenderTarget(0, g_rt)); D->SetDepthStencilSurface(g_z); T(D->StretchRect(a, nullptr, g_rt, nullptr, D3DTEXF_NONE)); a->Release(); break; }
    case 20: { g_que = "enteros y logicas"; const DWORD *a = Compila("int n : register(i0); bool q : register(b0); float4 k[8] : register(c4); struct S { float4 p : POSITION; float4 c : COLOR0; float2 t : TEXCOORD0; }; S main(float4 p : POSITION, float4 c : COLOR0) { S s; s.p = p; s.c = 0; s.t = p.xy; for (int i = 0; i < n; i++) s.c += k[i]; if (q) s.c = s.c.zyxw; return s; }", "vs_3_0"), *b = Compila("int n : register(i1); bool q : register(b2); bool z : register(b3); float4 k[4] : register(c8); float4 main(float4 c : COLOR0, float2 t : TEXCOORD0) : COLOR { float4 r = c; for (int i = 0; i < n; i++) r += k[i % 4] * frac(t.x * 3); if (q) r.g += frac(t.y * 4) * .5; if (z) r = 0; return r; }", "ps_3_0");
        IDirect3DVertexShader9 *vs = nullptr; IDirect3DPixelShader9 *ps = nullptr; if (!a || !b) break; T(D->CreateVertexShader(a, &vs)); T(D->CreatePixelShader(b, &ps)); float k[32]; for (int i = 0; i < 32; i++) k[i] = (i % 5) * .04f; const int n0[8] = { 5, 0, 1, 0, 3, 0, 1, 0 }; const BOOL q[4] = { TRUE, FALSE, TRUE, FALSE };
        T(D->SetVertexShaderConstantF(4, k, 8)); T(D->SetPixelShaderConstantF(8, k + 8, 4)); T(D->SetVertexShaderConstantI(0, n0, 1)); T(D->SetPixelShaderConstantI(1, n0 + 4, 1)); T(D->SetVertexShaderConstantB(0, q, 4)); T(D->SetPixelShaderConstantB(0, q, 4)); struct V { float x, y, z; DWORD c; } v[4] = { { -.9f, .9f, .5f, 0 }, { .9f, .9f, .5f, 0 }, { -.9f, -.9f, .5f, 0 }, { .9f, -.9f, .5f, 0 } };
        T(D->SetVertexShader(vs)); T(D->SetPixelShader(ps)); D->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE); T(D->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof v[0])); D->SetVertexShader(nullptr); D->SetPixelShader(nullptr); if (vs) vs->Release(); if (ps) ps->Release(); break; }
    case 21: { g_que = "copiar y cambiar formato"; static const D3DFORMAT k[8] = { D3DFMT_A2R10G10B10, D3DFMT_A2B10G10R10, D3DFMT_R5G6B5, D3DFMT_A1R5G5B5, D3DFMT_A16B16G16R16, D3DFMT_A16B16G16R16F, D3DFMT_A32B32G32R32F, D3DFMT_A8R8G8B8 };
        for (int i = 0; i < 8; i++) { IDirect3DSurface9 *a = nullptr; T(D->CreateRenderTarget(W, H, k[i], D3DMULTISAMPLE_NONE, 0, FALSE, &a, nullptr)); if (!a) continue; T(D->SetRenderTarget(0, a)); T(D->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF204060, 1, 0)); Tri(); T(D->SetRenderTarget(0, g_rt)); const RECT q = { i % 4 * 80, i / 4 * 120, i % 4 * 80 + 78, i / 4 * 120 + 100 }; T(D->StretchRect(a, nullptr, g_rt, &q, i & 1 ? D3DTEXF_NONE : D3DTEXF_LINEAR)); a->Release(); } break; }
    case 22: { g_que = "profundidad pequena"; IDirect3DSurface9 *z = nullptr; T(D->CreateDepthStencilSurface(128, 128, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE, &z, nullptr)); if (!z) break; D->SetRenderState(D3DRS_ZENABLE, 1); D->SetRenderState(D3DRS_ZWRITEENABLE, 1); D->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL); T(D->SetDepthStencilSurface(z)); Tri(); T(D->SetDepthStencilSurface(nullptr)); T(D->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF402010, 1, 0)); Tri(); T(D->SetDepthStencilSurface(z)); D->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF104020, 1, 0); Tri(); T(D->SetDepthStencilSurface(g_z)); T(D->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1, 0)); Cuadro(200, 10, 300, 60); z->Release(); break; }
    }
    T(D->EndScene()); if (t) { D->SetTexture(0, nullptr); t->Release(); }
}
// ---- lo que contesta un driver a las preguntas de Windows (/mira dll)
struct AbreT { HANDLE Tarjeta; UINT Interfaz, Version; const void *Avisos; void **Funciones; UINT VersionDriver; };
struct Capa { int Tipo; void *Info, *Datos; UINT Tam; };
static HRESULT WINAPI NoSe(HANDLE, const void *) { return E_NOTIMPL; }
static void Mira(const char *ruta)
{
    typedef HRESULT (WINAPI *AB)(AbreT *); typedef HRESULT (WINAPI *CA)(HANDLE, const Capa *);
    AB ab = (AB)GetProcAddress(LoadLibraryA(ruta), "OpenAdapter"); static const void *av[8] = { (void *)NoSe, (void *)NoSe, (void *)NoSe }; void *fn[8] = {}; AbreT t = { (HANDLE)(UINT_PTR)0x40000040, 9, 0xE000, av, fn, 0 };
    Di("mirar %s: %p", ruta, ab); if (!ab) return; HRESULT h = ab(&t); Di("abrir: %08lX, version %X", (unsigned long)h, t.VersionDriver); if (FAILED(h)) return; CA ca = (CA)fn[0];
    static DWORD d[4000]; auto P = [&](int q, UINT tam, void *info = nullptr) { memset(d, 0, sizeof d); Capa c = { q, info, d, tam }; return ca(t.Tarjeta, &c); };
    h = P(13, 304); Di("CAPS9 %08lX", (unsigned long)h); for (int i = 0; i < 76; i++) Di("  K%02d %08lX", i, d[i]);
    P(6, 4); UINT n = d[0]; P(7, n * 4); for (UINT i = 0; i < n; i++) Di("  pregunta %lu", d[i]);
    P(3, 4); n = d[0]; P(4, n * 20); for (UINT i = 0; i < n; i++) Di("  F %08lX op %08lX flip %lX blt %lX bits %lu", d[i * 5], d[i * 5 + 1], d[i * 5 + 2], d[i * 5 + 3], d[i * 5 + 4]);
}
static LONG WINAPI Cae(EXCEPTION_POINTERS *e)
{
    HMODULE m = nullptr; char r[MAX_PATH] = ""; BYTE *p = (BYTE *)e->ExceptionRecord->ExceptionAddress; GetModuleHandleExA(6, (LPCSTR)p, &m); GetModuleFileNameA(m, r, MAX_PATH);
    Di("SE HA CAIDO en \"%s\": %08lX en %s+%llX", g_que, e->ExceptionRecord->ExceptionCode, r, (unsigned long long)(p - (BYTE *)m));
    void *f[24]; const USHORT k = CaptureStackBackTrace(0, 24, f, nullptr); for (USHORT i = 0; i < k; i++) { m = nullptr; r[0] = 0; GetModuleHandleExA(6, (LPCSTR)f[i], &m); GetModuleFileNameA(m, r, MAX_PATH); Di("    %s+%llX", strrchr(r, '\\') ? strrchr(r, '\\') + 1 : r, (unsigned long long)((BYTE *)f[i] - (BYTE *)m)); }
    TerminateProcess(GetCurrentProcess(), 9); return 1;
}
// /grande: el mismo dibujo en imagenes sueltas, normales y con 4 muestras, de varios tamanos.  Guarda grande.raw: 1 punto de cada 4 (de 4 en 4), con un texto en el .txt
static void Grande(const char *sal)
{
    static const UINT T0[3][2] = { { 320, 240 }, { 1280, 720 }, { 2000, 1200 } }; char b[MAX_PATH]; snprintf(b, sizeof b, "%s-grande.raw", sal); FILE *o = fopen(b, "wb");
    for (int i = 0; i < 3; i++) { const UINT an = T0[i][0], al = T0[i][1]; DWORD *g[2] = {};
        for (int q = 0; q < 2; q++) {
            static char que[60]; snprintf(que, sizeof que, "%ux%u con %d muestras", an, al, q ? 4 : 1); g_que = que;
            IDirect3DSurface9 *c = nullptr, *z = nullptr, *u = nullptr, *m = nullptr; T(D->CreateRenderTarget(an, al, D3DFMT_A8R8G8B8, q ? D3DMULTISAMPLE_4_SAMPLES : D3DMULTISAMPLE_NONE, 0, FALSE, &c, nullptr)); T(D->CreateDepthStencilSurface(an, al, D3DFMT_D24S8, q ? D3DMULTISAMPLE_4_SAMPLES : D3DMULTISAMPLE_NONE, 0, FALSE, &z, nullptr));
            T(D->CreateRenderTarget(an, al, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &u, nullptr)); T(D->CreateOffscreenPlainSurface(an, al, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &m, nullptr)); if (!c || !z || !u || !m) continue;
            D->SetDepthStencilSurface(nullptr); T(D->SetRenderTarget(0, c)); T(D->SetDepthStencilSurface(z)); D3DVIEWPORT9 v = { 0, 0, an, al, 0, 1 }; T(D->SetViewport(&v)); D->SetVertexShader(nullptr); D->SetPixelShader(nullptr); D->SetTexture(0, nullptr);
            D->SetRenderState(D3DRS_ZENABLE, 1); D->SetRenderState(D3DRS_ZWRITEENABLE, 1); D->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL); D->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); D->SetRenderState(D3DRS_ALPHABLENDENABLE, 0); D->SetRenderState(D3DRS_ALPHATESTENABLE, 0);
            T(D->BeginScene()); T(D->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF203040, 1, 0)); const float w = (float)an, h = (float)al;
            const VC x[9] = { { w * .1f, h * .9f, .6f, 1, 0xFFFF0000 }, { w * .5f, h * .05f, .6f, 1, 0xFF00FF00 }, { w * .95f, h * .85f, .6f, 1, 0xFF0000FF }, { w * .3f, h * .2f, .3f, 1, 0xFFFFFF00 }, { w * .9f, h * .3f, .3f, 1, 0xFFFFFF00 }, { w * .4f, h * .6f, .3f, 1, 0xFFFFFF00 }, { 0, h * .5f, .8f, 1, 0xFFFFFFFF }, { w, h * .45f, .8f, 1, 0xFF808080 }, { w, h * .55f, .8f, 1, 0xFF808080 } };
            T(D->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE)); D->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); D->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE); T(D->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 3, x, sizeof(VC))); T(D->EndScene());
            T(D->StretchRect(c, nullptr, u, nullptr, D3DTEXF_NONE)); T(D->GetRenderTargetData(u, m)); D3DLOCKED_RECT k = {}; T(m->LockRect(&k, nullptr, D3DLOCK_READONLY));
            g[q] = (DWORD *)calloc(an * al, 4); if (k.pBits) for (UINT y = 0; y < al; y++) memcpy(g[q] + y * an, (BYTE *)k.pBits + y * k.Pitch, an * 4); m->UnlockRect();
            if (o) for (UINT y = 0; y < al; y += 4) for (UINT xx = 0; xx < an; xx += 4) fwrite(&g[q][y * an + xx], 4, 1, o);
            D->SetDepthStencilSurface(nullptr); D->SetRenderTarget(0, u); c->Release(); z->Release(); u->Release(); m->Release(); }
        if (g[0] && g[1]) { UINT mal = 0; for (UINT y = 0; y < an * al; y++) { int d = 0; for (int k = 0; k < 24; k += 8) d = d > abs((int)(g[0][y] >> k & 255) - (int)(g[1][y] >> k & 255)) ? d : abs((int)(g[0][y] >> k & 255) - (int)(g[1][y] >> k & 255)); mal += d > 16; } Di("%ux%u: %u puntos distintos con 4 muestras (%.2f %%)", an, al, mal, mal * 100.0 / (an * al)); }
        free(g[0]); free(g[1]); }
    if (o) fclose(o);
}
int main(int n, char **a)
{
    SetUnhandledExceptionFilter(Cae);
    const char *sal = "nueve", *dll = nullptr, *ref = nullptr; bool ent = false, mue = false, gra = false, alfa = false, ex = false, ya = false; int tarda = 0; UINT moan = 0, moal = 0; for (int i = 1; i < n; i++) if (!strcmp(a[i], "/entera")) ent = true; else if (!strcmp(a[i], "/muestras")) ent = mue = true; else if (!strcmp(a[i], "/modo") && i + 2 < n) { ent = mue = true; moan = atoi(a[++i]); moal = atoi(a[++i]); } else if (!strcmp(a[i], "/alfa")) alfa = true; else if (!strcmp(a[i], "/ex")) ex = true; else if (!strcmp(a[i], "/ya")) ya = true; else if (!strcmp(a[i], "/tarda") && i + 1 < n) tarda = atoi(a[++i]); else if (!strcmp(a[i], "/grande")) gra = true; else if (!strcmp(a[i], "/dll") && i + 1 < n) dll = a[++i]; else if (!strcmp(a[i], "/sal") && i + 1 < n) sal = a[++i]; else if (!strcmp(a[i], "/compara") && i + 1 < n) ref = a[++i];
    if (n > 2 && !strcmp(a[1], "/mira")) { Mira(a[2]); return 0; }
    char b[300]; snprintf(b, sizeof b, "%s.txt", sal); g_f = fopen(b, "w"); if (dll) { MultiByteToWideChar(CP_ACP, 0, dll, -1, g_dll, MAX_PATH); Engancha(); }
    WNDCLASSA c = {}; c.lpfnWndProc = DefWindowProcA; c.lpszClassName = "T500Nueve"; RegisterClassA(&c); HWND w = CreateWindowA("T500Nueve", "Direct3D 9", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, W + 16, H + 39, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9 *d = nullptr; IDirect3D9Ex *dx = nullptr; if (ex) { const HRESULT q = Direct3DCreate9Ex(D3D_SDK_VERSION, &dx); d = dx; Di("Direct3D 9Ex: %08lX", (unsigned long)q); } else d = Direct3DCreate9(D3D_SDK_VERSION); D3DCAPS9 k = {}; D3DADAPTER_IDENTIFIER9 id = {}; if (!d) { Di("sin Direct3D 9"); return 1; } d->GetAdapterIdentifier(0, 0, &id); Di("%s, %s", id.Description, id.Driver);
    HRESULT h = d->GetDeviceCaps(0, D3DDEVTYPE_HAL, &k); Di("capacidades %08lX: vertices %lX, puntos %lX, textura %lu, destinos %lu", (unsigned long)h, k.VertexShaderVersion, k.PixelShaderVersion, k.MaxTextureWidth, k.NumSimultaneousRTs);
    D3DPRESENT_PARAMETERS p = {}; p.BackBufferWidth = W; p.BackBufferHeight = H; p.BackBufferFormat = D3DFMT_X8R8G8B8; p.BackBufferCount = 1; p.SwapEffect = D3DSWAPEFFECT_DISCARD; p.hDeviceWindow = w; p.Windowed = TRUE; p.EnableAutoDepthStencil = TRUE; p.AutoDepthStencilFormat = D3DFMT_D24S8; p.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    if (ent) { D3DDISPLAYMODE q = {}; T(d->GetAdapterDisplayMode(0, &q)); Di("pantalla: %ux%u, formato %d, %u Hz", q.Width, q.Height, q.Format, q.RefreshRate); p.BackBufferWidth = q.Width; p.BackBufferHeight = q.Height; p.Windowed = FALSE; p.PresentationInterval = ya ? D3DPRESENT_INTERVAL_IMMEDIATE : D3DPRESENT_INTERVAL_ONE; if (moan) { p.BackBufferWidth = moan; p.BackBufferHeight = moal; p.FullScreen_RefreshRateInHz = 0; Di("se pide %ux%u%s", moan, moal, alfa ? " con alfa" : ""); } else if (mue) p.MultiSampleType = D3DMULTISAMPLE_4_SAMPLES; if (alfa) p.BackBufferFormat = D3DFMT_A8R8G8B8; SetWindowLongA(w, GWL_STYLE, WS_POPUP | WS_VISIBLE); }
    if (dx) { D3DDISPLAYMODEEX m = { sizeof m, p.BackBufferWidth, p.BackBufferHeight, 60, D3DFMT_X8R8G8B8, D3DSCANLINEORDERING_PROGRESSIVE }; p.FullScreen_RefreshRateInHz = p.Windowed ? 0 : 60; IDirect3DDevice9Ex *q = nullptr; h = dx->CreateDeviceEx(0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, p.Windowed ? nullptr : &m, &q); D = q; } else h = d->CreateDevice(0, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &p, &D); Di("dispositivo: %08lX", (unsigned long)h); if (FAILED(h)) return 1;
    for (int i = 0; i < tarda * 50; i++) { MSG q; while (PeekMessageA(&q, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&q); Sleep(20); }
    if (gra) { Grande(sal); const ULONG z = D->Release(); Di("cerrado: %lu", z); return 0; }
    if (ent) {
        LARGE_INTEGER f, x, y; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&x); int c = 0; g_que = "pantalla completa"; IDirect3DSurface9 *bb = nullptr; if (mue) { T(D->GetDepthStencilSurface(&g_z)); T(D->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &g_rt)); } else { T(D->CreateRenderTarget(W, H, D3DFMT_A2R10G10B10, D3DMULTISAMPLE_NONE, 0, FALSE, &g_rt, nullptr)); T(D->CreateDepthStencilSurface(W, H, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE, &g_z, nullptr)); } do { Escena(c % 60 < 30 ? 0 : 3); if (!mue) T(D->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)); if (!mue && bb) { T(D->StretchRect(g_rt, nullptr, bb, nullptr, D3DTEXF_LINEAR)); bb->Release(); } h = D->Present(nullptr, nullptr, nullptr, nullptr); if (FAILED(h) && c < 5) Di("presentar: %08lX", (unsigned long)h); c++; QueryPerformanceCounter(&y); MSG q; while (PeekMessageA(&q, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&q); } while (y.QuadPart - x.QuadPart < (mue ? 12 : 4) * f.QuadPart);
        Di("pantalla completa: %.1f imagenes por segundo", c * (double)f.QuadPart / (y.QuadPart - x.QuadPart)); if (g_z) g_z->Release(); if (g_rt) g_rt->Release(); const ULONG z = D->Release(); Di("cerrado: %lu", z); d->Release(); Di("FIN"); return 0;
    }
    IDirect3DSurface9 *m = nullptr; T(D->GetRenderTarget(0, &g_rt)); T(D->GetDepthStencilSurface(&g_z)); T(D->CreateOffscreenPlainSurface(W, H, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &m, nullptr));
    snprintf(b, sizeof b, "%s.raw", sal); FILE *o = fopen(b, "wb"), *fr = ref ? fopen(ref, "rb") : nullptr; static DWORD l1[320], l2[320];
    for (int e = 0; e < 23; e++) { Escena(e); D3DLOCKED_RECT r; T(D->GetRenderTargetData(g_rt, m)); T(m->LockRect(&r, nullptr, D3DLOCK_READONLY)); UINT dist = 0, peor = 0; for (UINT y = 0; r.pBits && y < H; y++) { memcpy(l1, (BYTE *)r.pBits + y * r.Pitch, 4 * W); fwrite(l1, 4, W, o); if (fr && fread(l2, 4, W, fr) == W) for (UINT x = 0; x < W; x++) { UINT q = 0; for (int k = 0; k < 24; k += 8) { const int z = abs((int)(l1[x] >> k & 255) - (int)(l2[x] >> k & 255)); if (z > (int)q) q = z; } if (q > 16) dist++; if (q > peor) peor = q; } } m->UnlockRect(); T(D->Present(nullptr, nullptr, nullptr, nullptr)); if (fr) Di("escena %d: %-20s %5u puntos distintos de los de Microsoft, como mucho %u", e, g_que, dist, peor); else Di("escena %d: %s", e, g_que); }
    fclose(o);
    g_que = "preguntas"; IDirect3DQuery9 *q = nullptr; T(D->CreateQuery(D3DQUERYTYPE_OCCLUSION, &q)); if (q) { DWORD v = 0; Normal(); D->BeginScene(); q->Issue(D3DISSUE_BEGIN); Tri(); q->Issue(D3DISSUE_END); D->EndScene(); int i = 0; while ((h = q->GetData(&v, 4, D3DGETDATA_FLUSH)) == S_FALSE && i++ < 200) Sleep(5); Di("puntos dibujados: %lu (%08lX)", v, (unsigned long)h); q->Release(); }
    g_que = "avisos"; for (int i = 0; i < 4; i++) { static const D3DQUERYTYPE k[4] = { D3DQUERYTYPE_EVENT, D3DQUERYTYPE_TIMESTAMP, D3DQUERYTYPE_TIMESTAMPDISJOINT, D3DQUERYTYPE_TIMESTAMPFREQ }; IDirect3DQuery9 *q = nullptr; h = D->CreateQuery(k[i], &q); if (!q) { Di("aviso %d: no se puede crear: %08lX", k[i], (unsigned long)h); continue; } if (i == 2) q->Issue(D3DISSUE_BEGIN); Normal(); D->BeginScene(); Tri(); D->EndScene(); T(q->Issue(D3DISSUE_END)); UINT64 v = 0; int n = 0; while ((h = q->GetData(&v, q->GetDataSize(), D3DGETDATA_FLUSH)) == S_FALSE && n++ < 400) Sleep(1); Di("aviso %d: %s (%08lX), %d veces, %s", k[i], h == S_OK ? "bien" : "MAL", (unsigned long)h, n, v ? "si" : "0"); q->Release(); }
    { LARGE_INTEGER f, x, y; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&x); int c = 0; g_que = "velocidad"; do { Escena(c % 23); T(D->Present(nullptr, nullptr, nullptr, nullptr)); c++; QueryPerformanceCounter(&y); } while (y.QuadPart - x.QuadPart < 4 * f.QuadPart); Di("velocidad: %.1f imagenes por segundo", c * (double)f.QuadPart / (y.QuadPart - x.QuadPart)); }
    m->Release(); g_rt->Release(); g_z->Release(); g_que = "empezar de nuevo"; p.BackBufferWidth = 400; p.BackBufferHeight = 300; h = D->Reset(&p); Di("empezar de nuevo: %08lX", (unsigned long)h); if (h == S_OK) { T(D->Clear(0, nullptr, D3DCLEAR_TARGET, 0xFF00FF00, 1, 0)); T(D->Present(nullptr, nullptr, nullptr, nullptr)); } const ULONG z = D->Release(); Di("cerrado: %lu", z); d->Release(); Di("FIN"); return 0;
}
