/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What a renderer backend is: a table of functions that renderer.c calls, the
 * same whoever draws. renderer.c keeps what does not depend on the GPU: the
 * checks on what a game passes, the camera, the textures' handles and sizes,
 * the geometry of the shapes. A backend gets shapes ready to draw, and never a
 * stale handle, a call outside a frame or a minimized window.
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

typedef struct rb_renderer_quad {
    rb_sprite_quad corners;
    rb_color       color;   /* multiplies the texture's */
    u32            texture; /* its slot: there is always one, white for a plain quad */
    /*
     * The region of the texture, in its pixels; a negative size is read backward. The quad
     * shows nothing beside it, whatever the filter; past the texture, its edge pixels.
     */
    rb_rect source;
    /* Rounded corners and a border; NULL: none, the edges end at a whole pixel. */
    const rb_sprite_edges *edges;
    /* How much of the space a pixel measures: as far as `edges` fade. */
    f32 pixel_size;
} rb_renderer_quad;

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

    /* These three only inside a frame. */
    void (*set_space)(void *state, const rb_renderer_space *space);
    void (*draw_quad)(void *state, const rb_renderer_quad *quad);
    void (*draw_circle)(void *state, const rb_circle_shape *shape, rb_color color);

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

    /* Without `backend` and `vsync`, which renderer.c fills in. */
    rb_renderer_info (*get_info)(const void *state);
    rb_renderer_validation_stats (*get_validation_stats)(const void *state);
} rb_renderer_backend;

/* vulkan/vulkan_renderer.c */
extern const rb_renderer_backend RB_RENDERER_BACKEND_VULKAN;
/* null/null_renderer.c */
extern const rb_renderer_backend RB_RENDERER_BACKEND_NULL;

#endif /* RB_RENDERER_RENDERER_BACKEND_H */
