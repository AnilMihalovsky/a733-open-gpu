/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* Puts the two busy threads of a Source engine game on a fast core each and the others on the slow cores.
 * The thread that records the GL work for zink (gdrv0) shares the core of the thread that feeds it.
 * ./oyun_cekirdek hl2_linux ; made for the A733 (cores 6 and 7 are Cortex-A76). */
/* oyun_cekirdek <surec adi> [saniye]: Source oyununun ana is parcacigini 6., MatQueue0'i 7. cekirdege (A76), zink'in cizim parcacigini ("...:gdrv0") 7'ye, gerisini 0-5'e (A55) koyar.
 * Ikisi ayni cekirdege dusunce HL2 34 -> 48 FPS kaybettiriyordu (31 Aralik 2026). Yeni parcaciklar anadan miras aldigi icin 2 sn'de bir bakar;
 * surec bitince cikar. gcc -O2 oyun_cekirdek.c -o oyun_cekirdek */
#define _GNU_SOURCE
#include <dirent.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int oku(const char *y, char *b, int n) { FILE *f = fopen(y, "r"); if (!f) return 0; int k = fgets(b, n, f) != 0; fclose(f); b[strcspn(b, "\n")] = 0; return k; }
static int bul(const char *ad)
{
   DIR *d = opendir("/proc"); struct dirent *e; char y[64], b[64]; int p = 0;
   while (d && (e = readdir(d))) { int n = atoi(e->d_name); if (!n) continue; snprintf(y, 64, "/proc/%d/comm", n); if (oku(y, b, 64) && !strcmp(b, ad)) p = n; }
   if (d) closedir(d);
   return p;
}
static void koy(int t, int ilk, int son)
{
   cpu_set_t v, s; CPU_ZERO(&s); for (int c = ilk; c <= son; c++) CPU_SET(c, &s);
   if (!sched_getaffinity(t, sizeof(v), &v) && !CPU_EQUAL(&v, &s)) sched_setaffinity(t, sizeof(s), &s);
}
int main(int argc, char **argv)
{
   if (argc < 2) return fprintf(stderr, "kullanim: %s <surec adi> [en cok kac sn beklesin]\n", argv[0]), 2;
   int p = 0, bek = argc > 2 ? atoi(argv[2]) : 120; char y[96], b[64];
   while (!(p = bul(argv[1])) && bek-- > 0) sleep(1);
   if (!p) return 1;
   for (;;) {
      snprintf(y, 96, "/proc/%d/task", p); DIR *d = opendir(y); struct dirent *e; int cizim = 0; if (!d) return 0;
      while ((e = readdir(d))) { int t = atoi(e->d_name); snprintf(y, 96, "/proc/%d/task/%d/comm", p, t); if (t && oku(y, b, 64) && !strcmp(b, "MatQueue0")) cizim = t; }
      rewinddir(d); /* cizim parcacigi yokken (acilis) dokunma: yukleme butun buyuk cekirdekleri kullansin */
      while (cizim && (e = readdir(d))) { int t = atoi(e->d_name); if (!t) continue;
         snprintf(y, 96, "/proc/%d/task/%d/comm", p, t); const char *k = oku(y, b, 64) ? strrchr(b, ':') : 0;
         int c = t == p ? 6 : t == cizim || (k && !strcmp(k, ":gdrv0")) ? 7 : -1; koy(t, c < 0 ? 0 : c, c < 0 ? 5 : c); }
      closedir(d); sleep(2);
   }
}
