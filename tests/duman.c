/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* Transparent full screen layers at 1080p, as games use for smoke and glass. Prints ms per layer. Written by us,
 * see "Our own tests" in the README. */
/* duman.c: ust uste binen saydam katmanin bedeli (Half-Life 2 dumani). 1920x1080, RGBA8 + D24S8. Katman basina ms = (ust-alt)/fark. GLES3, iki surucude de calisir.
 * gcc -O2 duman.c -o duman -lEGL -lGLESv2 ; ./duman [tekrar] [bicim: 0 rgba8 1 r32f 2 r8 3 rg8 4 rgba16f 5 rgb10a2 6 rg32f 7 rgba32f 8 565] [ilk] [son deneme] */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define G 1920
#define H 1080
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static GLuint sh(GLenum t, const char *k) { GLuint s = glCreateShader(t); GLint ok; char l[999]; glShaderSource(s, 1, &k, 0); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { glGetShaderInfoLog(s, 999, 0, l); puts(l); exit(1); } return s; }
#define FB "#version 310 es\n" EB
#define EB "precision highp float;precision highp sampler2D;in vec4 r;in vec2 u;in float w;uniform sampler2D t;uniform vec4 f;layout(location=0)out vec4 o;void main(){"
static const struct { const char *ad, *fs; int harman, don; } V[] = {
   { "duz renk, harmansiz", FB "o=r;}", 0, 0 },
   { "duz renk, harmanli", FB "o=r;}", 1, 0 },
   { "doku, harmansiz", FB "o=texture(t,u);}", 0, 0 },
   { "doku, harmanli", FB "o=texture(t,u);}", 1, 0 },
   { "doku*renk, harmanli", FB "o=texture(t,u)*r;}", 1, 0 },
   { "doku*renk, toplama", FB "o=texture(t,u)*r;}", 2, 0 },
   { "+ alfa testi (discard)", FB "o=texture(t,u)*r;if(o.a<=f.w)discard;}", 1, 0 },
   { "+ sis", FB "o=texture(t,u)*r;o.rgb=mix(o.rgb,f.rgb,clamp(w,0.,1.));}", 1, 0 },
   { "+ sis + discard", FB "o=texture(t,u)*r;if(o.a<=f.w)discard;o.rgb=mix(o.rgb,f.rgb,clamp(w,0.,1.));}", 1, 0 },
   { "duz, discard, harmansiz", FB "if(w<-9.)discard;o=r;}", 0, 0 },
   { "duz renk, toplama 1+1", FB "o=r;}", 3, 0 },
   { "sabit renk, toplama 1+1", FB "o=f;}", 3, 0 },
   { "sabit renk, harmanli", FB "o=f;}", 1, 0 },
   { "ERKEN + discard", "#version 310 es\nlayout(early_fragment_tests) in;\n" EB "o=texture(t,u)*r;if(o.a<=f.w)discard;}", 1, 0 },
   { "ERKEN + sis + discard", "#version 310 es\nlayout(early_fragment_tests) in;\n" EB "o=texture(t,u)*r;if(o.a<=f.w)discard;o.rgb=mix(o.rgb,f.rgb,clamp(w,0.,1.));}", 1, 0 },
   { "ERKEN duz, discard, harmansiz", "#version 310 es\nlayout(early_fragment_tests) in;\n" EB "if(w<-9.)discard;o=r;}", 0, 0 },
   { "degisken renk, harmanli", FB "o=vec4(u,u.yx);}", 1, 0 },
   { "degisken renk, toplama", FB "o=vec4(u,u.yx);}", 2, 0 },
   { "doku*degisken, harmanli", FB "o=texture(t,u)*vec4(u,u.yx);}", 1, 0 },
   { "+ sis, dondurulmus dortgen", FB "o=texture(t,u)*r;o.rgb=mix(o.rgb,f.rgb,clamp(w,0.,1.));}", 1, 1 },
};
int main(int ac, char **av) {
   int tek = ac > 1 ? atoi(av[1]) : 5, ilk = ac > 3 ? atoi(av[3]) : 0, son = ac > 4 ? atoi(av[4]) : 99; GLenum BL[] = { GL_RGBA8, GL_R32F, GL_R8, GL_RG8, GL_RGBA16F, GL_RGB10_A2, GL_RG32F, GL_RGBA32F, GL_RGB565 }, BICIM = BL[ac > 2 ? atoi(av[2]) : 0];
   EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0); if (!d || !eglInitialize(d, 0, 0)) { d = eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(d, 0, 0); }
   EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE }, xa[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE }, n = 0; EGLConfig c = 0;
   eglBindAPI(EGL_OPENGL_ES_API); eglChooseConfig(d, ca, &c, 1, &n);
   if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, eglCreateContext(d, n ? c : EGL_NO_CONFIG_KHR, 0, xa))) { printf("EGL 0x%x\n", eglGetError()); return 9; }
   printf("%s\n", glGetString(GL_RENDERER));
   GLuint vs = sh(GL_VERTEX_SHADER, "#version 310 es\nprecision highp float;uniform vec2 k;uniform float a;out vec4 r;out vec2 u;out float w;void main(){vec2 q=vec2(gl_VertexID==1||gl_VertexID==2||gl_VertexID==4?1:-1,gl_VertexID==2||gl_VertexID==4||gl_VertexID==5?1:-1);u=q*.5+.5;float s=sin(a),c=cos(a);vec2 p=vec2(q.x*c-q.y*s,q.x*s+q.y*c)*(a==0.?1.:1.5);r=vec4(.8,.7,.5,.06);w=.2+.1*q.x;gl_Position=vec4(p,k.x,1);}");
   GLuint f, rb[2], t, v, p[32]; glGenVertexArrays(1, &v); glBindVertexArray(v);
   glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glGenRenderbuffers(2, rb);
   glBindRenderbuffer(GL_RENDERBUFFER, rb[0]); glRenderbufferStorage(GL_RENDERBUFFER, BICIM, G, H); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb[0]);
   glBindRenderbuffer(GL_RENDERBUFFER, rb[1]); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, G, H); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, rb[1]);
   static unsigned char px[256 * 256 * 4]; for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) { unsigned char *q = px + (y * 256 + x) * 4; int g = (x - 128) * (x - 128) + (y - 128) * (y - 128); q[0] = q[1] = q[2] = 128 + (x * 7 ^ y * 13) % 64; q[3] = g < 16384 ? 255 - g / 65 : 0; }
   glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 9, GL_RGBA8, 256, 256); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 256, GL_RGBA, GL_UNSIGNED_BYTE, px); glGenerateMipmap(GL_TEXTURE_2D); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
   glViewport(0, 0, G, H); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(0); int N = sizeof V / sizeof *V;
   for (int i = 0; i < N; i++) { p[i] = glCreateProgram(); glAttachShader(p[i], vs); glAttachShader(p[i], sh(GL_FRAGMENT_SHADER, V[i].fs)); glLinkProgram(p[i]); }
   for (int i = ilk; i < N && i <= son; i++) { glUseProgram(p[i]); GLint k = glGetUniformLocation(p[i], "k"), a = glGetUniformLocation(p[i], "a"); glUniform4f(glGetUniformLocation(p[i], "f"), .5, .4, .3, .004);
      if (V[i].harman) { glEnable(GL_BLEND); if (V[i].harman == 1) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); else glBlendFunc(V[i].harman == 3 ? GL_ONE : GL_SRC_ALPHA, GL_ONE); } else glDisable(GL_BLEND);
      double en[2] = { 1e9, 1e9 }; int say[2] = { 4, 20 };
      for (int r = 0; r < tek + 1; r++) for (int h = 0; h < 2; h++) { glFinish(); double b = ms();
         for (int kare = 0; kare < 3; kare++) { glDepthMask(1); glClearColor(.3, .2, .1, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); glDepthMask(0);
            for (int j = 0; j < say[h]; j++) { glUniform2f(k, .9 - .04 * j, 0); glUniform1f(a, V[i].don ? .3 + j : 0.); glDrawArrays(GL_TRIANGLES, 0, 6); } glFlush(); }
         glFinish(); double s = (ms() - b) / 3; if (r && s < en[h]) en[h] = s; }
      printf("%-28s 4 katman %6.2f  20 katman %6.2f  katman %.3f ms\n", V[i].ad, en[0], en[1], (en[1] - en[0]) / 16); fflush(stdout); }
   printf("glGetError 0x%x\n", glGetError()); return 0; }
