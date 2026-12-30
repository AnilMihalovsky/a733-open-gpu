/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* itme_sinav.c: parca programinin UBO okumalari PDS ile yazmaca tasiniyor (pco_nir_push_ubos). Her durumda beklenen renk islemcide hesaplanir.
 * gcc -O2 itme_sinav.c -o itme_sinav -lEGL -lGLESv2 ; ./itme_sinav [tur] [robust]: kisa tampon satirlari yalniz robust iken hata sayilir */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define B 256
#define ND 256 /* tampondaki vec4 */
static int yanlis, toplam;
static GLuint sh(GLenum t, const char *k) { GLuint s = glCreateShader(t); GLint ok; char l[2000]; glShaderSource(s, 1, &k, 0); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { glGetShaderInfoLog(s, 2000, 0, l); puts(l); exit(1); } return s; }
static GLuint pr(const char *v, const char *f) { GLuint p = glCreateProgram(); GLint ok; if (v) { glAttachShader(p, sh(GL_VERTEX_SHADER, v)); glAttachShader(p, sh(GL_FRAGMENT_SHADER, f)); } else glAttachShader(p, sh(GL_COMPUTE_SHADER, f)); glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { puts("baglanamadi"); exit(1); } return p; }
static unsigned char px[B * B * 4];
static void bak(const char *ad, int x0, int y0, int g, int yuk, const float *b)
{
   glReadPixels(x0, y0, g, yuk, GL_RGBA, GL_UNSIGNED_BYTE, px); toplam++;
   for (int i = 0; i < g * yuk; i++) for (int c = 0; c < 4; c++) { float v = b[c] < 0 ? 0 : b[c] > 1 ? 1 : b[c]; int d = px[i * 4 + c] - (int)(v * 255.f + .5f); if (d > 1 || d < -1) { yanlis++; printf("YANLIS %s: piksel %d kanal %d: %d, beklenen %.1f\n", ad, i, c, px[i * 4 + c], v * 255); return; } }
}
#define VS "#version 310 es\nvoid main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(p*2.-1.,0.,1.);}"
#define FS(d, g) "#version 310 es\nprecision highp float;\n" d "layout(location=0) out vec4 o;void main(){" g "}"
int main(int argc, char **argv)
{
   int tur = argc > 1 ? atoi(argv[1]) : 40;
   PFNEGLGETPLATFORMDISPLAYEXTPROC gp = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT");
   EGLDisplay d = gp ? gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0) : eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(d, 0, 0); eglBindAPI(EGL_OPENGL_ES_API);
   EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE }, n; EGLConfig c; eglChooseConfig(d, ca, &c, 1, &n);
   EGLint xa[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_CONTEXT_OPENGL_ROBUST_ACCESS_EXT, argc > 2, EGL_NONE }; EGLContext x = eglCreateContext(d, c, 0, xa); eglMakeCurrent(d, 0, 0, x); printf("%s\n", glGetString(GL_RENDERER));
   GLuint t, f, va; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, B, B); glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); glGenVertexArrays(1, &va); glBindVertexArray(va); glViewport(0, 0, B, B); glEnable(GL_SCISSOR_TEST);
#define BL "layout(std140,binding=0) uniform U{vec4 a[256];};layout(std140,binding=1) uniform V{vec4 b[256];};layout(std140,binding=2) uniform W{vec4 e[256];};"
   GLuint yakin = pr(VS, FS(BL, "o=a[0]*.5+a[1]*.25+a[3]*.25;")), uzak = pr(VS, FS(BL, "o=a[0]*.25+a[40]*.25+a[90]*.25+a[200]*.25;")), uc = pr(VS, FS(BL, "o=a[2]*.25+b[5]*.25+e[7]*.25+vec4(a[9].w,b[60].zy,e[255].x)*.25;")),
          kayan = pr(VS, FS(BL "uniform int k;", "o=a[k]*.5+a[1]*.5;")), dallar = pr(VS, FS(BL, "if(a[4].x>.5)o=b[4];else o=vec4(b[9].x,a[5].yz,1.);")), atan = pr(VS, FS(BL, "if(a[1].x>.5&&(int(gl_FragCoord.x)&1)==0)discard;o=a[0];")),
          hesap = pr(0, "#version 310 es\nlayout(local_size_x=64) in;layout(std430,binding=0) buffer S{vec4 s[];};uniform float m;void main(){uint i=gl_GlobalInvocationID.x;s[i]=vec4(fract(float(i)*m),fract(float(i)*m*3.),fract(float(i)*m*7.),1.);}");
   static float u[3][ND][4]; GLuint ub[3]; glGenBuffers(3, ub);
   GLint al; glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &al);
   srand(1); float e[4];
#define DOLDUR(j) for (int i = 0; i < ND; i++) for (int k = 0; k < 4; k++) u[j][i][k] = (rand() & 1023) / 1023.f
#define CIZ(p) glUseProgram(p); glDrawArrays(GL_TRIANGLES, 0, 3)
   for (int j = 0; j < 3; j++) { DOLDUR(j); glBindBuffer(GL_UNIFORM_BUFFER, ub[j]); glBufferData(GL_UNIFORM_BUFFER, sizeof u[0], u[j], GL_DYNAMIC_DRAW); glBindBufferBase(GL_UNIFORM_BUFFER, j, ub[j]); }
   for (int r = 0; r < tur; r++) {
      glScissor(0, 0, B, B);
      for (int j = 0; j < 3; j++) { DOLDUR(j); glBindBuffer(GL_UNIFORM_BUFFER, ub[j]); glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof u[0], u[j]); glBindBufferBase(GL_UNIFORM_BUFFER, j, ub[j]); }
      CIZ(yakin); for (int k = 0; k < 4; k++) e[k] = u[0][0][k] * .5f + u[0][1][k] * .25f + u[0][3][k] * .25f; bak("yakin", 0, 0, B, B, e);
      CIZ(uzak); for (int k = 0; k < 4; k++) e[k] = (u[0][0][k] + u[0][40][k] + u[0][90][k] + u[0][200][k]) * .25f; bak("uzak", 0, 0, B, B, e);
      CIZ(uc); { float q[4] = { u[0][9][3], u[1][60][2], u[1][60][1], u[2][255][0] }; for (int k = 0; k < 4; k++) e[k] = (u[0][2][k] + u[1][5][k] + u[2][7][k] + q[k]) * .25f; } bak("uc tampon", 0, 0, B, B, e);
      int k0 = rand() % ND; glUseProgram(kayan); glUniform1i(glGetUniformLocation(kayan, "k"), k0); CIZ(kayan); for (int k = 0; k < 4; k++) e[k] = (u[0][k0][k] + u[0][1][k]) * .5f; bak("kayan sira", 0, 0, B, B, e);
      CIZ(dallar); if (u[0][4][0] > .5f) memcpy(e, u[1][4], 16); else { e[0] = u[1][9][0]; e[1] = u[0][5][1]; e[2] = u[0][5][2]; e[3] = 1; } bak("dallar", 0, 0, B, B, e);
      glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); CIZ(atan); if (u[0][1][0] <= .5f) bak("discard yok", 0, 0, B, B, u[0][0]); else { float s[4] = { 0 }; bak("discard var", 100, 0, 1, B, s); bak("discard tek", 101, 0, 1, B, u[0][0]); }
      /* ayni karede: her karoda baska adres, arada icerik degisir */
      float bk[8][4];
      for (int i = 0; i < 8; i++) { int o = (rand() % 100); glBindBufferRange(GL_UNIFORM_BUFFER, 0, ub[0], (GLintptr)o * 16 / al * al, 64 * 16); int oo = (o * 16 / al * al) / 16; if (i & 1) { float y[4] = { i / 8.f, 1 - i / 8.f, .25f, 1 }; memcpy(u[0][oo], y, 16); glBindBuffer(GL_UNIFORM_BUFFER, ub[0]); glBufferSubData(GL_UNIFORM_BUFFER, oo * 16, 16, y); }
         glScissor(i * 32, 0, 32, B); CIZ(yakin); for (int k = 0; k < 4; k++) bk[i][k] = u[0][oo][k] * .5f + u[0][oo + 1][k] * .25f + u[0][oo + 3][k] * .25f; }
      for (int i = 0; i < 8; i++) bak("ayni karede kayan adres", i * 32, 0, 32, B, bk[i]);
      /* GPU yazar, hemen ardindan parca okur */
      glScissor(0, 0, B, B); float m = .013f + r * .0007f; glUseProgram(hesap); glUniform1f(glGetUniformLocation(hesap, "m"), m); glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ub[1]); glDispatchCompute(ND / 64, 1, 1); glMemoryBarrier(GL_UNIFORM_BARRIER_BIT);
      glBindBufferBase(GL_UNIFORM_BUFFER, 0, ub[1]); CIZ(yakin); for (int k = 0; k < 4; k++) { float q[3], c[4] = { 1, 3, 7, 0 }; int id[3] = { 0, 1, 3 }; for (int i = 0; i < 3; i++) { float v = (float)id[i] * m * c[k]; q[i] = k == 3 ? 1 : v - (int)v; } e[k] = q[0] * .5f + q[1] * .25f + q[2] * .25f; } bak("GPU yazdi", 0, 0, B, B, e);
      /* parca programi ayni tampona, sonra tekrar hesap: iki kez arka arkaya */
      m += .1f; glUseProgram(hesap); glUniform1f(glGetUniformLocation(hesap, "m"), m); glDispatchCompute(ND / 64, 1, 1); glMemoryBarrier(GL_UNIFORM_BARRIER_BIT); CIZ(yakin); for (int k = 0; k < 4; k++) { float q[3], c[4] = { 1, 3, 7, 0 }; int id[3] = { 0, 1, 3 }; for (int i = 0; i < 3; i++) { float v = (float)id[i] * m * c[k]; q[i] = k == 3 ? 1 : v - (int)v; } e[k] = q[0] * .5f + q[1] * .25f + q[2] * .25f; } bak("GPU yine yazdi", 0, 0, B, B, e);
      /* baglanan parca bloktan kisa: sonrasi 0 okunmali (robust), komsu veri sizmamali */
      if (argc > 2) for (int kisa = 1; kisa <= 3; kisa += 2) { glBindBufferRange(GL_UNIFORM_BUFFER, 0, ub[2], 0, kisa * 16); CIZ(yakin); for (int k = 0; k < 4; k++) e[k] = u[2][0][k] * .5f + (kisa > 1 ? u[2][1][k] * .25f : 0); bak(kisa == 1 ? "kisa tampon 16" : "kisa tampon 48", 0, 0, B, B, e); }
   }
   printf("SONUC itme: %d bakis, %d YANLIS, glGetError 0x%x\n", toplam, yanlis, glGetError()); return yanlis != 0;
}
