/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* Copies between 2D and 3D textures and checks each slice. */
// kopya3d.c: glCopyImageSubData ile 2B -> 3B doku kopyasi. Her katman/bolge icin: dogru mu, hic yazilmamis mi, baska yerden mi. gcc -O2 kopya3d.c -o kopya3d -lEGL -lGLESv2
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { W = 65, H = 65, D = 9 };
static unsigned a[H][W], b[D][H][W], o[D][H][W];
int main(int ac, char **av) {
   int ayni = ac > 1 ? atoi(av[1]) : 0, hedef = ac > 2 ? atoi(av[2]) : 3, top = 0, bitir = ac > 4 ? atoi(av[4]) : 0; const char *sira = ac > 3 ? av[3] : "087143"; EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, 0); eglInitialize(d, 0, 0); eglBindAPI(EGL_OPENGL_ES_API);
   EGLint at[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE }; if (!eglMakeCurrent(d, 0, 0, eglCreateContext(d, EGL_NO_CONFIG_KHR, 0, at))) return printf("baglam yok\n"), 2; PFNGLCOPYIMAGESUBDATAPROC kopya = (void *)eglGetProcAddress("glCopyImageSubDataEXT");
   GLuint t[2], f; glGenTextures(2, t); glGenFramebuffers(1, &f); GLenum T = hedef == 3 ? GL_TEXTURE_3D : GL_TEXTURE_2D_ARRAY, F = ayni ? GL_R32UI : GL_R32I;
   for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) a[y][x] = 0xA0000000 | y << 8 | x;
   for (int z = 0; z < D; z++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) b[z][y][x] = 0x0B000000 | z << 16 | y << 8 | x;
   glBindTexture(GL_TEXTURE_2D, t[0]); glTexStorage2D(GL_TEXTURE_2D, 1, GL_R32UI, W, H); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RED_INTEGER, GL_UNSIGNED_INT, a); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
   for (int n = 0; n < 6; n++) { int z = sira[n] - 48, x0 = n * 5, y0 = n * 3, sx = 30 - n, sy = 20 + n;
      glBindTexture(T, t[1]); if (!n || bitir & 4) { if (n) { glDeleteTextures(1, t + 1); glGenTextures(1, t + 1); glBindTexture(T, t[1]); } glTexStorage3D(T, 1, F, W, H, D); } glTexSubImage3D(T, 0, 0, 0, 0, W, H, D, GL_RED_INTEGER, ayni ? GL_UNSIGNED_INT : GL_INT, b);
      if (bitir & 1) glFinish();
      kopya(t[0], GL_TEXTURE_2D, 0, sx, sy, 0, t[1], T, 0, x0, y0, z, 31, 29, 1); if (bitir & 2) glFinish();
      for (int k = 0; k < D; k++) { glBindFramebuffer(GL_READ_FRAMEBUFFER, f); glFramebufferTextureLayer(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, t[1], 0, k); glReadPixels(0, 0, W, H, GL_RED_INTEGER, ayni ? GL_UNSIGNED_INT : GL_INT, o[k]); }
      int dogru = 0, eski = 0, baska = 0, dis = 0; unsigned orn = 0; for (int k = 0; k < D; k++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int ic = k == z && x >= x0 && x < x0 + 31 && y >= y0 && y < y0 + 29; unsigned v = o[k][y][x];
         if (!ic) { dis += v != b[k][y][x]; if (v != b[k][y][x] && !orn) orn = v; } else if (v == a[y - y0 + sy][x - x0 + sx]) dogru++; else { if (v == b[k][y][x]) eski++; else { if (!baska) orn = v; baska++; } } }
      printf("z=%d: dogru %d/899 yazilmamis %d baska deger %d (or. %08x) bolge disi bozuk %d\n", z, dogru, eski, baska, orn, dis); top += 899 - dogru + dis; }
   printf("TOPLAM YANLIS: %d GL 0x%x\n", top, glGetError()); return !!top; }
