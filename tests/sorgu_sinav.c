/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
// Gorunurluk sorgusu sinavi: hangi durumda "hazir" isareti yaziliyor? (host okumasi, kopya golgelendiricisi yok)
// glslangValidator -V -S vert ... --vn vs_spv -o sv.h ; gcc -O1 sorgu_sinav.c -o sorgu_sinav -lvulkan
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sv.h"
#include "sf.h"
#define T(x) do { VkResult r_ = (x); if (r_) { printf("HATA %d satir %d\n", r_, __LINE__); exit(1); } } while (0)
enum { BOS, TEMIZLE, DISTA_CIZIM, ICTE_CIZIM, IKI_SORGU, PASS_DISI, PASSSIZ, HOST_RESET, ARDISIK, N };
static const char *ad[N] = { "bos sorgu", "sorguda ClearAttachments", "cizim sorgudan once", "cizim sorguda", "bos + cizimli iki sorgu",
	"sorgu pass'i sariyor", "hic pass yok", "bos sorgu, host reset", "sorgusuz pass'ten sonra bos sorgu" };
int main(void)
{
	VkInstance in; VkPhysicalDevice pd; VkDevice d; VkQueue q; uint32_t n = 1;
	VkApplicationInfo ai = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_2 };
	T(vkCreateInstance(&(VkInstanceCreateInfo){ .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &ai }, 0, &in));
	VkResult e = vkEnumeratePhysicalDevices(in, &n, &pd); if (e && e != VK_INCOMPLETE) T(e);
	VkPhysicalDeviceProperties pp; vkGetPhysicalDeviceProperties(pd, &pp); printf("%s\n", pp.deviceName);
	float pr = 1; VkDeviceQueueCreateInfo qi = { .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &pr };
	VkPhysicalDeviceVulkan12Features f = { .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .hostQueryReset = 1 };
	T(vkCreateDevice(pd, &(VkDeviceCreateInfo){ .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi }, 0, &d));
	vkGetDeviceQueue(d, 0, 0, &q);
	VkImage im; T(vkCreateImage(d, &(VkImageCreateInfo){ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM,
		.extent = { 128, 128, 1 }, .mipLevels = 1, .arrayLayers = 1, .samples = 1, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT }, 0, &im));
	VkMemoryRequirements mr; vkGetImageMemoryRequirements(d, im, &mr); VkDeviceMemory mem;
	T(vkAllocateMemory(d, &(VkMemoryAllocateInfo){ .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = __builtin_ctz(mr.memoryTypeBits) }, 0, &mem));
	T(vkBindImageMemory(d, im, mem, 0));
	VkImageView iv; T(vkCreateImageView(d, &(VkImageViewCreateInfo){ .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im, .viewType = VK_IMAGE_VIEW_TYPE_2D,
		.format = VK_FORMAT_R8G8B8A8_UNORM, .subresourceRange = { 1, 0, 1, 0, 1 } }, 0, &iv));
	VkAttachmentDescription ad0 = { .format = VK_FORMAT_R8G8B8A8_UNORM, .samples = 1, .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
		.stencilLoadOp = 2, .stencilStoreOp = 1, .finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
	VkAttachmentReference ar = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
	VkSubpassDescription sp = { .colorAttachmentCount = 1, .pColorAttachments = &ar }; VkRenderPass rp;
	T(vkCreateRenderPass(d, &(VkRenderPassCreateInfo){ .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &ad0, .subpassCount = 1, .pSubpasses = &sp }, 0, &rp));
	VkFramebuffer fb; T(vkCreateFramebuffer(d, &(VkFramebufferCreateInfo){ .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = rp, .attachmentCount = 1, .pAttachments = &iv,
		.width = 128, .height = 128, .layers = 1 }, 0, &fb));
	VkShaderModule vm, fm;
	T(vkCreateShaderModule(d, &(VkShaderModuleCreateInfo){ .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof vs_spv, .pCode = vs_spv }, 0, &vm));
	T(vkCreateShaderModule(d, &(VkShaderModuleCreateInfo){ .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof fs_spv, .pCode = fs_spv }, 0, &fm));
	VkPipelineLayout pl; T(vkCreatePipelineLayout(d, &(VkPipelineLayoutCreateInfo){ .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO }, 0, &pl));
	VkPipelineShaderStageCreateInfo ss[2] = { { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = 1, .module = vm, .pName = "main" },
		{ .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = 16, .module = fm, .pName = "main" } };
	VkViewport vp = { 0, 0, 128, 128, 0, 1 }; VkRect2D sc = { { 0, 0 }, { 128, 128 } };
	VkPipelineColorBlendAttachmentState cb0 = { .colorWriteMask = 15 };
	VkPipeline pi; T(vkCreateGraphicsPipelines(d, 0, 1, &(VkGraphicsPipelineCreateInfo){ .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = ss,
		.pVertexInputState = &(VkPipelineVertexInputStateCreateInfo){ .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO },
		.pInputAssemblyState = &(VkPipelineInputAssemblyStateCreateInfo){ .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST },
		.pViewportState = &(VkPipelineViewportStateCreateInfo){ .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .pViewports = &vp, .scissorCount = 1, .pScissors = &sc },
		.pRasterizationState = &(VkPipelineRasterizationStateCreateInfo){ .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1 },
		.pMultisampleState = &(VkPipelineMultisampleStateCreateInfo){ .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1 },
		.pColorBlendState = &(VkPipelineColorBlendStateCreateInfo){ .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &cb0 },
		.layout = pl, .renderPass = rp }, 0, &pi));
	VkCommandPool cp; T(vkCreateCommandPool(d, &(VkCommandPoolCreateInfo){ .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }, 0, &cp));
	VkFence fe; T(vkCreateFence(d, &(VkFenceCreateInfo){ .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO }, 0, &fe));
	VkClearValue cv = { 0 }; VkRenderPassBeginInfo rb = { .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = rp, .framebuffer = fb, .renderArea = sc, .clearValueCount = 1, .pClearValues = &cv };
	int kotu = 0;
	for (int tur = 0; tur < 3; tur++) for (int v = 0; v < N; v++) {
		VkQueryPool qp; T(vkCreateQueryPool(d, &(VkQueryPoolCreateInfo){ .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_OCCLUSION, .queryCount = 8 }, 0, &qp));
		vkResetQueryPool(d, qp, 0, 8);
		VkCommandBuffer c; T(vkAllocateCommandBuffers(d, &(VkCommandBufferAllocateInfo){ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1 }, &c));
		T(vkBeginCommandBuffer(c, &(VkCommandBufferBeginInfo){ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }));
		int a = tur + 1, b = a + 2, iki = v == IKI_SORGU;
		if (v != HOST_RESET) vkCmdResetQueryPool(c, qp, 0, 8);
		if (v == ARDISIK) { vkCmdBeginRenderPass(c, &rb, 0); vkCmdEndRenderPass(c); }
		if (v == PASS_DISI || v == PASSSIZ) vkCmdBeginQuery(c, qp, a, 0);
		if (v != PASSSIZ) {
			vkCmdBeginRenderPass(c, &rb, 0);
			vkCmdBindPipeline(c, 0, pi);
			if (v == DISTA_CIZIM) vkCmdDraw(c, 3, 1, 0, 0);
			if (v != PASS_DISI) vkCmdBeginQuery(c, qp, a, 0);
			if (v == TEMIZLE) vkCmdClearAttachments(c, 1, &(VkClearAttachment){ .aspectMask = 1 }, 1, &(VkClearRect){ { { 0, 0 }, { 32, 32 } }, 0, 1 });
			if (v == ICTE_CIZIM) vkCmdDraw(c, 3, 1, 0, 0);
			if (v != PASS_DISI) vkCmdEndQuery(c, qp, a);
			if (iki) { vkCmdBeginQuery(c, qp, b, 0); vkCmdDraw(c, 3, 1, 0, 0); vkCmdEndQuery(c, qp, b); }
			vkCmdEndRenderPass(c);
		}
		if (v == PASS_DISI || v == PASSSIZ) vkCmdEndQuery(c, qp, a);
		T(vkEndCommandBuffer(c));
		T(vkQueueSubmit(q, 1, &(VkSubmitInfo){ .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &c }, fe));
		T(vkWaitForFences(d, 1, &fe, 1, 5000000000ull)); T(vkResetFences(d, 1, &fe));
		uint32_t s[16] = { 0 }; vkGetQueryPoolResults(d, qp, 0, 8, sizeof s, s, 8, VK_QUERY_RESULT_WITH_AVAILABILITY_BIT | VK_QUERY_RESULT_PARTIAL_BIT);
		int ok = 1; for (int i = 0; i < 8; i++) ok &= (!!s[i * 2 + 1]) == (i == a || (iki && i == b));
		ok &= v == ICTE_CIZIM ? s[a * 2] == 16384 : v == TEMIZLE || s[a * 2] == 0; if (iki) ok &= s[b * 2] == 16384;
		kotu += !ok; printf("%-36s %s  hazir:", ad[v], ok ? "TAMAM" : "HATALI"); for (int i = 0; i < 8; i++) printf(" %u", !!s[i * 2 + 1]);
		printf("  sayi[%d]=%u%s", a, s[a * 2], iki ? "" : "\n"); if (iki) printf(" sayi[%d]=%u\n", b, s[b * 2]);
		vkDestroyQueryPool(d, qp, 0);
	}
	/* GPU kopyasi: 0 ayni komut tamponu, 1 ayri submit, 2 ayri submit + arada bekle, 3 ayri submit + arada bos compute bariyeri */
	VkBuffer bu; T(vkCreateBuffer(d, &(VkBufferCreateInfo){ .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = 64, .usage = 3 }, 0, &bu));
	vkGetBufferMemoryRequirements(d, bu, &mr); VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(pd, &mp); uint32_t mi = 0;
	while (!((mr.memoryTypeBits >> mi & 1) && (mp.memoryTypes[mi].propertyFlags & 6) == 6)) mi++;
	VkDeviceMemory bm; T(vkAllocateMemory(d, &(VkMemoryAllocateInfo){ .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = mi }, 0, &bm));
	T(vkBindBufferMemory(d, bu, bm, 0)); volatile uint32_t *m; T(vkMapMemory(d, bm, 0, 64, 0, (void **)&m));
	{ /* host reset sonrasi eski sonuc kaliyor mu? ciz(16384) -> vkResetQueryPool -> bos sorgu ve tekrar ciz */
		VkQueryPool qp; T(vkCreateQueryPool(d, &(VkQueryPoolCreateInfo){ .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_OCCLUSION, .queryCount = 8 }, 0, &qp));
		static const int cz[] = { 1, 0, 1, 1, 0 };
		for (int t = 0; t < 5; t++) {
			vkResetQueryPool(d, qp, 0, 8); VkCommandBuffer c; T(vkAllocateCommandBuffers(d, &(VkCommandBufferAllocateInfo){ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 1 }, &c));
			T(vkBeginCommandBuffer(c, &(VkCommandBufferBeginInfo){ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }));
			vkCmdBeginRenderPass(c, &rb, 0); vkCmdBindPipeline(c, 0, pi); vkCmdBeginQuery(c, qp, 5, 0); if (cz[t]) vkCmdDraw(c, 3, 1, 0, 0); vkCmdEndQuery(c, qp, 5); vkCmdEndRenderPass(c); T(vkEndCommandBuffer(c));
			T(vkQueueSubmit(q, 1, &(VkSubmitInfo){ .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &c }, fe)); T(vkWaitForFences(d, 1, &fe, 1, 5000000000ull)); T(vkResetFences(d, 1, &fe));
			uint32_t s = 7; VkResult r = vkGetQueryPoolResults(d, qp, 5, 1, 4, &s, 4, 0); int ok = !r && s == (cz[t] ? 16384u : 0u); kotu += !ok;
			printf("host reset, %s: sayi=%u sonuc=%d %s\n", cz[t] ? "cizimli" : "cizimsiz", s, r, ok ? "TAMAM" : "HATALI");
		}
	}
	static const char *kad[] = { "kopya ayni tamponda", "kopya ayri submit", "kopya ayri submit, arada bekle", "ayni sorgu tekrar: sifirla+kopya" };
	for (int v = 0; v < 4; v++) for (int ciz = 0; ciz < 2; ciz++) {
		int iyi = 0, h0 = 0, s0 = 0; const int TUR = 50;
		for (int t = 0; t < TUR; t++) {
			static VkQueryPool ortak; VkQueryPool qp = ortak;
			if (v != 3 || !ortak) T(vkCreateQueryPool(d, &(VkQueryPoolCreateInfo){ .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_OCCLUSION, .queryCount = 8 }, 0, &qp));
			if (v == 3) ortak = qp;
			VkCommandBuffer c[2]; T(vkAllocateCommandBuffers(d, &(VkCommandBufferAllocateInfo){ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = cp, .commandBufferCount = 2 }, c));
			for (int i = 0; i < 4; i++) m[i] = 0xdeadbeef;
			for (int i = 0; i < 2; i++) T(vkBeginCommandBuffer(c[i], &(VkCommandBufferBeginInfo){ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }));
			vkCmdResetQueryPool(c[0], qp, 2, 1);
			vkCmdBeginRenderPass(c[0], &rb, 0); vkCmdBindPipeline(c[0], 0, pi);
			vkCmdBeginQuery(c[0], qp, 2, 0); if (ciz) vkCmdDraw(c[0], 3, 1, 0, 0); vkCmdEndQuery(c[0], qp, 2); vkCmdEndRenderPass(c[0]);
			vkCmdCopyQueryPoolResults(c[v == 1 || v == 2], qp, 2, 1, bu, 0, 16, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
			for (int i = 0; i < 2; i++) T(vkEndCommandBuffer(c[i]));
			for (int i = 0; i < 2; i++) { T(vkQueueSubmit(q, 1, &(VkSubmitInfo){ .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &c[i] }, i ? fe : 0)); if (!i && v == 2) vkQueueWaitIdle(q); }
			T(vkWaitForFences(d, 1, &fe, 1, 5000000000ull)); T(vkResetFences(d, 1, &fe));
			int ok = m[0] == (ciz ? 16384u : 0u) && !m[1] && m[2]; iyi += ok; h0 += !m[2]; s0 += m[0] == 0xdeadbeef;
			if (v != 3) vkDestroyQueryPool(d, qp, 0);
		}
		kotu += iyi != TUR; printf("%-34s %-8s %d/%d dogru  (hazir=0: %d, sayi yazilmadi: %d)\n", kad[v], ciz ? "cizimli" : "cizimsiz", iyi, TUR, h0, s0);
	}
	printf("TOPLAM HATALI: %d / %d\n", kotu, 3 * N); return !!kotu;
}
