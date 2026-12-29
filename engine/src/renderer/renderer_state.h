/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The renderer's state, the same over every backend. For renderer.c and the
 * tests: the rest of the engine goes through the functions.
 */
#ifndef RB_RENDERER_RENDERER_STATE_H
#define RB_RENDERER_RENDERER_STATE_H

#include <reborn/core/memory.h>

#include "core/containers/handle_pool.h"
#include "renderer/renderer_backend.h"
#include "renderer/renderer_internal.h"

typedef struct rb_renderer_texture_size {
    u32 width;
    u32 height;
} rb_renderer_texture_size;

struct rb_renderer {
    rb_allocator               allocator;
    const rb_renderer_backend *backend;
    void                      *backend_state;
    const rb_platform         *platform;
    rb_window                  window;

    rb_vsync vsync;       /* as last asked for */
    rb_color clear_color; /* linear */

    /* Between a successful begin and its end. */
    bool in_frame;
    /*
     * In a frame, and not held back by the app: inside `render`. Draws need it;
     * destroying a texture needs its opposite, the frame may already use it.
     */
    bool draws_allowed;
    u32  frame_width; /* pixels */
    u32  frame_height;
    /*
     * How much of the current space one pixel measures: 1 in window pixels, the
     * camera's otherwise. What is drawn for a shape with fading edges reaches
     * this far past them, so the fade fits.
     */
    f32 pixel_size;
    /*
     * The current space. Its clip is the camera's field, off the frame too: the
     * backend gets the part of it inside `clip`, the game's.
     */
    rb_renderer_space space;
    rb_camera2d_field clip; /* inside the frame; the whole frame when the game sets none */

    /*
     * The open batch: the shapes drawn and not yet handed to the backend, none when
     * `batch_count` is 0. Its kind and texture are those of its first shape.
     */
    rb_renderer_shape        batch_shape;
    u32                      batch_texture;
    u32                      batch_count;
    rb_renderer_records      batch_records;
    rb_renderer_frame_counts counts; /* since the last frame begun */

    u32                      max_texture_size;
    rb_handle_pool           textures;
    u16                      texture_generations[RB_RENDERER_MAX_TEXTURES];
    u32                      texture_free_slots[RB_RENDERER_MAX_TEXTURES];
    rb_renderer_texture_size texture_sizes[RB_RENDERER_TEXTURE_SLOTS];
};

#endif /* RB_RENDERER_RENDERER_STATE_H */
