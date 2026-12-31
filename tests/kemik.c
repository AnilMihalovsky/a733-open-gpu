/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* Skinned vertices, as games use for characters: 60000 vertices, each follows 3 of 50 bones. Prints a hash of the
 * picture and the time per vertex. ./kemik 20 ; written by us, see "Our own tests" in the README. */
/* kemik.c: kemikli kose programi (kendi yazdigimiz) resim + hiz. ./kemik [tur] ; gcc -O2 kemik.c -o kemik -lEGL -lGLESv2 -lm */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static const char *V[] = {
 "#version 100\nprecision highp float; attribute vec3 p; attribute vec4 ix; attribute vec2 w; uniform vec4 vcb[150]; uniform mat4 m; varying vec4 c;\n"
 "void main(){ ivec3 a=ivec3(ix.xyz*3.0); vec3 g=vec3(w,1.0-w.x-w.y); vec4 q=vec4(p,1.0); vec4 r0=vcb[a.x]*g.x+vcb[a.y]*g.y+vcb[a.z]*g.z; vec4 r1=vcb[a.x+1]*g.x+vcb[a.y+1]*g.y+vcb[a.z+1]*g.z; vec4 r2=vcb[a.x+2]*g.x+vcb[a.y+2]*g.y+vcb[a.z+2]*g.z; vec3 s=vec3(dot(r0,q),dot(r1,q),dot(r2,q)); gl_Position=m*vec4(s,1.0); c=vec4(fract(s*3.0),1.0); }",
 "#version 100\nprecision highp float; attribute vec3 p; attribute vec4 ix; attribute vec2 w; uniform vec4 vc[256]; varying vec4 c; vec4 r0,r1,r2; ivec4 a0;\n"
 "void main(){ r0=ix*3.0+0.5; a0.x=int(floor(r0.x)); a0.y=int(floor(r0.y)); a0.z=int(floor(r0.z)); float w2=1.0-w.x-w.y; r0=vc[a0.y+58]*w.y; r0=vc[a0.x+58]*w.x+r0; r0=vc[a0.z+58]*w2+r0; r1.x=dot(vec4(p,1.0),r0); r0=vc[a0.y+59]*w.y; r0=vc[a0.x+59]*w.x+r0; r0=vc[a0.z+59]*w2+r0; r1.y=dot(vec4(p,1.0),r0); r0=vc[a0.y+60]*w.y; r0=vc[a0.x+60]*w.x+r0; r0=vc[a0.z+60]*w2+r0; r1.z=dot(vec4(p,1.0),r0); r1.w=1.0; gl_Position=vec4(dot(r1,vc[4]),dot(r1,vc[5]),dot(r1,vc[6]),dot(r1,vc[7])); c=vec4(fract(r1.xyz*3.0),1.0); }"};
static const char *F = "#version 100\nprecision highp float; varying vec4 c; void main(){ gl_FragColor=c; }";
static double sn(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(int argc, char **argv)
{
   int tur = argc > 1 ? atoi(argv[1]) : 0; PFNEGLGETPLATFORMDISPLAYEXTPROC gp = (void *)eglGetProcAddress("eglGetPlatformDisplayEXT"); EGLDisplay D = gp ? gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0) : 0; if (!D || !eglInitialize(D, 0, 0)) { D = eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(D, 0, 0); } eglBindAPI(EGL_OPENGL_ES_API); EGLint ca[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE}; EGLConfig cf; EGLint n, at[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE}; eglChooseConfig(D, at, &cf, 1, &n); if (!eglMakeCurrent(D, 0, 0, eglCreateContext(D, cf, 0, ca))) return printf("baglam yok 0x%x\n", eglGetError()), 1; fprintf(stderr, "%s\n", glGetString(GL_RENDERER));
   GLuint fb, rt; glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glGenTextures(1, &rt); glBindTexture(GL_TEXTURE_2D, rt); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt, 0); glViewport(0, 0, 256, 256);
   for (int v = 0; v < 2; v++) {
      GLuint p = glCreateProgram(), a = glCreateShader(GL_VERTEX_SHADER), b = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(a, 1, &V[v], 0); glShaderSource(b, 1, &F, 0); glCompileShader(a); glCompileShader(b); glAttachShader(p, a); glAttachShader(p, b); glBindAttribLocation(p, 0, "p"); glBindAttribLocation(p, 1, "ix"); glBindAttribLocation(p, 2, "w"); glLinkProgram(p); int ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { char l[999]; glGetShaderInfoLog(a, 999, 0, l); puts(l); return 1; } glUseProgram(p);
      static float B[256][4]; int taban = v ? 58 : 0; srand(5); for (int k = 0; k < 50; k++) for (int r = 0; r < 3; r++) for (int j = 0; j < 4; j++) B[taban + k * 3 + r][j] = (r == j) + (rand() % 200 - 100) / 900.f; float M[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, .5, 0}, {0, 0, 0, 1}}; if (v) { memcpy(B[4], M, 64); glUniform4fv(glGetUniformLocation(p, "vc"), 256, B[0]); } else { glUniform4fv(glGetUniformLocation(p, "vcb"), 150, B[0]); glUniformMatrix4fv(glGetUniformLocation(p, "m"), 1, 0, M[0]); }
      enum { N = 60000 }; struct kose { float p[3]; unsigned char ix[4]; float w[2]; } *k = malloc(N * sizeof(*k)); srand(9); for (int i = 0; i < N; i++) { static float o[2]; if (i % 3 == 0) { o[0] = rand() % 1900 / 1000.f - .95f; o[1] = rand() % 1900 / 1000.f - .95f; } k[i].p[0] = o[0] + (i % 3 == 1) * .03f; k[i].p[1] = o[1] + (i % 3 == 2) * .03f; k[i].p[2] = rand() % 1000 / 1000.f; for (int j = 0; j < 4; j++) k[i].ix[j] = rand() % 50; k[i].w[0] = rand() % 500 / 1000.f; k[i].w[1] = rand() % 500 / 1000.f; }
      GLuint vb; glGenBuffers(1, &vb); glBindBuffer(GL_ARRAY_BUFFER, vb); glBufferData(GL_ARRAY_BUFFER, N * sizeof(*k), k, GL_STATIC_DRAW); glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(*k), 0); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, 0, sizeof(*k), (void *)12); glVertexAttribPointer(2, 2, GL_FLOAT, 0, sizeof(*k), (void *)16); for (int i = 0; i < 3; i++) glEnableVertexAttribArray(i);
      glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); glDrawArrays(GL_TRIANGLES, 0, N); static unsigned char o[256 * 256 * 4]; glReadPixels(0, 0, 256, 256, GL_RGBA, GL_UNSIGNED_BYTE, o); unsigned h = 2166136261u; long dolu = 0, top = 0; for (int i = 0; i < 65536 * 4; i++) { h = (h ^ (o[i] >> 3)) * 16777619u; dolu += o[i] && i % 4 != 3; top += o[i]; }
      printf("program %d: ozet %08x dolu %ld toplam %ld GL 0x%x", v, h, dolu, top, glGetError());
      if (tur) { glEnable(GL_SCISSOR_TEST); glScissor(0, 0, 1, 1); double en = 1e9; for (int t = 0; t < 6; t++) { double s = sn(); for (int i = 0; i < tur; i++) glDrawArrays(GL_TRIANGLES, 0, N); glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, o); s = sn() - s; if (t && s < en) en = s; } printf("  %.1f ns/kose", en * 1e9 / tur / N); glDisable(GL_SCISSOR_TEST); }
      puts("");
   }
}
