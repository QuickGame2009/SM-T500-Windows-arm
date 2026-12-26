/*
 * T500Cubo - cubos girando con OpenGL, para probar la GPU.  Con el opengl32.dll de nuestro Mesa al lado, los dibuja la Adreno 610.
 * T500Cubo [N]      N: cuantos cubos (1 a 400, por defecto 3)
 * T500Cubo N /prueba archivo.txt      dibuja 300 veces, apunta la velocidad, guarda la ultima imagen en archivo.bmp y sale
 * T500Cubo N /suave ...      como Half-Life: 4 muestras por punto en una imagen aparte, juntarlas, y glFinish en cada fotograma
 * T500Cubo N /viejo ...      dibuja como los juegos de los 90: glBegin y cada punto por separado, matrices, glEnable y glDisable todo el rato
 * T500Cubo N /meneo ...      ademas cambia de tamano, se minimiza y hace y deshace otros contextos mientras dibuja
 * Teclas: + y -, mas o menos cubos; F11, pantalla completa; Esc, salir.
 */
#include <windows.h>
#include <GL/gl.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FUNCS \
    F(GLuint, glCreateShader, (GLenum)) F(void, glShaderSource, (GLuint, GLsizei, const char **, const GLint *)) F(void, glCompileShader, (GLuint)) \
    F(void, glGetShaderiv, (GLuint, GLenum, GLint *)) F(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *)) F(GLuint, glCreateProgram, (void)) \
    F(void, glAttachShader, (GLuint, GLuint)) F(void, glBindAttribLocation, (GLuint, GLuint, const char *)) F(void, glLinkProgram, (GLuint)) F(void, glUseProgram, (GLuint)) \
    F(GLint, glGetUniformLocation, (GLuint, const char *)) F(void, glUniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *)) F(void, glUniform3f, (GLint, GLfloat, GLfloat, GLfloat)) \
    F(void, glGenBuffers, (GLsizei, GLuint *)) F(void, glBindBuffer, (GLenum, GLuint)) F(void, glBufferData, (GLenum, ptrdiff_t, const void *, GLenum)) \
    F(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) F(void, glEnableVertexAttribArray, (GLuint))
#define F(r, n, a) static r (APIENTRY *n##_) a;
FUNCS
#undef F
static int g_N = 3, g_W, g_H, g_Fin; static WINDOWPLACEMENT g_Pl;

static void Aviso(const char *t) { fprintf(stderr, "%s\n", t); MessageBoxA(NULL, t, "T500Cubo", MB_ICONERROR); exit(1); }
static void Mul(float *r, const float *a, const float *b) { float t[16]; for (int c = 0; c < 4; c++) for (int f = 0; f < 4; f++) { t[c * 4 + f] = 0; for (int k = 0; k < 4; k++) t[c * 4 + f] += a[k * 4 + f] * b[c * 4 + k]; } memcpy(r, t, 64); }
static double Hora(void) { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return (double)c.QuadPart / f.QuadPart; }

static LRESULT CALLBACK Ventana(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_SIZE: g_W = LOWORD(l); g_H = HIWORD(l); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_DESTROY: g_Fin = 1; PostQuitMessage(0); return 0;
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) DestroyWindow(h);
        if ((w == VK_ADD || w == VK_OEM_PLUS) && g_N < 400) g_N = g_N < 10 ? g_N + 1 : min(400, g_N * 3 / 2);
        if ((w == VK_SUBTRACT || w == VK_OEM_MINUS) && g_N > 1) g_N = g_N <= 10 ? g_N - 1 : g_N * 2 / 3;
        if (w == VK_F11) {
            const LONG_PTR s = GetWindowLongPtrA(h, GWL_STYLE);
            if (s & WS_OVERLAPPEDWINDOW) { MONITORINFO i = { sizeof(i) }; GetWindowPlacement(h, &g_Pl); GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTOPRIMARY), &i); SetWindowLongPtrA(h, GWL_STYLE, s & ~WS_OVERLAPPEDWINDOW); SetWindowPos(h, HWND_TOP, i.rcMonitor.left, i.rcMonitor.top, i.rcMonitor.right - i.rcMonitor.left, i.rcMonitor.bottom - i.rcMonitor.top, SWP_FRAMECHANGED); }
            else { SetWindowLongPtrA(h, GWL_STYLE, s | WS_OVERLAPPEDWINDOW); SetWindowPlacement(h, &g_Pl); SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED); }
        }
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static GLuint Programa(const char *v, const char *f)
{
    const char *s[2] = { v, f }; GLuint p = glCreateProgram_(); GLint ok; char log[900];
    for (int i = 0; i < 2; i++) {
        GLuint o = glCreateShader_(i ? 0x8B30 : 0x8B31);
        glShaderSource_(o, 1, &s[i], NULL); glCompileShader_(o); glGetShaderiv_(o, 0x8B81, &ok);
        if (!ok) { glGetShaderInfoLog_(o, sizeof(log), NULL, log); Aviso(log); }
        glAttachShader_(p, o);
    }
    glBindAttribLocation_(p, 0, "pos"); glBindAttribLocation_(p, 1, "nor"); glBindAttribLocation_(p, 2, "uv");
    glLinkProgram_(p); glUseProgram_(p);
    return p;
}

static void Bmp(const char *n)
{
    const int w = g_W, h = g_H; const DWORD t = w * h * 4; BITMAPFILEHEADER a = { 0x4D42, 54 + t, 0, 0, 54 }; BITMAPINFOHEADER b = { 40, w, h, 1, 32 };
    unsigned char *p = malloc(t); FILE *f = fopen(n, "wb");
    if (!p || !f) return;
    glReadPixels(0, 0, w, h, 0x80E1, GL_UNSIGNED_BYTE, p);
    fwrite(&a, 14, 1, f); fwrite(&b, 40, 1, f); fwrite(p, 1, t, f); fclose(f); free(p);
}

/* /viejo: lo mismo sin sombreadores ni buffers */
static void (APIENTRY *g_Mt)(GLenum, GLfloat, GLfloat);
static void Viejo(const float *P, const float *T, const float *r, int i)
{
    static const float q[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    float m[16];
    glMatrixMode(GL_PROJECTION); glLoadMatrixf(P); glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadMatrixf(T); glMultMatrixf(r);
    for (int f = 0; f < 6; f++) {
        const float s = f & 1 ? -1.f : 1.f; const int e = f / 2; float n[3] = { 0 };
        n[e] = s;
        { const float *k = r; const float ny = k[1] * n[0] + k[5] * n[1] + k[9] * n[2], nx = k[0] * n[0] + k[4] * n[1] + k[8] * n[2], nz = k[2] * n[0] + k[6] * n[1] + k[10] * n[2]; float l = (nx * .4f + ny * .7f + nz * .6f) / 1.005f; l = .25f + .75f * (l > 0 ? l : 0);
          glColor4f((i % 3 == 1 ? .6f : 1.f) * l, (i % 3 == 2 ? .7f : 1.f) * l, (i % 2 ? 1.f : .8f) * l, 1); }
        if (f & 1) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
        glEnable(GL_TEXTURE_2D); glShadeModel(f & 1 ? GL_SMOOTH : GL_FLAT); glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glBegin(f % 3 ? GL_TRIANGLES : GL_TRIANGLE_FAN);
        for (int k = 0; k < 6; k++) {
            float a[3]; if (!(f % 3) && (k == 3 || k == 4)) continue;
            a[e] = s; a[(e + 1) % 3] = q[k][0] * s; a[(e + 2) % 3] = q[k][1];
            if (g_Mt && (k & 1)) g_Mt(0x84C0, q[k][0] * .5f + .5f, q[k][1] * .5f + .5f); else glTexCoord2f(q[k][0] * .5f + .5f, q[k][1] * .5f + .5f);
            if (k & 1) glVertex3fv(a); else glVertex3f(a[0], a[1], a[2]);
        }
        glEnd();
    }
    if (i % 16 == 0) glGetFloatv(GL_MODELVIEW_MATRIX, m);
    glPopMatrix(); glDisable(GL_CULL_FACE);
}
/* /suave */
static GLuint g_Fbo, g_Rb[2]; static GLint g_Mu; static double g_Finish;
#define FBO(X) X(void, glGenFramebuffers, (GLsizei, GLuint *)) X(void, glGenRenderbuffers, (GLsizei, GLuint *)) X(void, glBindFramebuffer, (GLenum, GLuint)) X(void, glBindRenderbuffer, (GLenum, GLuint)) \
    X(void, glRenderbufferStorageMultisample, (GLenum, GLsizei, GLenum, GLsizei, GLsizei)) X(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) X(GLenum, glCheckFramebufferStatus, (GLenum)) \
    X(void, glBlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) X(void, glGetRenderbufferParameteriv, (GLenum, GLenum, GLint *))
#define X(r, n, a) static r (APIENTRY *n##_) a;
FBO(X)
#undef X
static void Suave(void)
{
    static int w, h;
    if (!g_Fbo) {
#define X(r, n, a) if ((n##_ = (void *)wglGetProcAddress(#n)) == NULL) Aviso("falta " #n);
        FBO(X)
#undef X
        glGenFramebuffers_(1, &g_Fbo); glGenRenderbuffers_(2, g_Rb);
    }
    glBindFramebuffer_(0x8D40, g_Fbo);
    if (w == g_W && h == g_H) return;
    w = g_W; h = g_H;
    for (int i = 0; i < 2; i++) { glBindRenderbuffer_(0x8D41, g_Rb[i]); glRenderbufferStorageMultisample_(0x8D41, 4, i ? 0x88F0 : 0x8058, w, h); glFramebufferRenderbuffer_(0x8D40, i ? 0x821A : 0x8CE0, 0x8D41, g_Rb[i]); }
    glGetRenderbufferParameteriv_(0x8D41, 0x8CAB, &g_Mu);
    if (glCheckFramebufferStatus_(0x8D40) != 0x8CD5) Aviso("la imagen de 4 muestras no esta completa");
    glEnable(0x809D);
}
static void Junta(void)
{
    glBindFramebuffer_(0x8CA8, g_Fbo); glBindFramebuffer_(0x8CA9, 0);
    glBlitFramebuffer_(0, 0, g_W, g_H, 0, 0, g_W, g_H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer_(0x8D40, 0);
}

static LONG WINAPI Revienta(EXCEPTION_POINTERS *x)
{
    void *v[40]; const CONTEXT *c = x->ContextRecord; int n = 0;
    fprintf(stderr, "REVIENTA %08lX, dato %p, hilo %lu:", x->ExceptionRecord->ExceptionCode, (void *)x->ExceptionRecord->ExceptionInformation[1], GetCurrentThreadId());
    v[n++] = x->ExceptionRecord->ExceptionAddress;
#if defined(__x86_64__)
    { const ULONG_PTR *p = (const ULONG_PTR *)c->Rsp; for (int i = 0; i < 400 && n < 40 && (ULONG_PTR)(p + i) < (ULONG_PTR)((NT_TIB *)NtCurrentTeb())->StackBase; i++) { MEMORY_BASIC_INFORMATION m; if (VirtualQuery((void *)p[i], &m, sizeof(m)) && m.State == MEM_COMMIT && (m.Protect & 0xF0) && m.Type == MEM_IMAGE) v[n++] = (void *)p[i]; } }
#endif
    (void)c;
    for (int i = 0; i < n; i++) { HMODULE m = NULL; char r[MAX_PATH] = "?"; if (GetModuleHandleExA(6, v[i], &m) && m) GetModuleFileNameA(m, r, sizeof(r)); { const char *b = strrchr(r, '\\'); fprintf(stderr, " %s+%llX", b ? b + 1 : r, (unsigned long long)((ULONG_PTR)v[i] - (ULONG_PTR)m)); } }
    fprintf(stderr, "\n"); fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}
int WINAPI WinMain(HINSTANCE inst, HINSTANCE x, LPSTR cmd, int ver)
{
    WNDCLASSA c = { CS_OWNDC, Ventana, 0, 0, inst, NULL, LoadCursor(NULL, IDC_ARROW), NULL, NULL, "T500Cubo" };
    PIXELFORMATDESCRIPTOR pf = { sizeof(pf), 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32 };
    char prueba[MAX_PATH] = "", titulo[200], *t; HWND h; HDC dc; HGLRC gl; MSG m; GLuint p, b, tx; GLint um, ur, uc; static float v[36 * 8]; int k = 0, fotos = 0, total = 0; double ini, t0, tarda = 0;
    static const float q[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    static unsigned char px[64][64][4];
    if (atoi(cmd) > 0) g_N = min(400, atoi(cmd));
    if ((t = strstr(cmd, "/prueba")) != NULL) sscanf(t + 7, " %259s", prueba);
    const int meneo = strstr(cmd, "/meneo") != NULL, viejo = meneo || strstr(cmd, "/viejo") != NULL;
    const int suave = strstr(cmd, "/suave") != NULL;
    SetUnhandledExceptionFilter(Revienta);
    RegisterClassA(&c);
    h = CreateWindowA("T500Cubo", "T500Cubo", WS_OVERLAPPEDWINDOW, 80, 60, 960, 700, NULL, NULL, inst, NULL);
    dc = GetDC(h);
    pf.cDepthBits = 24;
    if (!SetPixelFormat(dc, ChoosePixelFormat(dc, &pf), &pf)) Aviso("OpenGL no da un formato de imagen.");
    gl = wglCreateContext(dc);
    if (!gl || !wglMakeCurrent(dc, gl)) Aviso("OpenGL no se puede encender.");
#define F(r, n, a) if ((n##_ = (void *)wglGetProcAddress(#n)) == NULL) Aviso("Este OpenGL es demasiado antiguo: falta " #n ".\nTiene que estar al lado el opengl32.dll de la GPU.");
    FUNCS
#undef F
    { BOOL (WINAPI *sw)(int) = (void *)wglGetProcAddress("wglSwapIntervalEXT"); if (sw) sw(0); }
    ShowWindow(h, SW_SHOW);

    for (int f = 0; f < 6; f++) for (int i = 0; i < 6; i++) {
        float s = f & 1 ? -1.f : 1.f, a[3], n[3] = { 0 }; int e = f / 2;
        a[e] = s; n[e] = s; a[(e + 1) % 3] = q[i][0] * s; a[(e + 2) % 3] = q[i][1];
        for (int j = 0; j < 3; j++) v[k++] = a[j];
        for (int j = 0; j < 3; j++) v[k++] = n[j];
        v[k++] = q[i][0] * .5f + .5f; v[k++] = q[i][1] * .5f + .5f;
    }
    for (int y = 0; y < 64; y++) for (int i = 0; i < 64; i++) { int o = ((i >> 3) ^ (y >> 3)) & 1; px[y][i][0] = o ? 255 : 30; px[y][i][1] = (unsigned char)(o ? 200 : 110 + y); px[y][i][2] = o ? 60 : 200; px[y][i][3] = 255; }
    glGenTextures(1, &tx); glBindTexture(GL_TEXTURE_2D, tx); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenBuffers_(1, &b); glBindBuffer_(0x8892, b); glBufferData_(0x8892, sizeof(v), v, 0x88E4);
    p = Programa("attribute vec3 pos, nor; attribute vec2 uv; uniform mat4 m, r; varying vec3 n; varying vec2 t; void main() { n = (r * vec4(nor, 0.)).xyz; t = uv; gl_Position = m * vec4(pos, 1.); }",
        "varying vec3 n; varying vec2 t; uniform sampler2D s; uniform vec3 c; void main() { float l = .25 + .75 * max(dot(normalize(n), normalize(vec3(.4, .7, .6))), 0.); gl_FragColor = vec4(texture2D(s, t).rgb * c * l, 1.); }");
    um = glGetUniformLocation_(p, "m"); ur = glGetUniformLocation_(p, "r"); uc = glGetUniformLocation_(p, "c");
    glVertexAttribPointer_(0, 3, GL_FLOAT, 0, 32, 0); glVertexAttribPointer_(1, 3, GL_FLOAT, 0, 32, (void *)12); glVertexAttribPointer_(2, 2, GL_FLOAT, 0, 32, (void *)24);
    for (int i = 0; i < 3; i++) glEnableVertexAttribArray_(i);
    glEnable(GL_DEPTH_TEST); glClearColor(.125f, .125f, .1875f, 1);

    if (viejo) { glUseProgram_(0); for (int i = 0; i < 3; i++) ((void (APIENTRY *)(GLuint))wglGetProcAddress("glDisableVertexAttribArray"))(i); glBindBuffer_(0x8892, 0); g_Mt = (void *)wglGetProcAddress("glMultiTexCoord2fARB"); }
    ini = t0 = Hora();
    while (!g_Fin) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        if (g_Fin) break;
        if (meneo && total < 290) {
            if (total % 7 == 3) SetWindowPos(h, NULL, 80, 60, 500 + total * 37 % 500, 400 + total * 53 % 300, SWP_NOZORDER);
            if (total % 50 == 20) { ShowWindow(h, SW_MINIMIZE); ShowWindow(h, SW_RESTORE); }
            if (total % 30 == 11) { HGLRC g2 = wglCreateContext(dc); wglShareLists(gl, g2); wglMakeCurrent(dc, g2); glClear(GL_COLOR_BUFFER_BIT); if (total & 1) glFinish(); wglMakeCurrent(dc, gl); wglDeleteContext(g2); }
        } else if (meneo && total == 290) SetWindowPos(h, NULL, 80, 60, 960, 700, SWP_NOZORDER);
        if (!g_W || !g_H) { Sleep(5); if (!meneo) continue; ShowWindow(h, SW_RESTORE); if (!g_W || !g_H) continue; }
        const double a0 = Hora(), s = prueba[0] ? total / 60. : a0 - ini;
        const int lado = (int)ceil(sqrt(g_N));
        const float zn = 1, zf = 60, as = (float)g_H / g_W, dist = lado * 2.6f + 2;
        const float P[16] = { 2 * as, 0, 0, 0, 0, 2, 0, 0, 0, 0, -(zf + zn) / (zf - zn), -1, 0, 0, -2 * zf * zn / (zf - zn), 0 };
        if (suave) Suave();
        glViewport(0, 0, g_W, g_H);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        for (int i = 0; i < g_N; i++) {
            const float A = (float)(s * (1 + i % 5 * .2) + i), B = (float)(s * .7 + i * .6), ca = cosf(A), sa = sinf(A), cb = cosf(B), sb = sinf(B);
            const float ry[16] = { ca, 0, -sa, 0, 0, 1, 0, 0, sa, 0, ca, 0, 0, 0, 0, 1 }, rx[16] = { 1, 0, 0, 0, 0, cb, sb, 0, 0, -sb, cb, 0, 0, 0, 0, 1 };
            float r[16], o[16], T[16] = { .8f, 0, 0, 0, 0, .8f, 0, 0, 0, 0, .8f, 0, (i % lado - (lado - 1) * .5f) * 2.7f, ((lado - 1) * .5f - i / lado) * 2.7f, -dist, 1 };
            Mul(r, rx, ry);
            if (viejo) { Viejo(P, T, r, i); continue; }
            Mul(o, T, r); Mul(o, P, o);
            glUniformMatrix4fv_(um, 1, 0, o); glUniformMatrix4fv_(ur, 1, 0, r); glUniform3f_(uc, i % 3 == 1 ? .6f : 1.f, i % 3 == 2 ? .7f : 1.f, i % 2 ? 1.f : .8f);
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
        if (suave) Junta();
        if (prueba[0] && total == 299) { char n[MAX_PATH + 8]; snprintf(n, sizeof(n), "%s.bmp", prueba); Bmp(n); }
        SwapBuffers(dc);
        if (suave) { const double f0 = Hora(); glFinish(); g_Finish += Hora() - f0; }
        tarda += Hora() - a0; fotos++; total++;
        if (a0 - t0 >= 1 && !prueba[0]) {
            snprintf(titulo, sizeof(titulo), "%s - %d cubos - %.0f imagenes por segundo (%.1f ms) - %dx%d", glGetString(GL_RENDERER), g_N, fotos / (a0 - t0), tarda * 1000 / fotos, g_W, g_H);
            SetWindowTextA(h, titulo); fotos = 0; tarda = 0; t0 = a0;
        }
        if (prueba[0] && total == 300) {
            FILE *f = fopen(prueba, "a");
            if (f) { fprintf(f, "%s | OpenGL %s | %d cubos, %dx%d: %.1f imagenes por segundo, error %x\n", glGetString(GL_RENDERER), glGetString(GL_VERSION), g_N, g_W, g_H, 300 / (Hora() - ini), glGetError()); if (suave) fprintf(f, "  /suave: dice %d muestras; glFinish %.2f ms cada vez\n", g_Mu, g_Finish * 1000 / 300); fclose(f); }
            break;
        }
    }
    wglMakeCurrent(NULL, NULL); wglDeleteContext(gl);
    return 0;
}
