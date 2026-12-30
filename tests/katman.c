/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* katman.c: katmanli cizim sinavi. Her katmanin rengini basar.
 * derle: gcc -O2 -o katman katman.c -lvulkan ; kullanim: katman [katman] [taban] [adet] [en] [boy] */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define V(x) do{VkResult r_=(x); if(r_){printf("HATA %s = %d\n",#x,r_);exit(1);}}while(0)
static VkPhysicalDevice pd; static VkDevice d;
static uint32_t tip(uint32_t b, VkMemoryPropertyFlags f){VkPhysicalDeviceMemoryProperties m;vkGetPhysicalDeviceMemoryProperties(pd,&m);
 for(uint32_t i=0;i<m.memoryTypeCount;i++)if((b>>i&1)&&(m.memoryTypes[i].propertyFlags&f)==f)return i;exit(2);}
int main(int c,char**v){
 uint32_t L=c>1?atoi(v[1]):12,T=c>2?atoi(v[2]):2,A=c>3?atoi(v[3]):5,W=c>4?atoi(v[4]):64,H=c>5?atoi(v[5]):64;
 VkApplicationInfo ai={VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_2};
 VkInstance in;V(vkCreateInstance(&(VkInstanceCreateInfo){VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai},0,&in));
 uint32_t n=1;vkEnumeratePhysicalDevices(in,&n,&pd); float p=1;
 VkDeviceQueueCreateInfo qi={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&p};
 V(vkCreateDevice(pd,&(VkDeviceCreateInfo){VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi},0,&d));
 VkQueue q;vkGetDeviceQueue(d,0,0,&q); VkFormat F=VK_FORMAT_R8G8B8A8_UNORM;
 VkImage im;V(vkCreateImage(d,&(VkImageCreateInfo){VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=F,.extent={W,H,1},.mipLevels=1,.arrayLayers=L,.samples=1,.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT},0,&im));
 VkMemoryRequirements r;vkGetImageMemoryRequirements(d,im,&r);VkDeviceMemory m,bm;
 V(vkAllocateMemory(d,&(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=tip(r.memoryTypeBits,0)},0,&m));V(vkBindImageMemory(d,im,m,0));
 VkBuffer b;V(vkCreateBuffer(d,&(VkBufferCreateInfo){VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=W*H*4*L,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT},0,&b));
 vkGetBufferMemoryRequirements(d,b,&r);V(vkAllocateMemory(d,&(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=tip(r.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)},0,&bm));V(vkBindBufferMemory(d,b,bm,0));
 VkImageSubresourceRange sr={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,L};
 VkImageView iv;V(vkCreateImageView(d,&(VkImageViewCreateInfo){VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=im,.viewType=VK_IMAGE_VIEW_TYPE_2D_ARRAY,.format=F,.subresourceRange=sr},0,&iv));
 VkAttachmentDescription ad={.format=F,.samples=1,.loadOp=getenv("YUKLE")?VK_ATTACHMENT_LOAD_OP_LOAD:VK_ATTACHMENT_LOAD_OP_CLEAR,.storeOp=VK_ATTACHMENT_STORE_OP_STORE,.stencilLoadOp=2,.stencilStoreOp=1,.initialLayout=VK_IMAGE_LAYOUT_GENERAL,.finalLayout=VK_IMAGE_LAYOUT_GENERAL};
 VkAttachmentReference ar={0,VK_IMAGE_LAYOUT_GENERAL};VkSubpassDescription sd={.colorAttachmentCount=1,.pColorAttachments=&ar};
 VkRenderPass rp;V(vkCreateRenderPass(d,&(VkRenderPassCreateInfo){VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=1,.pAttachments=&ad,.subpassCount=1,.pSubpasses=&sd},0,&rp));
 VkFramebuffer fb;V(vkCreateFramebuffer(d,&(VkFramebufferCreateInfo){VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=rp,.attachmentCount=1,.pAttachments=&iv,.width=W,.height=H,.layers=L},0,&fb));
 VkCommandPool cp;V(vkCreateCommandPool(d,&(VkCommandPoolCreateInfo){VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO},0,&cp));
 VkCommandBuffer cb;V(vkAllocateCommandBuffers(d,&(VkCommandBufferAllocateInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=1},&cb));
 V(vkBeginCommandBuffer(cb,&(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}));
 VkImageMemoryBarrier ib={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.dstAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.newLayout=VK_IMAGE_LAYOUT_GENERAL,.image=im,.subresourceRange=sr};
 #define BAR vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,0,0,0,1,&ib);ib.oldLayout=VK_IMAGE_LAYOUT_GENERAL;ib.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;ib.dstAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;
 BAR vkCmdClearColorImage(cb,im,VK_IMAGE_LAYOUT_GENERAL,&(VkClearColorValue){{1,1,1,1}},1,&sr); BAR
 VkClearValue cv={.color={{1,0,0,1}}};
 vkCmdBeginRenderPass(cb,&(VkRenderPassBeginInfo){VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp,.framebuffer=fb,.renderArea={{0,0},{W,H}},.clearValueCount=1,.pClearValues=&cv},VK_SUBPASS_CONTENTS_INLINE);
 VkClearRect re={{{0,0},{W/2,H}},T,A};VkClearAttachment ca={VK_IMAGE_ASPECT_COLOR_BIT,0,{.color={{0,1,0,1}}}};
 if(A)vkCmdClearAttachments(cb,1,&ca,1,&re);
 vkCmdEndRenderPass(cb); BAR
 vkCmdCopyImageToBuffer(cb,im,VK_IMAGE_LAYOUT_GENERAL,b,1,&(VkBufferImageCopy){.imageSubresource={1,0,0,L},.imageExtent={W,H,1}});
 V(vkEndCommandBuffer(cb));V(vkQueueSubmit(q,1,&(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb},0));V(vkQueueWaitIdle(q));
 uint8_t*x;V(vkMapMemory(d,bm,0,VK_WHOLE_SIZE,0,(void**)&x)); int kotu=0;
 for(uint32_t l=0;l<L;l++){int say[2][5]={{0}};for(uint32_t i=0;i<W*H;i++){uint8_t*z=x+(l*W*H+i)*4;int s=(i%W)>=W/2;
   int t=z[0]&&z[1]&&z[2]?0:z[0]&&!z[1]?1:z[1]&&!z[0]?2:!z[0]&&!z[1]&&!z[2]?3:4;say[s][t]++;}
  int bek=l>=T&&l<T+A?2:(getenv("YUKLE")?0:1),bek2=getenv("YUKLE")?0:1; int iyi=say[0][bek]==(int)(W/2*H)&&say[1][bek2]==(int)((W-W/2)*H); kotu+=!iyi;
  printf("katman %2u %s sol: beyaz %d kirmizi %d yesil %d siyah %d | sag: beyaz %d kirmizi %d yesil %d siyah %d\n",l,iyi?"iyi  ":"BOZUK",say[0][0],say[0][1],say[0][2],say[0][3],say[1][0],say[1][1],say[1][2],say[1][3]);}
 printf("bozuk katman: %d\n",kotu);return kotu!=0;}
