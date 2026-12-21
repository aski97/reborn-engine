/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What a renderer backend is: a table of functions that renderer.c calls, the
 * same whoever draws. renderer.c keeps what does not depend on the GPU: the
 * checks on what a game passes, the camera, the textures' handles and sizes,
 * the geometry of the shapes, what goes in a batch. A backend gets shapes ready
 * to draw, and never a stale handle, a call outside a frame or a minimized
 * window.
 *
 * A new backend is a file with its table, declared below and listed in renderer.c.
 */
#ifndef RB_RENDERER_RENDERER_BACKEND_H
#define RB_RENDERER_RENDERER_BACKEND_H

#include <reborn/image/image.h>
#include <reborn/core/math.h>
#include <reborn/renderer/renderer.h>

#include "platform/window_native.h"
#include "renderer/camera2d_internal.h"
#include "renderer/circle_internal.h"
#include "renderer/sprite_internal.h"

/* The game's textures and one of renderer.c's own. A backend knows them by slot, below this. */
#define RB_RENDERER_TEXTURE_SLOTS (RB_RENDERER_MAX_TEXTURES + 1)

typedef struct rb_renderer_backend_desc {
    rb_allocator     allocator; /* outlives the backend */
    rb_window_native window;
    u32              window_width; /* in pixels */
    u32              window_height;
    bool             validation;
    rb_vsync         vsync;
} rb_renderer_backend_desc;

typedef struct rb_renderer_frame_desc {
    /* The window's size now, in pixels: what the frame should measure. 0 is possible. */
    u32      window_width;
    u32      window_height;
    rb_color clear_color; /* linear */
} rb_renderer_frame_desc;

/* The space the draws that follow are in. */
typedef struct rb_renderer_space {
    /* Onto the image, whose sides go from -1 (left, top) to 1: position * scale + offset. */
    rb_vec2 scale;
    rb_vec2 offset;
    /* The draws show only here. Inside the image, at times with no pixels. */
    rb_camera2d_field clip;
} rb_renderer_space;

/* ============================================================================
 * Batches
 *
 * Shapes that follow one another, alike in all a GPU sets once for a draw call:
 * the kind of shape, the texture, the space. One call draws them all, each from
 * a record of its own. The records hold nothing but f32: no padding, so a
 * backend can hand an array of them to the GPU as it is.
 * ========================================================================== */

typedef enum rb_renderer_shape {
    RB_RENDERER_SHAPE_QUAD,
    RB_RENDERER_SHAPE_EDGED_QUAD, /* with rounded corners or a border */
    RB_RENDERER_SHAPE_CIRCLE,
    RB_RENDERER_SHAPE_COUNT
} rb_renderer_shape;

typedef struct rb_renderer_quad {
    rb_sprite_quad corners;
    /*
     * The region of the texture, in its pixels; a negative size is read backward. The quad
     * shows nothing beside it, whatever the filter; past the texture, its edge pixels.
     */
    rb_rect  source;
    rb_color color; /* multiplies the texture's */
} rb_renderer_quad;

typedef struct rb_renderer_edged_quad {
    rb_renderer_quad quad;
    rb_sprite_edges  edges;
    /* How much of the space a pixel measures: as far as the edges fade. */
    f32 pixel_size;
} rb_renderer_edged_quad;

typedef struct rb_renderer_circle {
    rb_circle_shape shape;
    rb_color        color;
} rb_renderer_circle;

_Static_assert(sizeof(rb_renderer_quad) == 14 * sizeof(f32), "only f32, no padding");
_Static_assert(sizeof(rb_renderer_edged_quad) == 23 * sizeof(f32), "only f32, no padding");
_Static_assert(sizeof(rb_renderer_circle) == 13 * sizeof(f32), "only f32, no padding");

/* Past it a batch ends and another begins: no limit for a game. */
#define RB_RENDERER_MAX_BATCH_SHAPES 1024u

/* One kind at a time. */
typedef union rb_renderer_records {
    rb_renderer_quad       quads[RB_RENDERER_MAX_BATCH_SHAPES];
    rb_renderer_edged_quad edged_quads[RB_RENDERER_MAX_BATCH_SHAPES];
    rb_renderer_circle     circles[RB_RENDERER_MAX_BATCH_SHAPES];
} rb_renderer_records;

typedef struct rb_renderer_batch {
    rb_renderer_shape shape; /* which array of the records */
    u32               count; /* at least 1 */
    /* Its slot: there is always one, white for plain quads. Circles have none: 0. */
    u32                        texture;
    const rb_renderer_records *records; /* until the call returns */
} rb_renderer_batch;

/* `state` is the backend's own: `state_size` bytes, zeroed before startup, which never move. */
typedef struct rb_renderer_backend {
    rb_string name; /* in the config and in rb_renderer_info */
    usize     state_size;

    /*
     * False on failure (logged), with nothing left open: shutdown does not
     * follow. `*max_texture_size`: the longest side a texture may have, in pixels.
     */
    bool (*startup)(void *state, const rb_renderer_backend_desc *desc, u32 *max_texture_size);
    /* Frees the textures still there too. */
    void (*shutdown)(void *state);

    /*
     * Starts a frame cleared to its color and stores its size in pixels, which
     * may differ from the window's. With vsync, waits as long as it takes to pace
     * the loop. False when there is nothing to draw into. A space is always set
     * before the first draw.
     */
    bool (*begin_frame)(void *state, const rb_renderer_frame_desc *desc, u32 *width, u32 *height);
    /* Shows the frame. Only after a begin_frame that returned true. */
    void (*end_frame)(void *state);

    /* These two only inside a frame. */
    void (*set_space)(void *state, const rb_renderer_space *space);
    /* Over what is already there, each shape over those before it. */
    void (*draw_batch)(void *state, const rb_renderer_batch *batch);

    /*
     * Into a free slot, inside a frame too; the pixels may go once it returns.
     * The size is within the limit. False on failure (logged): the slot stays free.
     */
    bool (*create_texture)(void *state, u32 slot, const rb_texture_desc *desc);
    /* Earlier frames may still use it, the one begun does not. */
    void (*destroy_texture)(void *state, u32 slot);

    /* A value other than the last; takes effect at the next frame begun. */
    void (*set_vsync)(void *state, rb_vsync vsync);

    /* Inside a frame: the capture is there once the frame has ended. */
    void (*capture_frame)(void *state);
    const rb_image *(*get_captured_image)(const void *state);

    /* Without `backend`, `vsync` and `texture_count`, which renderer.c fills in. */
    rb_renderer_info (*get_info)(const void *state);
    rb_renderer_validation_stats (*get_validation_stats)(const void *state);
} rb_renderer_backend;

/* vulkan/vulkan_renderer.c */
extern const rb_renderer_backend RB_RENDERER_BACKEND_VULKAN;
/* null/null_renderer.c */
extern const rb_renderer_backend RB_RENDERER_BACKEND_NULL;

#endif /* RB_RENDERER_RENDERER_BACKEND_H */
