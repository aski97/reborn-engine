/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The Vulkan backend's state, behind renderer/renderer_backend.h.
 * Tests reach the Vulkan objects through it.
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_RENDERER_H
#define RB_RENDERER_VULKAN_VULKAN_RENDERER_H

#include <reborn/core/memory.h>

#include "renderer/renderer_backend.h"
#include "renderer/vulkan/vulkan_capture.h"
#include "renderer/vulkan/vulkan_debug.h"
#include "renderer/vulkan/vulkan_device.h"
#include "renderer/vulkan/vulkan_frame.h"
#include "renderer/vulkan/vulkan_instance.h"
#include "renderer/vulkan/vulkan_loader.h"
#include "renderer/vulkan/vulkan_pipeline.h"
#include "renderer/vulkan/vulkan_swapchain.h"
#include "renderer/vulkan/vulkan_texture.h"

typedef struct rb_vk_renderer {
    rb_allocator allocator; /* for temporary query lists */
    rb_vsync     vsync;     /* as last asked for */

    rb_vk_loader    loader;
    rb_vk_instance  instance;
    VkSurfaceKHR    surface;
    rb_vk_device    device;
    rb_vk_swapchain swapchain;
    /*
     * The window's pixel size the swapchain was last built for, even when that
     * failed or gave none: without a swapchain only another size, or another
     * vsync, tries again, so a failure is logged once, not every frame.
     */
    u32 built_width;
    u32 built_height;
    /* Out of date or suboptimal, or another vsync was asked for: rebuild at the next begin. */
    bool swapchain_stale;

    /* Textures and what they share: the pipelines are built with their set layout. */
    rb_vk_textures textures;
    /* One per kind of shape, built for the swapchain's format once a swapchain exists. */
    rb_vk_pipelines pipelines;

    rb_vk_frame frames[RB_VK_FRAMES_IN_FLIGHT];
    u32         frame_index; /* the copy the current or next frame uses */
    u32         image_index; /* the swapchain image acquired by the current frame */
    /* The texture set the current frame last bound: a batch rebinds only on a change. */
    VkDescriptorSet bound_set;
    /* The pipeline the current frame last bound: rebound only on a change. */
    VkPipeline bound_pipeline;
    /*
     * A Vulkan call failed in a way a rebuild cannot fix (device lost, out of
     * memory): logged once, nothing is drawn any more.
     */
    bool failed;
    /* A booked capture, and the last one's pixels. */
    rb_vk_capture capture;

    /* The messenger's user data: its address must not change while the instance lives. */
    rb_vk_debug debug;
} rb_vk_renderer;

#endif /* RB_RENDERER_VULKAN_VULKAN_RENDERER_H */
