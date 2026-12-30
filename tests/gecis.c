/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* gecis.c: 1080p'de bir gecisin (render pass) temizleyerek ya da eski icerigi yukleyerek baslamasinin bedeli (ms).
 * gcc -O2 gecis.c -o gecis -lEGL -lGLESv2 ; ./gecis [kare] */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#define W 1920
#define H 1080
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static GLuint sh(GLenum t, const char *k) { GLuint s = glCreateShader(t); GLint ok; glShaderSource(s, 1, &k, 0); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { puts("derlenmedi"); exit(1); } return s; }
static int kars(const void *a, const void *b) { double x = *(double *)a, y = *(double *)b; return x < y ? -1 : x > y; }
int main(int argc, char **argv)
{
   int nb = argc > 1 ? atoi(argv[1]) : 8;
   PFNEGLGETPLATFORMDISPLAYEXTPROC gp = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT"); EGLDisplay d = gp ? gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0) : EGL_NO_DISPLAY;
   if (d == EGL_NO_DISPLAY) d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
   eglInitialize(d, 0, 0); eglBindAPI(EGL_OPENGL_ES_API);
   EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE }, n; EGLConfig c; eglChooseConfig(d, ca, &c, 1, &n);
   EGLint xa[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE }; EGLContext x = eglCreateContext(d, c, 0, xa); eglMakeCurrent(d, 0, 0, x); printf("%s\n", glGetString(GL_RENDERER));
   GLuint p = glCreateProgram(), va, t[2], f[4], rb[3]; glAttachShader(p, sh(GL_VERTEX_SHADER, "#version 300 es\nuniform vec4 r;void main(){vec2 q=vec2(float(gl_VertexID&1),float(gl_VertexID>>1));gl_Position=vec4(r.xy+q*r.zw,0.,1.);}"));
   glAttachShader(p, sh(GL_FRAGMENT_SHADER, "#version 300 es\nprecision mediump float;out vec4 o;void main(){o=vec4(.2,.4,.6,1.);}")); glLinkProgram(p); glUseProgram(p); GLint r = glGetUniformLocation(p, "r"); glGenVertexArrays(1, &va); glBindVertexArray(va);
   glGenTextures(2, t); glGenRenderbuffers(3, rb); glGenFramebuffers(4, f);
   for (int i = 0; i < 2; i++) { glBindTexture(GL_TEXTURE_2D, t[i]); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, i ? 32 : W, i ? 32 : H); }
   GLenum db[3] = { GL_DEPTH24_STENCIL8, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT16 }, da[3] = { GL_DEPTH_STENCIL_ATTACHMENT, GL_DEPTH_ATTACHMENT, GL_DEPTH_ATTACHMENT };
   glBindFramebuffer(GL_FRAMEBUFFER, f[3]); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t[1], 0);
   /* yukle: her deneme tek gecis, onunde kucuk hedefe tek cizim. T: temizleyerek baslar, Y: eski icerigi yukler; q: tam ekran opak; y: sag yari; k: %1; c: gecis icinde temizleme */
   static const char *dz[] = { "Tq", "Tqq", "Tqc", "Y", "Yk", "Yy", "Yq", "Yqq", "Ykc", "Ykcq", "Tk", "Ty" };
   for (int dv = 0; dv < 3; dv++) { GLuint fb = f[dv ? 0 : 2]; int di = dv == 2 ? 2 : 0;
      glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t[0], 0);
      if (dv) { glBindRenderbuffer(GL_RENDERBUFFER, rb[di]); glRenderbufferStorage(GL_RENDERBUFFER, db[di], W, H); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0); glFramebufferRenderbuffer(GL_FRAMEBUFFER, da[di], GL_RENDERBUFFER, rb[di]); }
      GLbitfield tm = GL_COLOR_BUFFER_BIT | (dv ? GL_DEPTH_BUFFER_BIT : 0) | (dv == 1 ? GL_STENCIL_BUFFER_BIT : 0);
      if (dv) { glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); } else glDisable(GL_DEPTH_TEST);
      printf("%s:", dv == 0 ? "renk       " : dv == 1 ? "renk+D24S8 " : "renk+D16   ");
      for (int i = 0; i < 12; i++) { double o[15];
         for (int q = -3; q < 15; q++) { double z = ms(); for (int kare = 0; kare < nb; kare++) {
               glBindFramebuffer(GL_FRAMEBUFFER, f[3]); glViewport(0, 0, 32, 32); glUniform4f(r, -1, -1, 2, 2); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
               glBindFramebuffer(GL_FRAMEBUFFER, fb); glViewport(0, 0, W, H);
               for (const char *h = dz[i]; *h; h++) switch (*h) {
                  case 'T': case 'c': glClear(tm); break;
                  case 'q': glUniform4f(r, -1, -1, 2, 2); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); break;
                  case 'y': glUniform4f(r, 0, -1, 1, 2); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); break;
                  case 'k': glUniform4f(r, -.1, -.1, .2, .2); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); break; } }
            glFinish(); if (q >= 0) o[q] = (ms() - z) / nb; }
         qsort(o, 15, sizeof *o, kars); printf(" %s %.2f", dz[i], o[7]); fflush(stdout); }
      puts(""); }
   printf("glGetError 0x%x\n", glGetError()); return 0;
}
