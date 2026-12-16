/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Vulkan surfaces for X11 windows, through Xlib. */
#include "renderer/vulkan/vulkan_surface.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <X11/Xlib.h>

/* After Xlib: its types use Display, Window and VisualID. */
#include <vulkan/vulkan_xlib.h>

const char *rb_vk_surface_extension(void) {
    return VK_KHR_XLIB_SURFACE_EXTENSION_NAME;
}

bool rb_vk_surface_create(VkSurfaceKHR *surface, const rb_vk_loader *loader,
                          const rb_vk_instance *instance, const rb_window_native *window) {
    RB_ASSERT(surface != NULL && loader != NULL && instance != NULL && window != NULL);
    *surface = VK_NULL_HANDLE;
    /* Present whenever the instance enabled the extension. */
    PFN_vkCreateXlibSurfaceKHR create = (PFN_vkCreateXlibSurfaceKHR)loader->vkGetInstanceProcAddr(
        instance->handle, "vkCreateXlibSurfaceKHR");
    if (create == NULL) {
        RB_LOG_ERROR("Vulkan instance lacks vkCreateXlibSurfaceKHR: "
                     "was " VK_KHR_XLIB_SURFACE_EXTENSION_NAME " enabled?");
        return false;
    }
    /*
     * The driver talks to the X server through this connection, so it must
     * outlive the surface: the renderer stops before the platform.
     */
    VkXlibSurfaceCreateInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR,
        .dpy = (Display *)window->display,
        .window = (Window)window->window,
    };
    VkResult result = create(instance->handle, &info, NULL, surface);
    if (result != VK_SUCCESS) {
        RB_LOG_ERROR("vkCreateXlibSurfaceKHR failed: %s", rb_vk_result_name(result));
        *surface = VK_NULL_HANDLE;
        return false;
    }
    return true;
}
