/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* karo_cift.c: karo esleme sinavi. A) resmi yukle (LOAD) + tek/cift karolara seyrek kare ciz: bos karolar bozuluyor mu? B) cok sabitli parca shader'i, tam ekran: sonuc dogru mu? Her piksel denetlenir. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static GLuint sh(GLenum t, const char *k) { GLuint s = glCreateShader(t); GLint ok; char l[999]; glShaderSource(s, 1, &k, 0); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { glGetShaderInfoLog(s, 999, 0, l); puts(l); exit(1); } return s; }
static GLuint pr(const char *v, const char *f) { GLuint p = glCreateProgram(); glAttachShader(p, sh(GL_VERTEX_SHADER, v)); glAttachShader(p, sh(GL_FRAGMENT_SHADER, f)); glLinkProgram(p); glUseProgram(p); return p; }
static unsigned char px[1280 * 720 * 4]; static int top;
static const char *TAM = "#version 310 es\nvoid main(){gl_Position=vec4(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.,0,1);}";
static void yukle(int W, int H, GLenum bic, int ms, int kay, GLuint desen, GLuint kare) {
 GLuint fb, r, fb2, t2; glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glGenRenderbuffers(1, &r); glBindRenderbuffer(GL_RENDERBUFFER, r); glRenderbufferStorageMultisample(GL_RENDERBUFFER, ms, bic, W, H); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, r);
 if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { printf("%dx%d bicim %x: hedef desteklenmiyor, atlandi\n", W, H, bic); return; }
 glViewport(0, 0, W, H); glDisable(GL_SCISSOR_TEST); glUseProgram(desen); glDrawArrays(GL_TRIANGLES, 0, 3); glFinish();
 int kotu = 0; for (int tur = 0; tur < 3; tur++) { glUseProgram(kare); glUniform4f(glGetUniformLocation(kare, "b"), W, H, kay, 0); glDrawArrays(GL_TRIANGLES, 0, 6 * ((W + 31) / 32) * ((H + 15) / 16)); glFinish(); }
 glGenFramebuffers(1, &fb2); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb2); glGenTextures(1, &t2); glBindTexture(GL_TEXTURE_2D, t2); glTexStorage2D(GL_TEXTURE_2D, 1, bic, W, H); glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t2, 0); glBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST); glBindFramebuffer(GL_FRAMEBUFFER, fb2);
 static float fx[1280 * 720 * 4]; if (bic == GL_RGBA8) { glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px); } else { glReadPixels(0, 0, W, H, GL_RGBA, GL_FLOAT, fx); for (int i = 0; i < W * H * 4; i++) px[i] = fx[i] * 255 + .5; }
 for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { unsigned char *q = px + (y * W + x) * 4; int e[4] = { x * 7 & 255, y * 5 & 255, (x ^ y) & 255, 255 }; int kx = x - kay * 16; if (kx >= 0 && kx % 32 >= 4 && kx % 32 < 12 && y % 16 >= 4 && y % 16 < 12) e[0] = 255, e[1] = 0, e[2] = 255; for (int c = 0; c < 4; c++) if (abs(q[c] - e[c]) > 0) { kotu++; break; } }
 printf("yukle %4dx%-4d bicim %x ornek %d kayma %d: %d YANLIS piksel\n", W, H, bic, ms, kay, kotu); top += kotu != 0; glDeleteTextures(1, &t2); glDeleteRenderbuffers(1, &r); glDeleteFramebuffers(1, &fb); glDeleteFramebuffers(1, &fb2); }
static void sabit(int n, int temiz) { static char f[60000]; int m = sprintf(f, "#version 310 es\nprecision highp float;uniform vec4 k[%d];out vec4 r;void main(){vec4 t=vec4(0);", n); for (int i = 0; i < n; i++) m += sprintf(f + m, "t=t%sk[%d].%s;", i & 1 ? "-" : "+", i, i % 3 ? "xyzw" : "yxwz"); sprintf(f + m, "r=t*.25+.5+vec4(gl_FragCoord.xy*.0001,0,0);}");
 GLuint p = pr(TAM, f), fb, t; float *k = malloc(n * 16), e[4] = { 0 }; for (int i = 0; i < n; i++) { for (int c = 0; c < 4; c++) k[i * 4 + c] = (i * 37 + c * 11) % 64 / 64.f; for (int c = 0; c < 4; c++) e[c] += (i & 1 ? -1 : 1) * k[i * 4 + (i % 3 ? c : c ^ 1)]; } glUniform4fv(glGetUniformLocation(p, "k"), n, k);
 for (int c = 0; c < 4; c++) e[c] = e[c] * .25 + .5; glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 1280, 720); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); glViewport(0, 0, 1280, 720); int kotu = 0;
 for (int tur = 0; tur < 6; tur++) { if (temiz) { glClearColor(.1, .2, .3, 1); glClear(GL_COLOR_BUFFER_BIT); } glDrawArrays(GL_TRIANGLES, 0, 3); glFlush(); } glReadPixels(0, 0, 1280, 720, GL_RGBA, GL_UNSIGNED_BYTE, px);
 for (int y = 0; y < 720; y++) for (int x = 0; x < 1280; x++) for (int c = 0; c < 4; c++) { float b = e[c] + (c == 0 ? (x + .5) * .0001 : c == 1 ? (y + .5) * .0001 : 0); b = b < 0 ? 0 : b > 1 ? 1 : b; if (abs(px[(y * 1280 + x) * 4 + c] - (int)(b * 255 + .5)) > 1) { kotu++; break; } }
 printf("sabit %3d vec4 temizle %d: %d YANLIS piksel\n", n, temiz, kotu); top += kotu != 0; glDeleteTextures(1, &t); glDeleteFramebuffers(1, &fb); free(k); }
int main(void) { EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0); EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE }, xa[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE }, nc; EGLConfig cf; eglInitialize(d, 0, 0); eglBindAPI(EGL_OPENGL_ES_API); eglChooseConfig(d, ca, &cf, 1, &nc); if (!eglMakeCurrent(d, 0, 0, eglCreateContext(d, cf, 0, xa))) return 2; GLuint va; glGenVertexArrays(1, &va); glBindVertexArray(va);
 GLuint desen = pr(TAM, "#version 310 es\nprecision highp float;out vec4 r;void main(){ivec2 p=ivec2(gl_FragCoord.xy);r=vec4(p.x*7&255,p.y*5&255,(p.x^p.y)&255,255)/255.;}");
 GLuint kare = pr("#version 310 es\nprecision highp float;uniform vec4 b;void main(){int W=(int(b.x)+31)/32,q=gl_VertexID/6,k=gl_VertexID%6;vec2 o=vec2(k==1||k==2||k==4?1:0,k==2||k==4||k==5?1:0);vec2 p=vec2(q%W,q/W)*vec2(32,16)+vec2(b.z*16.+4.,4.)+o*8.;gl_Position=vec4(p/b.xy*2.-1.,0,1);}", "#version 310 es\nprecision highp float;out vec4 r;void main(){r=vec4(1,0,1,1);}");
 int B[][2] = { { 16, 16 }, { 17, 17 }, { 48, 16 }, { 100, 37 }, { 512, 512 }, { 1280, 720 } }; GLenum F[] = { GL_RGBA8, GL_RGBA16F, GL_RGBA32F }; for (int i = 0; i < 6; i++) for (int k = 0; k < 2; k++) for (int f = 0; f < 3; f++) { yukle(B[i][0], B[i][1], F[f], 0, k, desen, kare); if (!f) yukle(B[i][0], B[i][1], F[f], 4, k, desen, kare); }
 int N[] = { 20, 40, 75, 112, 148, 200 }; for (int i = 0; i < 6; i++) sabit(N[i], 1), sabit(N[i], 0); printf("karo_cift TOPLAM %d durum YANLIS, glGetError 0x%x\n", top, glGetError()); return top; }
