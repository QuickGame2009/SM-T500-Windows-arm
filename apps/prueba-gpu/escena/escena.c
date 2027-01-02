/* escena.c - dibuja con OpenGL ES 2 lo que luego ejecutara la GPU de la tablet.  escena triangulo|cubo */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define W 512
#define H 512
static GLuint prog(const char *v, const char *f)
{
    const char *s[2] = { v, f }; GLuint p = glCreateProgram(); GLint ok; char log[999];
    for (int i = 0; i < 2; i++) { GLuint o = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER); glShaderSource(o, 1, &s[i], 0); glCompileShader(o); glGetShaderiv(o, GL_COMPILE_STATUS, &ok); if (!ok) { glGetShaderInfoLog(o, 999, 0, log); puts(log); exit(1); } glAttachShader(p, o); }
    glBindAttribLocation(p, 0, "pos"); glBindAttribLocation(p, 1, "col"); glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { puts("no enlaza"); exit(1); }
    glUseProgram(p); return p;
}
static void mul(float *r, const float *a, const float *b) { float t[16]; for (int c = 0; c < 4; c++) for (int f = 0; f < 4; f++) { t[c*4+f] = 0; for (int k = 0; k < 4; k++) t[c*4+f] += a[k*4+f] * b[c*4+k]; } memcpy(r, t, 64); }
int main(int n, char **a)
{
    PFNEGLGETPLATFORMDISPLAYEXTPROC gp = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0); EGLint x; EGLConfig c;
    static const EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE }, cc[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    GLuint fb, t, z, tex;
    if (!eglInitialize(d, 0, 0)) { puts("sin EGL"); return 1; }
    eglBindAPI(EGL_OPENGL_ES_API); eglChooseConfig(d, ca, &c, 1, &x);
    eglMakeCurrent(d, 0, 0, eglCreateContext(d, c, 0, cc));
    printf("%s\n", glGetString(GL_RENDERER));
    glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
    glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    const int cubo = !strcmp(a[1], "cubo");
    if (cubo) { glGenRenderbuffers(1, &z); glBindRenderbuffer(GL_RENDERBUFFER, z); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, W, H); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, z); }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { puts("fb"); return 1; }
    glViewport(0, 0, W, H); glClearColor(0.125f, 0.125f, 0.1875f, 1);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
    if (!cubo) {
        static const float v[] = { 0, .8f, 1, 0, 0,  -.8f, -.7f, 0, 1, 0,  .8f, -.7f, 0, 0, 1 };
        GLuint b; glGenBuffers(1, &b); glBindBuffer(GL_ARRAY_BUFFER, b); glBufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STATIC_DRAW);
        prog("attribute vec2 pos; attribute vec3 col; varying vec3 c; void main(){ c=col; gl_Position=vec4(pos,0.,1.); }", "precision mediump float; varying vec3 c; void main(){ gl_FragColor=vec4(c,1.); }");
        glVertexAttribPointer(0, 2, GL_FLOAT, 0, 20, 0); glVertexAttribPointer(1, 3, GL_FLOAT, 0, 20, (void *)8);
        glClear(GL_COLOR_BUFFER_BIT); glDrawArrays(GL_TRIANGLES, 0, 3);
    } else {
        /* 6 caras: posicion, normal, uv; con textura de cuadros, luz y profundidad */
        static float v[36 * 8]; int k = 0; static const float q[6][2] = { {-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1} };
        for (int f = 0; f < 6; f++) for (int i = 0; i < 6; i++) { float s = f & 1 ? -1 : 1, p[3], nn[3] = { 0 }; int e = f / 2; p[e] = s; nn[e] = s; p[(e+1)%3] = q[i][0] * s; p[(e+2)%3] = q[i][1]; for (int j = 0; j < 3; j++) v[k++] = p[j]; for (int j = 0; j < 3; j++) v[k++] = nn[j]; v[k++] = q[i][0] * .5f + .5f; v[k++] = q[i][1] * .5f + .5f; }
        static unsigned char px[64][64][4]; for (int y = 0; y < 64; y++) for (int i = 0; i < 64; i++) { int o = ((i >> 3) ^ (y >> 3)) & 1; px[y][i][0] = o ? 255 : 30; px[y][i][1] = o ? 200 : 110 + y; px[y][i][2] = o ? 60 : 200; px[y][i][3] = 255; }
        glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        GLuint b, p; glGenBuffers(1, &b); glBindBuffer(GL_ARRAY_BUFFER, b); glBufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STATIC_DRAW);
        p = glCreateProgram(); (void)p;
        p = prog("attribute vec3 pos; attribute vec3 col; attribute vec2 uv; uniform mat4 m, r; varying vec3 nor; varying vec2 t; void main(){ nor=(r*vec4(col,0.)).xyz; t=uv; gl_Position=m*vec4(pos,1.); }",
                 "precision mediump float; varying vec3 nor; varying vec2 t; uniform sampler2D s; void main(){ vec3 n=normalize(nor); float l=.25+.75*max(dot(n,normalize(vec3(.4,.7,.6))),0.); gl_FragColor=vec4(texture2D(s,t).rgb*l,1.); }");
        GLint uv = glGetAttribLocation(p, "uv"); glEnableVertexAttribArray(uv);
        glVertexAttribPointer(0, 3, GL_FLOAT, 0, 32, 0); glVertexAttribPointer(1, 3, GL_FLOAT, 0, 32, (void *)12); glVertexAttribPointer(uv, 2, GL_FLOAT, 0, 32, (void *)24);
        glEnable(GL_DEPTH_TEST); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        for (int i = 0; i < 3; i++) {
            float A = .6f + i * .7f, B = .5f + i * .4f, ca2 = cosf(A), sa = sinf(A), cb = cosf(B), sb = sinf(B), e = i ? .45f : 1;
            float ry[16] = { ca2,0,-sa,0, 0,1,0,0, sa,0,ca2,0, 0,0,0,1 }, rx[16] = { 1,0,0,0, 0,cb,sb,0, 0,-sb,cb,0, 0,0,0,1 }, r[16], m[16], es[16] = { e,0,0,0, 0,e,0,0, 0,0,e,0, i == 1 ? -1.6f : i == 2 ? 1.5f : 0, i == 1 ? 1.4f : i == 2 ? -1.3f : 0, i ? 1.2f : 0, 1 };
            float zn = 1, zf = 20, P[16] = { 2,0,0,0, 0,2,0,0, 0,0,-(zf+zn)/(zf-zn),-1, 0,0,-2*zf*zn/(zf-zn),0 }, V[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,-6,1 };
            mul(r, rx, ry); mul(m, es, r); mul(m, V, m); mul(m, P, m);
            glUniformMatrix4fv(glGetUniformLocation(p, "m"), 1, 0, m); glUniformMatrix4fv(glGetUniformLocation(p, "r"), 1, 0, r);
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }
    glFinish(); printf("error GL %x\n", glGetError());
    unsigned char *o = malloc(W * H * 4); glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, o);
    if (n > 2) { FILE *f = fopen(a[2], "wb"); fwrite(o, 4, W * H, f); fclose(f); }
    return 0;
}
