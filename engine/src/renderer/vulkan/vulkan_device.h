/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Vulkan device: the GPU the renderer works with.
 *
 * A physical device is a GPU as the installation lists it (a CPU
 * implementation such as lavapipe included): it is chosen, not created. The
 * logical device is the engine's session with it, opened with the features,
 * extensions and queues the engine uses; device-level functions belong to it.
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_DEVICE_H
#define RB_RENDERER_VULKAN_VULKAN_DEVICE_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>

#include "renderer/vulkan/vulkan_functions.h"
#include "renderer/vulkan/vulkan_instance.h"

typedef struct rb_vk_device {
    VkPhysicalDevice           physical;
    VkPhysicalDeviceProperties properties; /* name, type, version, limits */
    /* Heaps and memory types, for rb_vk_memory_find_type. */
    VkPhysicalDeviceMemoryProperties memory;
    VkDevice                         handle;
    rb_vk_device_functions           vk;
    /* One family does graphics and presents to the surface: one queue for both. */
    u32     queue_family;
    VkQueue queue;
} rb_vk_device;

/*
 * Picks the best GPU that can present to `surface` and opens a device on it
 * with VK_KHR_swapchain, dynamic rendering and synchronization2. `allocator`
 * serves the temporary lists (GPUs, queue families, extensions). False
 * (logged): no suitable GPU or a Vulkan error; *device is zeroed then.
 */
bool rb_vk_device_init(rb_vk_device *device, const rb_vk_instance *instance, rb_allocator allocator,
                       VkSurfaceKHR surface);

/* Waits for the device to go idle, destroys it, zeroes *device. A zeroed device is ignored. */
void rb_vk_device_deinit(rb_vk_device *device);

/*
 * Blocks until `fence` is signaled, that is until the GPU is done with the
 * submit it came with. Whatever it returns, what that submit used may then be
 * destroyed: a wait that fails, out of memory, leaves the GPU at work, so the
 * whole device is waited for instead. The result is the fence's own.
 */
VkResult rb_vk_device_wait_fence(const rb_vk_device *device, VkFence fence);

/*
 * Preference among suitable GPUs, higher is better: discrete, integrated,
 * virtual, CPU, then anything else. Ties keep the loader's order.
 */
u32 rb_vk_device_type_rank(VkPhysicalDeviceType type);

/* "discrete", "integrated", "virtual", "CPU", "other": for logs. */
const char *rb_vk_device_type_name(VkPhysicalDeviceType type);

#endif /* RB_RENDERER_VULKAN_VULKAN_DEVICE_H */
