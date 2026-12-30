/* SPDX-License-Identifier: MPL-2.0
 * Copyright (c) 2026 Anıl Mihalovsky */
/* yazilmayan.c: N renk resmi temizlenir, tam ekran ucgen yalniz W maskesindekilere yazar. Yazilmayan resim temizleme renginde kalmali.
 * derle: gcc -O2 -o yazilmayan yazilmayan.c -lvulkan ; kullanim: yazilmayan <N> <W maske> [harman maskesi] [bicim 0=rgba8 1=r32ui 2=rgba16f 3=r8ui] [yazma maskesi] (glslc gerekir). IKI=<maske>: once o maskeyle yazan (100+i yerine 60+i) bir cizim daha */
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define V(x) do{VkResult r_=(x); if(r_){printf("HATA %s = %d\n",#x,r_);exit(1);}}while(0)
static VkPhysicalDevice pd; static VkDevice d;
static uint32_t tip(uint32_t b, VkMemoryPropertyFlags f){VkPhysicalDeviceMemoryProperties m;vkGetPhysicalDeviceMemoryProperties(pd,&m);
 for(uint32_t i=0;i<m.memoryTypeCount;i++)if((b>>i&1)&&(m.memoryTypes[i].propertyFlags&f)==f)return i;exit(2);}
static VkShaderModule mod(const char*k,const char*s){char ad[64],o[64],c[256];sprintf(ad,"/tmp/yz_%d.%s",getpid(),s);sprintf(o,"%s.spv",ad);FILE*f=fopen(ad,"w");fputs(k,f);fclose(f);
 sprintf(c,"glslc -O0 %s -o %s",ad,o);if(system(c))exit(3);static uint32_t b[65536];f=fopen(o,"rb");size_t n=fread(b,1,sizeof b,f);fclose(f);remove(ad);remove(o);
 VkShaderModule m;V(vkCreateShaderModule(d,&(VkShaderModuleCreateInfo){VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=n,.pCode=b},0,&m));return m;}
int main(int c,char**v){
 uint32_t N=c>1?atoi(v[1]):4,W=c>2?strtol(v[2],0,0):0xb,B=c>3?strtol(v[3],0,0):0,Fi=c>4?atoi(v[4]):0,M=c>5?strtol(v[5],0,0):0xff; const uint32_t S=64;
 VkFormat F=(VkFormat[]){VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R32_UINT,VK_FORMAT_R16G16B16A16_SFLOAT,VK_FORMAT_R8_UINT}[Fi]; int bp=(int[]){4,4,8,1}[Fi],ui=Fi&1;
 VkApplicationInfo ai={VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_2};
 VkInstance in;V(vkCreateInstance(&(VkInstanceCreateInfo){VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai},0,&in));
 uint32_t n=1;vkEnumeratePhysicalDevices(in,&n,&pd); float p=1;
 VkDeviceQueueCreateInfo qi={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&p};
 VkPhysicalDeviceFeatures ft={.independentBlend=1};
 V(vkCreateDevice(pd,&(VkDeviceCreateInfo){VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.pEnabledFeatures=&ft},0,&d));
 VkQueue q;vkGetDeviceQueue(d,0,0,&q); VkMemoryRequirements r; VkImage im[8];VkImageView iv[8];VkClearValue cv[8];
 VkAttachmentDescription ad[8];VkAttachmentReference ar[8];VkPipelineColorBlendAttachmentState ba[8]; VkImageMemoryBarrier ib[8];
 VkImageSubresourceRange sr={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 for(uint32_t i=0;i<N;i++){
  V(vkCreateImage(d,&(VkImageCreateInfo){VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=VK_IMAGE_TYPE_2D,.format=F,.extent={S,S,1},.mipLevels=1,.arrayLayers=1,.samples=1,.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT},0,&im[i]));
  vkGetImageMemoryRequirements(d,im[i],&r);VkDeviceMemory m;V(vkAllocateMemory(d,&(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=tip(r.memoryTypeBits,0)},0,&m));V(vkBindImageMemory(d,im[i],m,0));
  V(vkCreateImageView(d,&(VkImageViewCreateInfo){VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=im[i],.viewType=VK_IMAGE_VIEW_TYPE_2D,.format=F,.subresourceRange=sr},0,&iv[i]));
  if(ui)cv[i]=(VkClearValue){.color.uint32={10+i,0,0,0}};else cv[i]=(VkClearValue){.color.float32={(10+i)/255.f,(20+i)/255.f,(30+i)/255.f,(40+i)/255.f}};
  ad[i]=(VkAttachmentDescription){.format=F,.samples=1,.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR,.stencilLoadOp=2,.stencilStoreOp=1,.finalLayout=VK_IMAGE_LAYOUT_GENERAL};
  ar[i]=(VkAttachmentReference){i,VK_IMAGE_LAYOUT_GENERAL};
  ba[i]=(VkPipelineColorBlendAttachmentState){.blendEnable=B>>i&1,.srcColorBlendFactor=1,.dstColorBlendFactor=1,.srcAlphaBlendFactor=1,.dstAlphaBlendFactor=1,.colorWriteMask=(M>>i&1)?15:0};
  ib[i]=(VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT,.oldLayout=VK_IMAGE_LAYOUT_GENERAL,.newLayout=VK_IMAGE_LAYOUT_GENERAL,.image=im[i],.subresourceRange=sr};}
 VkBuffer b;VkDeviceMemory bm;V(vkCreateBuffer(d,&(VkBufferCreateInfo){VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=S*S*8*8,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT},0,&b));
 vkGetBufferMemoryRequirements(d,b,&r);V(vkAllocateMemory(d,&(VkMemoryAllocateInfo){VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=r.size,.memoryTypeIndex=tip(r.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)},0,&bm));V(vkBindBufferMemory(d,b,bm,0));
 VkSubpassDescription sd={.colorAttachmentCount=N,.pColorAttachments=ar};
 VkRenderPass rp;V(vkCreateRenderPass(d,&(VkRenderPassCreateInfo){VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=N,.pAttachments=ad,.subpassCount=1,.pSubpasses=&sd},0,&rp));
 VkFramebuffer fb;V(vkCreateFramebuffer(d,&(VkFramebufferCreateInfo){VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=rp,.attachmentCount=N,.pAttachments=iv,.width=S,.height=S,.layers=1},0,&fb));
 char k[4096]="#version 450\n";int o=strlen(k);
 for(uint32_t i=0;i<N;i++)if(W>>i&1)o+=sprintf(k+o,"layout(location=%u) out %svec4 c%u;\n",i,ui?"u":"",i);
 o+=sprintf(k+o,"void main(){\n");for(uint32_t i=0;i<N;i++)if(W>>i&1)o+=sprintf(k+o,ui?"c%u=uvec4(%u);\n":"c%u=vec4(%u/255.);\n",i,100+i);sprintf(k+o,"}\n");
 char*iki=getenv("IKI");uint32_t W2=iki?strtol(iki,0,0):0;char k2[4096]="#version 450\n";o=strlen(k2);
 for(uint32_t i=0;i<N;i++)if(W2>>i&1)o+=sprintf(k2+o,"layout(location=%u) out %svec4 c%u;\n",i,ui?"u":"",i);
 o+=sprintf(k2+o,"void main(){\n");for(uint32_t i=0;i<N;i++)if(W2>>i&1)o+=sprintf(k2+o,ui?"c%u=uvec4(%u);\n":"c%u=vec4(%u/255.);\n",i,60+i);sprintf(k2+o,"}\n");
 VkPipelineShaderStageCreateInfo ss[2]={{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=mod("#version 450\nvoid main(){vec2 p=vec2(gl_VertexIndex&1,gl_VertexIndex>>1)*4.-1.;gl_Position=vec4(p,0,1);}\n","vert"),.pName="main"},
  {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=mod(k,"frag"),.pName="main"}};
 VkPipelineLayout pl;V(vkCreatePipelineLayout(d,&(VkPipelineLayoutCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO},0,&pl));
 VkViewport vp={0,0,S,S,0,1};VkRect2D sc={{0,0},{S,S}};VkPipeline pi;
 VkPipeline pi2=0;for(int t=0;t<(iki?2:1);t++){if(t)ss[1].module=mod(k2,"frag");
 V(vkCreateGraphicsPipelines(d,0,1,&(VkGraphicsPipelineCreateInfo){VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=2,.pStages=ss,
  .pVertexInputState=&(VkPipelineVertexInputStateCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO},
  .pInputAssemblyState=&(VkPipelineInputAssemblyStateCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST},
  .pViewportState=&(VkPipelineViewportStateCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&sc},
  .pRasterizationState=&(VkPipelineRasterizationStateCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1},
  .pMultisampleState=&(VkPipelineMultisampleStateCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=1},
  .pColorBlendState=&(VkPipelineColorBlendStateCreateInfo){VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=N,.pAttachments=ba},
  .layout=pl,.renderPass=rp},0,t?&pi2:&pi));
 }
 VkCommandPool cp;V(vkCreateCommandPool(d,&(VkCommandPoolCreateInfo){VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO},0,&cp));
 VkCommandBuffer cb;V(vkAllocateCommandBuffers(d,&(VkCommandBufferAllocateInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=1},&cb));
 V(vkBeginCommandBuffer(cb,&(VkCommandBufferBeginInfo){VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}));
 vkCmdBeginRenderPass(cb,&(VkRenderPassBeginInfo){VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp,.framebuffer=fb,.renderArea=sc,.clearValueCount=N,.pClearValues=cv},VK_SUBPASS_CONTENTS_INLINE);
 if(pi2){vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pi2);vkCmdDraw(cb,3,1,0,0);}
 vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,pi);vkCmdDraw(cb,3,1,0,0);vkCmdEndRenderPass(cb);
 vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,0,0,0,N,ib);
 for(uint32_t i=0;i<N;i++)vkCmdCopyImageToBuffer(cb,im[i],VK_IMAGE_LAYOUT_GENERAL,b,1,&(VkBufferImageCopy){.bufferOffset=S*S*8*i,.imageSubresource={1,0,0,1},.imageExtent={S,S,1}});
 V(vkEndCommandBuffer(cb));V(vkQueueSubmit(q,1,&(VkSubmitInfo){VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb},0));V(vkQueueWaitIdle(q));
 uint8_t*x;V(vkMapMemory(d,bm,0,VK_WHOLE_SIZE,0,(void**)&x)); int kotu=0;
 for(uint32_t i=0;i<N;i++){uint8_t*z=x+S*S*8*i;int y=(W&M)>>i&1,y2=(W2&M)>>i&1,al=y2?60+i:10+i,al4=y2?60+i:40+i;if(y2&&(B>>i&1)){al+=10+i;al4+=40+i;}int bek=y?100+i+((B>>i&1)?al:0):al,g,yan=0;
  for(uint32_t j=0;j<S*S;j++){uint8_t*t=z+j*bp;if(Fi==2)continue;int e=t[0]!=bek;if(Fi==0)e|=abs(t[3]-(y?100+(int)i+((B>>i&1)?al4:0):al4))>1;yan+=e;}
  g=z[S*S/2*bp];kotu+=yan!=0;printf("%u:%s%d/%d%s ",i,y?"yaz ":"bos ",g,bek,yan?" YANLIS":"");if(Fi==0&&yan)printf("(%d %d %d %d) ",z[S*S/2*4],z[S*S/2*4+1],z[S*S/2*4+2],z[S*S/2*4+3]);}
 printf("| %s\n",kotu?"KALDI":"iyi");return kotu!=0;}
