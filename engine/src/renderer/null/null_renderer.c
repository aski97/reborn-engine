/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The null backend: a monitor simulated on the clock, nothing drawn. The loop,
 * the game's `render` and the textures' handles work as with a GPU, so what
 * does not look at the pixels runs on machines without Vulkan.
 */
#include <reborn/core/clock.h>
#include <reborn/core/log.h>

#include "renderer/renderer_backend.h"

/* The refresh vsync waits for: the most common one. */
#define NULL_REFRESH_NS (RB_NS_PER_S / 60)

/* A common limit of desktop GPUs. */
#define NULL_TEXTURE_SIZE_MAX 16384

typedef struct null_renderer {
    rb_vsync vsync;
    u64      next_refresh; /* the clock's time of the next one */
    u32      width;        /* of the last frame begun, in pixels */
    u32      height;
} null_renderer;

static bool null_startup(void *state, const rb_renderer_backend_desc *desc, u32 *max_texture_size) {
    null_renderer *renderer = state;
    renderer->vsync = desc->vsync;
    renderer->next_refresh = rb_time_now();
    renderer->width = desc->window_width;
    renderer->height = desc->window_height;
    *max_texture_size = NULL_TEXTURE_SIZE_MAX;
    RB_LOG_INFO("Renderer: null backend, nothing is drawn");
    return true;
}

static void null_shutdown(void *state) {
    (void)state;
}

static bool null_begin_frame(void *state, const rb_renderer_frame_desc *desc, u32 *width,
                             u32 *height) {
    null_renderer *renderer = state;
    renderer->width = desc->window_width;
    renderer->height = desc->window_height;
    if (desc->window_width == 0 || desc->window_height == 0) {
        return false;
    }
    if (renderer->vsync == RB_VSYNC_ON) {
        u64 now = rb_time_now();
        if (now < renderer->next_refresh) {
            rb_time_sleep(renderer->next_refresh - now);
            now = renderer->next_refresh;
        }
        /* A late frame starts the count again: refreshes missed are gone, not made up for. */
        renderer->next_refresh = now + NULL_REFRESH_NS;
    }
    *width = desc->window_width;
    *height = desc->window_height;
    return true;
}

static void null_end_frame(void *state) {
    (void)state;
}

static void null_set_space(void *state, const rb_renderer_space *space) {
    (void)state;
    (void)space;
}

static void null_draw_quad(void *state, const rb_renderer_quad *quad) {
    (void)state;
    (void)quad;
}

static void null_draw_circle(void *state, const rb_circle_shape *shape, rb_color color) {
    (void)state;
    (void)shape;
    (void)color;
}

static bool null_create_texture(void *state, u32 slot, const rb_texture_desc *desc) {
    (void)state;
    (void)slot;
    (void)desc;
    return true;
}

static void null_destroy_texture(void *state, u32 slot) {
    (void)state;
    (void)slot;
}

static void null_set_vsync(void *state, rb_vsync vsync) {
    null_renderer *renderer = state;
    renderer->vsync = vsync;
}

static void null_capture_frame(void *state) {
    (void)state;
    RB_LOG_ERROR("Capture: the null renderer draws nothing to capture");
}

static const rb_image *null_get_captured_image(const void *state) {
    (void)state;
    return NULL;
}

static rb_renderer_info null_get_info(const void *state) {
    const null_renderer *renderer = state;
    return (rb_renderer_info){
        .gpu_name = RB_STRING("none"),
        .gpu_type = RB_STRING("none"),
        .present_mode = RB_STRING("none"),
        .width = renderer->width,
        .height = renderer->height,
    };
}

static rb_renderer_validation_stats null_get_validation_stats(const void *state) {
    (void)state;
    return (rb_renderer_validation_stats){0};
}

const rb_renderer_backend RB_RENDERER_BACKEND_NULL = {
    .name = RB_STRING("null"),
    .state_size = sizeof(null_renderer),
    .startup = null_startup,
    .shutdown = null_shutdown,
    .begin_frame = null_begin_frame,
    .end_frame = null_end_frame,
    .set_space = null_set_space,
    .draw_quad = null_draw_quad,
    .draw_circle = null_draw_circle,
    .create_texture = null_create_texture,
    .destroy_texture = null_destroy_texture,
    .set_vsync = null_set_vsync,
    .capture_frame = null_capture_frame,
    .get_captured_image = null_get_captured_image,
    .get_info = null_get_info,
    .get_validation_stats = null_get_validation_stats,
};
