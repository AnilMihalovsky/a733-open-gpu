/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2027 Anıl Mihalovsky */
// zincir_sinav: bekleyen isler zinciri (next_job_wait / older_job_wait) dogru mu? Uzun compute -> semafor -> TRANSFER'de bekle; sonra N bos gonderi
// (her biri TRANSFER'de baska semafor bekler, zincir derinlesir); en son kopya. Kopya compute'tan ONCE kosarsa eski deger okunur = HATA.
// Derle: gcc -O2 zincir_sinav.c -o zincir_sinav -lvulkan; yaninda zincir_sinav.spv. Ters denetim: ilk semafor beklenmeyince HATA cikmali.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <vulkan/vulkan.h>
#define T(x) do{VkResult r_=(x); if(r_){printf("HATA vk %d satir %d\nTOPLAM HATA: 1\n",r_,__LINE__);exit(1);}}while(0)
enum{N=65536,M=80};
static VkPhysicalDevice pd; static VkDevice d; static VkQueue q;
static double ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
static VkBuffer buf(VkDeviceMemory*m,unsigned**p){VkBuffer b;VkMemoryRequirements r;VkPhysicalDeviceMemoryProperties mp;
 T(vkCreateBuffer(d,&(VkBufferCreateInfo){VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=N*4,.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT},0,&b));
 vkGetBufferMemoryRequirements(d,b,&r);vkGetPhysicalDeviceMemoryProperties(pd,&mp);unsigned i,w=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
 for(i=0;i<mp.memoryTypeCount;i++)if((r.memoryTypeBits>>i&1)&&(mp.memoryTypes[i].propertyFlags&w)==w)break;
 T(vkAllocateMemory(d,&(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=i},0,m));T(vkBindBufferMemory(d,b,*m,0));T(vkMapMemory(d,*m,0,VK_WHOLE_SIZE,0,(void**)p));return b;}
int main(int c,char**v){unsigned tur=c>1?atoi(v[1]):20000;VkInstance in;unsigned one=1;
 T(vkCreateInstance(&(VkInstanceCreateInfo){VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&(VkApplicationInfo){VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_1}},0,&in));
 VkResult er=vkEnumeratePhysicalDevices(in,&one,&pd);if(er<0||!one){puts("TOPLAM HATA: 1");return 1;}
 float pr=1;T(vkCreateDevice(pd,&(VkDeviceCreateInfo){VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&(VkDeviceQueueCreateInfo){VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&pr}},0,&d));vkGetDeviceQueue(d,0,0,&q);
 VkDeviceMemory ma,mb;unsigned*pa,*pb;VkBuffer a=buf(&ma,&pa),b=buf(&mb,&pb);
 FILE*f=fopen("zincir_sinav.spv","rb");if(!f){puts("spv yok\nTOPLAM HATA: 1");return 1;}static unsigned s[16384];size_t n=fread(s,1,sizeof s,f);fclose(f);VkShaderModule sm;T(vkCreateShaderModule(d,&(VkShaderModuleCreateInfo){VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n,.pCode=s},0,&sm));
 VkDescriptorSetLayout sl;T(vkCreateDescriptorSetLayout(d,&(VkDescriptorSetLayoutCreateInfo){VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&(VkDescriptorSetLayoutBinding){0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT}},0,&sl));
 VkPipelineLayout pl;T(vkCreatePipelineLayout(d,&(VkPipelineLayoutCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl,.pushConstantRangeCount=1,.pPushConstantRanges=&(VkPushConstantRange){VK_SHADER_STAGE_COMPUTE_BIT,0,8}},0,&pl));
 VkPipeline pp;T(vkCreateComputePipelines(d,0,1,&(VkComputePipelineCreateInfo){VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=sm,.pName="main"},.layout=pl},0,&pp));
 VkDescriptorPool dp;T(vkCreateDescriptorPool(d,&(VkDescriptorPoolCreateInfo){VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&(VkDescriptorPoolSize){VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}},0,&dp));
 VkDescriptorSet ds;T(vkAllocateDescriptorSets(d,&(VkDescriptorSetAllocateInfo){VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=dp,.descriptorSetCount=1,.pSetLayouts=&sl},&ds));
 vkUpdateDescriptorSets(d,1,&(VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&(VkDescriptorBufferInfo){a,0,VK_WHOLE_SIZE}},0,0);
 VkCommandPool cp;T(vkCreateCommandPool(d,&(VkCommandPoolCreateInfo){VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT},0,&cp));
 VkCommandBuffer cb[2];T(vkAllocateCommandBuffers(d,&(VkCommandBufferAllocateInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=2},cb));
 VkSemaphore se[M+1];for(int i=0;i<=M;i++)T(vkCreateSemaphore(d,&(VkSemaphoreCreateInfo){VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO},0,&se[i]));VkFence fe;T(vkCreateFence(d,&(VkFenceCreateInfo){VK_STRUCTURE_TYPE_FENCE_CREATE_INFO},0,&fe));
 VkPipelineStageFlags tr=VK_PIPELINE_STAGE_TRANSFER_BIT;int derin[]={0,1,5,7,8,9,12,15,16,17,24,31,33,45,70},hata=0;unsigned deger=1000;
 for(int ters=0;ters<2;ters++)for(unsigned k=0;k<sizeof derin/sizeof*derin;k++){if(ters&&derin[k]>31)break;deger+=100000;
  T(vkBeginCommandBuffer(cb[0],&(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}));vkCmdBindPipeline(cb[0],VK_PIPELINE_BIND_POINT_COMPUTE,pp);vkCmdBindDescriptorSets(cb[0],VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&ds,0,0);unsigned pc[2]={tur,deger};vkCmdPushConstants(cb[0],pl,VK_SHADER_STAGE_COMPUTE_BIT,0,8,pc);vkCmdDispatch(cb[0],N/64,1,1);T(vkEndCommandBuffer(cb[0]));
  T(vkBeginCommandBuffer(cb[1],&(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}));vkCmdCopyBuffer(cb[1],a,b,1,&(VkBufferCopy){0,0,N*4});T(vkEndCommandBuffer(cb[1]));
  int w=derin[k];for(int i=1;i<=w;i++)T(vkQueueSubmit(q,1,&(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO,.signalSemaphoreCount=1,.pSignalSemaphores=&se[i]},0));
  double t0=ms(),enuzun=0;
  T(vkQueueSubmit(q,1,&(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb[0],.signalSemaphoreCount=ters?0:1,.pSignalSemaphores=&se[0]},0));
  // bos gonderiler: se[i]'yi bekle (ilki gercek), hepsi compute'tan ONCE isaretlendi: ona bagli degiller, bekleme yitirilirse kopya erken kosar
  if(!ters)T(vkQueueSubmit(q,1,&(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO,.waitSemaphoreCount=1,.pWaitSemaphores=&se[0],.pWaitDstStageMask=&tr},0));
  for(int i=1;i<=w;i++){double t=ms();T(vkQueueSubmit(q,1,&(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO,.waitSemaphoreCount=1,.pWaitSemaphores=&se[i],.pWaitDstStageMask=&tr},0));t=ms()-t;if(t>enuzun)enuzun=t;}
  double t1=ms();T(vkQueueSubmit(q,1,&(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb[1]},fe));T(vkWaitForFences(d,1,&fe,1,20000000000ull));double t2=ms();T(vkResetFences(d,1,&fe));
  int y=0;for(unsigned i=0;i<N;i++)y+=pb[i]!=deger+i;T(vkQueueWaitIdle(q));
  printf("%s derinlik %2d: yanlis %5d | gonderme %.1f ms (en uzun %.1f) | toplam %.1f ms\n",ters?"TERS (yanlis cikmali)":"dogru",w,y,t1-t0,enuzun,t2-t0);if(ters?!y:y)hata++;}
 printf("TOPLAM HATA: %d\n",hata);return hata>0;}
