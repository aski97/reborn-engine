/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Graphics pipelines: the shaders and the fixed-function state the GPU runs a
 * draw with, baked into one immutable object before any drawing. One per kind of
 * shape, sharing one layout.
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_PIPELINE_H
#define RB_RENDERER_VULKAN_VULKAN_PIPELINE_H

#include <reborn/core/defines.h>

#include "renderer/renderer_backend.h"
#include "renderer/vulkan/vulkan_device.h"

/*
 * The push constants, few bytes recorded among the commands: the current space
 * to normalized coordinates, its scale x and y and its offset x and y. As
 * shaders/view.glsl has it. They stay for every draw until pushed again.
 */
#define RB_VK_VIEW_PUSH_SIZE (4u * sizeof(f32))

typedef struct rb_vk_pipelines {
    /*
     * What the shaders receive besides the shapes: the texture's set, the view.
     * Shared by the pipelines, so switching between them keeps the pushed view
     * and the bound set (pipeline layout compatibility).
     */
    VkPipelineLayout layout;
    /*
     * Each draws 6 vertices, two triangles, once per record: the vertex buffer
     * bound at 0 is the array of that shape's records (rb_renderer_records).
     */
    VkPipeline shapes[RB_RENDERER_SHAPE_COUNT];
    /* The image format they draw into (dynamic rendering bakes it in): a change needs a rebuild. */
    VkFormat color_format;
} rb_vk_pipelines;

/*
 * Builds the layout and the pipelines for images of `color_format`, with the
 * texture's set at set 0 (`texture_layout`, rb_vk_textures.set_layout: must
 * outlive the pipelines). False (logged): *pipelines is zeroed.
 */
bool rb_vk_pipelines_init(rb_vk_pipelines *pipelines, const rb_vk_device *device,
                          VkFormat color_format, VkDescriptorSetLayout texture_layout);

/* The GPU must be done with them. Zeroes *pipelines; zeroed pipelines are ignored. */
void rb_vk_pipelines_deinit(rb_vk_pipelines *pipelines, const rb_vk_device *device);

#endif /* RB_RENDERER_VULKAN_VULKAN_PIPELINE_H */
