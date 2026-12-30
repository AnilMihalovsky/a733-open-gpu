/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/*
 * senk_sinav.c - PowerVR (pvr) submit'ler arasi GPU senkronizasyon sinavi
 *
 * Derleme (Pi):
 *   gcc -O2 -Wall -Wextra senk_sinav.c -o senk_sinav -lvulkan
 *
 * Headless, tek kuyruk, shader'siz Vulkan 1.3 (synchronization2,
 * dynamicRendering, timelineSemaphore; 1.2 + KHR uzantilariyla da uyumlu).
 */

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#define MAX_LOG_MISMATCHES 24u

typedef struct {
   VkInstance instance;
   VkPhysicalDevice phys;
   VkPhysicalDeviceProperties props;
   VkPhysicalDeviceMemoryProperties mem_props;
   uint32_t queue_family;
   uint32_t timestamp_valid_bits;
   VkDevice dev;
   VkQueue queue;

   bool has_sync2;
   bool has_dyn;
   bool has_timeline;
   bool device_lost;

   PFN_vkCmdPipelineBarrier2 pfnCmdPipelineBarrier2;
   PFN_vkQueueSubmit2 pfnQueueSubmit2;
   PFN_vkCmdBeginRendering pfnCmdBeginRendering;
   PFN_vkCmdEndRendering pfnCmdEndRendering;
   PFN_vkGetSemaphoreCounterValue pfnGetSemaphoreCounterValue;
   PFN_vkCmdWriteTimestamp2 pfnCmdWriteTimestamp2;
} Ctx;

typedef struct {
   VkBuffer buf;
   VkDeviceMemory mem;
   VkDeviceSize size;
   void *map;
   bool coherent;
} Buffer;

typedef struct {
   VkImage img;
   VkImageView view;
   VkDeviceMemory mem;
   uint32_t width;
   uint32_t height;
} Image;

typedef struct {
   VkRenderPass rp;
   VkFramebuffer fb;
} ClassicRP;

typedef enum {
   TEST_STATUS_OK = 0,
   TEST_STATUS_FAIL = 1,
   TEST_STATUS_SKIP = 2
} TestStatus;

typedef struct {
   TestStatus status;
   uint64_t errors;
   const char *skip_reason;
} TestResult;

static const char *vk_result_str(VkResult r)
{
   switch (r) {
   case VK_SUCCESS: return "VK_SUCCESS";
   case VK_NOT_READY: return "VK_NOT_READY";
   case VK_TIMEOUT: return "VK_TIMEOUT";
   case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
   case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
   case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
   case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
   case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
   case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
   case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
   case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
   case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
   default: return "VK_RESULT_OTHER";
   }
}

#define VK_TRY(ctx_ptr, call)                                                 \
   do {                                                                       \
      VkResult _r = (call);                                                   \
      if (_r != VK_SUCCESS) {                                                 \
         fprintf(stderr, "  [VK HATA] %s:%d: %s -> %s (%d)\n",                \
                 __func__, __LINE__, #call, vk_result_str(_r), (int)_r);      \
         if (_r == VK_ERROR_DEVICE_LOST && (ctx_ptr) != NULL)                 \
            (ctx_ptr)->device_lost = true;                                    \
         res.errors++;                                                        \
         goto cleanup;                                                        \
      }                                                                       \
   } while (0)

static bool has_ext(const VkExtensionProperties *exts, uint32_t count,
                    const char *name)
{
   for (uint32_t i = 0; i < count; i++) {
      if (strcmp(exts[i].extensionName, name) == 0)
         return true;
   }
   return false;
}

static PFN_vkVoidFunction load_dev_proc(VkDevice dev, bool prefer_core,
                                        const char *core_name,
                                        const char *khr_name)
{
   PFN_vkVoidFunction fn = NULL;
   if (prefer_core) {
      fn = vkGetDeviceProcAddr(dev, core_name);
      if (!fn && khr_name)
         fn = vkGetDeviceProcAddr(dev, khr_name);
   } else {
      if (khr_name)
         fn = vkGetDeviceProcAddr(dev, khr_name);
      if (!fn)
         fn = vkGetDeviceProcAddr(dev, core_name);
   }
   return fn;
}

static void round_rgba(uint32_t round, uint8_t tag,
                       uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a)
{
   uint32_t h = (round + 1u) * 2654435761u ^ ((uint32_t)tag * 0x9e3779b9u);
   *r = (uint8_t)(1u + (h % 253u));
   *g = (uint8_t)(1u + ((h >> 8) % 253u));
   *b = (uint8_t)(1u + ((h >> 16) % 253u));
   *a = (uint8_t)(0x80u | ((round + (uint32_t)tag) & 0x7Fu));
}

static VkClearColorValue make_color_unorm(uint8_t r, uint8_t g, uint8_t b,
                                          uint8_t a)
{
   VkClearColorValue v;
   memset(&v, 0, sizeof(v));
   v.float32[0] = (float)r / 255.0f;
   v.float32[1] = (float)g / 255.0f;
   v.float32[2] = (float)b / 255.0f;
   v.float32[3] = (float)a / 255.0f;
   return v;
}

static uint32_t pack_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
   return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) |
          ((uint32_t)a << 24);
}

static uint32_t find_memory_type(const Ctx *ctx, uint32_t type_bits,
                                 VkMemoryPropertyFlags req,
                                 VkMemoryPropertyFlags pref,
                                 bool *coherent_out)
{
   for (uint32_t i = 0; i < ctx->mem_props.memoryTypeCount; i++) {
      if (!(type_bits & (1u << i)))
         continue;
      VkMemoryPropertyFlags flags = ctx->mem_props.memoryTypes[i].propertyFlags;
      if ((flags & (req | pref)) == (req | pref)) {
         if (coherent_out)
            *coherent_out = !!(flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
         return i;
      }
   }
   for (uint32_t i = 0; i < ctx->mem_props.memoryTypeCount; i++) {
      if (!(type_bits & (1u << i)))
         continue;
      VkMemoryPropertyFlags flags = ctx->mem_props.memoryTypes[i].propertyFlags;
      if ((flags & req) == req) {
         if (coherent_out)
            *coherent_out = !!(flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
         return i;
      }
   }
   return UINT32_MAX;
}

static VkResult create_buffer(Ctx *ctx, VkDeviceSize size,
                              VkBufferUsageFlags usage, bool host_visible,
                              Buffer *out)
{
   memset(out, 0, sizeof(*out));
   out->size = size;

   VkBufferCreateInfo bci = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
      .size = size,
      .usage = usage,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
   };
   VkResult r = vkCreateBuffer(ctx->dev, &bci, NULL, &out->buf);
   if (r != VK_SUCCESS)
      return r;

   VkMemoryRequirements mr;
   vkGetBufferMemoryRequirements(ctx->dev, out->buf, &mr);

   VkMemoryPropertyFlags req = host_visible ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT
                                            : 0;
   VkMemoryPropertyFlags pref = host_visible
                                   ? VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
                                   : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
   uint32_t mt =
      find_memory_type(ctx, mr.memoryTypeBits, req, pref, &out->coherent);
   if (mt == UINT32_MAX) {
      vkDestroyBuffer(ctx->dev, out->buf, NULL);
      out->buf = VK_NULL_HANDLE;
      return VK_ERROR_OUT_OF_DEVICE_MEMORY;
   }

   VkMemoryAllocateInfo mai = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = mr.size,
      .memoryTypeIndex = mt,
   };
   r = vkAllocateMemory(ctx->dev, &mai, NULL, &out->mem);
   if (r != VK_SUCCESS) {
      vkDestroyBuffer(ctx->dev, out->buf, NULL);
      out->buf = VK_NULL_HANDLE;
      return r;
   }

   r = vkBindBufferMemory(ctx->dev, out->buf, out->mem, 0);
   if (r != VK_SUCCESS) {
      vkFreeMemory(ctx->dev, out->mem, NULL);
      vkDestroyBuffer(ctx->dev, out->buf, NULL);
      memset(out, 0, sizeof(*out));
      return r;
   }

   if (host_visible) {
      r = vkMapMemory(ctx->dev, out->mem, 0, VK_WHOLE_SIZE, 0, &out->map);
      if (r != VK_SUCCESS) {
         vkFreeMemory(ctx->dev, out->mem, NULL);
         vkDestroyBuffer(ctx->dev, out->buf, NULL);
         memset(out, 0, sizeof(*out));
         return r;
      }
   }

   return VK_SUCCESS;
}

static void destroy_buffer(Ctx *ctx, Buffer *b)
{
   if (!b)
      return;
   if (b->map && b->mem != VK_NULL_HANDLE)
      vkUnmapMemory(ctx->dev, b->mem);
   if (b->buf != VK_NULL_HANDLE)
      vkDestroyBuffer(ctx->dev, b->buf, NULL);
   if (b->mem != VK_NULL_HANDLE)
      vkFreeMemory(ctx->dev, b->mem, NULL);
   memset(b, 0, sizeof(*b));
}

static VkResult buf_flush(Ctx *ctx, const Buffer *b)
{
   if (b->coherent)
      return VK_SUCCESS;
   VkMappedMemoryRange range = {
      .sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
      .memory = b->mem,
      .offset = 0,
      .size = VK_WHOLE_SIZE,
   };
   return vkFlushMappedMemoryRanges(ctx->dev, 1, &range);
}

static VkResult buf_invalidate(Ctx *ctx, const Buffer *b)
{
   if (b->coherent)
      return VK_SUCCESS;
   VkMappedMemoryRange range = {
      .sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
      .memory = b->mem,
      .offset = 0,
      .size = VK_WHOLE_SIZE,
   };
   return vkInvalidateMappedMemoryRanges(ctx->dev, 1, &range);
}

static VkResult create_image(Ctx *ctx, uint32_t w, uint32_t h,
                             VkImageUsageFlags usage, Image *out)
{
   memset(out, 0, sizeof(*out));
   out->width = w;
   out->height = h;

   VkImageCreateInfo ici = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
      .imageType = VK_IMAGE_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM,
      .extent = { w, h, 1 },
      .mipLevels = 1,
      .arrayLayers = 1,
      .samples = VK_SAMPLE_COUNT_1_BIT,
      .tiling = VK_IMAGE_TILING_OPTIMAL,
      .usage = usage,
      .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
      .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
   };
   VkResult r = vkCreateImage(ctx->dev, &ici, NULL, &out->img);
   if (r != VK_SUCCESS)
      return r;

   VkMemoryRequirements mr;
   vkGetImageMemoryRequirements(ctx->dev, out->img, &mr);

   uint32_t mt = find_memory_type(ctx, mr.memoryTypeBits, 0,
                                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, NULL);
   if (mt == UINT32_MAX) {
      vkDestroyImage(ctx->dev, out->img, NULL);
      out->img = VK_NULL_HANDLE;
      return VK_ERROR_OUT_OF_DEVICE_MEMORY;
   }

   VkMemoryAllocateInfo mai = {
      .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
      .allocationSize = mr.size,
      .memoryTypeIndex = mt,
   };
   r = vkAllocateMemory(ctx->dev, &mai, NULL, &out->mem);
   if (r != VK_SUCCESS) {
      vkDestroyImage(ctx->dev, out->img, NULL);
      out->img = VK_NULL_HANDLE;
      return r;
   }

   r = vkBindImageMemory(ctx->dev, out->img, out->mem, 0);
   if (r != VK_SUCCESS) {
      vkFreeMemory(ctx->dev, out->mem, NULL);
      vkDestroyImage(ctx->dev, out->img, NULL);
      memset(out, 0, sizeof(*out));
      return r;
   }

   VkImageViewCreateInfo ivci = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
      .image = out->img,
      .viewType = VK_IMAGE_VIEW_TYPE_2D,
      .format = VK_FORMAT_R8G8B8A8_UNORM,
      .components = {
         VK_COMPONENT_SWIZZLE_IDENTITY,
         VK_COMPONENT_SWIZZLE_IDENTITY,
         VK_COMPONENT_SWIZZLE_IDENTITY,
         VK_COMPONENT_SWIZZLE_IDENTITY,
      },
      .subresourceRange = {
         .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
         .baseMipLevel = 0,
         .levelCount = 1,
         .baseArrayLayer = 0,
         .layerCount = 1,
      },
   };
   r = vkCreateImageView(ctx->dev, &ivci, NULL, &out->view);
   if (r != VK_SUCCESS) {
      vkFreeMemory(ctx->dev, out->mem, NULL);
      vkDestroyImage(ctx->dev, out->img, NULL);
      memset(out, 0, sizeof(*out));
      return r;
   }

   return VK_SUCCESS;
}

static void destroy_image(Ctx *ctx, Image *im)
{
   if (!im)
      return;
   if (im->view != VK_NULL_HANDLE)
      vkDestroyImageView(ctx->dev, im->view, NULL);
   if (im->img != VK_NULL_HANDLE)
      vkDestroyImage(ctx->dev, im->img, NULL);
   if (im->mem != VK_NULL_HANDLE)
      vkFreeMemory(ctx->dev, im->mem, NULL);
   memset(im, 0, sizeof(*im));
}

static VkResult create_classic_rp_fb(Ctx *ctx, const Image *im, ClassicRP *out)
{
   memset(out, 0, sizeof(*out));

   VkAttachmentDescription att = {
      .format = VK_FORMAT_R8G8B8A8_UNORM,
      .samples = VK_SAMPLE_COUNT_1_BIT,
      .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
      .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
      .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
      .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
      .initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
   };
   VkAttachmentReference color_ref = {
      .attachment = 0,
      .layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
   };
   VkSubpassDescription subpass = {
      .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
      .colorAttachmentCount = 1,
      .pColorAttachments = &color_ref,
   };
   VkRenderPassCreateInfo rpci = {
      .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
      .attachmentCount = 1,
      .pAttachments = &att,
      .subpassCount = 1,
      .pSubpasses = &subpass,
   };
   VkResult r = vkCreateRenderPass(ctx->dev, &rpci, NULL, &out->rp);
   if (r != VK_SUCCESS)
      return r;

   VkFramebufferCreateInfo fbci = {
      .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
      .renderPass = out->rp,
      .attachmentCount = 1,
      .pAttachments = &im->view,
      .width = im->width,
      .height = im->height,
      .layers = 1,
   };
   r = vkCreateFramebuffer(ctx->dev, &fbci, NULL, &out->fb);
   if (r != VK_SUCCESS) {
      vkDestroyRenderPass(ctx->dev, out->rp, NULL);
      out->rp = VK_NULL_HANDLE;
      return r;
   }
   return VK_SUCCESS;
}

static void destroy_classic_rp_fb(Ctx *ctx, ClassicRP *rp)
{
   if (!rp)
      return;
   if (rp->fb != VK_NULL_HANDLE)
      vkDestroyFramebuffer(ctx->dev, rp->fb, NULL);
   if (rp->rp != VK_NULL_HANDLE)
      vkDestroyRenderPass(ctx->dev, rp->rp, NULL);
   memset(rp, 0, sizeof(*rp));
}

static void cmd_img_barrier(const Ctx *ctx, VkCommandBuffer cb, VkImage img,
                            VkPipelineStageFlags2 src_stage,
                            VkAccessFlags2 src_access,
                            VkPipelineStageFlags2 dst_stage,
                            VkAccessFlags2 dst_access,
                            VkImageLayout old_layout,
                            VkImageLayout new_layout)
{
   VkImageMemoryBarrier2 imb = {
      .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
      .srcStageMask = src_stage,
      .srcAccessMask = src_access,
      .dstStageMask = dst_stage,
      .dstAccessMask = dst_access,
      .oldLayout = old_layout,
      .newLayout = new_layout,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .image = img,
      .subresourceRange = {
         .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
         .baseMipLevel = 0,
         .levelCount = 1,
         .baseArrayLayer = 0,
         .layerCount = 1,
      },
   };
   VkDependencyInfo dep = {
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .imageMemoryBarrierCount = 1,
      .pImageMemoryBarriers = &imb,
   };
   ctx->pfnCmdPipelineBarrier2(cb, &dep);
}

static void cmd_buf_barrier(const Ctx *ctx, VkCommandBuffer cb, VkBuffer buf,
                            VkDeviceSize offset, VkDeviceSize size,
                            VkPipelineStageFlags2 src_stage,
                            VkAccessFlags2 src_access,
                            VkPipelineStageFlags2 dst_stage,
                            VkAccessFlags2 dst_access)
{
   VkBufferMemoryBarrier2 bmb = {
      .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
      .srcStageMask = src_stage,
      .srcAccessMask = src_access,
      .dstStageMask = dst_stage,
      .dstAccessMask = dst_access,
      .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
      .buffer = buf,
      .offset = offset,
      .size = size,
   };
   VkDependencyInfo dep = {
      .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
      .bufferMemoryBarrierCount = 1,
      .pBufferMemoryBarriers = &bmb,
   };
   ctx->pfnCmdPipelineBarrier2(cb, &dep);
}

static VkResult submit_one_cb(Ctx *ctx, VkCommandBuffer cb,
                              const VkSemaphoreSubmitInfo *wait_info,
                              const VkSemaphoreSubmitInfo *sig_info,
                              VkFence fence)
{
   VkCommandBufferSubmitInfo cbsi = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
      .commandBuffer = cb,
   };
   VkSubmitInfo2 si = {
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
      .waitSemaphoreInfoCount = wait_info ? 1u : 0u,
      .pWaitSemaphoreInfos = wait_info,
      .commandBufferInfoCount = 1u,
      .pCommandBufferInfos = &cbsi,
      .signalSemaphoreInfoCount = sig_info ? 1u : 0u,
      .pSignalSemaphoreInfos = sig_info,
   };
   return ctx->pfnQueueSubmit2(ctx->queue, 1u, &si, fence);
}

static VkResult submit_empty(Ctx *ctx,
                             const VkSemaphoreSubmitInfo *wait_info,
                             const VkSemaphoreSubmitInfo *sig_info,
                             VkFence fence)
{
   VkSubmitInfo2 si = {
      .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
      .waitSemaphoreInfoCount = wait_info ? 1u : 0u,
      .pWaitSemaphoreInfos = wait_info,
      .commandBufferInfoCount = 0u,
      .pCommandBufferInfos = NULL,
      .signalSemaphoreInfoCount = sig_info ? 1u : 0u,
      .pSignalSemaphoreInfos = sig_info,
   };
   return ctx->pfnQueueSubmit2(ctx->queue, 1u, &si, fence);
}

static bool ctx_init(Ctx *ctx)
{
   memset(ctx, 0, sizeof(*ctx));

   uint32_t inst_ver = VK_API_VERSION_1_0;
   if (vkEnumerateInstanceVersion(&inst_ver) != VK_SUCCESS)
      inst_ver = VK_API_VERSION_1_0;

   uint32_t req_ver =
      (inst_ver >= VK_API_VERSION_1_3) ? VK_API_VERSION_1_3 : inst_ver;

   VkApplicationInfo app = {
      .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
      .pApplicationName = "senk_sinav",
      .applicationVersion = VK_MAKE_API_VERSION(0, 1, 0, 0),
      .pEngineName = "senk_sinav",
      .engineVersion = VK_MAKE_API_VERSION(0, 1, 0, 0),
      .apiVersion = req_ver,
   };
   VkInstanceCreateInfo ici = {
      .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
      .pApplicationInfo = &app,
   };
   VkResult r = vkCreateInstance(&ici, NULL, &ctx->instance);
   if (r != VK_SUCCESS) {
      fprintf(stderr, "vkCreateInstance basarisiz: %s (%d)\n",
              vk_result_str(r), (int)r);
      return false;
   }

   uint32_t pdev_count = 0;
   r = vkEnumeratePhysicalDevices(ctx->instance, &pdev_count, NULL);
   if (r != VK_SUCCESS || pdev_count == 0) {
      fprintf(stderr, "Fiziksel Vulkan cihazi bulunamadi (%s)\n",
              vk_result_str(r));
      return false;
   }

   VkPhysicalDevice *pdevs = calloc(pdev_count, sizeof(*pdevs));
   if (!pdevs)
      return false;
   r = vkEnumeratePhysicalDevices(ctx->instance, &pdev_count, pdevs);
   if (r != VK_SUCCESS) {
      free(pdevs);
      return false;
   }

   int best_score = -1;
   uint32_t best_idx = 0;
   uint32_t best_qf = UINT32_MAX;
   uint32_t best_ts_bits = 0;

   for (uint32_t i = 0; i < pdev_count; i++) {
      VkPhysicalDeviceProperties p;
      vkGetPhysicalDeviceProperties(pdevs[i], &p);

      uint32_t qf_count = 0;
      vkGetPhysicalDeviceQueueFamilyProperties(pdevs[i], &qf_count, NULL);
      if (qf_count == 0)
         continue;
      VkQueueFamilyProperties *qfp = calloc(qf_count, sizeof(*qfp));
      if (!qfp)
         continue;
      vkGetPhysicalDeviceQueueFamilyProperties(pdevs[i], &qf_count, qfp);

      uint32_t chosen_qf = UINT32_MAX;
      for (uint32_t q = 0; q < qf_count; q++) {
         VkQueueFlags f = qfp[q].queueFlags;
         if ((f & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_TRANSFER_BIT)) ==
             (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_TRANSFER_BIT)) {
            chosen_qf = q;
            if (f & VK_QUEUE_COMPUTE_BIT)
               break;
         }
      }

      if (chosen_qf != UINT32_MAX) {
         int score = 1;
         if (p.vendorID == 0x1010u || strstr(p.deviceName, "PowerVR") != NULL)
            score = 100;
         else if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ||
                  p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
            score = 50;

         if (score > best_score) {
            best_score = score;
            best_idx = i;
            best_qf = chosen_qf;
            best_ts_bits = qfp[chosen_qf].timestampValidBits;
         }
      }
      free(qfp);
   }

   if (best_score < 0) {
      fprintf(stderr, "Graphics+Transfer kuyruklu cihaz bulunamadi.\n");
      free(pdevs);
      return false;
   }

   ctx->phys = pdevs[best_idx];
   ctx->queue_family = best_qf;
   ctx->timestamp_valid_bits = best_ts_bits;
   free(pdevs);

   vkGetPhysicalDeviceProperties(ctx->phys, &ctx->props);
   vkGetPhysicalDeviceMemoryProperties(ctx->phys, &ctx->mem_props);

   uint32_t ext_count = 0;
   vkEnumerateDeviceExtensionProperties(ctx->phys, NULL, &ext_count, NULL);
   VkExtensionProperties *exts =
      ext_count ? calloc(ext_count, sizeof(*exts)) : NULL;
   if (ext_count && !exts) {
      ext_count = 0;
   } else if (ext_count) {
      vkEnumerateDeviceExtensionProperties(ctx->phys, NULL, &ext_count, exts);
   }

   VkPhysicalDeviceSynchronization2Features sync2_feat = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES,
   };
   VkPhysicalDeviceDynamicRenderingFeatures dyn_feat = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
      .pNext = &sync2_feat,
   };
   VkPhysicalDeviceTimelineSemaphoreFeatures tl_feat = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES,
      .pNext = &dyn_feat,
   };
   VkPhysicalDeviceFeatures2 feats2 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
      .pNext = &tl_feat,
   };
   vkGetPhysicalDeviceFeatures2(ctx->phys, &feats2);

   const bool is_vk13 = ctx->props.apiVersion >= VK_API_VERSION_1_3;
   const bool is_vk12 = ctx->props.apiVersion >= VK_API_VERSION_1_2;

   ctx->has_sync2 =
      (is_vk13 || has_ext(exts, ext_count, VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME)) &&
      sync2_feat.synchronization2;
   ctx->has_dyn =
      (is_vk13 || has_ext(exts, ext_count, VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME)) &&
      dyn_feat.dynamicRendering;
   ctx->has_timeline =
      (is_vk12 || has_ext(exts, ext_count, VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME)) &&
      tl_feat.timelineSemaphore;

   const char *enabled_exts[8];
   uint32_t enabled_ext_count = 0;
   if (!is_vk13) {
      if (ctx->has_sync2)
         enabled_exts[enabled_ext_count++] =
            VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME;
      if (ctx->has_dyn) {
         enabled_exts[enabled_ext_count++] =
            VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME;
         if (!is_vk12) {
            if (has_ext(exts, ext_count, "VK_KHR_create_renderpass2"))
               enabled_exts[enabled_ext_count++] = "VK_KHR_create_renderpass2";
            if (has_ext(exts, ext_count, "VK_KHR_depth_stencil_resolve"))
               enabled_exts[enabled_ext_count++] =
                  "VK_KHR_depth_stencil_resolve";
         }
      }
      if (!is_vk12 && ctx->has_timeline)
         enabled_exts[enabled_ext_count++] =
            VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME;
   }
   free(exts);

   VkPhysicalDeviceSynchronization2Features en_sync2 = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES,
      .synchronization2 = VK_TRUE,
   };
   VkPhysicalDeviceDynamicRenderingFeatures en_dyn = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES,
      .dynamicRendering = VK_TRUE,
   };
   VkPhysicalDeviceTimelineSemaphoreFeatures en_tl = {
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES,
      .timelineSemaphore = VK_TRUE,
   };

   void *pnext = NULL;
   if (ctx->has_sync2) {
      en_sync2.pNext = pnext;
      pnext = &en_sync2;
   }
   if (ctx->has_dyn) {
      en_dyn.pNext = pnext;
      pnext = &en_dyn;
   }
   if (ctx->has_timeline) {
      en_tl.pNext = pnext;
      pnext = &en_tl;
   }

   float qprio = 1.0f;
   VkDeviceQueueCreateInfo dqci = {
      .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
      .queueFamilyIndex = ctx->queue_family,
      .queueCount = 1,
      .pQueuePriorities = &qprio,
   };
   VkDeviceCreateInfo dci = {
      .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
      .pNext = pnext,
      .queueCreateInfoCount = 1,
      .pQueueCreateInfos = &dqci,
      .enabledExtensionCount = enabled_ext_count,
      .ppEnabledExtensionNames = enabled_ext_count ? enabled_exts : NULL,
   };
   r = vkCreateDevice(ctx->phys, &dci, NULL, &ctx->dev);
   if (r != VK_SUCCESS) {
      fprintf(stderr, "vkCreateDevice basarisiz: %s (%d)\n",
              vk_result_str(r), (int)r);
      return false;
   }

   vkGetDeviceQueue(ctx->dev, ctx->queue_family, 0, &ctx->queue);

   if (ctx->has_sync2) {
      ctx->pfnCmdPipelineBarrier2 = (PFN_vkCmdPipelineBarrier2)load_dev_proc(
         ctx->dev, is_vk13, "vkCmdPipelineBarrier2", "vkCmdPipelineBarrier2KHR");
      ctx->pfnQueueSubmit2 = (PFN_vkQueueSubmit2)load_dev_proc(
         ctx->dev, is_vk13, "vkQueueSubmit2", "vkQueueSubmit2KHR");
      ctx->pfnCmdWriteTimestamp2 = (PFN_vkCmdWriteTimestamp2)load_dev_proc(
         ctx->dev, is_vk13, "vkCmdWriteTimestamp2", "vkCmdWriteTimestamp2KHR");
      if (!ctx->pfnCmdPipelineBarrier2 || !ctx->pfnQueueSubmit2)
         ctx->has_sync2 = false;
   }
   if (ctx->has_dyn) {
      ctx->pfnCmdBeginRendering = (PFN_vkCmdBeginRendering)load_dev_proc(
         ctx->dev, is_vk13, "vkCmdBeginRendering", "vkCmdBeginRenderingKHR");
      ctx->pfnCmdEndRendering = (PFN_vkCmdEndRendering)load_dev_proc(
         ctx->dev, is_vk13, "vkCmdEndRendering", "vkCmdEndRenderingKHR");
      if (!ctx->pfnCmdBeginRendering || !ctx->pfnCmdEndRendering)
         ctx->has_dyn = false;
   }
   if (ctx->has_timeline) {
      ctx->pfnGetSemaphoreCounterValue =
         (PFN_vkGetSemaphoreCounterValue)load_dev_proc(
            ctx->dev, is_vk12, "vkGetSemaphoreCounterValue",
            "vkGetSemaphoreCounterValueKHR");
      if (!ctx->pfnGetSemaphoreCounterValue)
         ctx->has_timeline = false;
   }

   printf("Cihaz: %s (vendor=0x%04x device=0x%04x api=%u.%u.%u "
          "sync2=%d dynRender=%d timeline=%d tsBits=%u)\n",
          ctx->props.deviceName, ctx->props.vendorID, ctx->props.deviceID,
          VK_API_VERSION_MAJOR(ctx->props.apiVersion),
          VK_API_VERSION_MINOR(ctx->props.apiVersion),
          VK_API_VERSION_PATCH(ctx->props.apiVersion),
          (int)ctx->has_sync2, (int)ctx->has_dyn, (int)ctx->has_timeline,
          ctx->timestamp_valid_bits);
   fflush(stdout);

   return true;
}

static void ctx_destroy(Ctx *ctx)
{
   if (ctx->dev != VK_NULL_HANDLE) {
      if (!ctx->device_lost)
         vkDeviceWaitIdle(ctx->dev);
      vkDestroyDevice(ctx->dev, NULL);
   }
   if (ctx->instance != VK_NULL_HANDLE)
      vkDestroyInstance(ctx->instance, NULL);
   memset(ctx, 0, sizeof(*ctx));
}

/* =========================================================================
 * TEST 1: transfer -> render -> transfer zinciri
 * - 256x256 goruntuyu TRANSFER ile temizle (vkCmdClearColorImage)
 * - Ayni goruntuye dynamic rendering LOAD_OP_LOAD + vkCmdClearAttachments
 *   (kismi dikdortgen [64..191]x[64..191])
 * - Tampona kopyala (16 satir, ustten alta ve dikdortgen sinirlari dahil)
 * - 200 tur, her adim AYRI submit (toplam 600 submit), en sonda tek fence
 * ========================================================================= */
static TestResult test1_transfer_render_transfer(Ctx *ctx)
{
   TestResult res = { TEST_STATUS_OK, 0, NULL };
   if (!ctx->has_sync2 || !ctx->has_dyn) {
      res.status = TEST_STATUS_SKIP;
      res.skip_reason = "synchronization2 veya dynamicRendering desteklenmiyor";
      return res;
   }

   const uint32_t W = 256, H = 256;
   const uint32_t ROUNDS = 200;
   const uint32_t NUM_ROWS = 16;
   const uint32_t RX = 64, RY = 64, RW = 128, RH = 128;
   static const uint32_t sample_y[16] = {
      0, 16, 32, 48, 63, 64, 80, 96, 128, 160, 191, 192, 208, 224, 240, 255
   };

   Image img = { 0 };
   Buffer readback = { 0 };
   VkCommandPool pool = VK_NULL_HANDLE;
   VkCommandBuffer *cbs = NULL;
   VkFence fence = VK_NULL_HANDLE;

   const VkDeviceSize round_bytes = (VkDeviceSize)NUM_ROWS * W * 4u;
   const VkDeviceSize total_bytes = (VkDeviceSize)ROUNDS * round_bytes;

   VK_TRY(ctx, create_image(ctx, W, H,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                               VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                               VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            &img));
   VK_TRY(ctx, create_buffer(ctx, total_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             true, &readback));

   /* Zehir degeri ile doldur */
   {
      uint32_t *p = (uint32_t *)readback.map;
      uint32_t total_px = ROUNDS * NUM_ROWS * W;
      for (uint32_t i = 0; i < total_px; i++)
         p[i] = 0x11111111u;
      VK_TRY(ctx, buf_flush(ctx, &readback));
   }

   VkCommandPoolCreateInfo cpci = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .queueFamilyIndex = ctx->queue_family,
   };
   VK_TRY(ctx, vkCreateCommandPool(ctx->dev, &cpci, NULL, &pool));

   cbs = calloc(ROUNDS * 3u, sizeof(*cbs));
   if (!cbs) {
      res.errors++;
      goto cleanup;
   }
   VkCommandBufferAllocateInfo cbai = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = ROUNDS * 3u,
   };
   VK_TRY(ctx, vkAllocateCommandBuffers(ctx->dev, &cbai, cbs));

   VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
   VK_TRY(ctx, vkCreateFence(ctx->dev, &fci, NULL, &fence));

   const VkImageSubresourceRange full_range = {
      .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
      .baseMipLevel = 0,
      .levelCount = 1,
      .baseArrayLayer = 0,
      .layerCount = 1,
   };
   const VkCommandBufferBeginInfo bi = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
   };

   /* Tum komut tamponlarini onceden kaydet ki submit dongusu siki olsun */
   for (uint32_t r = 0; r < ROUNDS; r++) {
      uint8_t br, bg, bb, ba, fr, fg, fb, fa;
      round_rgba(r, 1, &br, &bg, &bb, &ba);
      round_rgba(r, 2, &fr, &fg, &fb, &fa);
      VkClearColorValue bg_col = make_color_unorm(br, bg, bb, ba);
      VkClearColorValue fg_col = make_color_unorm(fr, fg, fb, fa);

      VkCommandBuffer cb0 = cbs[r * 3u + 0u];
      VkCommandBuffer cb1 = cbs[r * 3u + 1u];
      VkCommandBuffer cb2 = cbs[r * 3u + 2u];

      /* Adim 1: TRANSFER clear */
      VK_TRY(ctx, vkBeginCommandBuffer(cb0, &bi));
      cmd_img_barrier(
         ctx, cb0, img.img,
         (r == 0) ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_TRANSFER_BIT,
         (r == 0) ? VK_ACCESS_2_NONE : VK_ACCESS_2_TRANSFER_READ_BIT,
         VK_PIPELINE_STAGE_2_TRANSFER_BIT,
         VK_ACCESS_2_TRANSFER_WRITE_BIT,
         (r == 0) ? VK_IMAGE_LAYOUT_UNDEFINED
                  : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      vkCmdClearColorImage(cb0, img.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           &bg_col, 1, &full_range);
      VK_TRY(ctx, vkEndCommandBuffer(cb0));

      /* Adim 2: Dynamic rendering LOAD_OP_LOAD + kismi vkCmdClearAttachments */
      VK_TRY(ctx, vkBeginCommandBuffer(cb1, &bi));
      cmd_img_barrier(ctx, cb1, img.img,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT |
                         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

      VkRenderingAttachmentInfo att = {
         .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
         .imageView = img.view,
         .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
         .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
         .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
      };
      VkRenderingInfo ri = {
         .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
         .renderArea = { { 0, 0 }, { W, H } },
         .layerCount = 1,
         .colorAttachmentCount = 1,
         .pColorAttachments = &att,
      };
      ctx->pfnCmdBeginRendering(cb1, &ri);

      VkClearAttachment catt = {
         .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
         .colorAttachment = 0,
         .clearValue = { .color = fg_col },
      };
      VkClearRect crect = {
         .rect = { { (int32_t)RX, (int32_t)RY }, { RW, RH } },
         .baseArrayLayer = 0,
         .layerCount = 1,
      };
      vkCmdClearAttachments(cb1, 1, &catt, 1, &crect);
      ctx->pfnCmdEndRendering(cb1);
      VK_TRY(ctx, vkEndCommandBuffer(cb1));

      /* Adim 3: COLOR_OUTPUT -> TRANSFER bariyeri + kopya */
      VK_TRY(ctx, vkBeginCommandBuffer(cb2, &bi));
      cmd_img_barrier(ctx, cb2, img.img,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

      VkBufferImageCopy regions[16];
      for (uint32_t k = 0; k < NUM_ROWS; k++) {
         regions[k] = (VkBufferImageCopy){
            .bufferOffset = (VkDeviceSize)r * round_bytes +
                            (VkDeviceSize)k * W * 4u,
            .bufferRowLength = 0,
            .bufferImageHeight = 0,
            .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
            .imageOffset = { 0, (int32_t)sample_y[k], 0 },
            .imageExtent = { W, 1, 1 },
         };
      }
      vkCmdCopyImageToBuffer(cb2, img.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             readback.buf, NUM_ROWS, regions);
      VK_TRY(ctx, vkEndCommandBuffer(cb2));
   }

   /* Arada fence beklemeden 600 ayri submit */
   for (uint32_t i = 0; i < ROUNDS * 3u; i++) {
      VkFence f = (i == ROUNDS * 3u - 1u) ? fence : VK_NULL_HANDLE;
      VK_TRY(ctx, submit_one_cb(ctx, cbs[i], NULL, NULL, f));
   }

   VK_TRY(ctx, vkWaitForFences(ctx->dev, 1, &fence, VK_TRUE, UINT64_MAX));
   VK_TRY(ctx, buf_invalidate(ctx, &readback));

   const uint32_t *px = (const uint32_t *)readback.map;
   uint32_t logged = 0;
   for (uint32_t r = 0; r < ROUNDS; r++) {
      uint8_t br, bg, bb, ba, fr, fg, fb, fa;
      round_rgba(r, 1, &br, &bg, &bb, &ba);
      round_rgba(r, 2, &fr, &fg, &fb, &fa);
      uint32_t exp_bg = pack_rgba(br, bg, bb, ba);
      uint32_t exp_fg = pack_rgba(fr, fg, fb, fa);

      bool round_logged = false;
      for (uint32_t k = 0; k < NUM_ROWS; k++) {
         uint32_t y = sample_y[k];
         const uint32_t *row = px + ((size_t)r * NUM_ROWS + k) * W;
         for (uint32_t x = 0; x < W; x++) {
            bool in_rect =
               (x >= RX && x < RX + RW && y >= RY && y < RY + RH);
            uint32_t exp = in_rect ? exp_fg : exp_bg;
            uint32_t got = row[x];
            if (got != exp) {
               res.errors++;
               if (!round_logged && logged < MAX_LOG_MISMATCHES) {
                  printf("  [TEST 1] tur %u (%u,%u %s): beklenen=0x%08X "
                         "gelen=0x%08X (bg=0x%08X fg=0x%08X)\n",
                         r, x, y, in_rect ? "ic" : "dis", exp, got,
                         exp_bg, exp_fg);
                  round_logged = true;
                  logged++;
               }
            }
         }
      }
   }

cleanup:
   if (!ctx->device_lost && ctx->dev != VK_NULL_HANDLE)
      vkQueueWaitIdle(ctx->queue);
   if (fence != VK_NULL_HANDLE)
      vkDestroyFence(ctx->dev, fence, NULL);
   free(cbs);
   if (pool != VK_NULL_HANDLE)
      vkDestroyCommandPool(ctx->dev, pool, NULL);
   destroy_buffer(ctx, &readback);
   destroy_image(ctx, &img);
   res.status = (res.errors == 0) ? TEST_STATUS_OK : TEST_STATUS_FAIL;
   return res;
}

/* =========================================================================
 * TEST 2: Ayni klasik VkFramebuffer + VkRenderPass ile 64 art arda submit
 * - 1024x1024 goruntu, her submit loadOp=CLEAR ile farkli renk
 * - Araya COLOR_OUTPUT -> TRANSFER bariyeri ve kopya (32 tile satiri)
 * - Fence yok (en sonda tek fence)
 * ========================================================================= */
static TestResult test2_classic_renderpass_64(Ctx *ctx)
{
   TestResult res = { TEST_STATUS_OK, 0, NULL };
   if (!ctx->has_sync2) {
      res.status = TEST_STATUS_SKIP;
      res.skip_reason = "synchronization2 desteklenmiyor";
      return res;
   }

   const uint32_t W = 1024, H = 1024;
   const uint32_t ROUNDS = 64;
   const uint32_t NUM_ROWS = 32;

   Image img = { 0 };
   ClassicRP rp = { 0 };
   Buffer readback = { 0 };
   VkCommandPool pool = VK_NULL_HANDLE;
   VkCommandBuffer *cbs = NULL;
   VkFence fence = VK_NULL_HANDLE;

   const VkDeviceSize round_bytes = (VkDeviceSize)NUM_ROWS * W * 4u;
   const VkDeviceSize total_bytes = (VkDeviceSize)ROUNDS * round_bytes;

   VK_TRY(ctx, create_image(ctx, W, H,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                               VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                            &img));
   VK_TRY(ctx, create_classic_rp_fb(ctx, &img, &rp));
   VK_TRY(ctx, create_buffer(ctx, total_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             true, &readback));

   {
      uint32_t *p = (uint32_t *)readback.map;
      uint32_t total_px = ROUNDS * NUM_ROWS * W;
      for (uint32_t i = 0; i < total_px; i++)
         p[i] = 0x22222222u;
      VK_TRY(ctx, buf_flush(ctx, &readback));
   }

   VkCommandPoolCreateInfo cpci = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .queueFamilyIndex = ctx->queue_family,
   };
   VK_TRY(ctx, vkCreateCommandPool(ctx->dev, &cpci, NULL, &pool));

   cbs = calloc(ROUNDS, sizeof(*cbs));
   if (!cbs) {
      res.errors++;
      goto cleanup;
   }
   VkCommandBufferAllocateInfo cbai = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = ROUNDS,
   };
   VK_TRY(ctx, vkAllocateCommandBuffers(ctx->dev, &cbai, cbs));

   VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
   VK_TRY(ctx, vkCreateFence(ctx->dev, &fci, NULL, &fence));

   const VkCommandBufferBeginInfo bi = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
   };

   for (uint32_t r = 0; r < ROUNDS; r++) {
      uint8_t cr, cg, cb_c, ca;
      round_rgba(r, 3, &cr, &cg, &cb_c, &ca);
      VkClearValue clear_val;
      memset(&clear_val, 0, sizeof(clear_val));
      clear_val.color = make_color_unorm(cr, cg, cb_c, ca);

      VK_TRY(ctx, vkBeginCommandBuffer(cbs[r], &bi));

      /* Onceki turun kopyasindan (TRANSFER_READ) bu turun render'ina (WAR) */
      cmd_img_barrier(
         ctx, cbs[r], img.img,
         (r == 0) ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_TRANSFER_BIT,
         (r == 0) ? VK_ACCESS_2_NONE : VK_ACCESS_2_TRANSFER_READ_BIT,
         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
         (r == 0) ? VK_IMAGE_LAYOUT_UNDEFINED
                  : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

      VkRenderPassBeginInfo rpbi = {
         .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
         .renderPass = rp.rp,
         .framebuffer = rp.fb,
         .renderArea = { { 0, 0 }, { W, H } },
         .clearValueCount = 1,
         .pClearValues = &clear_val,
      };
      vkCmdBeginRenderPass(cbs[r], &rpbi, VK_SUBPASS_CONTENTS_INLINE);
      vkCmdEndRenderPass(cbs[r]);

      /* COLOR_OUTPUT -> TRANSFER bariyeri ve kopya */
      cmd_img_barrier(ctx, cbs[r], img.img,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

      VkBufferImageCopy regions[32];
      for (uint32_t k = 0; k < NUM_ROWS; k++) {
         uint32_t y = (k == NUM_ROWS - 1u) ? (H - 1u) : (k * 32u);
         regions[k] = (VkBufferImageCopy){
            .bufferOffset = (VkDeviceSize)r * round_bytes +
                            (VkDeviceSize)k * W * 4u,
            .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
            .imageOffset = { 0, (int32_t)y, 0 },
            .imageExtent = { W, 1, 1 },
         };
      }
      vkCmdCopyImageToBuffer(cbs[r], img.img,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             readback.buf, NUM_ROWS, regions);
      VK_TRY(ctx, vkEndCommandBuffer(cbs[r]));
   }

   for (uint32_t r = 0; r < ROUNDS; r++) {
      VkFence f = (r == ROUNDS - 1u) ? fence : VK_NULL_HANDLE;
      VK_TRY(ctx, submit_one_cb(ctx, cbs[r], NULL, NULL, f));
   }

   VK_TRY(ctx, vkWaitForFences(ctx->dev, 1, &fence, VK_TRUE, UINT64_MAX));
   VK_TRY(ctx, buf_invalidate(ctx, &readback));

   const uint32_t *px = (const uint32_t *)readback.map;
   uint32_t logged = 0;
   for (uint32_t r = 0; r < ROUNDS; r++) {
      uint8_t cr, cg, cb_c, ca;
      round_rgba(r, 3, &cr, &cg, &cb_c, &ca);
      uint32_t exp = pack_rgba(cr, cg, cb_c, ca);

      bool round_logged = false;
      for (uint32_t k = 0; k < NUM_ROWS; k++) {
         uint32_t y = (k == NUM_ROWS - 1u) ? (H - 1u) : (k * 32u);
         const uint32_t *row = px + ((size_t)r * NUM_ROWS + k) * W;
         for (uint32_t x = 0; x < W; x++) {
            uint32_t got = row[x];
            if (got != exp) {
               res.errors++;
               if (!round_logged && logged < MAX_LOG_MISMATCHES) {
                  printf("  [TEST 2] tur %u (%u,%u): beklenen=0x%08X "
                         "gelen=0x%08X\n",
                         r, x, y, exp, got);
                  round_logged = true;
                  logged++;
               }
            }
         }
      }
   }

cleanup:
   if (!ctx->device_lost && ctx->dev != VK_NULL_HANDLE)
      vkQueueWaitIdle(ctx->queue);
   if (fence != VK_NULL_HANDLE)
      vkDestroyFence(ctx->dev, fence, NULL);
   free(cbs);
   if (pool != VK_NULL_HANDLE)
      vkDestroyCommandPool(ctx->dev, pool, NULL);
   destroy_buffer(ctx, &readback);
   destroy_classic_rp_fb(ctx, &rp);
   destroy_image(ctx, &img);
   res.status = (res.errors == 0) ? TEST_STATUS_OK : TEST_STATUS_FAIL;
   return res;
}

/* =========================================================================
 * TEST 3: Gecisli bagimlilik zinciri (128 tur, 384 ayri submit)
 * - Submit A: 512x512 render + bariyer (COLOR_OUTPUT -> COMPUTE,
 *             COLOR_ATTACHMENT_OPTIMAL -> GENERAL)
 * - Submit B: SADECE bariyer (COMPUTE -> TRANSFER,
 *             GENERAL -> TRANSFER_SRC_OPTIMAL)
 * - Submit C: SADECE kopya (vkCmdCopyImageToBuffer)
 * ========================================================================= */
static TestResult test3_transitive_barrier(Ctx *ctx)
{
   TestResult res = { TEST_STATUS_OK, 0, NULL };
   if (!ctx->has_sync2) {
      res.status = TEST_STATUS_SKIP;
      res.skip_reason = "synchronization2 desteklenmiyor";
      return res;
   }

   const uint32_t W = 512, H = 512;
   const uint32_t ROUNDS = 128;
   const uint32_t NUM_ROWS = 16;

   Image img = { 0 };
   ClassicRP rp = { 0 };
   Buffer readback = { 0 };
   VkCommandPool pool = VK_NULL_HANDLE;
   VkCommandBuffer *cbs = NULL;
   VkFence fence = VK_NULL_HANDLE;

   const VkDeviceSize round_bytes = (VkDeviceSize)NUM_ROWS * W * 4u;
   const VkDeviceSize total_bytes = (VkDeviceSize)ROUNDS * round_bytes;

   VK_TRY(ctx, create_image(ctx, W, H,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                               VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                            &img));
   VK_TRY(ctx, create_classic_rp_fb(ctx, &img, &rp));
   VK_TRY(ctx, create_buffer(ctx, total_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             true, &readback));

   {
      uint32_t *p = (uint32_t *)readback.map;
      uint32_t total_px = ROUNDS * NUM_ROWS * W;
      for (uint32_t i = 0; i < total_px; i++)
         p[i] = 0x33333333u;
      VK_TRY(ctx, buf_flush(ctx, &readback));
   }

   VkCommandPoolCreateInfo cpci = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .queueFamilyIndex = ctx->queue_family,
   };
   VK_TRY(ctx, vkCreateCommandPool(ctx->dev, &cpci, NULL, &pool));

   cbs = calloc(ROUNDS * 3u, sizeof(*cbs));
   if (!cbs) {
      res.errors++;
      goto cleanup;
   }
   VkCommandBufferAllocateInfo cbai = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = ROUNDS * 3u,
   };
   VK_TRY(ctx, vkAllocateCommandBuffers(ctx->dev, &cbai, cbs));

   VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
   VK_TRY(ctx, vkCreateFence(ctx->dev, &fci, NULL, &fence));

   const VkCommandBufferBeginInfo bi = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
   };

   for (uint32_t r = 0; r < ROUNDS; r++) {
      uint8_t cr, cg, cb_c, ca;
      round_rgba(r, 4, &cr, &cg, &cb_c, &ca);
      VkClearValue clear_val;
      memset(&clear_val, 0, sizeof(clear_val));
      clear_val.color = make_color_unorm(cr, cg, cb_c, ca);

      VkCommandBuffer cbA = cbs[r * 3u + 0u];
      VkCommandBuffer cbB = cbs[r * 3u + 1u];
      VkCommandBuffer cbC = cbs[r * 3u + 2u];

      /* Submit A: render + COLOR_OUTPUT -> COMPUTE bariyeri */
      VK_TRY(ctx, vkBeginCommandBuffer(cbA, &bi));
      cmd_img_barrier(
         ctx, cbA, img.img,
         (r == 0) ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_TRANSFER_BIT,
         (r == 0) ? VK_ACCESS_2_NONE : VK_ACCESS_2_TRANSFER_READ_BIT,
         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
         (r == 0) ? VK_IMAGE_LAYOUT_UNDEFINED
                  : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

      VkRenderPassBeginInfo rpbi = {
         .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
         .renderPass = rp.rp,
         .framebuffer = rp.fb,
         .renderArea = { { 0, 0 }, { W, H } },
         .clearValueCount = 1,
         .pClearValues = &clear_val,
      };
      vkCmdBeginRenderPass(cbA, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
      vkCmdEndRenderPass(cbA);

      cmd_img_barrier(ctx, cbA, img.img,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                      VK_ACCESS_2_NONE,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_GENERAL);
      VK_TRY(ctx, vkEndCommandBuffer(cbA));

      /* Submit B: SADECE COMPUTE -> TRANSFER bariyeri (layout zincirleme) */
      VK_TRY(ctx, vkBeginCommandBuffer(cbB, &bi));
      cmd_img_barrier(ctx, cbB, img.img,
                      VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                      VK_ACCESS_2_NONE,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT,
                      VK_IMAGE_LAYOUT_GENERAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      VK_TRY(ctx, vkEndCommandBuffer(cbB));

      /* Submit C: SADECE kopya */
      VK_TRY(ctx, vkBeginCommandBuffer(cbC, &bi));
      VkBufferImageCopy regions[16];
      for (uint32_t k = 0; k < NUM_ROWS; k++) {
         uint32_t y = (k == NUM_ROWS - 1u) ? (H - 1u) : (k * 32u);
         regions[k] = (VkBufferImageCopy){
            .bufferOffset = (VkDeviceSize)r * round_bytes +
                            (VkDeviceSize)k * W * 4u,
            .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
            .imageOffset = { 0, (int32_t)y, 0 },
            .imageExtent = { W, 1, 1 },
         };
      }
      vkCmdCopyImageToBuffer(cbC, img.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             readback.buf, NUM_ROWS, regions);
      VK_TRY(ctx, vkEndCommandBuffer(cbC));
   }

   for (uint32_t i = 0; i < ROUNDS * 3u; i++) {
      VkFence f = (i == ROUNDS * 3u - 1u) ? fence : VK_NULL_HANDLE;
      VK_TRY(ctx, submit_one_cb(ctx, cbs[i], NULL, NULL, f));
   }

   VK_TRY(ctx, vkWaitForFences(ctx->dev, 1, &fence, VK_TRUE, UINT64_MAX));
   VK_TRY(ctx, buf_invalidate(ctx, &readback));

   const uint32_t *px = (const uint32_t *)readback.map;
   uint32_t logged = 0;
   for (uint32_t r = 0; r < ROUNDS; r++) {
      uint8_t cr, cg, cb_c, ca;
      round_rgba(r, 4, &cr, &cg, &cb_c, &ca);
      uint32_t exp = pack_rgba(cr, cg, cb_c, ca);

      bool round_logged = false;
      for (uint32_t k = 0; k < NUM_ROWS; k++) {
         uint32_t y = (k == NUM_ROWS - 1u) ? (H - 1u) : (k * 32u);
         const uint32_t *row = px + ((size_t)r * NUM_ROWS + k) * W;
         for (uint32_t x = 0; x < W; x++) {
            uint32_t got = row[x];
            if (got != exp) {
               res.errors++;
               if (!round_logged && logged < MAX_LOG_MISMATCHES) {
                  printf("  [TEST 3] tur %u (%u,%u): beklenen=0x%08X "
                         "gelen=0x%08X\n",
                         r, x, y, exp, got);
                  round_logged = true;
                  logged++;
               }
            }
         }
      }
   }

cleanup:
   if (!ctx->device_lost && ctx->dev != VK_NULL_HANDLE)
      vkQueueWaitIdle(ctx->queue);
   if (fence != VK_NULL_HANDLE)
      vkDestroyFence(ctx->dev, fence, NULL);
   free(cbs);
   if (pool != VK_NULL_HANDLE)
      vkDestroyCommandPool(ctx->dev, pool, NULL);
   destroy_buffer(ctx, &readback);
   destroy_classic_rp_fb(ctx, &rp);
   destroy_image(ctx, &img);
   res.status = (res.errors == 0) ? TEST_STATUS_OK : TEST_STATUS_FAIL;
   return res;
}

/* =========================================================================
 * TEST 4: Timeline + binary semaforlar, bos (0 cmdbuf) submit'ler,
 *         fence erken sinyallenme kontrolu
 * - 32 tur: Render -> binary -> [bos submit] -> timeline -> Copy -> binary
 *           -> [bos submit] -> timeline (tur 15'te 20 ardisik bos submit
 *           zinciri ile next_job_wait derinlik sinirini da zorlar)
 * - En sonda 1024x1024 (4 MB) agir render+kopya -> binary -> 2 bos submit
 *   -> tek fence; vkWaitForFences doner donmez (vkQueueWaitIdle OLMADAN)
 *   tamponun tamami ve timeline sayaci dogrulanir.
 * ========================================================================= */
static TestResult test4_semaphores_empty_submits_fence(Ctx *ctx)
{
   TestResult res = { TEST_STATUS_OK, 0, NULL };
   if (!ctx->has_sync2 || !ctx->has_timeline) {
      res.status = TEST_STATUS_SKIP;
      res.skip_reason = "synchronization2 veya timelineSemaphore desteklenmiyor";
      return res;
   }

   const uint32_t W = 512, H = 512;
   const uint32_t FW = 1024, FH = 1024;
   const uint32_t ROUNDS = 32;
   const uint32_t NUM_ROWS = 16;
   const uint32_t BURST_PAIRS = 10; /* 20 ardisik bos submit */

   Image img_loop = { 0 };
   Image img_final = { 0 };
   ClassicRP rp_loop = { 0 };
   ClassicRP rp_final = { 0 };
   Buffer rb_loop = { 0 };
   Buffer rb_final = { 0 };
   VkCommandPool pool = VK_NULL_HANDLE;
   VkCommandBuffer *cbs = NULL;
   VkSemaphore tl_sem = VK_NULL_HANDLE;
   VkSemaphore *bin_sems = NULL;
   const uint32_t num_bin_sems = ROUNDS * 2u + BURST_PAIRS + 1u;
   VkFence fence = VK_NULL_HANDLE;

   const VkDeviceSize round_bytes = (VkDeviceSize)NUM_ROWS * W * 4u;
   const VkDeviceSize loop_bytes = (VkDeviceSize)ROUNDS * round_bytes;
   const VkDeviceSize final_bytes = (VkDeviceSize)FW * FH * 4u;

   VK_TRY(ctx, create_image(ctx, W, H,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                               VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                            &img_loop));
   VK_TRY(ctx, create_classic_rp_fb(ctx, &img_loop, &rp_loop));
   VK_TRY(ctx, create_image(ctx, FW, FH,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                               VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                            &img_final));
   VK_TRY(ctx, create_classic_rp_fb(ctx, &img_final, &rp_final));

   VK_TRY(ctx, create_buffer(ctx, loop_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             true, &rb_loop));
   VK_TRY(ctx, create_buffer(ctx, final_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             true, &rb_final));

   {
      uint32_t *p = (uint32_t *)rb_loop.map;
      for (uint32_t i = 0; i < ROUNDS * NUM_ROWS * W; i++)
         p[i] = 0x44444444u;
      VK_TRY(ctx, buf_flush(ctx, &rb_loop));

      uint32_t *pf = (uint32_t *)rb_final.map;
      for (uint32_t i = 0; i < FW * FH; i++)
         pf[i] = 0xA55A3CC3u;
      VK_TRY(ctx, buf_flush(ctx, &rb_final));
   }

   /* Timeline semafor */
   {
      VkSemaphoreTypeCreateInfo stci = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,
         .semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE,
         .initialValue = 0,
      };
      VkSemaphoreCreateInfo sci = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
         .pNext = &stci,
      };
      VK_TRY(ctx, vkCreateSemaphore(ctx->dev, &sci, NULL, &tl_sem));
   }

   /* Binary semaforlar */
   bin_sems = calloc(num_bin_sems, sizeof(*bin_sems));
   if (!bin_sems) {
      res.errors++;
      goto cleanup;
   }
   {
      VkSemaphoreCreateInfo sci = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
      };
      for (uint32_t i = 0; i < num_bin_sems; i++)
         VK_TRY(ctx, vkCreateSemaphore(ctx->dev, &sci, NULL, &bin_sems[i]));
   }

   VkCommandPoolCreateInfo cpci = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .queueFamilyIndex = ctx->queue_family,
   };
   VK_TRY(ctx, vkCreateCommandPool(ctx->dev, &cpci, NULL, &pool));

   const uint32_t num_cbs = ROUNDS * 2u + 1u;
   cbs = calloc(num_cbs, sizeof(*cbs));
   if (!cbs) {
      res.errors++;
      goto cleanup;
   }
   VkCommandBufferAllocateInfo cbai = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = num_cbs,
   };
   VK_TRY(ctx, vkAllocateCommandBuffers(ctx->dev, &cbai, cbs));

   VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
   VK_TRY(ctx, vkCreateFence(ctx->dev, &fci, NULL, &fence));

   const VkCommandBufferBeginInfo bi = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
   };

   /* 32 turun render ve kopya komut tamponlarini kaydet */
   for (uint32_t r = 0; r < ROUNDS; r++) {
      uint8_t cr, cg, cb_c, ca;
      round_rgba(r, 5, &cr, &cg, &cb_c, &ca);
      VkClearValue cv;
      memset(&cv, 0, sizeof(cv));
      cv.color = make_color_unorm(cr, cg, cb_c, ca);

      VkCommandBuffer cb_ren = cbs[r * 2u + 0u];
      VkCommandBuffer cb_cpy = cbs[r * 2u + 1u];

      /* Render submit (onceki kopya semaforla beklendi) */
      VK_TRY(ctx, vkBeginCommandBuffer(cb_ren, &bi));
      cmd_img_barrier(
         ctx, cb_ren, img_loop.img,
         (r == 0) ? VK_PIPELINE_STAGE_2_NONE
                  : VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_ACCESS_2_NONE,
         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
         (r == 0) ? VK_IMAGE_LAYOUT_UNDEFINED
                  : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

      VkRenderPassBeginInfo rpbi = {
         .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
         .renderPass = rp_loop.rp,
         .framebuffer = rp_loop.fb,
         .renderArea = { { 0, 0 }, { W, H } },
         .clearValueCount = 1,
         .pClearValues = &cv,
      };
      vkCmdBeginRenderPass(cb_ren, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
      vkCmdEndRenderPass(cb_ren);
      VK_TRY(ctx, vkEndCommandBuffer(cb_ren));

      /* Kopya submit (render semaforla beklendi) */
      VK_TRY(ctx, vkBeginCommandBuffer(cb_cpy, &bi));
      cmd_img_barrier(ctx, cb_cpy, img_loop.img,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_NONE,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

      VkBufferImageCopy regions[16];
      for (uint32_t k = 0; k < NUM_ROWS; k++) {
         uint32_t y = (k == NUM_ROWS - 1u) ? (H - 1u) : (k * 32u);
         regions[k] = (VkBufferImageCopy){
            .bufferOffset = (VkDeviceSize)r * round_bytes +
                            (VkDeviceSize)k * W * 4u,
            .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
            .imageOffset = { 0, (int32_t)y, 0 },
            .imageExtent = { W, 1, 1 },
         };
      }
      vkCmdCopyImageToBuffer(cb_cpy, img_loop.img,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             rb_loop.buf, NUM_ROWS, regions);
      VK_TRY(ctx, vkEndCommandBuffer(cb_cpy));
   }

   /* Final agir 1024x1024 (4 MB) render + tam kopya */
   uint8_t fr, fg, fb_c, fa;
   round_rgba(999, 5, &fr, &fg, &fb_c, &fa);
   const uint32_t exp_final = pack_rgba(fr, fg, fb_c, fa);
   {
      VkCommandBuffer cb_final = cbs[ROUNDS * 2u];
      VkClearValue cv;
      memset(&cv, 0, sizeof(cv));
      cv.color = make_color_unorm(fr, fg, fb_c, fa);

      VK_TRY(ctx, vkBeginCommandBuffer(cb_final, &bi));
      cmd_img_barrier(ctx, cb_final, img_final.img,
                      VK_PIPELINE_STAGE_2_NONE,
                      VK_ACCESS_2_NONE,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

      VkRenderPassBeginInfo rpbi = {
         .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
         .renderPass = rp_final.rp,
         .framebuffer = rp_final.fb,
         .renderArea = { { 0, 0 }, { FW, FH } },
         .clearValueCount = 1,
         .pClearValues = &cv,
      };
      vkCmdBeginRenderPass(cb_final, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
      vkCmdEndRenderPass(cb_final);

      cmd_img_barrier(ctx, cb_final, img_final.img,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

      VkBufferImageCopy full_copy = {
         .bufferOffset = 0,
         .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
         .imageOffset = { 0, 0, 0 },
         .imageExtent = { FW, FH, 1 },
      };
      vkCmdCopyImageToBuffer(cb_final, img_final.img,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             rb_final.buf, 1, &full_copy);
      VK_TRY(ctx, vkEndCommandBuffer(cb_final));
   }

   /* Tum zinciri tek seferde, arada hic fence beklemeden gonder */
   uint64_t tl_val = 0;
   uint32_t bin_idx = 0;
   for (uint32_t r = 0; r < ROUNDS; r++) {
      VkSemaphore sem_a = bin_sems[bin_idx++];
      VkSemaphore sem_b = bin_sems[bin_idx++];

      /* 1) Render -> signal binary sem_a */
      VkSemaphoreSubmitInfo w_tl = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = tl_sem,
         .value = tl_val,
         .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
      };
      VkSemaphoreSubmitInfo s_bin_a = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = sem_a,
         .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
      };
      VK_TRY(ctx, submit_one_cb(ctx, cbs[r * 2u + 0u],
                                (r > 0) ? &w_tl : NULL, &s_bin_a,
                                VK_NULL_HANDLE));

      /* 2) Bos submit: wait binary sem_a -> signal timeline */
      VkPipelineStageFlags2 st = (r & 1u) ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
                                          : VK_PIPELINE_STAGE_2_TRANSFER_BIT;
      VkSemaphoreSubmitInfo w_bin_a = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = sem_a,
         .stageMask = st,
      };
      VkSemaphoreSubmitInfo s_tl1 = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = tl_sem,
         .value = ++tl_val,
         .stageMask = st,
      };
      VK_TRY(ctx, submit_empty(ctx, &w_bin_a, &s_tl1, VK_NULL_HANDLE));

      /* Tur 15'te 20 ardisik bos submit (timeline <-> binary) */
      if (r == 15u) {
         for (uint32_t e = 0; e < BURST_PAIRS; e++) {
            VkSemaphore sb = bin_sems[bin_idx++];
            VkSemaphoreSubmitInfo wt = {
               .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
               .semaphore = tl_sem,
               .value = tl_val,
               .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            };
            VkSemaphoreSubmitInfo sb_sig = {
               .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
               .semaphore = sb,
               .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            };
            VK_TRY(ctx, submit_empty(ctx, &wt, &sb_sig, VK_NULL_HANDLE));

            VkSemaphoreSubmitInfo sb_wait = {
               .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
               .semaphore = sb,
               .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            };
            VkSemaphoreSubmitInfo st_sig = {
               .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
               .semaphore = tl_sem,
               .value = ++tl_val,
               .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
            };
            VK_TRY(ctx, submit_empty(ctx, &sb_wait, &st_sig, VK_NULL_HANDLE));
         }
      }

      /* 3) Kopya: wait timeline -> signal binary sem_b */
      VkSemaphoreSubmitInfo w_tl_cpy = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = tl_sem,
         .value = tl_val,
         .stageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
      };
      VkSemaphoreSubmitInfo s_bin_b = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = sem_b,
         .stageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
      };
      VK_TRY(ctx, submit_one_cb(ctx, cbs[r * 2u + 1u], &w_tl_cpy, &s_bin_b,
                                VK_NULL_HANDLE));

      /* 4) Bos submit: wait binary sem_b -> signal timeline */
      VkSemaphoreSubmitInfo w_bin_b = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = sem_b,
         .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      };
      VkSemaphoreSubmitInfo s_tl2 = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = tl_sem,
         .value = ++tl_val,
         .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      };
      VK_TRY(ctx, submit_empty(ctx, &w_bin_b, &s_tl2, VK_NULL_HANDLE));
   }

   /* Final agir submit -> binary -> bos submit 1 -> bos submit 2 + FENCE */
   VkSemaphore sem_final = bin_sems[bin_idx++];
   {
      VkSemaphoreSubmitInfo w_last = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = tl_sem,
         .value = tl_val,
         .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
      };
      VkSemaphoreSubmitInfo s_fin = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = sem_final,
         .stageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
      };
      VK_TRY(ctx, submit_one_cb(ctx, cbs[ROUNDS * 2u], &w_last, &s_fin,
                                VK_NULL_HANDLE));
   }

   const uint64_t v_final_1 = ++tl_val;
   {
      VkSemaphoreSubmitInfo w_fin = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = sem_final,
         .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      };
      VkSemaphoreSubmitInfo s_v1 = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = tl_sem,
         .value = v_final_1,
         .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      };
      VK_TRY(ctx, submit_empty(ctx, &w_fin, &s_v1, VK_NULL_HANDLE));
   }

   const uint64_t v_final_2 = ++tl_val;
   {
      VkSemaphoreSubmitInfo w_v1 = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = tl_sem,
         .value = v_final_1,
         .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      };
      VkSemaphoreSubmitInfo s_v2 = {
         .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
         .semaphore = tl_sem,
         .value = v_final_2,
         .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
      };
      VK_TRY(ctx, submit_empty(ctx, &w_v1, &s_v2, fence));
   }

   /* FENCE BEKLENDIKTEN HEMEN SONRA (vkQueueWaitIdle OLMADAN) DOGRULA */
   VK_TRY(ctx, vkWaitForFences(ctx->dev, 1, &fence, VK_TRUE, UINT64_MAX));
   VK_TRY(ctx, buf_invalidate(ctx, &rb_final));
   VK_TRY(ctx, buf_invalidate(ctx, &rb_loop));

   uint64_t cur_tl = 0;
   VK_TRY(ctx, ctx->pfnGetSemaphoreCounterValue(ctx->dev, tl_sem, &cur_tl));
   if (cur_tl < v_final_1) {
      res.errors++;
      printf("  [TEST 4] timeline sayaci erken fence: beklenen>=%" PRIu64
             " gelen=%" PRIu64 "\n",
             v_final_1, cur_tl);
   }

   /* Final 4 MB tamponu SONDAN BASA kontrol et (erken fence'i aninda yakalar) */
   uint32_t logged = 0;
   {
      const uint32_t *pf = (const uint32_t *)rb_final.map;
      bool final_logged = false;
      for (uint32_t idx = FW * FH; idx > 0; idx--) {
         uint32_t i = idx - 1u;
         uint32_t got = pf[i];
         if (got != exp_final) {
            res.errors++;
            if (!final_logged && logged < MAX_LOG_MISMATCHES) {
               printf("  [TEST 4] final 4MB (%u,%u): beklenen=0x%08X "
                      "gelen=0x%08X (erken fence?)\n",
                      i % FW, i / FW, exp_final, got);
               final_logged = true;
               logged++;
            }
         }
      }
   }

   /* 32 turun tamamini dogrula */
   {
      const uint32_t *px = (const uint32_t *)rb_loop.map;
      for (uint32_t r = 0; r < ROUNDS; r++) {
         uint8_t cr, cg, cb_c, ca;
         round_rgba(r, 5, &cr, &cg, &cb_c, &ca);
         uint32_t exp = pack_rgba(cr, cg, cb_c, ca);

         bool round_logged = false;
         for (uint32_t k = 0; k < NUM_ROWS; k++) {
            uint32_t y = (k == NUM_ROWS - 1u) ? (H - 1u) : (k * 32u);
            const uint32_t *row = px + ((size_t)r * NUM_ROWS + k) * W;
            for (uint32_t x = 0; x < W; x++) {
               uint32_t got = row[x];
               if (got != exp) {
                  res.errors++;
                  if (!round_logged && logged < MAX_LOG_MISMATCHES) {
                     printf("  [TEST 4] tur %u (%u,%u): beklenen=0x%08X "
                            "gelen=0x%08X\n",
                            r, x, y, exp, got);
                     round_logged = true;
                     logged++;
                  }
               }
            }
         }
      }
   }

cleanup:
   if (!ctx->device_lost && ctx->dev != VK_NULL_HANDLE)
      vkQueueWaitIdle(ctx->queue);
   if (fence != VK_NULL_HANDLE)
      vkDestroyFence(ctx->dev, fence, NULL);
   if (bin_sems) {
      for (uint32_t i = 0; i < num_bin_sems; i++) {
         if (bin_sems[i] != VK_NULL_HANDLE)
            vkDestroySemaphore(ctx->dev, bin_sems[i], NULL);
      }
      free(bin_sems);
   }
   if (tl_sem != VK_NULL_HANDLE)
      vkDestroySemaphore(ctx->dev, tl_sem, NULL);
   free(cbs);
   if (pool != VK_NULL_HANDLE)
      vkDestroyCommandPool(ctx->dev, pool, NULL);
   destroy_buffer(ctx, &rb_final);
   destroy_buffer(ctx, &rb_loop);
   destroy_classic_rp_fb(ctx, &rp_final);
   destroy_classic_rp_fb(ctx, &rp_loop);
   destroy_image(ctx, &img_final);
   destroy_image(ctx, &img_loop);
   res.status = (res.errors == 0) ? TEST_STATUS_OK : TEST_STATUS_FAIL;
   return res;
}

/* =========================================================================
 * TEST 5: Occlusion (ve destekleniyorsa Timestamp) query:
 *         vkCmdCopyQueryPoolResults sonra AYRI submit'te kopya
 * - Her tur (64 tur, 192 ayri submit):
 *   Submit 1: tmp_buf zehirle (vkCmdFillBuffer) + ResetQueryPool +
 *             512x512 render icinde BeginQuery/EndQuery (0 draw -> count=0)
 *   Submit 2: WAW bariyeri + vkCmdCopyQueryPoolResults (64|WAIT|AVAIL)
 *   Submit 3: RAW bariyeri (TRANSFER_WRITE->TRANSFER_READ) + vkCmdCopyBuffer
 *             (tmp_buf -> readback_buf[r])
 * - En sonda tek fence. Timestamp query destekleniyorsa ek olarak test edilir.
 * ========================================================================= */
static TestResult test5_query_copy(Ctx *ctx)
{
   TestResult res = { TEST_STATUS_OK, 0, NULL };
   if (!ctx->has_sync2) {
      res.status = TEST_STATUS_SKIP;
      res.skip_reason = "synchronization2 desteklenmiyor";
      return res;
   }

   const uint32_t W = 512, H = 512;
   const uint32_t ROUNDS = 64;
   const uint64_t RB_POISON = 0xCAFEBABECAFEBABEULL;

   Image img = { 0 };
   ClassicRP rp = { 0 };
   Buffer tmp_buf = { 0 };
   Buffer rb_buf = { 0 };
   VkQueryPool oq_pool = VK_NULL_HANDLE;
   VkQueryPool ts_pool = VK_NULL_HANDLE;
   VkCommandPool pool = VK_NULL_HANDLE;
   VkCommandBuffer *cbs = NULL;
   VkFence fence = VK_NULL_HANDLE;

   const bool test_ts =
      (ctx->timestamp_valid_bits > 0 && ctx->pfnCmdWriteTimestamp2 != NULL);
   const uint32_t ts_rounds = test_ts ? 32u : 0u;
   const uint32_t total_rounds = ROUNDS + ts_rounds;

   VK_TRY(ctx, create_image(ctx, W, H,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                               VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                            &img));
   VK_TRY(ctx, create_classic_rp_fb(ctx, &img, &rp));
   VK_TRY(ctx, create_buffer(ctx, 64,
                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             false, &tmp_buf));
   VK_TRY(ctx, create_buffer(ctx, (VkDeviceSize)total_rounds * 16u,
                             VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, &rb_buf));

   {
      uint64_t *p = (uint64_t *)rb_buf.map;
      for (uint32_t i = 0; i < total_rounds * 2u; i++)
         p[i] = RB_POISON;
      VK_TRY(ctx, buf_flush(ctx, &rb_buf));
   }

   VkQueryPoolCreateInfo qpci = {
      .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
      .queryType = VK_QUERY_TYPE_OCCLUSION,
      .queryCount = ROUNDS,
   };
   VK_TRY(ctx, vkCreateQueryPool(ctx->dev, &qpci, NULL, &oq_pool));

   if (test_ts) {
      VkQueryPoolCreateInfo tspci = {
         .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
         .queryType = VK_QUERY_TYPE_TIMESTAMP,
         .queryCount = ts_rounds,
      };
      VK_TRY(ctx, vkCreateQueryPool(ctx->dev, &tspci, NULL, &ts_pool));
   } else {
      printf("  [TEST 5] Not: timestamp query desteklenmiyor "
             "(timestampValidBits=0), occlusion query test ediliyor.\n");
   }

   VkCommandPoolCreateInfo cpci = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .queueFamilyIndex = ctx->queue_family,
   };
   VK_TRY(ctx, vkCreateCommandPool(ctx->dev, &cpci, NULL, &pool));

   cbs = calloc(total_rounds * 3u, sizeof(*cbs));
   if (!cbs) {
      res.errors++;
      goto cleanup;
   }
   VkCommandBufferAllocateInfo cbai = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = total_rounds * 3u,
   };
   VK_TRY(ctx, vkAllocateCommandBuffers(ctx->dev, &cbai, cbs));

   VkFenceCreateInfo fci = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
   VK_TRY(ctx, vkCreateFence(ctx->dev, &fci, NULL, &fence));

   const VkCommandBufferBeginInfo bi = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
   };
   const VkQueryResultFlags qflags =
      VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT |
      VK_QUERY_RESULT_WITH_AVAILABILITY_BIT;

   /* Occlusion query turlari */
   for (uint32_t r = 0; r < ROUNDS; r++) {
      uint32_t poison32 = 0xDE000000u | (r + 1u);
      uint8_t cr, cg, cb_c, ca;
      round_rgba(r, 6, &cr, &cg, &cb_c, &ca);
      VkClearValue cv;
      memset(&cv, 0, sizeof(cv));
      cv.color = make_color_unorm(cr, cg, cb_c, ca);

      VkCommandBuffer cb0 = cbs[r * 3u + 0u];
      VkCommandBuffer cb1 = cbs[r * 3u + 1u];
      VkCommandBuffer cb2 = cbs[r * 3u + 2u];

      /* Submit 1: tmp_buf zehirle + query reset + render + Begin/EndQuery */
      VK_TRY(ctx, vkBeginCommandBuffer(cb0, &bi));
      if (r > 0) {
         cmd_buf_barrier(ctx, cb0, tmp_buf.buf, 0, 16,
                         VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                         VK_ACCESS_2_TRANSFER_READ_BIT,
                         VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                         VK_ACCESS_2_TRANSFER_WRITE_BIT);
      }
      vkCmdFillBuffer(cb0, tmp_buf.buf, 0, 16, poison32);
      vkCmdResetQueryPool(cb0, oq_pool, r, 1);

      cmd_img_barrier(
         ctx, cb0, img.img,
         (r == 0) ? VK_PIPELINE_STAGE_2_NONE
                  : VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
         (r == 0) ? VK_ACCESS_2_NONE : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
         (r == 0) ? VK_IMAGE_LAYOUT_UNDEFINED
                  : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

      VkRenderPassBeginInfo rpbi = {
         .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
         .renderPass = rp.rp,
         .framebuffer = rp.fb,
         .renderArea = { { 0, 0 }, { W, H } },
         .clearValueCount = 1,
         .pClearValues = &cv,
      };
      vkCmdBeginRenderPass(cb0, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
      vkCmdBeginQuery(cb0, oq_pool, r, 0);
      vkCmdEndQuery(cb0, oq_pool, r);
      vkCmdEndRenderPass(cb0);
      VK_TRY(ctx, vkEndCommandBuffer(cb0));

      /* Submit 2: WAW bariyeri + vkCmdCopyQueryPoolResults */
      VK_TRY(ctx, vkBeginCommandBuffer(cb1, &bi));
      cmd_buf_barrier(ctx, cb1, tmp_buf.buf, 0, 16,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT);
      vkCmdCopyQueryPoolResults(cb1, oq_pool, r, 1, tmp_buf.buf, 0, 16, qflags);
      VK_TRY(ctx, vkEndCommandBuffer(cb1));

      /* Submit 3: RAW bariyeri + ayri submit'te vkCmdCopyBuffer */
      VK_TRY(ctx, vkBeginCommandBuffer(cb2, &bi));
      cmd_buf_barrier(ctx, cb2, tmp_buf.buf, 0, 16,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT);
      VkBufferCopy bc = {
         .srcOffset = 0,
         .dstOffset = (VkDeviceSize)r * 16u,
         .size = 16,
      };
      vkCmdCopyBuffer(cb2, tmp_buf.buf, rb_buf.buf, 1, &bc);
      VK_TRY(ctx, vkEndCommandBuffer(cb2));
   }

   /* Destekleniyorsa Timestamp query turlari */
   for (uint32_t t = 0; t < ts_rounds; t++) {
      uint32_t r = ROUNDS + t;
      uint32_t poison32 = 0xDF000000u | (t + 1u);
      uint8_t cr, cg, cb_c, ca;
      round_rgba(t, 7, &cr, &cg, &cb_c, &ca);
      VkClearValue cv;
      memset(&cv, 0, sizeof(cv));
      cv.color = make_color_unorm(cr, cg, cb_c, ca);

      VkCommandBuffer cb0 = cbs[r * 3u + 0u];
      VkCommandBuffer cb1 = cbs[r * 3u + 1u];
      VkCommandBuffer cb2 = cbs[r * 3u + 2u];

      VK_TRY(ctx, vkBeginCommandBuffer(cb0, &bi));
      cmd_buf_barrier(ctx, cb0, tmp_buf.buf, 0, 16,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT);
      vkCmdFillBuffer(cb0, tmp_buf.buf, 0, 16, poison32);
      vkCmdResetQueryPool(cb0, ts_pool, t, 1);

      cmd_img_barrier(ctx, cb0, img.img,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

      VkRenderPassBeginInfo rpbi = {
         .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
         .renderPass = rp.rp,
         .framebuffer = rp.fb,
         .renderArea = { { 0, 0 }, { W, H } },
         .clearValueCount = 1,
         .pClearValues = &cv,
      };
      vkCmdBeginRenderPass(cb0, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
      vkCmdEndRenderPass(cb0);
      ctx->pfnCmdWriteTimestamp2(cb0,
                                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 ts_pool, t);
      VK_TRY(ctx, vkEndCommandBuffer(cb0));

      VK_TRY(ctx, vkBeginCommandBuffer(cb1, &bi));
      cmd_buf_barrier(ctx, cb1, tmp_buf.buf, 0, 16,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT);
      vkCmdCopyQueryPoolResults(cb1, ts_pool, t, 1, tmp_buf.buf, 0, 16, qflags);
      VK_TRY(ctx, vkEndCommandBuffer(cb1));

      VK_TRY(ctx, vkBeginCommandBuffer(cb2, &bi));
      cmd_buf_barrier(ctx, cb2, tmp_buf.buf, 0, 16,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT);
      VkBufferCopy bc = {
         .srcOffset = 0,
         .dstOffset = (VkDeviceSize)r * 16u,
         .size = 16,
      };
      vkCmdCopyBuffer(cb2, tmp_buf.buf, rb_buf.buf, 1, &bc);
      VK_TRY(ctx, vkEndCommandBuffer(cb2));
   }

   for (uint32_t i = 0; i < total_rounds * 3u; i++) {
      VkFence f = (i == total_rounds * 3u - 1u) ? fence : VK_NULL_HANDLE;
      VK_TRY(ctx, submit_one_cb(ctx, cbs[i], NULL, NULL, f));
   }

   VK_TRY(ctx, vkWaitForFences(ctx->dev, 1, &fence, VK_TRUE, UINT64_MAX));
   VK_TRY(ctx, buf_invalidate(ctx, &rb_buf));

   const uint64_t *qres = (const uint64_t *)rb_buf.map;
   uint32_t logged = 0;
   for (uint32_t r = 0; r < ROUNDS; r++) {
      uint32_t poison32 = 0xDE000000u | (r + 1u);
      uint64_t poison64 = ((uint64_t)poison32 << 32) | (uint64_t)poison32;
      uint64_t count = qres[r * 2u + 0u];
      uint64_t avail = qres[r * 2u + 1u];

      bool ok = (count == 0ULL && avail != 0ULL && avail != poison64 &&
                 avail != RB_POISON && (uint32_t)avail != poison32);
      if (!ok) {
         res.errors++;
         if (logged < MAX_LOG_MISMATCHES) {
            printf("  [TEST 5] occlusion tur %u: beklenen=(count=0, avail!=0) "
                   "gelen=(count=0x%016" PRIX64 ", avail=0x%016" PRIX64 ") "
                   "zehir=0x%016" PRIX64 "\n",
                   r, count, avail, poison64);
            logged++;
         }
      }
   }

   for (uint32_t t = 0; t < ts_rounds; t++) {
      uint32_t r = ROUNDS + t;
      uint32_t poison32 = 0xDF000000u | (t + 1u);
      uint64_t poison64 = ((uint64_t)poison32 << 32) | (uint64_t)poison32;
      uint64_t ts = qres[r * 2u + 0u];
      uint64_t avail = qres[r * 2u + 1u];

      bool ok = (ts != poison64 && ts != RB_POISON && avail != 0ULL &&
                 avail != poison64 && avail != RB_POISON &&
                 (uint32_t)avail != poison32);
      if (!ok) {
         res.errors++;
         if (logged < MAX_LOG_MISMATCHES) {
            printf("  [TEST 5] timestamp tur %u: beklenen=(ts!=zehir, avail!=0) "
                   "gelen=(ts=0x%016" PRIX64 ", avail=0x%016" PRIX64 ")\n",
                   t, ts, avail);
            logged++;
         }
      }
   }

cleanup:
   if (!ctx->device_lost && ctx->dev != VK_NULL_HANDLE)
      vkQueueWaitIdle(ctx->queue);
   if (fence != VK_NULL_HANDLE)
      vkDestroyFence(ctx->dev, fence, NULL);
   free(cbs);
   if (pool != VK_NULL_HANDLE)
      vkDestroyCommandPool(ctx->dev, pool, NULL);
   if (ts_pool != VK_NULL_HANDLE)
      vkDestroyQueryPool(ctx->dev, ts_pool, NULL);
   if (oq_pool != VK_NULL_HANDLE)
      vkDestroyQueryPool(ctx->dev, oq_pool, NULL);
   destroy_buffer(ctx, &rb_buf);
   destroy_buffer(ctx, &tmp_buf);
   destroy_classic_rp_fb(ctx, &rp);
   destroy_image(ctx, &img);
   res.status = (res.errors == 0) ? TEST_STATUS_OK : TEST_STATUS_FAIL;
   return res;
}

/* =========================================================================
 * TEST 6: vkQueueWaitIdle hemen ardindan CPU okumasi (fence yok)
 * - 16 tur; her turda hic fence olmadan 5 ardisik agir submit:
 *   0) 1024x1024 TRANSFER clear
 *   1) Dynamic rendering LOAD_OP_LOAD + occlusion query + kismi clear
 *   2) 1024x1024 tam goruntu kopyasi (4 MB -> verify_img)
 *   3) 4 MB FillBuffer + CopyBuffer (-> verify_xfer)
 *   4) vkCmdCopyQueryPoolResults (-> verify_query)
 * - Hemen vkQueueWaitIdle(queue) ve hemen ardindan CPU'da sondan basa
 *   tam dogrulama.
 * ========================================================================= */
static TestResult test6_queue_wait_idle(Ctx *ctx)
{
   TestResult res = { TEST_STATUS_OK, 0, NULL };
   if (!ctx->has_sync2 || !ctx->has_dyn) {
      res.status = TEST_STATUS_SKIP;
      res.skip_reason = "synchronization2 veya dynamicRendering desteklenmiyor";
      return res;
   }

   const uint32_t W = 1024, H = 1024;
   const uint32_t RX = 256, RY = 256, RW = 512, RH = 512;
   const uint32_t ITERS = 16;
   const VkDeviceSize buf_bytes = (VkDeviceSize)W * H * 4u; /* 4 MB */

   Image img = { 0 };
   Buffer verify_img = { 0 };
   Buffer scratch_xfer = { 0 };
   Buffer verify_xfer = { 0 };
   Buffer verify_query = { 0 };
   VkQueryPool oq_pool = VK_NULL_HANDLE;
   VkCommandPool pool = VK_NULL_HANDLE;
   VkCommandBuffer cbs[5] = { 0 };

   VK_TRY(ctx, create_image(ctx, W, H,
                            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                               VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                               VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                            &img));
   VK_TRY(ctx, create_buffer(ctx, buf_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             true, &verify_img));
   VK_TRY(ctx, create_buffer(ctx, buf_bytes,
                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             false, &scratch_xfer));
   VK_TRY(ctx, create_buffer(ctx, buf_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             true, &verify_xfer));
   VK_TRY(ctx, create_buffer(ctx, 16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true,
                             &verify_query));

   VkQueryPoolCreateInfo qpci = {
      .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
      .queryType = VK_QUERY_TYPE_OCCLUSION,
      .queryCount = ITERS,
   };
   VK_TRY(ctx, vkCreateQueryPool(ctx->dev, &qpci, NULL, &oq_pool));

   VkCommandPoolCreateInfo cpci = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
      .queueFamilyIndex = ctx->queue_family,
   };
   VK_TRY(ctx, vkCreateCommandPool(ctx->dev, &cpci, NULL, &pool));

   VkCommandBufferAllocateInfo cbai = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
      .commandPool = pool,
      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
      .commandBufferCount = 5,
   };
   VK_TRY(ctx, vkAllocateCommandBuffers(ctx->dev, &cbai, cbs));

   const VkImageSubresourceRange full_range = {
      .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
      .baseMipLevel = 0,
      .levelCount = 1,
      .baseArrayLayer = 0,
      .layerCount = 1,
   };
   const VkCommandBufferBeginInfo bi = {
      .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
   };
   const VkQueryResultFlags qflags =
      VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT |
      VK_QUERY_RESULT_WITH_AVAILABILITY_BIT;

   uint32_t logged = 0;

   for (uint32_t iter = 0; iter < ITERS; iter++) {
      if (iter > 0)
         VK_TRY(ctx, vkResetCommandPool(ctx->dev, pool, 0));

      uint32_t poison_img = 0x5A000000u | (iter + 1u);
      uint32_t poison_xfer = 0xA5000000u | (iter + 1u);
      uint64_t poison_q64 =
         ((uint64_t)(0xE6000000u | (iter + 1u)) << 32) |
         (uint64_t)(0xE6000000u | (iter + 1u));

      uint32_t *p_img = (uint32_t *)verify_img.map;
      uint32_t *p_xfer = (uint32_t *)verify_xfer.map;
      uint64_t *p_q = (uint64_t *)verify_query.map;
      for (uint32_t i = 0; i < W * H; i++) {
         p_img[i] = poison_img;
         p_xfer[i] = poison_xfer;
      }
      p_q[0] = poison_q64;
      p_q[1] = poison_q64;
      VK_TRY(ctx, buf_flush(ctx, &verify_img));
      VK_TRY(ctx, buf_flush(ctx, &verify_xfer));
      VK_TRY(ctx, buf_flush(ctx, &verify_query));

      uint8_t br, bg, bb, ba, fr, fg, fb, fa;
      round_rgba(iter, 8, &br, &bg, &bb, &ba);
      round_rgba(iter, 9, &fr, &fg, &fb, &fa);
      VkClearColorValue bg_col = make_color_unorm(br, bg, bb, ba);
      VkClearColorValue fg_col = make_color_unorm(fr, fg, fb, fa);
      uint32_t exp_bg = pack_rgba(br, bg, bb, ba);
      uint32_t exp_fg = pack_rgba(fr, fg, fb, fa);
      uint32_t fill_val = 0x71000000u ^ ((iter + 1u) * 0x01030507u);

      /* Submit 0: 1024x1024 TRANSFER clear */
      VK_TRY(ctx, vkBeginCommandBuffer(cbs[0], &bi));
      cmd_img_barrier(
         ctx, cbs[0], img.img,
         (iter == 0) ? VK_PIPELINE_STAGE_2_NONE
                     : VK_PIPELINE_STAGE_2_TRANSFER_BIT,
         (iter == 0) ? VK_ACCESS_2_NONE : VK_ACCESS_2_TRANSFER_READ_BIT,
         VK_PIPELINE_STAGE_2_TRANSFER_BIT,
         VK_ACCESS_2_TRANSFER_WRITE_BIT,
         (iter == 0) ? VK_IMAGE_LAYOUT_UNDEFINED
                     : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      vkCmdClearColorImage(cbs[0], img.img,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           &bg_col, 1, &full_range);
      VK_TRY(ctx, vkEndCommandBuffer(cbs[0]));

      /* Submit 1: Dynamic rendering LOAD_OP_LOAD + query + kismi clear */
      VK_TRY(ctx, vkBeginCommandBuffer(cbs[1], &bi));
      cmd_img_barrier(ctx, cbs[1], img.img,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT |
                         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
      vkCmdResetQueryPool(cbs[1], oq_pool, iter, 1);

      VkRenderingAttachmentInfo att = {
         .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
         .imageView = img.view,
         .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
         .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
         .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
      };
      VkRenderingInfo ri = {
         .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
         .renderArea = { { 0, 0 }, { W, H } },
         .layerCount = 1,
         .colorAttachmentCount = 1,
         .pColorAttachments = &att,
      };
      ctx->pfnCmdBeginRendering(cbs[1], &ri);
      vkCmdBeginQuery(cbs[1], oq_pool, iter, 0);
      vkCmdEndQuery(cbs[1], oq_pool, iter);

      VkClearAttachment catt = {
         .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
         .colorAttachment = 0,
         .clearValue = { .color = fg_col },
      };
      VkClearRect crect = {
         .rect = { { (int32_t)RX, (int32_t)RY }, { RW, RH } },
         .baseArrayLayer = 0,
         .layerCount = 1,
      };
      vkCmdClearAttachments(cbs[1], 1, &catt, 1, &crect);
      ctx->pfnCmdEndRendering(cbs[1]);
      VK_TRY(ctx, vkEndCommandBuffer(cbs[1]));

      /* Submit 2: 4 MB tam goruntu kopyasi */
      VK_TRY(ctx, vkBeginCommandBuffer(cbs[2], &bi));
      cmd_img_barrier(ctx, cbs[2], img.img,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                      VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      VkBufferImageCopy full_copy = {
         .bufferOffset = 0,
         .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
         .imageOffset = { 0, 0, 0 },
         .imageExtent = { W, H, 1 },
      };
      vkCmdCopyImageToBuffer(cbs[2], img.img,
                             VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             verify_img.buf, 1, &full_copy);
      VK_TRY(ctx, vkEndCommandBuffer(cbs[2]));

      /* Submit 3: 4 MB buffer fill + copy */
      VK_TRY(ctx, vkBeginCommandBuffer(cbs[3], &bi));
      vkCmdFillBuffer(cbs[3], scratch_xfer.buf, 0, buf_bytes, fill_val);
      cmd_buf_barrier(ctx, cbs[3], scratch_xfer.buf, 0, buf_bytes,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT);
      VkBufferCopy bc = { .srcOffset = 0, .dstOffset = 0, .size = buf_bytes };
      vkCmdCopyBuffer(cbs[3], scratch_xfer.buf, verify_xfer.buf, 1, &bc);
      VK_TRY(ctx, vkEndCommandBuffer(cbs[3]));

      /* Submit 4: Query sonucu kopyasi (QUERY isi icin QueueWaitIdle testi) */
      VK_TRY(ctx, vkBeginCommandBuffer(cbs[4], &bi));
      vkCmdCopyQueryPoolResults(cbs[4], oq_pool, iter, 1, verify_query.buf, 0,
                                16, qflags);
      VK_TRY(ctx, vkEndCommandBuffer(cbs[4]));

      /* 5 submit, FENCE YOK */
      for (uint32_t s = 0; s < 5; s++)
         VK_TRY(ctx, submit_one_cb(ctx, cbs[s], NULL, NULL, VK_NULL_HANDLE));

      /* vkQueueWaitIdle ve HEMEN ARDINDAN OKUMA */
      VK_TRY(ctx, vkQueueWaitIdle(ctx->queue));
      VK_TRY(ctx, buf_invalidate(ctx, &verify_query));
      VK_TRY(ctx, buf_invalidate(ctx, &verify_xfer));
      VK_TRY(ctx, buf_invalidate(ctx, &verify_img));

      /* 1) Query sonucu */
      {
         uint64_t cnt = p_q[0];
         uint64_t av = p_q[1];
         if (!(cnt == 0ULL && av != 0ULL && av != poison_q64)) {
            res.errors++;
            if (logged < MAX_LOG_MISMATCHES) {
               printf("  [TEST 6] tur %u query: beklenen=(0, avail!=0) "
                      "gelen=(0x%016" PRIX64 ", 0x%016" PRIX64 ")\n",
                      iter, cnt, av);
               logged++;
            }
         }
      }

      /* 2) 4 MB transfer tamponu (sondan basa) */
      {
         bool xfer_logged = false;
         for (uint32_t idx = W * H; idx > 0; idx--) {
            uint32_t i = idx - 1u;
            uint32_t got = p_xfer[i];
            if (got != fill_val) {
               res.errors++;
               if (!xfer_logged && logged < MAX_LOG_MISMATCHES) {
                  printf("  [TEST 6] tur %u xfer[%u]: beklenen=0x%08X "
                         "gelen=0x%08X\n",
                         iter, i, fill_val, got);
                  xfer_logged = true;
                  logged++;
               }
            }
         }
      }

      /* 3) 4 MB goruntu tamponu (sondan basa) */
      {
         bool img_logged = false;
         for (uint32_t y_rev = H; y_rev > 0; y_rev--) {
            uint32_t y = y_rev - 1u;
            const uint32_t *row = p_img + (size_t)y * W;
            for (uint32_t x_rev = W; x_rev > 0; x_rev--) {
               uint32_t x = x_rev - 1u;
               bool in_rect =
                  (x >= RX && x < RX + RW && y >= RY && y < RY + RH);
               uint32_t exp = in_rect ? exp_fg : exp_bg;
               uint32_t got = row[x];
               if (got != exp) {
                  res.errors++;
                  if (!img_logged && logged < MAX_LOG_MISMATCHES) {
                     printf("  [TEST 6] tur %u img(%u,%u %s): beklenen=0x%08X "
                            "gelen=0x%08X\n",
                            iter, x, y, in_rect ? "ic" : "dis", exp, got);
                     img_logged = true;
                     logged++;
                  }
               }
            }
         }
      }
   }

cleanup:
   if (!ctx->device_lost && ctx->dev != VK_NULL_HANDLE)
      vkQueueWaitIdle(ctx->queue);
   if (pool != VK_NULL_HANDLE)
      vkDestroyCommandPool(ctx->dev, pool, NULL);
   if (oq_pool != VK_NULL_HANDLE)
      vkDestroyQueryPool(ctx->dev, oq_pool, NULL);
   destroy_buffer(ctx, &verify_query);
   destroy_buffer(ctx, &verify_xfer);
   destroy_buffer(ctx, &scratch_xfer);
   destroy_buffer(ctx, &verify_img);
   destroy_image(ctx, &img);
   res.status = (res.errors == 0) ? TEST_STATUS_OK : TEST_STATUS_FAIL;
   return res;
}

typedef TestResult (*TestFn)(Ctx *);

int main(void)
{
   Ctx ctx;
   if (!ctx_init(&ctx)) {
      printf("TOPLAM HATA: 1\n");
      ctx_destroy(&ctx);
      return 1;
   }

   static const TestFn tests[6] = {
      test1_transfer_render_transfer,
      test2_classic_renderpass_64,
      test3_transitive_barrier,
      test4_semaphores_empty_submits_fence,
      test5_query_copy,
      test6_queue_wait_idle,
   };

   uint64_t total_errors = 0;

   for (int i = 0; i < 6; i++) {
      TestResult r;
      if (ctx.device_lost) {
         r.status = TEST_STATUS_FAIL;
         r.errors = 1;
         r.skip_reason = NULL;
         printf("  [TEST %d] Onceki testte VK_ERROR_DEVICE_LOST olustu.\n",
                i + 1);
      } else {
         r = tests[i](&ctx);
      }

      if (r.status == TEST_STATUS_SKIP) {
         printf("TEST %d: ATLANDI (%s)\n", i + 1,
                r.skip_reason ? r.skip_reason : "desteklenmiyor");
      } else if (r.status == TEST_STATUS_OK) {
         printf("TEST %d: TAMAM (0 hata)\n", i + 1);
      } else {
         printf("TEST %d: HATA (%" PRIu64 " hata)\n", i + 1, r.errors);
         total_errors += r.errors;
      }
      fflush(stdout);
   }

   ctx_destroy(&ctx);

   printf("TOPLAM HATA: %" PRIu64 "\n", total_errors);
   fflush(stdout);
   return (total_errors > 0) ? 1 : 0;
}
