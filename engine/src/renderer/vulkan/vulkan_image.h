/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the swapchain's images, the textures and the captures do alike with a
 * VkImage: 2D, color, one mip level, one layer.
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_IMAGE_H
#define RB_RENDERER_VULKAN_VULKAN_IMAGE_H

#include <reborn/core/defines.h>

#include "renderer/vulkan/vulkan_device.h"

/*
 * The layout is how the GPU arranges the pixels in memory: drawing, copying,
 * sampling and showing each want their own. `src` is what must be over before
 * the change, `dst` what must wait for it: pipeline stages, and how each
 * touches the image. Fields left out are zero, Vulkan's "none"; for
 * `old_layout` that is UNDEFINED, the old pixels are not kept.
 */
typedef struct rb_vk_image_transition_desc {
    VkImageLayout         old_layout;
    VkImageLayout         new_layout;
    VkPipelineStageFlags2 src_stage;
    VkAccessFlags2        src_access;
    VkPipelineStageFlags2 dst_stage;
    VkAccessFlags2        dst_access;
} rb_vk_image_transition_desc;

/* Records the barrier that changes the layout of `image`. */
void rb_vk_image_transition(const rb_vk_device *device, VkCommandBuffer commands, VkImage image,
                            const rb_vk_image_transition_desc *desc);

/* False, logged with `what` ("texture"): *view is VK_NULL_HANDLE. */
bool rb_vk_image_view_create(const rb_vk_device *device, VkImage image, VkFormat format,
                             const char *what, VkImageView *view);

#endif /* RB_RENDERER_VULKAN_VULKAN_IMAGE_H */
