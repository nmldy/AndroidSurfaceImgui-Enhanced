// Copyright 2016 Google Inc. All Rights Reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
// This file is generated.
#ifdef __cplusplus
extern "C" {
#endif

#include "vulkan_wrapper.h"
#include <dlfcn.h>
#ifdef __cplusplus
#include <mutex>
#endif

// ============================================================================
// 内部状态（命名空间内，C 链接边界之外）
//
// 修复要点：
//   1. 幂等：std::once_flag 保证 dlopen/dlsym 只执行一次；
//      重入调用返回缓存结果，避免"过录制"切换反复初始化导致的
//      libvulkan.so 引用计数泄漏。
//   2. 句柄保存：g_vulkan_lib 保存 dlopen 句柄，便于将来统一释放/复用
//      （当前不 dlclose，因为函数指针的生命周期与进程一致，
//       关闭句柄会立即失效 → 后续调用必定 SIGSEGV）。
//   3. 幂等 + 幂等结果缓存：g_vulkan_init_result 记录 1=成功 / -1=失败，
//      g_vulkan_init_attempted 用于区分"尚未尝试"。
// ============================================================================
#ifdef __cplusplus
namespace {
    std::once_flag g_vulkan_init_once;
    // 0 = 尚未尝试；1 = 成功；-1 = 失败
    int g_vulkan_init_result = 0;
    // 保存 dlopen 句柄（仅供诊断/将来统一管理，当前不作 dlclose）
    void *g_vulkan_lib = nullptr;

    // 加载"必须存在"的函数：Vulkan 1.0 核心 + KHR_surface/swapchain/android_surface。
    // 若缺失，直接判定为 Vulkan 不可用（后续 VulkanGraphics 会 abort 并输出日志）。
    #define VKW_LOAD_REQ(name)                                                   \
        do {                                                                     \
            name = reinterpret_cast<decltype(name)>(dlsym(libvulkan, #name));    \
            if (!name) { g_vulkan_init_result = -1; return; }                    \
        } while (0)

    // 加载"可选"的函数：KHR_display 系列、平台扩展、DebugReport。
    // 这些在 Android 上普遍缺失，判空会误伤，故仅赋值不校验。
    #define VKW_LOAD(name)                                                       \
        do {                                                                     \
            name = reinterpret_cast<decltype(name)>(dlsym(libvulkan, #name));    \
        } while (0)
}
#endif

int InitVulkan(void) {
    // 修复：使用 call_once 保证幂等 + 线程安全。
    // 若 Vulkan 加载成功/失败已经发生过，二次调用立即返回缓存结果，
    // 避免"过录制"切换窗口时重复 dlopen 导致 libvulkan.so 引用计数泄漏。
    std::call_once(g_vulkan_init_once, [] {
        void *libvulkan = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
        if (!libvulkan) {
            g_vulkan_init_result = -1;
            return;
        }
        g_vulkan_lib = libvulkan;

        // ---------------- Vulkan 1.0 核心（必须） ----------------
        VKW_LOAD_REQ(vkCreateInstance);
        VKW_LOAD_REQ(vkDestroyInstance);
        VKW_LOAD_REQ(vkEnumeratePhysicalDevices);
        VKW_LOAD_REQ(vkGetPhysicalDeviceFeatures);
        VKW_LOAD_REQ(vkGetPhysicalDeviceFormatProperties);
        VKW_LOAD_REQ(vkGetPhysicalDeviceImageFormatProperties);
        VKW_LOAD_REQ(vkGetPhysicalDeviceProperties);
        VKW_LOAD_REQ(vkGetPhysicalDeviceQueueFamilyProperties);
        VKW_LOAD_REQ(vkGetPhysicalDeviceMemoryProperties);
        VKW_LOAD_REQ(vkGetInstanceProcAddr);
        VKW_LOAD_REQ(vkGetDeviceProcAddr);
        VKW_LOAD_REQ(vkCreateDevice);
        VKW_LOAD_REQ(vkDestroyDevice);
        VKW_LOAD_REQ(vkEnumerateInstanceExtensionProperties);
        VKW_LOAD_REQ(vkEnumerateDeviceExtensionProperties);
        VKW_LOAD_REQ(vkEnumerateInstanceLayerProperties);
        VKW_LOAD_REQ(vkEnumerateDeviceLayerProperties);
        VKW_LOAD_REQ(vkGetDeviceQueue);
        VKW_LOAD_REQ(vkQueueSubmit);
        VKW_LOAD_REQ(vkQueueWaitIdle);
        VKW_LOAD_REQ(vkDeviceWaitIdle);
        VKW_LOAD_REQ(vkAllocateMemory);
        VKW_LOAD_REQ(vkFreeMemory);
        VKW_LOAD_REQ(vkMapMemory);
        VKW_LOAD_REQ(vkUnmapMemory);
        VKW_LOAD_REQ(vkFlushMappedMemoryRanges);
        VKW_LOAD_REQ(vkInvalidateMappedMemoryRanges);
        VKW_LOAD_REQ(vkGetDeviceMemoryCommitment);
        VKW_LOAD_REQ(vkBindBufferMemory);
        VKW_LOAD_REQ(vkBindImageMemory);
        VKW_LOAD_REQ(vkGetBufferMemoryRequirements);
        VKW_LOAD_REQ(vkGetImageMemoryRequirements);
        VKW_LOAD_REQ(vkGetImageSparseMemoryRequirements);
        VKW_LOAD_REQ(vkGetPhysicalDeviceSparseImageFormatProperties);
        VKW_LOAD_REQ(vkQueueBindSparse);
        VKW_LOAD_REQ(vkCreateFence);
        VKW_LOAD_REQ(vkDestroyFence);
        VKW_LOAD_REQ(vkResetFences);
        VKW_LOAD_REQ(vkGetFenceStatus);
        VKW_LOAD_REQ(vkWaitForFences);
        VKW_LOAD_REQ(vkCreateSemaphore);
        VKW_LOAD_REQ(vkDestroySemaphore);
        VKW_LOAD_REQ(vkCreateEvent);
        VKW_LOAD_REQ(vkDestroyEvent);
        VKW_LOAD_REQ(vkGetEventStatus);
        VKW_LOAD_REQ(vkSetEvent);
        VKW_LOAD_REQ(vkResetEvent);
        VKW_LOAD_REQ(vkCreateQueryPool);
        VKW_LOAD_REQ(vkDestroyQueryPool);
        VKW_LOAD_REQ(vkGetQueryPoolResults);
        VKW_LOAD_REQ(vkCreateBuffer);
        VKW_LOAD_REQ(vkDestroyBuffer);
        VKW_LOAD_REQ(vkCreateBufferView);
        VKW_LOAD_REQ(vkDestroyBufferView);
        VKW_LOAD_REQ(vkCreateImage);
        VKW_LOAD_REQ(vkDestroyImage);
        VKW_LOAD_REQ(vkGetImageSubresourceLayout);
        VKW_LOAD_REQ(vkCreateImageView);
        VKW_LOAD_REQ(vkDestroyImageView);
        VKW_LOAD_REQ(vkCreateShaderModule);
        VKW_LOAD_REQ(vkDestroyShaderModule);
        VKW_LOAD_REQ(vkCreatePipelineCache);
        VKW_LOAD_REQ(vkDestroyPipelineCache);
        VKW_LOAD_REQ(vkGetPipelineCacheData);
        VKW_LOAD_REQ(vkMergePipelineCaches);
        VKW_LOAD_REQ(vkCreateGraphicsPipelines);
        VKW_LOAD_REQ(vkCreateComputePipelines);
        VKW_LOAD_REQ(vkDestroyPipeline);
        VKW_LOAD_REQ(vkCreatePipelineLayout);
        VKW_LOAD_REQ(vkDestroyPipelineLayout);
        VKW_LOAD_REQ(vkCreateSampler);
        VKW_LOAD_REQ(vkDestroySampler);
        VKW_LOAD_REQ(vkCreateDescriptorSetLayout);
        VKW_LOAD_REQ(vkDestroyDescriptorSetLayout);
        VKW_LOAD_REQ(vkCreateDescriptorPool);
        VKW_LOAD_REQ(vkDestroyDescriptorPool);
        VKW_LOAD_REQ(vkResetDescriptorPool);
        VKW_LOAD_REQ(vkAllocateDescriptorSets);
        VKW_LOAD_REQ(vkFreeDescriptorSets);
        VKW_LOAD_REQ(vkUpdateDescriptorSets);
        VKW_LOAD_REQ(vkCreateFramebuffer);
        VKW_LOAD_REQ(vkDestroyFramebuffer);
        VKW_LOAD_REQ(vkCreateRenderPass);
        VKW_LOAD_REQ(vkDestroyRenderPass);
        VKW_LOAD_REQ(vkGetRenderAreaGranularity);
        VKW_LOAD_REQ(vkCreateCommandPool);
        VKW_LOAD_REQ(vkDestroyCommandPool);
        VKW_LOAD_REQ(vkResetCommandPool);
        VKW_LOAD_REQ(vkAllocateCommandBuffers);
        VKW_LOAD_REQ(vkFreeCommandBuffers);
        VKW_LOAD_REQ(vkBeginCommandBuffer);
        VKW_LOAD_REQ(vkEndCommandBuffer);
        VKW_LOAD_REQ(vkResetCommandBuffer);
        VKW_LOAD_REQ(vkCmdBindPipeline);
        VKW_LOAD_REQ(vkCmdSetViewport);
        VKW_LOAD_REQ(vkCmdSetScissor);
        VKW_LOAD_REQ(vkCmdSetLineWidth);
        VKW_LOAD_REQ(vkCmdSetDepthBias);
        VKW_LOAD_REQ(vkCmdSetBlendConstants);
        VKW_LOAD_REQ(vkCmdSetDepthBounds);
        VKW_LOAD_REQ(vkCmdSetStencilCompareMask);
        VKW_LOAD_REQ(vkCmdSetStencilWriteMask);
        VKW_LOAD_REQ(vkCmdSetStencilReference);
        VKW_LOAD_REQ(vkCmdBindDescriptorSets);
        VKW_LOAD_REQ(vkCmdBindIndexBuffer);
        VKW_LOAD_REQ(vkCmdBindVertexBuffers);
        VKW_LOAD_REQ(vkCmdDraw);
        VKW_LOAD_REQ(vkCmdDrawIndexed);
        VKW_LOAD_REQ(vkCmdDrawIndirect);
        VKW_LOAD_REQ(vkCmdDrawIndexedIndirect);
        VKW_LOAD_REQ(vkCmdDispatch);
        VKW_LOAD_REQ(vkCmdDispatchIndirect);
        VKW_LOAD_REQ(vkCmdCopyBuffer);
        VKW_LOAD_REQ(vkCmdCopyImage);
        VKW_LOAD_REQ(vkCmdBlitImage);
        VKW_LOAD_REQ(vkCmdCopyBufferToImage);
        VKW_LOAD_REQ(vkCmdCopyImageToBuffer);
        VKW_LOAD_REQ(vkCmdUpdateBuffer);
        VKW_LOAD_REQ(vkCmdFillBuffer);
        VKW_LOAD_REQ(vkCmdClearColorImage);
        VKW_LOAD_REQ(vkCmdClearDepthStencilImage);
        VKW_LOAD_REQ(vkCmdClearAttachments);
        VKW_LOAD_REQ(vkCmdResolveImage);
        VKW_LOAD_REQ(vkCmdSetEvent);
        VKW_LOAD_REQ(vkCmdResetEvent);
        VKW_LOAD_REQ(vkCmdWaitEvents);
        VKW_LOAD_REQ(vkCmdPipelineBarrier);
        VKW_LOAD_REQ(vkCmdBeginQuery);
        VKW_LOAD_REQ(vkCmdEndQuery);
        VKW_LOAD_REQ(vkCmdResetQueryPool);
        VKW_LOAD_REQ(vkCmdWriteTimestamp);
        VKW_LOAD_REQ(vkCmdCopyQueryPoolResults);
        VKW_LOAD_REQ(vkCmdPushConstants);
        VKW_LOAD_REQ(vkCmdBeginRenderPass);
        VKW_LOAD_REQ(vkCmdNextSubpass);
        VKW_LOAD_REQ(vkCmdEndRenderPass);
        VKW_LOAD_REQ(vkCmdExecuteCommands);

        // ---------------- VK_KHR_surface（Android 必须） ----------------
        VKW_LOAD_REQ(vkDestroySurfaceKHR);
        VKW_LOAD_REQ(vkGetPhysicalDeviceSurfaceSupportKHR);
        VKW_LOAD_REQ(vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
        VKW_LOAD_REQ(vkGetPhysicalDeviceSurfaceFormatsKHR);
        VKW_LOAD_REQ(vkGetPhysicalDeviceSurfacePresentModesKHR);

        // ---------------- VK_KHR_swapchain（Android 必须） ----------------
        VKW_LOAD_REQ(vkCreateSwapchainKHR);
        VKW_LOAD_REQ(vkDestroySwapchainKHR);
        VKW_LOAD_REQ(vkGetSwapchainImagesKHR);
        VKW_LOAD_REQ(vkAcquireNextImageKHR);
        VKW_LOAD_REQ(vkQueuePresentKHR);

        // ---------------- VK_KHR_display（Android 普遍缺失，容忍为空） ----------------
        VKW_LOAD(vkGetPhysicalDeviceDisplayPropertiesKHR);
        VKW_LOAD(vkGetPhysicalDeviceDisplayPlanePropertiesKHR);
        VKW_LOAD(vkGetDisplayPlaneSupportedDisplaysKHR);
        VKW_LOAD(vkGetDisplayModePropertiesKHR);
        VKW_LOAD(vkCreateDisplayModeKHR);
        VKW_LOAD(vkGetDisplayPlaneCapabilitiesKHR);
        VKW_LOAD(vkCreateDisplayPlaneSurfaceKHR);

        // ---------------- KHR_swapchain 附加 ----------------
        VKW_LOAD_REQ(vkCreateSharedSwapchainsKHR);

#ifdef VK_USE_PLATFORM_XLIB_KHR
        VKW_LOAD(vkCreateXlibSurfaceKHR);
        VKW_LOAD(vkGetPhysicalDeviceXlibPresentationSupportKHR);
#endif

#ifdef VK_USE_PLATFORM_XCB_KHR
        VKW_LOAD(vkCreateXcbSurfaceKHR);
        VKW_LOAD(vkGetPhysicalDeviceXcbPresentationSupportKHR);
#endif

#ifdef VK_USE_PLATFORM_WAYLAND_KHR
        VKW_LOAD(vkCreateWaylandSurfaceKHR);
        VKW_LOAD(vkGetPhysicalDeviceWaylandPresentationSupportKHR);
#endif

#ifdef VK_USE_PLATFORM_MIR_KHR
        VKW_LOAD(vkCreateMirSurfaceKHR);
        VKW_LOAD(vkGetPhysicalDeviceMirPresentationSupportKHR);
#endif

#ifdef VK_USE_PLATFORM_ANDROID_KHR
        // 修复：Android 上 VK_KHR_android_surface 必须存在，加入 REQUIRED
        VKW_LOAD_REQ(vkCreateAndroidSurfaceKHR);
#endif

#ifdef VK_USE_PLATFORM_WIN32_KHR
        VKW_LOAD(vkCreateWin32SurfaceKHR);
        VKW_LOAD(vkGetPhysicalDeviceWin32PresentationSupportKHR);
#endif

#ifdef USE_DEBUG_EXTENTIONS
        VKW_LOAD(vkCreateDebugReportCallbackEXT);
        VKW_LOAD(vkDestroyDebugReportCallbackEXT);
        VKW_LOAD(vkDebugReportMessageEXT);
#endif

        g_vulkan_init_result = 1;
    });

    // 保持原有返回语义：0 = 无 Vulkan 支持；1 = 有 Vulkan 支持
    return g_vulkan_init_result > 0 ? 1 : 0;
}

// No Vulkan support, do not set function addresses
PFN_vkCreateInstance vkCreateInstance;
PFN_vkDestroyInstance vkDestroyInstance;
PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices;
PFN_vkGetPhysicalDeviceFeatures vkGetPhysicalDeviceFeatures;
PFN_vkGetPhysicalDeviceFormatProperties vkGetPhysicalDeviceFormatProperties;
PFN_vkGetPhysicalDeviceImageFormatProperties vkGetPhysicalDeviceImageFormatProperties;
PFN_vkGetPhysicalDeviceProperties vkGetPhysicalDeviceProperties;
PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties;
PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties;
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;
PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr;
PFN_vkCreateDevice vkCreateDevice;
PFN_vkDestroyDevice vkDestroyDevice;
PFN_vkEnumerateInstanceExtensionProperties vkEnumerateInstanceExtensionProperties;
PFN_vkEnumerateDeviceExtensionProperties vkEnumerateDeviceExtensionProperties;
PFN_vkEnumerateInstanceLayerProperties vkEnumerateInstanceLayerProperties;
PFN_vkEnumerateDeviceLayerProperties vkEnumerateDeviceLayerProperties;
PFN_vkGetDeviceQueue vkGetDeviceQueue;
PFN_vkQueueSubmit vkQueueSubmit;
PFN_vkQueueWaitIdle vkQueueWaitIdle;
PFN_vkDeviceWaitIdle vkDeviceWaitIdle;
PFN_vkAllocateMemory vkAllocateMemory;
PFN_vkFreeMemory vkFreeMemory;
PFN_vkMapMemory vkMapMemory;
PFN_vkUnmapMemory vkUnmapMemory;
PFN_vkFlushMappedMemoryRanges vkFlushMappedMemoryRanges;
PFN_vkInvalidateMappedMemoryRanges vkInvalidateMappedMemoryRanges;
PFN_vkGetDeviceMemoryCommitment vkGetDeviceMemoryCommitment;
PFN_vkBindBufferMemory vkBindBufferMemory;
PFN_vkBindImageMemory vkBindImageMemory;
PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements;
PFN_vkGetImageMemoryRequirements vkGetImageMemoryRequirements;
PFN_vkGetImageSparseMemoryRequirements vkGetImageSparseMemoryRequirements;
PFN_vkGetPhysicalDeviceSparseImageFormatProperties vkGetPhysicalDeviceSparseImageFormatProperties;
PFN_vkQueueBindSparse vkQueueBindSparse;
PFN_vkCreateFence vkCreateFence;
PFN_vkDestroyFence vkDestroyFence;
PFN_vkResetFences vkResetFences;
PFN_vkGetFenceStatus vkGetFenceStatus;
PFN_vkWaitForFences vkWaitForFences;
PFN_vkCreateSemaphore vkCreateSemaphore;
PFN_vkDestroySemaphore vkDestroySemaphore;
PFN_vkCreateEvent vkCreateEvent;
PFN_vkDestroyEvent vkDestroyEvent;
PFN_vkGetEventStatus vkGetEventStatus;
PFN_vkSetEvent vkSetEvent;
PFN_vkResetEvent vkResetEvent;
PFN_vkCreateQueryPool vkCreateQueryPool;
PFN_vkDestroyQueryPool vkDestroyQueryPool;
PFN_vkGetQueryPoolResults vkGetQueryPoolResults;
PFN_vkCreateBuffer vkCreateBuffer;
PFN_vkDestroyBuffer vkDestroyBuffer;
PFN_vkCreateBufferView vkCreateBufferView;
PFN_vkDestroyBufferView vkDestroyBufferView;
PFN_vkCreateImage vkCreateImage;
PFN_vkDestroyImage vkDestroyImage;
PFN_vkGetImageSubresourceLayout vkGetImageSubresourceLayout;
PFN_vkCreateImageView vkCreateImageView;
PFN_vkDestroyImageView vkDestroyImageView;
PFN_vkCreateShaderModule vkCreateShaderModule;
PFN_vkDestroyShaderModule vkDestroyShaderModule;
PFN_vkCreatePipelineCache vkCreatePipelineCache;
PFN_vkDestroyPipelineCache vkDestroyPipelineCache;
PFN_vkGetPipelineCacheData vkGetPipelineCacheData;
PFN_vkMergePipelineCaches vkMergePipelineCaches;
PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines;
PFN_vkCreateComputePipelines vkCreateComputePipelines;
PFN_vkDestroyPipeline vkDestroyPipeline;
PFN_vkCreatePipelineLayout vkCreatePipelineLayout;
PFN_vkDestroyPipelineLayout vkDestroyPipelineLayout;
PFN_vkCreateSampler vkCreateSampler;
PFN_vkDestroySampler vkDestroySampler;
PFN_vkCreateDescriptorSetLayout vkCreateDescriptorSetLayout;
PFN_vkDestroyDescriptorSetLayout vkDestroyDescriptorSetLayout;
PFN_vkCreateDescriptorPool vkCreateDescriptorPool;
PFN_vkDestroyDescriptorPool vkDestroyDescriptorPool;
PFN_vkResetDescriptorPool vkResetDescriptorPool;
PFN_vkAllocateDescriptorSets vkAllocateDescriptorSets;
PFN_vkFreeDescriptorSets vkFreeDescriptorSets;
PFN_vkUpdateDescriptorSets vkUpdateDescriptorSets;
PFN_vkCreateFramebuffer vkCreateFramebuffer;
PFN_vkDestroyFramebuffer vkDestroyFramebuffer;
PFN_vkCreateRenderPass vkCreateRenderPass;
PFN_vkDestroyRenderPass vkDestroyRenderPass;
PFN_vkGetRenderAreaGranularity vkGetRenderAreaGranularity;
PFN_vkCreateCommandPool vkCreateCommandPool;
PFN_vkDestroyCommandPool vkDestroyCommandPool;
PFN_vkResetCommandPool vkResetCommandPool;
PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers;
PFN_vkFreeCommandBuffers vkFreeCommandBuffers;
PFN_vkBeginCommandBuffer vkBeginCommandBuffer;
PFN_vkEndCommandBuffer vkEndCommandBuffer;
PFN_vkResetCommandBuffer vkResetCommandBuffer;
PFN_vkCmdBindPipeline vkCmdBindPipeline;
PFN_vkCmdSetViewport vkCmdSetViewport;
PFN_vkCmdSetScissor vkCmdSetScissor;
PFN_vkCmdSetLineWidth vkCmdSetLineWidth;
PFN_vkCmdSetDepthBias vkCmdSetDepthBias;
PFN_vkCmdSetBlendConstants vkCmdSetBlendConstants;
PFN_vkCmdSetDepthBounds vkCmdSetDepthBounds;
PFN_vkCmdSetStencilCompareMask vkCmdSetStencilCompareMask;
PFN_vkCmdSetStencilWriteMask vkCmdSetStencilWriteMask;
PFN_vkCmdSetStencilReference vkCmdSetStencilReference;
PFN_vkCmdBindDescriptorSets vkCmdBindDescriptorSets;
PFN_vkCmdBindIndexBuffer vkCmdBindIndexBuffer;
PFN_vkCmdBindVertexBuffers vkCmdBindVertexBuffers;
PFN_vkCmdDraw vkCmdDraw;
PFN_vkCmdDrawIndexed vkCmdDrawIndexed;
PFN_vkCmdDrawIndirect vkCmdDrawIndirect;
PFN_vkCmdDrawIndexedIndirect vkCmdDrawIndexedIndirect;
PFN_vkCmdDispatch vkCmdDispatch;
PFN_vkCmdDispatchIndirect vkCmdDispatchIndirect;
PFN_vkCmdCopyBuffer vkCmdCopyBuffer;
PFN_vkCmdCopyImage vkCmdCopyImage;
PFN_vkCmdBlitImage vkCmdBlitImage;
PFN_vkCmdCopyBufferToImage vkCmdCopyBufferToImage;
PFN_vkCmdCopyImageToBuffer vkCmdCopyImageToBuffer;
PFN_vkCmdUpdateBuffer vkCmdUpdateBuffer;
PFN_vkCmdFillBuffer vkCmdFillBuffer;
PFN_vkCmdClearColorImage vkCmdClearColorImage;
PFN_vkCmdClearDepthStencilImage vkCmdClearDepthStencilImage;
PFN_vkCmdClearAttachments vkCmdClearAttachments;
PFN_vkCmdResolveImage vkCmdResolveImage;
PFN_vkCmdSetEvent vkCmdSetEvent;
PFN_vkCmdResetEvent vkCmdResetEvent;
PFN_vkCmdWaitEvents vkCmdWaitEvents;
PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier;
PFN_vkCmdBeginQuery vkCmdBeginQuery;
PFN_vkCmdEndQuery vkCmdEndQuery;
PFN_vkCmdResetQueryPool vkCmdResetQueryPool;
PFN_vkCmdWriteTimestamp vkCmdWriteTimestamp;
PFN_vkCmdCopyQueryPoolResults vkCmdCopyQueryPoolResults;
PFN_vkCmdPushConstants vkCmdPushConstants;
PFN_vkCmdBeginRenderPass vkCmdBeginRenderPass;
PFN_vkCmdNextSubpass vkCmdNextSubpass;
PFN_vkCmdEndRenderPass vkCmdEndRenderPass;
PFN_vkCmdExecuteCommands vkCmdExecuteCommands;
PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR;
PFN_vkGetPhysicalDeviceSurfaceSupportKHR vkGetPhysicalDeviceSurfaceSupportKHR;
PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR;
PFN_vkGetPhysicalDeviceSurfaceFormatsKHR vkGetPhysicalDeviceSurfaceFormatsKHR;
PFN_vkGetPhysicalDeviceSurfacePresentModesKHR vkGetPhysicalDeviceSurfacePresentModesKHR;
PFN_vkCreateSwapchainKHR vkCreateSwapchainKHR;
PFN_vkDestroySwapchainKHR vkDestroySwapchainKHR;
PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHR;
PFN_vkAcquireNextImageKHR vkAcquireNextImageKHR;
PFN_vkQueuePresentKHR vkQueuePresentKHR;
PFN_vkGetPhysicalDeviceDisplayPropertiesKHR vkGetPhysicalDeviceDisplayPropertiesKHR;
PFN_vkGetPhysicalDeviceDisplayPlanePropertiesKHR vkGetPhysicalDeviceDisplayPlanePropertiesKHR;
PFN_vkGetDisplayPlaneSupportedDisplaysKHR vkGetDisplayPlaneSupportedDisplaysKHR;
PFN_vkGetDisplayModePropertiesKHR vkGetDisplayModePropertiesKHR;
PFN_vkCreateDisplayModeKHR vkCreateDisplayModeKHR;
PFN_vkGetDisplayPlaneCapabilitiesKHR vkGetDisplayPlaneCapabilitiesKHR;
PFN_vkCreateDisplayPlaneSurfaceKHR vkCreateDisplayPlaneSurfaceKHR;
PFN_vkCreateSharedSwapchainsKHR vkCreateSharedSwapchainsKHR;

#ifdef VK_USE_PLATFORM_XLIB_KHR
PFN_vkCreateXlibSurfaceKHR vkCreateXlibSurfaceKHR;
PFN_vkGetPhysicalDeviceXlibPresentationSupportKHR vkGetPhysicalDeviceXlibPresentationSupportKHR;
#endif

#ifdef VK_USE_PLATFORM_XCB_KHR
PFN_vkCreateXcbSurfaceKHR vkCreateXcbSurfaceKHR;
PFN_vkGetPhysicalDeviceXcbPresentationSupportKHR vkGetPhysicalDeviceXcbPresentationSupportKHR;
#endif

#ifdef VK_USE_PLATFORM_WAYLAND_KHR
PFN_vkCreateWaylandSurfaceKHR vkCreateWaylandSurfaceKHR;
PFN_vkGetPhysicalDeviceWaylandPresentationSupportKHR vkGetPhysicalDeviceWaylandPresentationSupportKHR;
#endif

#ifdef VK_USE_PLATFORM_MIR_KHR
PFN_vkCreateMirSurfaceKHR vkCreateMirSurfaceKHR;
PFN_vkGetPhysicalDeviceMirPresentationSupportKHR vkGetPhysicalDeviceMirPresentationSupportKHR;
#endif

#ifdef VK_USE_PLATFORM_ANDROID_KHR
PFN_vkCreateAndroidSurfaceKHR vkCreateAndroidSurfaceKHR;
#endif

#ifdef VK_USE_PLATFORM_WIN32_KHR
PFN_vkCreateWin32SurfaceKHR vkCreateWin32SurfaceKHR;
PFN_vkGetPhysicalDeviceWin32PresentationSupportKHR vkGetPhysicalDeviceWin32PresentationSupportKHR;
#endif
PFN_vkCreateDebugReportCallbackEXT vkCreateDebugReportCallbackEXT;
PFN_vkDestroyDebugReportCallbackEXT vkDestroyDebugReportCallbackEXT;
PFN_vkDebugReportMessageEXT vkDebugReportMessageEXT;


#ifdef __cplusplus
}
#endif
