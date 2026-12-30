/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* nan_sinav.c: min/max/clamp bir kaynak NaN iken digerini vermeli; sonuc islemcide hesaplanan beklenenle kiyaslanir.
 * gcc -O2 nan_sinav.c -o nan_sinav -lEGL -lGLESv2 -lm */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static GLuint sh(GLenum t, const char *k) { GLuint s = glCreateShader(t); GLint ok; glShaderSource(s, 1, &k, 0); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { char l[500]; glGetShaderInfoLog(s, 500, 0, l); printf("derlenmedi: %s\n%s\n", l, k); exit(1); } return s; }
static float A, B, C;
static float mn(float a, float b) { return isnan(a) ? b : isnan(b) ? a : a < b ? a : b; }
static float mx(float a, float b) { return isnan(a) ? b : isnan(b) ? a : a > b ? a : b; }
#define L(X) X(min(a, .25), mn(A, .25f)) X(min(.25, a), mn(.25f, A)) X(max(a, .25), mx(A, .25f)) X(max(.25, a), mx(.25f, A)) \
 X(min(a, b), mn(A, B)) X(min(b, a), mn(B, A)) X(max(a, b), mx(A, B)) X(max(b, a), mx(B, A)) \
 X(clamp(a, .25, .75), mn(mx(A, .25f), .75f)) X(clamp(a, 0., 1.), mn(mx(A, 0), 1)) X(max(min(a, .75), .25), mx(mn(A, .75f), .25f)) \
 X(max(a + b, .25), mx(A + B, .25f)) X(min(.25, a * b), mn(.25f, A * B)) X(max(a * b + c, .25), mx(A * B + C, .25f)) X(min(c, a + b), mn(C, A + B)) \
 X(max(max(a, 0.), b), mx(mx(A, 0), B)) X(min(max(a, b), c), mn(mx(A, B), C)) X(max(-a, abs(b)), mx(-A, fabsf(B))) X(min(max(a, 0.), min(b, 1.)), mn(mx(A, 0), mn(B, 1))) \
 X(max(a, .5) * min(b, .5) + c, mx(A, .5f) * mn(B, .5f) + C)
static const char *dz[] = {
#define X(k, h) #k,
   L(X)
#undef X
};
static float bek(int i) { int n = 0;
#define X(k, h) if (i == n++) return h;
   L(X)
#undef X
   return 0; }
int main(void)
{
   PFNEGLGETPLATFORMDISPLAYEXTPROC gp = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT"); EGLDisplay d = gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0);
   eglInitialize(d, 0, 0); eglBindAPI(EGL_OPENGL_ES_API);
   EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE }, n; EGLConfig c; eglChooseConfig(d, ca, &c, 1, &n);
   EGLint xa[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE }; EGLContext x = eglCreateContext(d, c, 0, xa); eglMakeCurrent(d, 0, 0, x);
   int N = sizeof(dz) / sizeof(*dz), yanlis = 0, top = 0; const float v[] = { NAN, -NAN, 0, .1f, .5f, 2, -3, INFINITY, -INFINITY }; const int V = 9; char k[1500];
   GLuint va, t, f; glGenVertexArrays(1, &va); glBindVertexArray(va); glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, GL_R32UI, 1, 1); glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); glViewport(0, 0, 1, 1);
   for (int yer = 0; yer < 2; yer++) for (int i = 0; i < N; i++) { /* yer 0: piksel programi, 1: tepe programi; girdiler uniform ve tepe verisi */
      GLuint p = glCreateProgram();
      snprintf(k, 1500, "#version 310 es\nlayout(location=0) uniform highp vec4 u;layout(location=1) in highp vec4 g;flat out highp vec4 q;flat out highp float s;void main(){q=g;highp float a=g.x,b=u.y,c=u.z;s=%s;gl_Position=vec4(vec2(float(gl_VertexID&1),float(gl_VertexID>>1))*4.-1.,0.,1.);}", yer ? dz[i] : "0.");
      glAttachShader(p, sh(GL_VERTEX_SHADER, k));
      snprintf(k, 1500, "#version 310 es\nprecision highp float;layout(location=0) uniform highp vec4 u;flat in vec4 q;flat in float s;out highp uint o;void main(){float a=q.x,b=u.y,c=u.z;o=floatBitsToUint(%s);}", yer ? "s" : dz[i]);
      glAttachShader(p, sh(GL_FRAGMENT_SHADER, k)); glLinkProgram(p); glUseProgram(p); int kotu = 0;
      for (int a = 0; a < V; a++) for (int b = 0; b < V; b++) for (int e = 0; e < V; e++) {
         A = v[a]; B = v[b]; C = v[e]; union { unsigned u; float f; } r; glUniform4f(0, 0, B, C, 0); glVertexAttrib4f(1, A, B, C, 0); glDrawArrays(GL_TRIANGLES, 0, 3); glReadPixels(0, 0, 1, 1, GL_RED_INTEGER, GL_UNSIGNED_INT, &r.u); float w = bek(i); top++;
         if (!((isnan(w) && isnan(r.f)) || r.f == w || fabsf(r.f - w) < 1e-5f)) { if (!kotu++ ) printf("%s %s: a %g b %g c %g beklenen %g gelen %g\n", yer ? "tepe" : "piksel", dz[i], A, B, C, w, r.f); yanlis++; } }
      if (kotu) printf("   %d yanlis\n", kotu); glDeleteProgram(p); }
   printf("NAN SINAVI: %d deneme, YANLIS %d, glGetError 0x%x\n", top, yanlis, glGetError()); return !!yanlis;
}
