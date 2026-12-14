/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Vulkan surfaces: the object that lets Vulkan present to a window. Each
 * window system has its own extension and its own function to create one, so
 * there is a file for each (vulkan_surface_win32.c, vulkan_surface_xlib.c),
 * chosen by CMake. Destroyed with vkDestroySurfaceKHR, the same for all.
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_SURFACE_H
#define RB_RENDERER_VULKAN_VULKAN_SURFACE_H

#include "platform/window_native.h"
#include "renderer/vulkan/vulkan_instance.h"
#include "renderer/vulkan/vulkan_loader.h"

/*
 * The instance extension that creates surfaces here. The instance must enable
 * it, with VK_KHR_surface, before rb_vk_surface_create can work.
 */
const char *rb_vk_surface_extension(void);

/*
 * A surface for `window`, to destroy before the window and the instance. False
 * (logged) on a Vulkan error; *surface is then VK_NULL_HANDLE.
 */
bool rb_vk_surface_create(VkSurfaceKHR *surface, const rb_vk_loader *loader,
                          const rb_vk_instance *instance, const rb_window_native *window);

#endif /* RB_RENDERER_VULKAN_VULKAN_SURFACE_H */
