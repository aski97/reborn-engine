/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 5.2, driving the sandbox from outside: commands, injected input, screen
 * captures. Left, the step count and the pause, a ticker that advances one cell
 * per step, the last sandbox.clear: paused, the ticker stops with everything on
 * game time while the clear color, on the wall clock, keeps turning; `step 1`
 * moves it one cell. Right, the keys and buttons down and the mouse as the
 * engine sees them, injected or not, and whether real input is on.
 *
 * Below, P captures the next frame, saves it as a PNG and shows it, shrunk,
 * with its number and file size. The hall is in the next capture too: a picture
 * of a picture, one level deeper each time.
 */
#include "sandbox.h"

#include <stdio.h>
#include <string.h>

#include <reborn/core/log.h>
#include <reborn/image/image.h>

#define OUTSIDE_TICKS    60u /* steps per ticker round: a second at 60 steps/s */
#define OUTSIDE_TOP      44.0f
#define OUTSIDE_WIDTH    296.0f
#define OUTSIDE_HEIGHT   152.0f
#define OUTSIDE_INPUT_X  (SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - OUTSIDE_WIDTH)
#define OUTSIDE_KEYS_MAX 34u /* glyphs across the panel, after the margins */

/* In the current directory; git ignores it in the repository's root. */
#define OUTSIDE_CAPTURE_PATH "sandbox-capture.png"

#define OUTSIDE_CAPTURE_TOP    204.0f
#define OUTSIDE_CAPTURE_WIDTH  232.0f
#define OUTSIDE_CAPTURE_HEIGHT 130.5f /* 16:9 */

/* ============================================================================
 * sandbox.clear
 * ========================================================================== */

static void cmd_clear(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)app;
    sandbox_outside *outside = &((sandbox_state *)state)->outside;
    if (args->count == 0) {
        outside->clear_fixed = false;
        snprintf(outside->last_clear, sizeof(outside->last_clear), "turning");
        rb_json_write_bool(rb_command_reply_get_json(reply), RB_STRING("fixed"), false);
        return;
    }
    if (args->count != 3) {
        rb_command_reply_error(reply, "give r g b from 0 to 1, or nothing for the turning hue");
        return;
    }
    f32 rgb[3];
    for (u32 i = 0; i < 3; ++i) {
        if (!rb_command_arg_f32(args, i, &rgb[i], reply)) {
            return;
        }
        if (rgb[i] < 0.0f || rgb[i] > 1.0f) {
            rb_command_reply_error(reply, "argument %u: %g is outside 0..1", i + 1, (f64)rgb[i]);
            return;
        }
    }
    outside->clear_fixed = true;
    outside->clear_color = rb_color_srgb(rgb[0], rgb[1], rgb[2], 1.0f);
    snprintf(outside->last_clear, sizeof(outside->last_clear), "%.2f %.2f %.2f", (f64)rgb[0],
             (f64)rgb[1], (f64)rgb[2]);
    rb_json_write_bool(rb_command_reply_get_json(reply), RB_STRING("fixed"), true);
}

static const rb_command_desc OUTSIDE_CLEAR = {
    RB_STRING("sandbox.clear"),
    RB_STRING("[<r> <g> <b>]"),
    RB_STRING("fix the clear color (sRGB, 0..1); nothing: turning hue"),
    0,
    3,
    cmd_clear};

static void outside_init(sandbox_state *game, rb_app *app) {
    snprintf(game->outside.last_clear, sizeof(game->outside.last_clear), "none yet");
    /* A failure is logged; the sandbox goes on without that command. */
    rb_app_register_command(app, &OUTSIDE_CLEAR);
}

/* ============================================================================
 * Capture
 * ========================================================================== */

/*
 * The frame booked by the last render has ended: its pixels go to a PNG file
 * and into a texture. In update, not render, whose frame may already use the
 * old texture: it could not be destroyed.
 */
static void outside_collect(sandbox_outside *outside, rb_app *app) {
    rb_renderer    *renderer = rb_app_get_renderer(app);
    const rb_image *image = rb_renderer_get_captured_image(renderer);
    if (image == NULL) {
        snprintf(outside->capture_info, sizeof(outside->capture_info), "failed");
        return;
    }
    usize bytes = 0;
    bool  saved = rb_image_write_png(image, rb_string_from_cstr(OUTSIDE_CAPTURE_PATH),
                                     rb_app_get_allocator(app), &bytes);
    rb_texture_destroy(renderer, outside->capture);
    /* Linear: the hall shows it at a fraction of its size. */
    outside->capture =
        rb_texture_create(renderer, &(rb_texture_desc){.width = image->width,
                                                       .height = image->height,
                                                       .pixels = image->pixels,
                                                       .filter = RB_TEXTURE_FILTER_LINEAR});
    ++outside->captures;
    if (saved) {
        snprintf(outside->capture_info, sizeof(outside->capture_info), "#%u  %ux%u  %zu KB",
                 outside->captures, image->width, image->height, (bytes + 512) / 1024);
        RB_LOG_INFO("Frame captured to %s: %ux%u, %zu bytes (P)", OUTSIDE_CAPTURE_PATH,
                    image->width, image->height, bytes);
    } else {
        snprintf(outside->capture_info, sizeof(outside->capture_info), "#%u unsaved",
                 outside->captures);
    }
}

static void outside_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)app;
    if (key == RB_KEY_P) {
        game->outside.capture_wanted = true;
    }
}

static void outside_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)dt;
    if (game->outside.capture_booked) {
        game->outside.capture_booked = false;
        outside_collect(&game->outside, app);
    }
}

static void outside_shutdown(sandbox_state *game, rb_app *app) {
    rb_texture_destroy(rb_app_get_renderer(app), game->outside.capture);
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

static void outside_draw_app(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;
    const f32    top = OUTSIDE_TOP;
    sandbox_draw_panel(renderer, left, top, OUTSIDE_WIDTH, OUTSIDE_HEIGHT);

    bool          paused = rb_app_is_paused(view->app);
    u64           step = rb_app_get_step_index(view->app);
    rb_color      state_color = paused ? SANDBOX_YELLOW : SANDBOX_GREEN;
    rb_text_style style = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_string     line = rb_string_format(view->frame, "STEP %llu", (unsigned long long)step);
    rb_text_draw(renderer, left + 8.0f, top + 8.0f, &style, line);
    rb_text_style state_style = style;
    state_style.color = state_color;
    state_style.align_x = RB_TEXT_ALIGN_RIGHT;
    rb_text_draw(renderer, left + OUTSIDE_WIDTH - 8.0f, top + 8.0f, &state_style,
                 paused ? RB_STRING("PAUSED") : RB_STRING("RUNNING"));

    /* The ticker: one cell lit per step, the current one brighter. */
    const f32 cell = (OUTSIDE_WIDTH - 16.0f) / (f32)OUTSIDE_TICKS;
    u32       current = (u32)(step % OUTSIDE_TICKS);
    for (u32 i = 0; i <= current; ++i) {
        rb_color color = i == current ? state_color : rb_color_srgb(1.0f, 1.0f, 1.0f, 0.35f);
        rb_renderer_draw_quad(renderer, left + 8.0f + (f32)i * cell, top + 34.0f, cell - 1.0f,
                              12.0f, color);
    }

    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    rb_text_draw(renderer, left + 8.0f, top + 60.0f, &label, RB_STRING("sandbox.clear:"));
    rb_text_draw(renderer, left + 8.0f, top + 74.0f, &value,
                 rb_string_from_cstr(game->outside.last_clear));
    rb_text_draw(renderer, left + 8.0f, top + 104.0f, &label,
                 RB_STRING("reborn-cmd <port> pause\n"
                           "  step 10   resume   sandbox.goto 3\n"
                           "  sandbox.clear 0.2 0.25 0.3"));
}

static void outside_draw_input(const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    rb_platform *platform = rb_app_get_platform(view->app);
    const f32    left = OUTSIDE_INPUT_X;
    const f32    top = OUTSIDE_TOP;
    sandbox_draw_panel(renderer, left, top, OUTSIDE_WIDTH, OUTSIDE_HEIGHT);

    rb_text_style style = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_draw(renderer, left + 8.0f, top + 8.0f, &style, RB_STRING("INPUT"));
    bool          real = rb_app_is_real_input_enabled(view->app);
    rb_text_style real_style = style;
    real_style.align_x = RB_TEXT_ALIGN_RIGHT;
    real_style.color = real ? SANDBOX_GREEN : SANDBOX_YELLOW;
    rb_text_draw(renderer, left + OUTSIDE_WIDTH - 8.0f, top + 8.0f, &real_style,
                 real ? RB_STRING("REAL ON") : RB_STRING("REAL OFF"));

    /* Every key down, by name, as many as fit; "..." when more are held. */
    rb_string keys = RB_STRING("");
    for (u32 key = 1; key < RB_KEY_COUNT; ++key) {
        if (!rb_key_is_down(platform, (rb_key)key)) {
            continue;
        }
        rb_string   name = rb_key_name((rb_key)key);
        const char *space = keys.length > 0 ? " " : "";
        if (keys.length + strlen(space) + name.length > OUTSIDE_KEYS_MAX - 3) {
            keys = rb_string_format(view->frame, RB_STRING_FMT "...", RB_STRING_ARG(keys));
            break;
        }
        keys = rb_string_format(view->frame, RB_STRING_FMT "%s" RB_STRING_FMT, RB_STRING_ARG(keys),
                                space, RB_STRING_ARG(name));
    }
    if (keys.length == 0) {
        keys = RB_STRING("-");
    }
    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    rb_text_draw(renderer, left + 8.0f, top + 34.0f, &label, RB_STRING("keys down"));
    rb_text_draw(renderer, left + 8.0f, top + 46.0f, &value, keys);

    /* The mouse: where it is in window pixels, then one letter per button, lit while down. */
    rb_mouse_position mouse = rb_mouse_get_position(platform);
    rb_string where = rb_string_format(view->frame, "%d,%d (window pixels)", mouse.x, mouse.y);
    rb_text_draw(renderer, left + 8.0f, top + 64.0f, &label, RB_STRING("mouse"));
    rb_text_draw(renderer, left + 8.0f, top + 76.0f, &value, where);
    static const rb_string letters[RB_MOUSE_BUTTON_COUNT] = {
        RB_STRING("L"), RB_STRING("R"), RB_STRING("M"), RB_STRING("4"), RB_STRING("5")};
    for (u32 button = 0; button < RB_MOUSE_BUTTON_COUNT; ++button) {
        rb_text_style letter = style;
        letter.color = rb_mouse_button_is_down(platform, (rb_mouse_button)button)
                           ? SANDBOX_YELLOW
                           : rb_color_srgb(1.0f, 1.0f, 1.0f, 0.25f);
        rb_text_draw(renderer, left + 8.0f + (f32)button * 24.0f, top + 92.0f, &letter,
                     letters[button]);
    }
    rb_text_draw(renderer, left + 8.0f, top + 122.0f, &label,
                 RB_STRING("input.tap T, input.click <x> <y>:\n"
                           "injected input shows here too."));
}

static void outside_draw_capture(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;
    sandbox_draw_panel(renderer, left, OUTSIDE_CAPTURE_TOP, OUTSIDE_CAPTURE_WIDTH,
                       OUTSIDE_CAPTURE_HEIGHT);
    /* The picture's shape, fitted inside the box: the window may have another by now. */
    f32 width = OUTSIDE_CAPTURE_WIDTH;
    f32 height = OUTSIDE_CAPTURE_HEIGHT;
    if (rb_texture_is_valid(renderer, game->outside.capture)) {
        rb_vec2 size = rb_texture_get_size(renderer, game->outside.capture);
        f32     aspect = size.x / size.y;
        if (width / height > aspect) {
            width = height * aspect;
        } else {
            height = width / aspect;
        }
        rb_renderer_draw_sprite(
            renderer, &(rb_sprite){.rect = {left + OUTSIDE_CAPTURE_WIDTH * 0.5f,
                                            OUTSIDE_CAPTURE_TOP + OUTSIDE_CAPTURE_HEIGHT * 0.5f,
                                            width, height},
                                   .centered = true,
                                   .texture = game->outside.capture,
                                   .color = SANDBOX_WHITE});
    }
    if (view->font == NULL) {
        return;
    }
    const f32     text_left = left + OUTSIDE_CAPTURE_WIDTH + 16.0f;
    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    rb_text_draw(renderer, text_left, OUTSIDE_CAPTURE_TOP, &label, RB_STRING("last capture"));
    rb_text_draw(renderer, text_left, OUTSIDE_CAPTURE_TOP + 12.0f, &value,
                 game->outside.captures > 0 ? rb_string_from_cstr(game->outside.capture_info)
                                            : RB_STRING("none yet"));
    rb_text_draw(renderer, text_left, OUTSIDE_CAPTURE_TOP + 36.0f, &label,
                 RB_STRING("P saves " OUTSIDE_CAPTURE_PATH ". Press it again:\n"
                           "a picture of a picture. Paused, it waits for\n"
                           "the next step; screen.capture <file>.png,\n"
                           "for agents, does not.\n"
                           "\n"
                           "Start with --listen <port>, then send\n"
                           "commands with reborn-cmd. Paused, what is\n"
                           "on game time stands still; rendering and\n"
                           "the gallery go on."));
}

static void outside_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font != NULL) {
        outside_draw_app(game, view);
        outside_draw_input(view);
    }
    outside_draw_capture(game, view);
}

const sandbox_hall SANDBOX_HALL_OUTSIDE = {
    .name = RB_STRING("outside"),
    .title = RB_STRING("DRIVEN FROM OUTSIDE"),
    .keys = RB_STRING("P capture"),
    .init = outside_init,
    .shutdown = outside_shutdown,
    .update = outside_update,
    .draw = outside_draw,
    .key = outside_key,
};
