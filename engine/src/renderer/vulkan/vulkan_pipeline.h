/*
 * Graphics pipelines (ADR 0015): the shaders and the fixed-function state the
 * GPU runs a draw with, each baked into one immutable object at startup. Two,
 * sharing one layout: quads, colored and textured (ADR 0017), and circles
 * (ADR 0029).
 */
#ifndef RB_VULKAN_PIPELINE_H
#define RB_VULKAN_PIPELINE_H

#include <reborn/defines.h>

#include <stddef.h>

#include "renderer/vulkan/vulkan_device.h"

/*
 * The shaders' push constants (ADR 0015, F1; ADR 0016; ADR 0027). Mirrors the
 * block in shaders/quad.glsl byte for byte: std430 starts a mat4 and a vec4 on
 * 16-byte boundaries, so `color` comes right after `view`, where it needs no
 * padding, and the vec2s (8-byte boundaries) follow. Pushed in two parts, since
 * push constants persist across draws: the view when the space changes, the
 * quad (from `color`) with each draw.
 */
typedef struct rb_vk_quad_push {
    f32 view[16];     /* the current space to normalized coordinates, column-major (rb_mat4) */
    f32 color[4];     /* linear, straight alpha; multiplies the texture */
    f32 origin[2];    /* the quad's top-left corner, turned (rb_sprite_quad) */
    f32 axis_x[2];    /* its top edge, turned */
    f32 axis_y[2];    /* its left edge, turned */
    f32 uv_offset[2]; /* the region's top-left corner, as fractions of the texture (ADR 0018) */
    f32 uv_size[2];   /* the region's size, as fractions of the texture */
} rb_vk_quad_push;

/* A mismatch would draw garbage without any error: checked at compile time. */
_Static_assert(offsetof(rb_vk_quad_push, color) == 64, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, origin) == 80, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, axis_x) == 88, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, axis_y) == 96, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, uv_offset) == 104, "must match shaders/quad.glsl");
_Static_assert(offsetof(rb_vk_quad_push, uv_size) == 112, "must match shaders/quad.glsl");
/* Vulkan guarantees at least 128 bytes of push constants. */
_Static_assert(sizeof(rb_vk_quad_push) == 120, "must match shaders/quad.glsl");

/* The part pushed with each draw. */
#define RB_VK_QUAD_PUSH_OFFSET offsetof(rb_vk_quad_push, color)
#define RB_VK_QUAD_PUSH_SIZE   (sizeof(rb_vk_quad_push) - RB_VK_QUAD_PUSH_OFFSET)

/*
 * The circle's push constants (ADR 0029). Mirrors the block in
 * shaders/circle.glsl. It shares the quad's layout and range: `view` and
 * `color` where rb_vk_quad_push has them, so the view pushed at a change of
 * space serves both pipelines; the rest means something else in each.
 */
typedef struct rb_vk_circle_push {
    f32 view[16];      /* as rb_vk_quad_push's */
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
_Static_assert(offsetof(rb_vk_circle_push, center) == 80, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, outer) == 88, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, inner) == 92, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, middle) == 96, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, half_sweep) == 104, "must match shaders/circle.glsl");
_Static_assert(offsetof(rb_vk_circle_push, extent) == 112, "must match shaders/circle.glsl");
/* Within the layout's range, which is the quad's. */
_Static_assert(sizeof(rb_vk_circle_push) <= sizeof(rb_vk_quad_push), "beyond the push range");

/* The part pushed with each draw. */
#define RB_VK_CIRCLE_PUSH_OFFSET offsetof(rb_vk_circle_push, color)
#define RB_VK_CIRCLE_PUSH_SIZE   (sizeof(rb_vk_circle_push) - RB_VK_CIRCLE_PUSH_OFFSET)

/* Both stages of both pipelines read the push constants. */
#define RB_VK_PUSH_STAGES (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)

typedef struct rb_vk_pipelines {
    /*
     * What the shaders receive besides the vertices: the texture's set, the
     * push constants. Shared by both pipelines, so switching between them keeps
     * the pushed view and the bound set (pipeline layout compatibility).
     */
    VkPipelineLayout layout;
    VkPipeline       quad;
    VkPipeline       circle;
    /* The image format they draw into (dynamic rendering bakes it in): a change needs a rebuild. */
    VkFormat color_format;
} rb_vk_pipelines;

/*
 * Builds the layout and both pipelines for images of `color_format`, with the
 * texture's set at set 0 (`texture_layout`, rb_vk_textures.set_layout: must
 * outlive the pipelines). False (logged): *pipelines is zeroed.
 */
bool rb_vk_pipelines_create(rb_vk_pipelines *pipelines, const rb_vk_device *device,
                            VkFormat color_format, VkDescriptorSetLayout texture_layout);

/* The GPU must be done with them. Zeroes *pipelines; zeroed pipelines are ignored. */
void rb_vk_pipelines_destroy(rb_vk_pipelines *pipelines, const rb_vk_device *device);

#endif /* RB_VULKAN_PIPELINE_H */
