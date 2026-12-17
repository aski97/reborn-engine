/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 4.2, screen capture (ADR 0024): P captures the next frame, saves it as
 * a PNG and shows it here, shrunk, with its number and file size. The hall is
 * in the next capture too: a picture of a picture, one level deeper each time.
 */
#include "sandbox.h"

#include <stdio.h>

#include <reborn/core/log.h>
#include <reborn/image/image.h>

/* In the working directory (the repository root when run as in CLAUDE.md), ignored by git. */
#define CAPTURE_PATH "sandbox-capture.png"

#define CAPTURE_BOX_WIDTH  384.0f
#define CAPTURE_BOX_HEIGHT 216.0f
#define CAPTURE_TOP        48.0f

/*
 * The frame booked by the last render has ended: its pixels go to a PNG file
 * and into a texture. In update, not render: the old texture cannot be
 * destroyed while a frame is being recorded.
 */
static void capture_collect(sandbox_capture *capture, rb_app *app) {
    rb_renderer    *renderer = rb_app_get_renderer(app);
    const rb_image *image = rb_renderer_get_captured_image(renderer);
    if (image == NULL) {
        snprintf(capture->info, sizeof(capture->info), "failed");
        return;
    }
    usize bytes = 0;
    bool  saved = rb_image_write_png(image, CAPTURE_PATH, rb_app_get_allocator(app), &bytes);
    rb_texture_destroy(renderer, capture->texture);
    /* Linear: the hall shows it at a fraction of its size. */
    capture->texture =
        rb_texture_create(renderer, &(rb_texture_desc){.width = image->width,
                                                       .height = image->height,
                                                       .pixels = image->pixels,
                                                       .filter = RB_TEXTURE_FILTER_LINEAR});
    capture->size = (rb_vec2){(f32)image->width, (f32)image->height};
    ++capture->count;
    if (saved) {
        snprintf(capture->info, sizeof(capture->info), "#%u  %ux%u  %zu KB", capture->count,
                 image->width, image->height, (bytes + 512) / 1024);
        RB_LOG_INFO("Frame captured to %s: %ux%u, %zu bytes (P)", CAPTURE_PATH, image->width,
                    image->height, bytes);
    } else {
        snprintf(capture->info, sizeof(capture->info), "#%u unsaved", capture->count);
    }
}

static void capture_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)dt;
    if (game->capture.booked) {
        game->capture.booked = false;
        capture_collect(&game->capture, app);
    }
    if (rb_key_was_pressed(rb_app_get_platform(app), RB_KEY_P)) {
        game->capture.wanted = true;
    }
}

static void capture_shutdown(sandbox_state *game, rb_app *app) {
    rb_texture_destroy(rb_app_get_renderer(app), game->capture.texture);
}

static void capture_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;
    sandbox_draw_panel(renderer, left, CAPTURE_TOP, CAPTURE_BOX_WIDTH, CAPTURE_BOX_HEIGHT);
    /* The picture's shape, fitted inside the box: the window may have another by now. */
    f32 width = CAPTURE_BOX_WIDTH;
    f32 height = CAPTURE_BOX_HEIGHT;
    if (rb_texture_is_valid(renderer, game->capture.texture)) {
        f32 aspect = game->capture.size.x / game->capture.size.y;
        if (width / height > aspect) {
            width = height * aspect;
        } else {
            height = width / aspect;
        }
        rb_renderer_draw_sprite(
            renderer, &(rb_sprite){.rect = {left + (CAPTURE_BOX_WIDTH - width) * 0.5f,
                                            CAPTURE_TOP + (CAPTURE_BOX_HEIGHT - height) * 0.5f,
                                            width, height},
                                   .texture = game->capture.texture,
                                   .color = SANDBOX_WHITE});
    }
    if (view->font == NULL) {
        return;
    }
    const f32     text_left = left + CAPTURE_BOX_WIDTH + 16.0f;
    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    rb_text_draw(renderer, text_left, CAPTURE_TOP, &label, "last capture");
    rb_text_draw(renderer, text_left, CAPTURE_TOP + 12.0f, &value,
                 game->capture.count > 0 ? game->capture.info : "none yet");
    rb_text_draw(renderer, text_left, CAPTURE_TOP + 40.0f, &label,
                 "saved as\n" CAPTURE_PATH "\nin the current directory\n\n"
                 "The hall shows up in the\nnext capture: a picture\nof a picture.\n\n"
                 "Agents: screen.capture\n<file>.png saves what\nthe window shows.");
}

const sandbox_hall SANDBOX_HALL_CAPTURE = {
    .name = "capture",
    .title = "SCREEN CAPTURE",
    .keys = "P capture",
    .shutdown = capture_shutdown,
    .update = capture_update,
    .draw = capture_draw,
};
