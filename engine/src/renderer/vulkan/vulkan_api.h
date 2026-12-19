/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * How engine code includes Vulkan: this file, never <vulkan/vulkan.h>.
 *
 * VK_NO_PROTOTYPES makes the header declare types and PFN_vk* function
 * pointer types only, not the functions: the engine never links the loader,
 * so a direct call such as vkCreateInstance(...) must fail to compile instead
 * of failing to link. Every call goes through a table (vulkan_functions.h).
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_API_H
#define RB_RENDERER_VULKAN_VULKAN_API_H

#ifndef VK_NO_PROTOTYPES
    #define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan.h>

/*
 * "VK_ERROR_OUT_OF_HOST_MEMORY", for logs; "VK_UNKNOWN_RESULT" for the codes of
 * extensions the engine does not use.
 */
const char *rb_vk_result_name(VkResult result);

#endif /* RB_RENDERER_VULKAN_VULKAN_API_H */
