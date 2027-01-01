/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2027 Anıl Mihalovsky */
/* onbellek_sinav.c: cached (HOST_CACHED, not coherent) memory. Does the CPU see what the GPU wrote and the other way around, and how fast is reading?
 * Rounds: GPU fills a random range -> invalidate -> the CPU checks everything; the CPU writes a random range -> flush -> the GPU copies it -> check.
 * gcc -O2 onbellek_sinav.c -o onbellek_sinav -lvulkan ; ./onbellek_sinav [rounds] [BOZ=1: leave out the invalidation, has to fail] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vulkan/vulkan.h>
#define C(x) do { VkResult r_ = (x); if (r_) { printf("error %d line %d\n", r_, __LINE__); exit(2); } } while (0)
enum { B = 1280 * 720 * 4, W = B / 4 };
static VkDevice d; static VkQueue q; static VkCommandBuffer cb; static VkPhysicalDeviceMemoryProperties mp;
static double t0(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
struct tampon { VkBuffer b; VkDeviceMemory m; unsigned *p; };
static struct tampon yap(int tur) { struct tampon t; VkMemoryRequirements r; C(vkCreateBuffer(d, &(VkBufferCreateInfo){ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, 0, 0, B, 3 }, 0, &t.b)); vkGetBufferMemoryRequirements(d, t.b, &r); if (!(r.memoryTypeBits >> tur & 1)) exit(3); C(vkAllocateMemory(d, &(VkMemoryAllocateInfo){ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0, r.size, tur }, 0, &t.m)); C(vkBindBufferMemory(d, t.b, t.m, 0)); C(vkMapMemory(d, t.m, 0, VK_WHOLE_SIZE, 0, (void **)&t.p)); return t; }
static void ac(void) { C(vkBeginCommandBuffer(cb, &(VkCommandBufferBeginInfo){ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO })); }
static void kapat(void) { vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &(VkMemoryBarrier){ VK_STRUCTURE_TYPE_MEMORY_BARRIER, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT }, 0, 0, 0, 0); C(vkEndCommandBuffer(cb)); C(vkQueueSubmit(q, 1, &(VkSubmitInfo){ VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb }, 0)); C(vkQueueWaitIdle(q)); }
static VkMappedMemoryRange ar(struct tampon t, VkDeviceSize o, VkDeviceSize n) { return (VkMappedMemoryRange){ VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE, 0, t.m, o, n }; }
int main(int ac_, char **av) {
   int tur = ac_ > 1 ? atoi(av[1]) : 400, boz = !!getenv("BOZ"), onb = -1, duz = -1; VkInstance in; VkPhysicalDevice pd; unsigned n = 1; float o = 1; VkCommandPool cp; VkPhysicalDeviceProperties pr;
   C(vkCreateInstance(&(VkInstanceCreateInfo){ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }, 0, &in)); vkEnumeratePhysicalDevices(in, &n, &pd); vkGetPhysicalDeviceProperties(pd, &pr); vkGetPhysicalDeviceMemoryProperties(pd, &mp);
   C(vkCreateDevice(pd, &(VkDeviceCreateInfo){ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &(VkDeviceQueueCreateInfo){ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, 0, 0, 0, 1, &o } }, 0, &d)); vkGetDeviceQueue(d, 0, 0, &q);
   C(vkCreateCommandPool(d, &(VkCommandPoolCreateInfo){ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0, 2 }, 0, &cp)); C(vkAllocateCommandBuffers(d, &(VkCommandBufferAllocateInfo){ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, cp, 0, 1 }, &cb));
   for (unsigned i = 0; i < mp.memoryTypeCount; i++) { int f = mp.memoryTypes[i].propertyFlags; if ((f & 8) && (f & 2) && onb < 0) onb = i; if (!(f & 8) && (f & 2) && duz < 0) duz = i; }
   printf("memory types %u, cached %d, atom %llu\n", mp.memoryTypeCount, onb, (unsigned long long)pr.limits.nonCoherentAtomSize); if (onb < 0) { printf("TOPLAM YANLIS: 0 (no cached memory)\n"); return 0; }
   struct tampon a = yap(onb), b = yap(onb), c = yap(duz); unsigned *s = malloc(B), *h = malloc(B); long yan = 0; unsigned at = pr.limits.nonCoherentAtomSize / 4; if (!at) at = 1;
   ac(); vkCmdFillBuffer(cb, a.b, 0, B, 0); vkCmdFillBuffer(cb, b.b, 0, B, 0); kapat(); memset(s, 0, B); VkMappedMemoryRange tam = ar(a, 0, VK_WHOLE_SIZE), tamb = ar(b, 0, VK_WHOLE_SIZE); C(vkInvalidateMappedMemoryRanges(d, 1, &tam)); C(vkInvalidateMappedMemoryRanges(d, 1, &tamb));
   for (int t = 0; t < tur; t++) {
      unsigned x = rand() % W, y = x + 1 + rand() % (W - x), v = rand();
      if (t & 1) { /* CPU writes, GPU copies */
         for (unsigned i = x; i < y; i++) a.p[i] = s[i] = v + i; unsigned lo = x / at * at, hi = (y + at - 1) / at * at; VkMappedMemoryRange r = ar(a, lo * 4ull, hi >= W ? VK_WHOLE_SIZE : (hi - lo) * 4ull); if (!boz) C(vkFlushMappedMemoryRanges(d, 1, &r));
         ac(); vkCmdCopyBuffer(cb, a.b, b.b, 1, &(VkBufferCopy){ 0, 0, B }); vkCmdCopyBuffer(cb, a.b, c.b, 1, &(VkBufferCopy){ 0, 0, B }); kapat(); if (!boz) C(vkInvalidateMappedMemoryRanges(d, 1, &tamb));
         memcpy(h, b.p, B); if (memcmp(h, s, B)) yan++; memcpy(h, c.p, B); if (memcmp(h, s, B)) yan++;
      } else { /* GPU fills, CPU reads */
         ac(); vkCmdFillBuffer(cb, a.b, x * 4ull, (y - x) * 4ull, v); kapat(); for (unsigned i = x; i < y; i++) s[i] = v; if (!boz) C(vkInvalidateMappedMemoryRanges(d, 1, &tam)); memcpy(h, a.p, B); if (memcmp(h, s, B)) yan++; } }
   struct tampon *k[2] = { &c, &a }; for (int i = 0; i < 2; i++) { double e = 1e9, f = 1e9; for (int j = 0; j < 6; j++) { VkMappedMemoryRange r = ar(*k[i], 0, VK_WHOLE_SIZE); double z = t0(); C(vkInvalidateMappedMemoryRanges(d, 1, &r)); double w = t0(); memcpy(h, k[i]->p, B); double u = t0(); if (w - z < f) f = w - z; if (u - z < e) e = u - z; } printf("%s: read a 1280x720 image %.2f ms (invalidate %.2f)\n", i ? "cached  " : "uncached", e, f); }
   printf("TOPLAM YANLIS: %ld / %d\n", yan, tur); return !!yan; }
