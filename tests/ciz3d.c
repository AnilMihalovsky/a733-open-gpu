/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* Draws into each slice of a 3D texture and checks them. */
// ciz3d.c W H D: 3B dokunun her katmanina ayri ayri duz renk cizer (kayan nokta bicim), sonra okuyup hangi katmanda ne var yazar. gcc -O2 -w ciz3d.c -o ciz3d -lEGL -lGLESv2
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <stdio.h>
#include <stdlib.h>
int main(int ac, char **av) {
   int W = atoi(av[1]), H = atoi(av[2]), D = atoi(av[3]), kis = ac > 4, top = 0; EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0); eglInitialize(d, 0, 0); eglBindAPI(EGL_OPENGL_ES_API);
   EGLint at[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE }; if (!eglMakeCurrent(d, 0, 0, eglCreateContext(d, EGL_NO_CONFIG_KHR, 0, at))) return 2;
   GLuint t, f, p = glCreateProgram(), *o = malloc(W * H * 4), *b = malloc(W * H * D * 4), v; const char *vs = "#version 310 es\nvoid main(){gl_Position=vec4(gl_VertexID==1?3:-1,gl_VertexID==2?3:-1,0,1);}", *fs = "#version 310 es\nprecision highp int;uniform uint r;out uvec4 c;void main(){c=uvec4(r|uint(gl_FragCoord.y)<<8|uint(gl_FragCoord.x));}";
   for (int i = 0; i < 2; i++) { GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER); glShaderSource(s, 1, i ? &fs : &vs, 0); glCompileShader(s); glAttachShader(p, s); } glLinkProgram(p); glUseProgram(p); glGenVertexArrays(1, &v); glBindVertexArray(v);
   for (int z = 0; z < D; z++) for (int i = 0; i < W * H; i++) b[z * W * H + i] = 0x0B000000 | z << 16 | i / W << 8 | i % W;
   glGenTextures(1, &t); glBindTexture(GL_TEXTURE_3D, t); glTexStorage3D(GL_TEXTURE_3D, 1, GL_R32UI, W, H, D); glTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, W, H, D, GL_RED_INTEGER, GL_UNSIGNED_INT, b);
   glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glViewport(0, 0, W, H);
   if (getenv("BITIR")) glFinish();
   for (int z = 0; z < D; z += 2) { if (getenv("TEK") && atoi(getenv("TEK")) != z) continue; glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t, 0, z); if (kis) { glEnable(GL_SCISSOR_TEST); glScissor(3, 5, W / 2, H / 2); } glUniform1ui(glGetUniformLocation(p, "r"), 0xA0000000 | z << 16); glDrawArrays(GL_TRIANGLES, 0, 3); if (getenv("BITIR")) glFinish(); }
   for (int z = 0; z < D; z++) { glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t, 0, z); glReadPixels(0, 0, W, H, GL_RED_INTEGER, GL_UNSIGNED_INT, o); int ok = 0, eski = 0; unsigned orn = 0;
      for (int i = 0; i < W * H; i++) { int x = i % W, y = i / W, ic = !(z & 1) && (!kis || x >= 3 && x < 3 + W / 2 && y >= 5 && y < 5 + H / 2); unsigned bek = (ic ? 0xA0000000 : 0x0B000000) | z << 16 | y << 8 | x; if (o[i] == bek) ok++; else if (o[i] == (0x0B000000 | z << 16 | y << 8 | x)) eski++; else orn = o[i]; }
      if (getenv("HARITA") && atoi(getenv("HARITA")) == z) for (int y = 0; y < H; y += 4) { for (int x = 0; x < W; x += 4) { int k = 0; for (int j = y; j < y + 4 && j < H; j++) for (int i = x; i < x + 4 && i < W; i++) { int ic = !(z & 1) && (!kis || i >= 3 && i < 3 + W / 2 && j >= 5 && j < 5 + H / 2); unsigned v = o[j * W + i], e = 0x0B000000 | z << 16 | j << 8 | i, n = 0xA0000000 | z << 16 | j << 8 | i; if (v != (ic ? n : e)) k |= v == e ? 1 : v == n ? 2 : v == 0 ? 4 : 8; } putchar(k ? "?e?n0"[k > 4 ? 0 : k] : '.'); } putchar('\n'); }
      if (ok != W * H) printf("  katman %d: dogru %d/%d, yazilmamis %d, baska %d (or. %08x)\n", z, ok, W * H, eski, W * H - ok - eski, orn), top += W * H - ok; }
   printf("%dx%dx%d kismi %d: YANLIS %d GL 0x%x\n", W, H, D, kis, top, glGetError()); return !!top; }
