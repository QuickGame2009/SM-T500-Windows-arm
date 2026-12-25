// T500Angle [/warp] [/carpeta C:\...\Edge\Application\x.y.z]: lo que ven Edge y Chrome de la grafica.  Usa el mismo ANGLE que ellos (libEGL.dll y libGLESv2.dll de su carpeta).
#define INITGUID
#include <windows.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
typedef void *P; typedef intptr_t A; typedef unsigned U; typedef int I;
static HMODULE g_gl, g_egl;
template <class F> static F GL(const char *n) { static P(__stdcall *gp)(const char *) = (P(__stdcall *)(const char *))GetProcAddress(g_egl, "eglGetProcAddress"); P p = (P)GetProcAddress(g_gl, n); if (!p) p = (P)GetProcAddress(g_egl, n); if (!p) p = gp(n); if (!p) printf("falta %s\n", n); return (F)p; }
static void __stdcall Aviso(U, U tipo, U, U grave, I, const char *m, const void *) { if (grave != 0x826B) printf("  aviso de GL (%x): %s\n", tipo, m); }
#define G(r, n, ...) auto n = GL<r(__stdcall *)(__VA_ARGS__)>(#n)
int main(int n, char **a) {
    setvbuf(stdout, nullptr, _IONBF, 0); bool warp = false; const char *c = "";
    for (int i = 1; i < n; i++) if (!strcmp(a[i], "/warp")) warp = true; else if (!strcmp(a[i], "/carpeta") && i + 1 < n) c = a[++i];
    char r[600]; SetDllDirectoryA(c); snprintf(r, sizeof r, "%s\\libGLESv2.dll", c); g_gl = LoadLibraryExA(r, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH); snprintf(r, sizeof r, "%s\\libEGL.dll", c); g_egl = LoadLibraryExA(r, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g_gl || !g_egl) { printf("no puedo cargar ANGLE de %s: %lu\n", c, GetLastError()); return 1; }
    G(P, eglGetPlatformDisplayEXT, U, P, const I *); G(U, eglInitialize, P, I *, I *); G(I, eglGetError, void); G(const char *, eglQueryString, P, I); G(U, eglChooseConfig, P, const I *, P *, I, I *); G(U, eglBindAPI, U);
    G(P, eglCreateContext, P, P, P, const I *); G(P, eglCreatePbufferSurface, P, P, const I *); G(U, eglMakeCurrent, P, P, P, P); G(U, eglQueryDisplayAttribEXT, P, I, A *); G(U, eglQueryDeviceAttribEXT, P, I, A *);
    const I at[] = { 0x3203, 0x3208, 0x3209, warp ? 0x320B : 0x320A, 0x3038 };
    P d = eglGetPlatformDisplayEXT(0x3202, nullptr, at); I ma = 0, me = 0; if (!eglInitialize(d, &ma, &me)) { printf("eglInitialize: %x\n", eglGetError()); return 1; }
    const I ca[] = { 0x3040, 4, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3033, 1, 0x3038 }; P cfg = nullptr; I nc = 0; eglChooseConfig(d, ca, &cfg, 1, &nc); eglBindAPI(0x30A0); P ctx = nullptr;
    for (I v : { 3, 2 }) { const I xa[] = { 0x3098, v, 0x31B0, 1, 0x3038 }; ctx = eglCreateContext(d, cfg, nullptr, xa); printf("contexto ES%d: %s (%x)\n", v, ctx ? "si" : "no", eglGetError()); if (ctx) break; }
    const I sa[] = { 0x3057, 64, 0x3056, 64, 0x3038 }; P s = eglCreatePbufferSurface(d, cfg, sa); printf("activar: %u (%x)\n", eglMakeCurrent(d, s, s, ctx), eglGetError());
    G(const char *, glGetString, U); G(void, glGetIntegerv, U, I *); G(U, glGetError, void); G(void, glGetInternalformativ, U, U, U, I, I *); G(void, glGenTextures, I, U *); G(void, glBindTexture, U, U); G(void, glTexImage2D, U, I, I, I, I, I, U, U, const void *); G(void, glTexParameteri, U, U, I);
    G(void, glGenFramebuffers, I, U *); G(void, glBindFramebuffer, U, U); G(void, glFramebufferTexture2D, U, U, U, U, I); G(U, glCheckFramebufferStatus, U); G(void, glClearColor, float, float, float, float); G(void, glClear, U); G(void, glReadPixels, I, I, I, I, U, U, void *);
    G(void, glTexStorage2DEXT, U, I, U, I, I); G(void, glEnable, U); G(U, glGetGraphicsResetStatusEXT, void); G(void, glDebugMessageCallbackKHR, P, const void *);
    if (glDebugMessageCallbackKHR) { glEnable(0x92E0); glEnable(0x8242); glDebugMessageCallbackKHR((P)Aviso, nullptr); }
    printf("%s\n%s\n", glGetString(0x1F01), glGetString(0x1F02)); I m = 0; glGetIntegerv(0x8D57, &m); printf("muestras %d, perdida %x, error %x\n", m, glGetGraphicsResetStatusEXT(), glGetError());
    for (U f : { 0x8058u, 0x93A1u, 0x8229u, 0x822Bu, 0x8C43u, 0x881Au, 0x8059u }) { I k = 0, v[8] = {}; glGetInternalformativ(0x8D41, f, 0x9380, 1, &k); if (k > 0) glGetInternalformativ(0x8D41, f, 0x80A9, k > 8 ? 8 : k, v);
        U t, b; glGenTextures(1, &t); glBindTexture(0xDE1, t); glTexStorage2DEXT(0xDE1, 1, f, 64, 64); U e1 = glGetError(); glGenFramebuffers(1, &b); glBindFramebuffer(0x8D40, b); glFramebufferTexture2D(0x8D40, 0x8CE0, 0xDE1, t, 0); U st = glCheckFramebufferStatus(0x8D40);
        glClearColor(1, .5f, 0, 1); glClear(0x4000); unsigned char p[16] = {}; glReadPixels(5, 5, 1, 1, 0x1908, 0x1401, p); printf("formato %x: muestras %d (%d %d), crear %x, marco %x, leer %02x%02x%02x%02x, error %x, perdida %x\n", f, k, v[0], v[1], e1, st, p[0], p[1], p[2], p[3], glGetError(), glGetGraphicsResetStatusEXT()); }
    A dev = 0, d3 = 0; eglQueryDisplayAttribEXT(d, 0x322C, &dev); eglQueryDeviceAttribEXT((P)dev, 0x33A1, &d3); auto *D = (ID3D11Device *)d3; if (!D) { printf("sin dispositivo D3D11\n"); return 1; }
    printf("nivel %X, marcas %x, perdido %08lx\n", D->GetFeatureLevel(), D->GetCreationFlags(), D->GetDeviceRemovedReason());
    // como Edge: una lista de NV12, y cada plano de una de ellas como imagen EGL
    {   G(P, eglCreateImageKHR, P, P, U, P, const I *); G(void, glEGLImageTargetTexture2DOES, U, P); G(U, glCreateShader, U); G(void, glShaderSource, U, I, const char *const *, const I *); G(void, glCompileShader, U); G(void, glGetShaderInfoLog, U, I, I *, char *); G(U, glCreateProgram, void); G(void, glAttachShader, U, U); G(void, glLinkProgram, U);
        G(void, glUseProgram, U); G(I, glGetUniformLocation, U, const char *); G(void, glUniform1i, I, I); G(void, glActiveTexture, U); G(void, glVertexAttribPointer, U, I, U, unsigned char, I, const void *); G(void, glEnableVertexAttribArray, U); G(void, glDrawArrays, U, I, I); G(void, glViewport, I, I, I, I); G(void, glBindAttribLocation, U, U, const char *);
        ID3D11DeviceContext *c0; D->GetImmediateContext(&c0); static unsigned char nv[64 * 96];
        for (int modo = 0; modo < 3; modo++) { UINT capas = modo ? 6 : 1; D3D11_TEXTURE2D_DESC t = { 64, 64, 1, capas, DXGI_FORMAT_NV12, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_SHARED }; if (modo == 2) t.BindFlags |= D3D11_BIND_DECODER;
            ID3D11Texture2D *x = nullptr; HRESULT h = D->CreateTexture2D(&t, nullptr, &x); if (!x) { printf("NV12 x%u: %08lx\n", capas, h); continue; }
            for (UINT i = 0; i < capas; i++) { memset(nv, 40 + 20 * i, 4096); for (int j = 0; j < 2048; j++) nv[4096 + j] = j & 1 ? 200 - 10 * i : 100 + 10 * i; c0->UpdateSubresource(x, i, nullptr, nv, 64, 0); } c0->Flush();
            for (UINT i = 0; i < capas; i += 5) for (U destino : { 0x8D65u, 0xDE1u }) { U im[2]; glGenTextures(2, im); bool ok = true;
                for (int pl = 0; pl < 2; pl++) { const I at2[] = { 0x345D, pl ? 0x8227 : 0x1903, 0x3493, (I)i, 0x3492, pl, 0x3038 }; P e = eglCreateImageKHR(d, nullptr, 0x3484, (P)x, at2); if (!e) { printf("imagen EGL, plano %d: error %x\n", pl, eglGetError()); ok = false; continue; } glActiveTexture(0x84C0 + pl); glBindTexture(destino, im[pl]); glEGLImageTargetTexture2DOES(destino, e); glTexParameteri(destino, 0x2801, 0x2601); glTexParameteri(destino, 0x2800, 0x2601); glTexParameteri(destino, 0x2802, 0x812F); glTexParameteri(destino, 0x2803, 0x812F); }
                if (!ok) continue; const char *v = "attribute vec2 p; varying vec2 u; void main() { u = p * .5 + .5; gl_Position = vec4(p, 0, 1); }"; const char *f = destino == 0x8D65 ? "#extension GL_OES_EGL_image_external : require\nprecision mediump float; uniform samplerExternalOES y, c; varying vec2 u; void main() { gl_FragColor = vec4(texture2D(y, u).r, texture2D(c, u).rg, 1); }" : "precision mediump float; uniform sampler2D y, c; varying vec2 u; void main() { gl_FragColor = vec4(texture2D(y, u).r, texture2D(c, u).rg, 1); }";
                U a1 = glCreateShader(0x8B31), a2 = glCreateShader(0x8B30), pr = glCreateProgram(); glShaderSource(a1, 1, &v, nullptr); glShaderSource(a2, 1, &f, nullptr); glCompileShader(a1); glCompileShader(a2); glAttachShader(pr, a1); glAttachShader(pr, a2); glBindAttribLocation(pr, 0, "p"); glLinkProgram(pr); glUseProgram(pr); glUniform1i(glGetUniformLocation(pr, "y"), 0); glUniform1i(glGetUniformLocation(pr, "c"), 1);
                U rt, fb; glActiveTexture(0x84C2); glGenTextures(1, &rt); glBindTexture(0xDE1, rt); glTexStorage2DEXT(0xDE1, 1, 0x8058, 16, 16); glGenFramebuffers(1, &fb); glBindFramebuffer(0x8D40, fb); glFramebufferTexture2D(0x8D40, 0x8CE0, 0xDE1, rt, 0); glViewport(0, 0, 16, 16);
                static const float q[] = { -1, -1, 3, -1, -1, 3 }; glVertexAttribPointer(0, 2, 0x1406, 0, 0, q); glEnableVertexAttribArray(0); glDrawArrays(4, 0, 3); unsigned char o[4] = {}; glReadPixels(8, 8, 1, 1, 0x1908, 0x1401, o); int m0 = 40 + 20 * i, m1 = 100 + 10 * i, m2 = 200 - 10 * i;
                printf("leer NV12 como Edge (modo %d, capa %u, %s): %d %d %d, tenia que ser %d %d %d: %s, error %x\n", modo, i, destino == 0xDE1 ? "2D" : "externa", o[0], o[1], o[2], m0, m1, m2, abs(o[0] - m0) < 2 && abs(o[1] - m1) < 2 && abs(o[2] - m2) < 2 ? "BIEN" : "MAL", glGetError()); } } }
    ID3D11VideoDevice1 *V = nullptr; printf("ID3D11VideoDevice1: %08lx\n", D->QueryInterface(__uuidof(ID3D11VideoDevice1), (void **)&V)); if (!V) return 0;
    ID3D11DeviceContext *C; D->GetImmediateContext(&C); ID3D11VideoContext1 *VC = nullptr; printf("ID3D11VideoContext1: %08lx, codecs %u\n", C->QueryInterface(__uuidof(ID3D11VideoContext1), (void **)&VC), V->GetVideoDecoderProfileCount());
    for (UINT i = 0; i < V->GetVideoDecoderProfileCount(); i++) { GUID g = {}; V->GetVideoDecoderProfile(i, &g); BOOL si = 0; HRESULT h = V->CheckVideoDecoderFormat(&g, DXGI_FORMAT_NV12, &si); D3D11_VIDEO_DECODER_DESC q = { g, 1920, 1088, DXGI_FORMAT_NV12 }; UINT k = 0; HRESULT h2 = V->GetVideoDecoderConfigCount(&q, &k); D3D11_VIDEO_DECODER_CONFIG cf = {}; HRESULT h3 = k ? V->GetVideoDecoderConfig(&q, 0, &cf) : E_FAIL;
        ID3D11VideoDecoder *vd = nullptr; HRESULT h4 = V->CreateVideoDecoder(&q, &cf, &vd); printf("codec %08lx: NV12 %d (%08lx), ajustes %u (%08lx %08lx) crudo %u, crear %08lx\n", g.Data1, si, h, k, h2, h3, cf.ConfigBitstreamRaw, h4);
        for (int marcas : { 2, 0, 0x802 }) for (UINT capas : { 1u, 12u }) { D3D11_TEXTURE2D_DESC t = { 1920, 1088, 1, capas, DXGI_FORMAT_NV12, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_DECODER | D3D11_BIND_SHADER_RESOURCE, 0, (UINT)marcas }; ID3D11Texture2D *x = nullptr; HRESULT h5 = D->CreateTexture2D(&t, nullptr, &x), h6 = E_FAIL, h7 = E_FAIL, h8 = E_FAIL;
            if (x) { D3D11_VIDEO_DECODER_OUTPUT_VIEW_DESC o = { g, D3D11_VDOV_DIMENSION_TEXTURE2D, { capas - 1 } }; ID3D11VideoDecoderOutputView *ov = nullptr; h6 = V->CreateVideoDecoderOutputView(x, &o, &ov); D3D11_SHADER_RESOURCE_VIEW_DESC w = {}; w.Format = DXGI_FORMAT_R8_UNORM; w.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY; w.Texture2DArray = { 0, 1, capas - 1, 1 }; ID3D11ShaderResourceView *sv = nullptr; h7 = D->CreateShaderResourceView(x, &w, &sv); w.Format = DXGI_FORMAT_R8G8_UNORM; h8 = D->CreateShaderResourceView(x, &w, &sv); }
            printf("  imagen marcas %x, capas %u: %08lx, salida %08lx, planos %08lx %08lx\n", marcas, capas, h5, h6, h7, h8); } }
    printf("perdido al final %08lx\n", D->GetDeviceRemovedReason()); return 0;
}
