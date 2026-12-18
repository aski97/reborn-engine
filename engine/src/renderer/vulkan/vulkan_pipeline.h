/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Graphics pipelines: the shaders and the fixed-function state the GPU runs a
 * draw with, baked into one immutable object before any drawing. Three, sharing
 * one layout: quads, colored and textured; quads with rounded corners or a
 * border; circles.
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_PIPELINE_H
#define RB_RENDERER_VULKAN_VULKAN_PIPELINE_H

#include <reborn/core/defines.h>

#include <stddef.h>

#include "renderer/vulkan/vulkan_device.h"

/*
 * The quads' push constants. Mirrors the block in shaders/quad.glsl byte for
 * byte: std430 starts a vec4 on a 16-byte boundary and a vec2 on an 8-byte one,
 * and this order needs no padding. Push constants persist across draws, so each
 * part is pushed only when it changes: the view with the space, the quad (from
 * `color`) with each draw, its edges only when it has rounded corners or a
 * border.
 */
typedef struct rb_vk_quad_push {
    f32 view[4];      /* the current space to normalized coordinates: scale x, y, offset x, y */
    f32 color[4];     /* linear, straight alpha; multiplies the texture */
    f32 origin[2];    /* the quad's top-left corner, turned (rb_sprite_quad) */
    f32 axis_x[2];    /* its top edge, turned */
    f32 axis_y[2];    /* its left edge, turned */
    f32 uv_offset[2]; /* the region's top-left corner, as fractions of the texture */
    f32 uv_size[2];   /* the region's size, as fractions of the texture */
    /* The edges: rb_sprite_edges, and the size of a pixel of the current space. */
    f32 size[2];
    f32 border_color[4];
    f32 corner_radius;
    f32 border_width;
    f32 pixel;
} rb_vk_quad_push;

/* A mismatch would draw garbage without any error: checked at compile time. */
_Static_assert(offsetof(rb_vk_quad_push, color) == 16, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, origin) == 32, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, axis_x) == 40, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, axis_y) == 48, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, uv_offset) == 56, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, uv_size) == 64, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, size) == 72, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, border_color) == 80, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, corner_radius) == 96, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, border_width) == 100, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, pixel) == 104, "must match shaders/quad.glsl");
_Static_assert(sizeof(rb_vk_quad_push) <= 128, "beyond what every device guarantees");

/* The part pushed with each draw: a plain quad stops before its edges. */
#define RB_VK_QUAD_PUSH_OFFSET     offsetof(rb_vk_quad_push, color)
#define RB_VK_QUAD_PUSH_SIZE       (offsetof(rb_vk_quad_push, size) - RB_VK_QUAD_PUSH_OFFSET)
#define RB_VK_QUAD_EDGES_PUSH_SIZE (sizeof(rb_vk_quad_push) - RB_VK_QUAD_PUSH_OFFSET)

/*
 * The circle's push constants. Mirrors the block in shaders/circle.glsl. It
 * shares the quad's layout and range: `view` and `color` where rb_vk_quad_push
 * has them, so the view pushed at a change of space serves every pipeline; the
 * rest means something else in each.
 */
typedef struct rb_vk_circle_push {
    f32 view[4];       /* as rb_vk_quad_push's */
    f32 color[4];      /* linear, straight alpha; the coverage multiplies its alpha */
    f32 center[2];     /* in the current space */
    f32 outer;         /* the radius */
    f32 inner;         /* the ring's inner edge; 0: filled */
    f32 middle[2];     /* cosine and sine of the arc's middle */
    f32 half_sweep[2]; /* cosine and sine of half the sweep; (-1, 0): the whole circle */
    f32 extent;        /* half the side of the square drawn */
} rb_vk_circle_push;

_Static_assert(offsetof(rb_vk_circle_push, view) == offsetof(rb_vk_quad_push, view),
               "the view is shared with the quad pipeline");
_Static_assert(offsetof(rb_vk_circle_push, color) == offsetof(rb_vk_quad_push, color),
               "the color is shared with the quad pipeline");
_Static_assert(offsetof(rb_vk_circle_push, center) == 32, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, outer) == 40, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, inner) == 44, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, middle) == 48, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, half_sweep) == 56, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, extent) == 64, "must match shaders/circle.glsl");
/* Within the layout's range, which is the quad's. */
_Static_assert(sizeof(rb_vk_circle_push) <= sizeof(rb_vk_quad_push), "beyond the push range");

/* The part pushed with each draw. */
#define RB_VK_CIRCLE_PUSH_OFFSET offsetof(rb_vk_circle_push, color)
#define RB_VK_CIRCLE_PUSH_SIZE   (sizeof(rb_vk_circle_push) - RB_VK_CIRCLE_PUSH_OFFSET)

/* The vertex shader reads where the shape goes, the fragment shader its color and edges. */
#define RB_VK_PUSH_STAGES (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)

typedef struct rb_vk_pipelines {
    /*
     * What the shaders receive besides the vertices: the texture's set, the
     * push constants. Shared by the pipelines, so switching between them keeps
     * the pushed view and the bound set (pipeline layout compatibility).
     */
    VkPipelineLayout layout;
    VkPipeline       quad;
    VkPipeline       quad_edges; /* a quad with rounded corners or a border */
    VkPipeline       circle;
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
