/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* Draws DXT textures and compares them with its own decoder. */
/* dxt_sinav.c: GLES'te DXT dokulari cizip kendi cozucusuyle kiyaslar. gcc -O2 dxt_sinav.c -o dxt_sinav -lEGL -lGLESv2 -lm */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <GLES2/gl2ext.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8;
static void renk(const u8 *b, int tur, u8 o[16][4]) /* tur 0 RGB DXT1, 1 RGBA DXT1, 2 DXT3, 3 DXT5 */
{
   const u8 *c = tur >= 2 ? b + 8 : b; int c0 = c[0] | c[1] << 8, c1 = c[2] | c[3] << 8; float p[4][4];
   for (int k = 0; k < 2; k++) { int v = k ? c1 : c0; int r = v >> 11, g = v >> 5 & 63, m = v & 31; p[k][0] = r << 3 | r >> 2; p[k][1] = g << 2 | g >> 4; p[k][2] = m << 3 | m >> 2; p[k][3] = 255; }
   int dort = tur >= 2 || c0 > c1;
   for (int j = 0; j < 4; j++) { p[2][j] = dort ? (2 * p[0][j] + p[1][j]) / 3 : (p[0][j] + p[1][j]) / 2; p[3][j] = dort ? (p[0][j] + 2 * p[1][j]) / 3 : (j == 3 && tur == 0 ? 255 : 0); }
   unsigned x = c[4] | c[5] << 8 | c[6] << 16 | (unsigned)c[7] << 24;
   for (int i = 0; i < 16; i++) for (int j = 0; j < 4; j++) o[i][j] = p[x >> 2 * i & 3][j] + .5f;
   if (tur == 2) for (int i = 0; i < 16; i++) o[i][3] = (b[i / 2] >> (i % 2 * 4) & 15) * 17;
   if (tur == 3) { float a[8] = {b[0], b[1]}; if (b[0] > b[1]) for (int i = 1; i < 7; i++) a[i + 1] = (a[0] * (7 - i) + a[1] * i) / 7; else { for (int i = 1; i < 5; i++) a[i + 1] = (a[0] * (5 - i) + a[1] * i) / 5; a[6] = 0; a[7] = 255; }
      unsigned long long y = 0; for (int i = 0; i < 6; i++) y |= (unsigned long long)b[2 + i] << 8 * i; for (int i = 0; i < 16; i++) o[i][3] = a[y >> 3 * i & 7] + .5f; }
}
static void uret(u8 *d, int w, int h, int tur, int tohum) /* yumusak alfa, rastgele renk ve dizin */
{
   int bs = tur >= 2 ? 16 : 8, bw = (w + 3) / 4, bh = (h + 3) / 4; srand(tohum);
   for (int n = 0; n < bw * bh; n++, d += bs) { u8 *c = tur >= 2 ? d + 8 : d; for (int i = 0; i < 8; i++) c[i] = rand() >> 5;
      if (tur < 2 && !(tur == 1 && n % 3 == 0)) { int a = c[0] | c[1] << 8, b = c[2] | c[3] << 8; if (a <= b) { int t = a; a = b; b = t; if (a == b) { if (b) b--; else a++; } } c[0] = a; c[1] = a >> 8; c[2] = b; c[3] = b >> 8; }
      if (tur == 2) for (int i = 0; i < 8; i++) d[i] = n % 2 ? 0xff : 0x77; if (tur == 3) { d[0] = n * 7; d[1] = d[0] > 30 ? d[0] - 30 : 0; for (int i = 2; i < 8; i++) d[i] = rand() >> 4; } }
}
static void coz(const u8 *d, int w, int h, int tur, u8 *o) { int bs = tur >= 2 ? 16 : 8, bw = (w + 3) / 4; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { u8 t[16][4]; renk(d + (y / 4 * bw + x / 4) * bs, tur, t); memcpy(o + (y * w + x) * 4, t[y % 4 * 4 + x % 4], 4); } }
static GLuint prog(const char *tip, const char *oku) { char f[600]; snprintf(f, 600, "#version 300 es\nprecision highp float; precision highp %s; uniform %s t; uniform int L; uniform int K; out vec4 c; void main(){ ivec2 p=ivec2(gl_FragCoord.xy); %s }", tip, tip, oku);
   const char *v = "#version 300 es\nvoid main(){ gl_Position=vec4(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.,0.,1.); }", *s = f; GLuint p = glCreateProgram(), a = glCreateShader(GL_VERTEX_SHADER), b = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(a, 1, &v, 0); glShaderSource(b, 1, &s, 0); glCompileShader(a); glCompileShader(b); glAttachShader(p, a); glAttachShader(p, b); glLinkProgram(p); int ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { char l[999]; glGetShaderInfoLog(b, 999, 0, l); puts(l); } return p; }
static int toplam;
static void bak(const char *ad, GLuint p, int w, int h, int L, int K, const u8 *d, int tur, int srgb, int esik)
{
   u8 *o = malloc(w * h * 4), *b = malloc(w * h * 4); coz(d, w, h, tur, b); glUseProgram(p); glUniform1i(glGetUniformLocation(p, "L"), L); glUniform1i(glGetUniformLocation(p, "K"), K); glViewport(0, 0, w, h); glClearColor(1, 0, 1, 1); glClear(GL_COLOR_BUFFER_BIT); glDrawArrays(GL_TRIANGLES, 0, 3); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, o);
   int en = 0, kotu = 0; for (int i = 0; i < w * h; i++) for (int j = 0; j < 4; j++) { if (j < 3 && b[i * 4 + 3] == 0 && tur == 1) continue; float r = b[i * 4 + j]; if (srgb && j < 3) { r /= 255; r = r <= .04045f ? r / 12.92f : powf((r + .055f) / 1.055f, 2.4f); r *= 255; } int f = abs((int)o[i * 4 + j] - (int)(r + .5f)); if (f > en) en = f; kotu += f > esik; }
   int e = glGetError(); int y = kotu || e; toplam += y; if (y || getenv("AYRINTI")) printf("%s %s %dx%d L%d K%d tur%d srgb%d: en buyuk fark %d, kotu %d, GL 0x%x\n", y ? "YANLIS" : "tamam", ad, w, h, L, K, tur, srgb, en, kotu, e); free(o); free(b);
}
int main(void)
{
   PFNEGLGETPLATFORMDISPLAYEXTPROC gp = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT"); EGLDisplay D = gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0); eglInitialize(D, 0, 0); eglBindAPI(EGL_OPENGL_ES_API); EGLint ca[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}; EGLConfig cf; EGLint n, at[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE}; eglChooseConfig(D, at, &cf, 1, &n); EGLContext C = eglCreateContext(D, cf, 0, ca); if (!eglMakeCurrent(D, 0, 0, C)) return puts("baglam yok"), 1;
   printf("%s | %s | s3tc %d\n", glGetString(GL_RENDERER), glGetString(GL_VERSION), !!strstr((char *)glGetString(GL_EXTENSIONS), "GL_EXT_texture_compression_s3tc "));
   GLuint fb, rt, va; glGenVertexArrays(1, &va); glBindVertexArray(va); glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glGenTextures(1, &rt); glBindTexture(GL_TEXTURE_2D, rt); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 256, 256); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt, 0);
   GLuint p2 = prog("sampler2D", "c=texelFetch(t,p,L);"), pa = prog("sampler2DArray", "c=texelFetch(t,ivec3(p,K),L);"), p3 = prog("sampler3D", "c=texelFetch(t,ivec3(p,K),L);"), pk = prog("samplerCube", "vec2 u=(vec2(p)+.5)/float(textureSize(t,L).x)*2.-1.; vec3 r=K==0?vec3(1,-u.y,-u.x):K==1?vec3(-1,-u.y,u.x):K==2?vec3(u.x,1,u.y):K==3?vec3(u.x,-1,-u.y):K==4?vec3(u.x,-u.y,1):vec3(-u.x,-u.y,-1); c=textureLod(t,r,float(L));");
   GLenum F[2][4] = {{0x83F0, 0x83F1, 0x83F2, 0x83F3}, {0x8C4C, 0x8C4D, 0x8C4E, 0x8C4F}}; static u8 d[6][256 * 256 * 2]; int boy[][2] = {{64, 64}, {256, 128}, {4, 4}, {60, 28}, {37, 53}, {130, 3}, {1, 1}, {2, 64}};
   for (int s = 0; s < 2; s++) for (int t = 0; t < 4; t++) { GLenum f = F[s][t]; int bs = t >= 2 ? 16 : 8, es = t == 3 ? 10 : 6;
#define BOY(w, h) (((w) + 3) / 4 * (((h) + 3) / 4) * bs)
      for (unsigned b = 0; b < sizeof(boy) / sizeof(*boy); b++) for (int depo = 0; depo < 2; depo++) { GLuint x; int w = boy[b][0], h = boy[b][1], m = 1; while ((w | h) >> m) m++; glGenTextures(1, &x); glBindTexture(GL_TEXTURE_2D, x); if (depo) glTexStorage2D(GL_TEXTURE_2D, m, f, w, h);
         for (int L = 0; L < m; L++) { int a = w >> L ? w >> L : 1, c = h >> L ? h >> L : 1; uret(d[0], a, c, t, L + 9); if (depo) glCompressedTexSubImage2D(GL_TEXTURE_2D, L, 0, 0, a, c, f, BOY(a, c), d[0]); else glCompressedTexImage2D(GL_TEXTURE_2D, L, f, a, c, 0, BOY(a, c), d[0]); }
         for (int L = 0; L < m; L++) { int a = w >> L ? w >> L : 1, c = h >> L ? h >> L : 1; uret(d[0], a, c, t, L + 9); bak(depo ? "depo" : "resim", p2, a, c, L, 0, d[0], t, s, es); }
         if (w == 64 && h == 64) { u8 q[256 * 2]; uret(d[0], 64, 64, t, 9); uret(q, 16, 8, t, 77); glCompressedTexSubImage2D(GL_TEXTURE_2D, 0, 20, 12, 16, 8, f, BOY(16, 8), q); for (int y = 0; y < 2; y++) memcpy(d[0] + ((3 + y) * 16 + 5) * bs, q + y * 4 * bs, 4 * bs); bak("parca", p2, 64, 64, 0, 0, d[0], t, s, es); }
         glDeleteTextures(1, &x); }
      GLuint x; glGenTextures(1, &x); glBindTexture(GL_TEXTURE_CUBE_MAP, x); glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST); glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST); for (int k = 0; k < 6; k++) for (int L = 0; L < 7; L++) { int a = 64 >> L; uret(d[0], a, a, t, k * 10 + L); glCompressedTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + k, L, f, a, a, 0, BOY(a, a), d[0]); } for (int k = 0; k < 6; k++) for (int L = 0; L < 4; L++) { int a = 64 >> L; uret(d[0], a, a, t, k * 10 + L); bak("kup", pk, a, a, L, k, d[0], t, s, es); } glDeleteTextures(1, &x);
      for (int uc = 0; uc < 2; uc++) { GLenum T = uc ? GL_TEXTURE_3D : GL_TEXTURE_2D_ARRAY; u8 *y = malloc(BOY(32, 32) * 4); for (int k = 0; k < 4; k++) uret(y + k * BOY(32, 32), 32, 32, t, k + 3); glGenTextures(1, &x); glBindTexture(T, x); glTexParameteri(T, GL_TEXTURE_MAX_LEVEL, 0); glCompressedTexImage3D(T, 0, f, 32, 32, 4, 0, BOY(32, 32) * 4, y); int e = glGetError(); if (e) { printf("not: %s DXT tur%d srgb%d kabul edilmedi 0x%x\n", uc ? "3B" : "dizi", t, s, e); } else for (int k = 0; k < 4; k++) bak(uc ? "3B" : "dizi", uc ? p3 : pa, 32, 32, 0, k, y + k * BOY(32, 32), t, s, es); glDeleteTextures(1, &x); free(y); }
      glGenTextures(1, &x); glBindTexture(GL_TEXTURE_2D, x); uret(d[0], 64, 64, t, 5); for (int i = 0; i < 256; i++) memcpy(d[0] + i * bs, d[0] + bs, bs); u8 *c = d[0] + (t >= 2 ? 8 : 0); (void)c; for (int i = 0; i < 256; i++) memset(d[0] + i * bs + (t >= 2 ? 8 : 0) + 4, 0, 4); glCompressedTexImage2D(GL_TEXTURE_2D, 0, f, 64, 64, 0, BOY(64, 64), d[0]); glGenerateMipmap(GL_TEXTURE_2D); int e = glGetError(); if (e) printf("not: GenerateMipmap tur%d srgb%d 0x%x\n", t, s, e); else bak("uretilen", p2, 16, 16, 2, 0, d[0], t == 3 ? 3 : t, s, 40); glDeleteTextures(1, &x);
   }
   printf("TOPLAM YANLIS: %d\n", toplam); return !!toplam;
}
