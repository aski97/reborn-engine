/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Textures: images in device memory that the quads' shaders sample.
 *
 * A texture is an image (the pixels, in the GPU's own tiling), its memory, a
 * view (how shaders see it: 2D, RGBA) and a descriptor set (binding 0: the
 * view with a sampler), which a draw binds so the fragment shader reads it.
 * What every texture shares lives next to them: the set layout the pipeline
 * is built with, the pool the sets come from, the two samplers.
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_TEXTURE_H
#define RB_RENDERER_VULKAN_VULKAN_TEXTURE_H

#include <reborn/core/defines.h>
#include <reborn/renderer/renderer.h>

#include "renderer/renderer_backend.h"
#include "renderer/vulkan/vulkan_device.h"

/*
 * sRGB: the sampler decodes the color to linear, alpha stays linear. The colors
 * are multiplied by their alpha (rb_premultiply_pixels).
 */
#define RB_VK_TEXTURE_FORMAT VK_FORMAT_R8G8B8A8_SRGB

typedef struct rb_vk_texture {
    VkImage         image;
    VkDeviceMemory  memory;      /* one allocation per texture */
    VkDeviceSize    memory_size; /* as allocated, padding included */
    VkImageView     view;
    VkDescriptorSet set; /* from rb_vk_textures.pool, written once at creation */
    u32             width;
    u32             height;
} rb_vk_texture;

typedef struct rb_vk_textures {
    /* Binding 0: one combined image sampler, read by the fragment shader. */
    VkDescriptorSetLayout set_layout;
    /* Sets for every slot, freed one by one. */
    VkDescriptorPool pool;
    VkSampler        samplers[2];                      /* indexed by rb_texture_filter */
    rb_vk_texture    slots[RB_RENDERER_TEXTURE_SLOTS]; /* a free one is zeroed */
} rb_vk_textures;

/*
 * The shared objects, every slot free. False (logged): *textures holds what was
 * created, for rb_vk_textures_deinit.
 */
bool rb_vk_textures_init(rb_vk_textures *textures, const rb_vk_device *device);

/*
 * The GPU must be done with every texture (device idle). Frees the textures
 * still alive, then the shared objects; zeroes *textures. A zeroed
 * *textures is ignored.
 */
void rb_vk_textures_deinit(rb_vk_textures *textures, const rb_vk_device *device);

/*
 * Creates the texture of the free slot `slot` and uploads its pixels, waiting
 * for the copy: the device's queue must be usable. False on failure (logged):
 * the slot stays free.
 */
bool rb_vk_textures_add(rb_vk_textures *textures, const rb_vk_device *device, u32 slot,
                        const rb_texture_desc *desc);

/*
 * Frees the texture of `slot`. The GPU must be done with it: no recorded or
 * running frame may use it.
 */
void rb_vk_textures_remove(rb_vk_textures *textures, const rb_vk_device *device, u32 slot);

#endif /* RB_RENDERER_VULKAN_VULKAN_TEXTURE_H */
