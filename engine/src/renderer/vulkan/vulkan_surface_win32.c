/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Vulkan surfaces for Win32 windows. */
#include "renderer/vulkan/vulkan_surface.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <stdint.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* After <windows.h>: its types use HWND and HINSTANCE. */
#include <vulkan/vulkan_win32.h>

const char *rb_vk_surface_extension(void) {
    return VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
}

bool rb_vk_surface_create(VkSurfaceKHR *surface, const rb_vk_loader *loader,
                          const rb_vk_instance *instance, const rb_window_native *window) {
    RB_ASSERT(surface != NULL && loader != NULL && instance != NULL && window != NULL);
    *surface = VK_NULL_HANDLE;
    /* Present whenever the instance enabled the extension. */
    PFN_vkCreateWin32SurfaceKHR create = (PFN_vkCreateWin32SurfaceKHR)loader->vkGetInstanceProcAddr(
        instance->handle, "vkCreateWin32SurfaceKHR");
    if (create == NULL) {
        RB_LOG_ERROR("Vulkan instance lacks vkCreateWin32SurfaceKHR: "
                     "was " VK_KHR_WIN32_SURFACE_EXTENSION_NAME " enabled?");
        return false;
    }
    VkWin32SurfaceCreateInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR,
        .hinstance = (HINSTANCE)window->display,
        .hwnd = (HWND)(uintptr_t)window->window,
    };
    VkResult result = create(instance->handle, &info, NULL, surface);
    if (result != VK_SUCCESS) {
        RB_LOG_ERROR("vkCreateWin32SurfaceKHR failed: %s", rb_vk_result_name(result));
        *surface = VK_NULL_HANDLE;
        return false;
    }
    return true;
}
