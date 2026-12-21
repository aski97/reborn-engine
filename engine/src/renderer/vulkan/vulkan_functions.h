/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Vulkan function tables.
 *
 * Each list is an X-macro: it takes the name of another macro, X, and applies
 * it to every function, so a function is named once and X decides what the
 * name becomes (a table field, a loading statement). Tables keep the full
 * Vulkan names: `loader->global.vkCreateInstance(...)`.
 *
 * A function missing from its list is missing from the table: using it is a
 * compile error, as calling it directly is (vulkan_api.h).
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_FUNCTIONS_H
#define RB_RENDERER_VULKAN_VULKAN_FUNCTIONS_H

#include "renderer/vulkan/vulkan_api.h"

/* `PFN_vkCreateInstance vkCreateInstance;` */
#define RB_VK_DECLARE_FUNCTION(name) PFN_##name name;

/* ============================================================================
 * Global level: callable before an instance exists, loaded with
 * vkGetInstanceProcAddr(NULL, name)
 * ========================================================================== */

/* Required: a loader without one of these is unusable. */
#define RB_VK_GLOBAL_FUNCTIONS(X)                                                                  \
    X(vkCreateInstance)                                                                            \
    X(vkEnumerateInstanceExtensionProperties)                                                      \
    X(vkEnumerateInstanceLayerProperties)

typedef struct rb_vk_global_functions {
    RB_VK_GLOBAL_FUNCTIONS(RB_VK_DECLARE_FUNCTION)
    /* Vulkan 1.1. NULL from a 1.0 loader, which means instance version 1.0. */
    PFN_vkEnumerateInstanceVersion vkEnumerateInstanceVersion;
} rb_vk_global_functions;

/* ============================================================================
 * Instance level: loaded with vkGetInstanceProcAddr(instance, name) once the
 * instance exists
 * ========================================================================== */

/* Core 1.0–1.3: required. */
#define RB_VK_INSTANCE_FUNCTIONS(X)                                                                \
    X(vkDestroyInstance)                                                                           \
    X(vkEnumeratePhysicalDevices)                                                                  \
    X(vkGetPhysicalDeviceProperties)                                                               \
    X(vkGetPhysicalDeviceMemoryProperties)                                                         \
    X(vkGetPhysicalDeviceQueueFamilyProperties)                                                    \
    X(vkEnumerateDeviceExtensionProperties)                                                        \
    X(vkCreateDevice)                                                                              \
    X(vkGetDeviceProcAddr)

/* VK_KHR_surface: loaded only when the instance presents to a window. */
#define RB_VK_SURFACE_FUNCTIONS(X)                                                                 \
    X(vkDestroySurfaceKHR)                                                                         \
    X(vkGetPhysicalDeviceSurfaceSupportKHR)                                                        \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR)                                                   \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR)                                                        \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR)

/* VK_EXT_debug_utils: loaded only when the extension is enabled (validation). */
#define RB_VK_DEBUG_UTILS_FUNCTIONS(X)                                                             \
    X(vkCreateDebugUtilsMessengerEXT)                                                              \
    X(vkDestroyDebugUtilsMessengerEXT)

typedef struct rb_vk_instance_functions {
    RB_VK_INSTANCE_FUNCTIONS(RB_VK_DECLARE_FUNCTION)
    /* NULL without a surface extension. */
    RB_VK_SURFACE_FUNCTIONS(RB_VK_DECLARE_FUNCTION)
    /* NULL without validation. */
    RB_VK_DEBUG_UTILS_FUNCTIONS(RB_VK_DECLARE_FUNCTION)
} rb_vk_instance_functions;

/* ============================================================================
 * Device level: loaded with vkGetDeviceProcAddr(device, name). They belong to
 * one device and skip the loader's dispatch: the driver, or the layers enabled
 * over it, gets the call directly.
 * ========================================================================== */

/* Core 1.0–1.3: required. */
#define RB_VK_DEVICE_FUNCTIONS(X)                                                                  \
    X(vkDestroyDevice)                                                                             \
    X(vkDeviceWaitIdle)                                                                            \
    X(vkGetDeviceQueue)                                                                            \
    X(vkCreateImageView)                                                                           \
    X(vkDestroyImageView)                                                                          \
    X(vkCreateCommandPool)                                                                         \
    X(vkDestroyCommandPool)                                                                        \
    X(vkResetCommandPool)                                                                          \
    X(vkAllocateCommandBuffers)                                                                    \
    X(vkBeginCommandBuffer)                                                                        \
    X(vkEndCommandBuffer)                                                                          \
    X(vkCreateSemaphore)                                                                           \
    X(vkDestroySemaphore)                                                                          \
    X(vkCreateFence)                                                                               \
    X(vkDestroyFence)                                                                              \
    X(vkWaitForFences)                                                                             \
    X(vkResetFences)                                                                               \
    X(vkQueueSubmit2)                                                                              \
    X(vkCmdPipelineBarrier2)                                                                       \
    X(vkCmdBeginRendering)                                                                         \
    X(vkCmdEndRendering)                                                                           \
    X(vkCreateShaderModule)                                                                        \
    X(vkDestroyShaderModule)                                                                       \
    X(vkCreatePipelineLayout)                                                                      \
    X(vkDestroyPipelineLayout)                                                                     \
    X(vkCreateGraphicsPipelines)                                                                   \
    X(vkDestroyPipeline)                                                                           \
    X(vkCmdBindPipeline)                                                                           \
    X(vkCmdSetViewport)                                                                            \
    X(vkCmdSetScissor)                                                                             \
    X(vkCmdPushConstants)                                                                          \
    X(vkCmdBindVertexBuffers)                                                                      \
    X(vkCmdDraw)                                                                                   \
    X(vkAllocateMemory)                                                                            \
    X(vkFreeMemory)                                                                                \
    X(vkMapMemory)                                                                                 \
    X(vkUnmapMemory)                                                                               \
    X(vkCreateBuffer)                                                                              \
    X(vkDestroyBuffer)                                                                             \
    X(vkGetBufferMemoryRequirements)                                                               \
    X(vkBindBufferMemory)                                                                          \
    X(vkCreateImage)                                                                               \
    X(vkDestroyImage)                                                                              \
    X(vkGetImageMemoryRequirements)                                                                \
    X(vkBindImageMemory)                                                                           \
    X(vkCmdCopyBufferToImage)                                                                      \
    X(vkCmdCopyImageToBuffer)                                                                      \
    X(vkCreateSampler)                                                                             \
    X(vkDestroySampler)                                                                            \
    X(vkCreateDescriptorSetLayout)                                                                 \
    X(vkDestroyDescriptorSetLayout)                                                                \
    X(vkCreateDescriptorPool)                                                                      \
    X(vkDestroyDescriptorPool)                                                                     \
    X(vkAllocateDescriptorSets)                                                                    \
    X(vkFreeDescriptorSets)                                                                        \
    X(vkUpdateDescriptorSets)                                                                      \
    X(vkCmdBindDescriptorSets)

/* VK_KHR_swapchain: always enabled, the renderer always presents to a window. */
#define RB_VK_SWAPCHAIN_FUNCTIONS(X)                                                               \
    X(vkCreateSwapchainKHR)                                                                        \
    X(vkDestroySwapchainKHR)                                                                       \
    X(vkGetSwapchainImagesKHR)                                                                     \
    X(vkAcquireNextImageKHR)                                                                       \
    X(vkQueuePresentKHR)

typedef struct rb_vk_device_functions {
    RB_VK_DEVICE_FUNCTIONS(RB_VK_DECLARE_FUNCTION)
    RB_VK_SWAPCHAIN_FUNCTIONS(RB_VK_DECLARE_FUNCTION)
} rb_vk_device_functions;

#endif /* RB_RENDERER_VULKAN_VULKAN_FUNCTIONS_H */
