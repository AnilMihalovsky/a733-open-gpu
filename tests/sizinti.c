/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* sizinti.c: her nesne turunu cok kez yaratir, cizimde kullanir, siler. Dongu basina kalan: islem bellegi (anonim) ve surucunun cekirdekte acik biraktigi nesneler
 * (ioctl sayilarak: BO adet/KB, baglam, free list, hwrt, vm). Isinmadan sonra iki esit parca olculur; ikisi de artiyorsa sizinti.
 * gcc -O2 -rdynamic sizinti.c -o sizinti -lEGL -lGLESv2 -ldl -I<uapi> ; ./sizinti [dongu] [tur] */
#define _GNU_SOURCE
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <dlfcn.h>
#include <malloc.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <drm/drm.h>
#include "drm/pvr_drm.h"
static pthread_mutex_t kl = PTHREAD_MUTEX_INITIALIZER; static struct { long bo, kb, ctx, fl, hwrt, vm; } say; static unsigned boy[1 << 20]; /* tutamac -> KB */
int ioctl(int fd, unsigned long ist, ...)
{
   va_list l; va_start(l, ist); void *p = va_arg(l, void *); va_end(l); unsigned h = 0; if (ist == DRM_IOCTL_GEM_CLOSE) h = ((struct drm_gem_close *)p)->handle;
   if (h) { pthread_mutex_lock(&kl); if (h < 1 << 20 && boy[h]) { say.bo--; say.kb -= boy[h]; boy[h] = 0; } pthread_mutex_unlock(&kl); }
   int r = syscall(SYS_ioctl, fd, ist, p); if (r) return r;
   pthread_mutex_lock(&kl);
   switch (ist) {
   case DRM_IOCTL_PVR_CREATE_BO: { struct drm_pvr_ioctl_create_bo_args *a = p; if (a->handle < 1 << 20) { boy[a->handle] = (a->size + 1023) / 1024; say.bo++; say.kb += boy[a->handle]; } break; }
   case DRM_IOCTL_PVR_CREATE_CONTEXT: say.ctx++; break; case DRM_IOCTL_PVR_DESTROY_CONTEXT: say.ctx--; break;
   case DRM_IOCTL_PVR_CREATE_FREE_LIST: say.fl++; break; case DRM_IOCTL_PVR_DESTROY_FREE_LIST: say.fl--; break;
   case DRM_IOCTL_PVR_CREATE_HWRT_DATASET: say.hwrt++; break; case DRM_IOCTL_PVR_DESTROY_HWRT_DATASET: say.hwrt--; break;
   case DRM_IOCTL_PVR_CREATE_VM_CONTEXT: say.vm++; break; case DRM_IOCTL_PVR_DESTROY_VM_CONTEXT: say.vm--; break;
   }
   pthread_mutex_unlock(&kl); return r;
}
static long anon(void) { char s[200]; long v = 0; FILE *f = fopen("/proc/self/status", "r"); while (fgets(s, 200, f)) if (sscanf(s, "RssAnon: %ld", &v) == 1) break; fclose(f); return v; }
static long yigin(void) { struct mallinfo2 m = mallinfo2(); return (m.uordblks + m.hblkhd) / 1024; }
static GLuint sh(GLenum t, const char *k) { GLuint s = glCreateShader(t); GLint ok; glShaderSource(s, 1, &k, 0); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { puts("derlenmedi"); exit(1); } return s; }
static GLuint pr(const char *v, const char *f, const char *xf) { GLuint p = glCreateProgram(), a = sh(GL_VERTEX_SHADER, v), b = sh(GL_FRAGMENT_SHADER, f); glAttachShader(p, a); glAttachShader(p, b); if (xf) glTransformFeedbackVaryings(p, 1, &xf, GL_INTERLEAVED_ATTRIBS); glLinkProgram(p); glDeleteShader(a); glDeleteShader(b); return p; }
#define VS "#version 310 es\nout vec2 u;void main(){vec2 q=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));u=q;gl_Position=vec4(q*2.-1.,0.,1.);}"
#define B 256
static EGLDisplay D; static EGLConfig C; static EGLContext X; static GLuint P, Q, f0, t0; static int no;
static void ciz(void) { glDrawArrays(GL_TRIANGLES, 0, 3); }
static void bos(void) { glUseProgram(P); ciz(); }
static void doku(void) { static unsigned char d[B * B * 4]; GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); int g = 16 << (no % 5); glTexStorage2D(GL_TEXTURE_2D, 1 + no % 4, GL_RGBA8, g, g); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g, g, GL_RGBA, GL_UNSIGNED_BYTE, d); glGenerateMipmap(GL_TEXTURE_2D); glUseProgram(Q); ciz(); glDeleteTextures(1, &t); }
static void hedef(void) { GLuint t, r, f; int g = 64 + (no % 7) * 48; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, no & 1 ? GL_RGBA8 : GL_RGBA16F, g, g); glGenRenderbuffers(1, &r); glBindRenderbuffer(GL_RENDERBUFFER, r); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, g, g);
   glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, r); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); glEnable(GL_DEPTH_TEST); glUseProgram(P); ciz(); glDisable(GL_DEPTH_TEST);
   glBindFramebuffer(GL_FRAMEBUFFER, f0); glUseProgram(Q); ciz(); glDeleteFramebuffers(1, &f); glDeleteTextures(1, &t); glDeleteRenderbuffers(1, &r); }
static void cokornek(void) { GLuint r, f; glGenRenderbuffers(1, &r); glBindRenderbuffer(GL_RENDERBUFFER, r); glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, B, B); glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, r); glUseProgram(P); ciz(); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, f0); glBlitFramebuffer(0, 0, B, B, 0, 0, B, B, GL_COLOR_BUFFER_BIT, GL_NEAREST); glBindFramebuffer(GL_FRAMEBUFFER, f0); glDeleteFramebuffers(1, &f); glDeleteRenderbuffers(1, &r); }
static void tampon(void) { static float d[65536]; GLuint b; glGenBuffers(1, &b); glBindBuffer(GL_ARRAY_BUFFER, b); glBufferData(GL_ARRAY_BUFFER, 1024 << (no % 9), d, no & 1 ? GL_STATIC_DRAW : GL_STREAM_DRAW); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, 0, 0, 0); glUseProgram(P); ciz(); glDisableVertexAttribArray(0); glBindBuffer(GL_ARRAY_BUFFER, 0); glDeleteBuffers(1, &b); }
static void program(void) { char k[400]; static int essiz; snprintf(k, 400, "#version 310 es\nprecision highp float;in vec2 u;out vec4 o;void main(){o=vec4(u*%d.5,sin(u.x*%d.),1.);}", ++essiz, essiz); GLuint p = pr(VS, k, 0); glUseProgram(p); ciz(); glUseProgram(P); glDeleteProgram(p); }
static void sorgu(void) { GLuint q; glGenQueries(1, &q); glUseProgram(P); glBeginQuery(GL_ANY_SAMPLES_PASSED, q); ciz(); glEndQuery(GL_ANY_SAMPLES_PASSED); GLuint s; glGetQueryObjectuiv(q, GL_QUERY_RESULT, &s); glDeleteQueries(1, &q); }
static void xfb(void) { static GLuint p; if (!p) p = pr(VS, "#version 310 es\nprecision highp float;in vec2 u;out vec4 o;void main(){o=vec4(u,0.,1.);}", "u"); GLuint b, x; glGenBuffers(1, &b); glBindBuffer(GL_TRANSFORM_FEEDBACK_BUFFER, b); glBufferData(GL_TRANSFORM_FEEDBACK_BUFFER, 4096, 0, GL_STREAM_COPY); glGenTransformFeedbacks(1, &x); glBindTransformFeedback(GL_TRANSFORM_FEEDBACK, x); glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, b); glUseProgram(p); glBeginTransformFeedback(GL_TRIANGLES); ciz(); glEndTransformFeedback(); glBindTransformFeedback(GL_TRANSFORM_FEEDBACK, 0); glDeleteTransformFeedbacks(1, &x); glDeleteBuffers(1, &b); }
static void oku(void) { static unsigned char d[B * B * 4]; glUseProgram(P); ciz(); glReadPixels(0, 0, B, B, GL_RGBA, GL_UNSIGNED_BYTE, d); }
static void hesap(void) { static GLuint p; if (!p) { p = glCreateProgram(); glAttachShader(p, sh(GL_COMPUTE_SHADER, "#version 310 es\nlayout(local_size_x=64) in;layout(std430,binding=0) buffer S{uint s[];};void main(){s[gl_GlobalInvocationID.x]=gl_GlobalInvocationID.x;}")); glLinkProgram(p); } GLuint b; glGenBuffers(1, &b); glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, b); glBufferData(GL_SHADER_STORAGE_BUFFER, 65536, 0, GL_DYNAMIC_COPY); glUseProgram(p); glDispatchCompute(256, 1, 1); glMemoryBarrier(GL_ALL_BARRIER_BITS); glDeleteBuffers(1, &b); }
static void baglam(void) { EGLint xa[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE }; EGLContext y = eglCreateContext(D, C, 0, xa); eglMakeCurrent(D, 0, 0, y); GLuint t, f, v; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 64, 64); glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); glGenVertexArrays(1, &v); glBindVertexArray(v); GLuint p = pr(VS, "#version 310 es\nprecision highp float;in vec2 u;out vec4 o;void main(){o=vec4(u,1.,1.);}", 0); glUseProgram(p); ciz(); glFinish(); eglMakeCurrent(D, 0, 0, X); eglDestroyContext(D, y); }
int main(int argc, char **argv)
{
   int n = argc > 1 ? atoi(argv[1]) : 600; const char *yalniz = argc > 2 ? argv[2] : 0;
   PFNEGLGETPLATFORMDISPLAYEXTPROC gp = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT"); D = gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0); eglInitialize(D, 0, 0); eglBindAPI(EGL_OPENGL_ES_API);
   EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE }, k; eglChooseConfig(D, ca, &C, 1, &k); EGLint xa[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE }; X = eglCreateContext(D, C, 0, xa); eglMakeCurrent(D, 0, 0, X); printf("%s\n", glGetString(GL_RENDERER));
   GLuint va; glGenVertexArrays(1, &va); glBindVertexArray(va); glGenTextures(1, &t0); glBindTexture(GL_TEXTURE_2D, t0); glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, B, B); glGenFramebuffers(1, &f0); glBindFramebuffer(GL_FRAMEBUFFER, f0); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t0, 0); glViewport(0, 0, B, B);
   P = pr(VS, "#version 310 es\nprecision highp float;in vec2 u;out vec4 o;void main(){o=vec4(u,0.,1.);}", 0); Q = pr(VS, "#version 310 es\nprecision highp float;in vec2 u;uniform sampler2D t;out vec4 o;void main(){o=texture(t,u);}", 0);
   struct { const char *ad; void (*f)(void); int bol; } T[] = { { "bos cizim", bos, 1 }, { "doku", doku, 1 }, { "hedef+derinlik", hedef, 1 }, { "4x hedef", cokornek, 1 }, { "tampon", tampon, 1 }, { "sorgu", sorgu, 1 }, { "xfb", xfb, 1 }, { "geri okuma", oku, 1 }, { "hesap", hesap, 1 }, { "program", program, 3 }, { "baglam", baglam, 12 } };
   printf("%-16s dongu | yigin KB 1./2. parca | anon KB | BO adet | BO KB | baglam/liste/hwrt/vm\n", "tur");
   for (int i = 0; i < (int)(sizeof T / sizeof *T); i++) { if (yalniz && !strstr(T[i].ad, yalniz)) continue;
      int m = n / T[i].bol; long y[4], a[4], b[4], kb[4], o[4][4];
      for (int e = 0; e < 4; e++) { if (e) for (int j = 0; j < m; j++) { no = j; T[i].f(); if (j % 16 == 15) glFlush(); if (j % 64 == 63) glFinish(); } glFinish(); usleep(100000); glFinish(); y[e] = yigin(); a[e] = anon(); b[e] = say.bo; kb[e] = say.kb; o[e][0] = say.ctx; o[e][1] = say.fl; o[e][2] = say.hwrt; o[e][3] = say.vm; }
      int kotu = (b[2] > b[1] && b[3] > b[2]) || (y[2] - y[1] > m / 20 + 16 && y[3] - y[2] > m / 20 + 16) || (o[2][2] > o[1][2] && o[3][2] > o[2][2]) || o[3][0] > o[1][0];
      printf("%-16s %5d | %+6ld %+6ld | %+6ld %+6ld | %+4ld %+4ld | %+6ld %+6ld | %+ld %+ld %+ld %+ld%s\n", T[i].ad, m, y[2] - y[1], y[3] - y[2], a[2] - a[1], a[3] - a[2], b[2] - b[1], b[3] - b[2], kb[2] - kb[1], kb[3] - kb[2], o[3][0] - o[1][0], o[3][1] - o[1][1], o[3][2] - o[1][2], o[3][3] - o[1][3], kotu ? "  <-- ARTIYOR" : ""); fflush(stdout); }
   printf("acik: %ld BO, %.1f MB, hwrt %ld | glGetError 0x%x\n", say.bo, say.kb / 1024., say.hwrt, glGetError());
   glDeleteProgram(P); glDeleteProgram(Q); eglMakeCurrent(D, 0, 0, 0); eglDestroyContext(D, X); eglTerminate(D); printf("kapanista kalan: %ld BO, %ld KB, baglam %ld liste %ld hwrt %ld vm %ld\n", say.bo, say.kb, say.ctx, say.fl, say.hwrt, say.vm); return 0;
}
