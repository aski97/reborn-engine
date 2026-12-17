/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 4.1, commands and input (ADR 0022, 0023): driving the sandbox from
 * outside. Left, the step count and the pause, a ticker that advances one
 * cell per step, the last sandbox.clear: paused, the ticker stops with
 * everything on game time while the clear color, on the wall clock, keeps
 * turning; `step 1` moves it one cell. Right, the keys and buttons down and
 * the mouse as the engine sees them, injected or not, and whether real input
 * is on.
 */
#include "sandbox.h"

#include <stdio.h>
#include <string.h>

#define COMMANDS_TICKS    60u /* steps per ticker round: a second at 60 steps/s */
#define COMMANDS_TOP      44.0f
#define COMMANDS_WIDTH    296.0f
#define COMMANDS_HEIGHT   152.0f
#define COMMANDS_INPUT_X  (SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - COMMANDS_WIDTH)
#define COMMANDS_KEYS_MAX 34u /* glyphs across the panel, after the margins */

static void cmd_clear(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)app;
    sandbox_commands *commands = &((sandbox_state *)state)->commands;
    if (args->count == 0) {
        commands->clear_fixed = false;
        snprintf(commands->last, sizeof(commands->last), "turning");
        rb_json_write_bool(rb_command_reply_get_json(reply), "fixed", false);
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
    commands->clear_fixed = true;
    commands->clear_color = rb_color_srgb(rgb[0], rgb[1], rgb[2], 1.0f);
    snprintf(commands->last, sizeof(commands->last), "%.2f %.2f %.2f", (f64)rgb[0], (f64)rgb[1],
             (f64)rgb[2]);
    rb_json_write_bool(rb_command_reply_get_json(reply), "fixed", true);
}

static const rb_command_desc COMMANDS_CLEAR = {
    "sandbox.clear",
    "[<r> <g> <b>]",
    "fix the clear color (sRGB, 0..1); nothing: turning hue",
    0,
    3,
    cmd_clear};

static void commands_init(sandbox_state *game, rb_app *app) {
    snprintf(game->commands.last, sizeof(game->commands.last), "none yet");
    /* A failure is logged; the sandbox goes on without that command. */
    rb_app_register_command(app, &COMMANDS_CLEAR);
}

static void commands_draw_app(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;
    const f32    top = COMMANDS_TOP;
    sandbox_draw_panel(renderer, left, top, COMMANDS_WIDTH, COMMANDS_HEIGHT);

    bool          paused = rb_app_is_paused(view->app);
    u64           step = rb_app_get_step_index(view->app);
    rb_color      state_color = paused ? SANDBOX_YELLOW : SANDBOX_GREEN;
    rb_text_style style = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    char          line[48];
    snprintf(line, sizeof(line), "STEP %llu", (unsigned long long)step);
    rb_text_draw(renderer, left + 8.0f, top + 8.0f, &style, line);
    rb_text_style state_style = style;
    state_style.color = state_color;
    state_style.align_x = RB_TEXT_ALIGN_RIGHT;
    rb_text_draw(renderer, left + COMMANDS_WIDTH - 8.0f, top + 8.0f, &state_style,
                 paused ? "PAUSED" : "RUNNING");

    /* The ticker: one cell lit per step, the current one brighter. */
    const f32 cell = (COMMANDS_WIDTH - 16.0f) / (f32)COMMANDS_TICKS;
    u32       current = (u32)(step % COMMANDS_TICKS);
    for (u32 i = 0; i <= current; ++i) {
        rb_color color = i == current ? state_color : rb_color_srgb(1.0f, 1.0f, 1.0f, 0.35f);
        rb_renderer_draw_quad(renderer, left + 8.0f + (f32)i * cell, top + 34.0f, cell - 1.0f,
                              12.0f, color);
    }

    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    rb_text_draw(renderer, left + 8.0f, top + 60.0f, &label, "sandbox.clear:");
    rb_text_draw(renderer, left + 8.0f, top + 74.0f, &value, game->commands.last);
    rb_text_draw(renderer, left + 8.0f, top + 104.0f, &label,
                 "reborn-cmd <port> pause\n"
                 "  step 10   resume   sandbox.goto 3\n"
                 "  sandbox.clear 0.2 0.25 0.3");
}

static void commands_draw_input(const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    rb_platform *platform = rb_app_get_platform(view->app);
    const f32    left = COMMANDS_INPUT_X;
    const f32    top = COMMANDS_TOP;
    sandbox_draw_panel(renderer, left, top, COMMANDS_WIDTH, COMMANDS_HEIGHT);

    rb_text_style style = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_draw(renderer, left + 8.0f, top + 8.0f, &style, "INPUT");
    bool          real = rb_app_is_real_input_enabled(view->app);
    rb_text_style real_style = style;
    real_style.align_x = RB_TEXT_ALIGN_RIGHT;
    real_style.color = real ? SANDBOX_GREEN : SANDBOX_YELLOW;
    rb_text_draw(renderer, left + COMMANDS_WIDTH - 8.0f, top + 8.0f, &real_style,
                 real ? "REAL ON" : "REAL OFF");

    /* Every key down, by name, as many as fit; "..." when more are held. */
    char  keys[COMMANDS_KEYS_MAX + 1];
    usize used = 0;
    bool  cut = false;
    for (u32 key = 1; key < RB_KEY_COUNT && !cut; ++key) {
        if (!rb_key_is_down(platform, (rb_key)key)) {
            continue;
        }
        const char *name = rb_key_name((rb_key)key);
        usize       need = strlen(name) + (used > 0 ? 1 : 0);
        if (used + need > COMMANDS_KEYS_MAX - 3) {
            cut = true;
            break;
        }
        snprintf(keys + used, sizeof(keys) - used, "%s%s", used > 0 ? " " : "", name);
        used += need;
    }
    if (cut) {
        snprintf(keys + used, sizeof(keys) - used, "...");
    } else if (used == 0) {
        snprintf(keys, sizeof(keys), "-");
    }
    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    rb_text_draw(renderer, left + 8.0f, top + 34.0f, &label, "keys down");
    rb_text_draw(renderer, left + 8.0f, top + 46.0f, &value, keys);

    /* The mouse: where it is in window pixels, then one letter per button, lit while down. */
    rb_mouse_position mouse = rb_mouse_get_position(platform);
    char              where[48];
    snprintf(where, sizeof(where), "%d,%d (window pixels)", mouse.x, mouse.y);
    rb_text_draw(renderer, left + 8.0f, top + 64.0f, &label, "mouse");
    rb_text_draw(renderer, left + 8.0f, top + 76.0f, &value, where);
    static const char *const letters[RB_MOUSE_BUTTON_COUNT] = {"L", "R", "M", "4", "5"};
    for (u32 button = 0; button < RB_MOUSE_BUTTON_COUNT; ++button) {
        rb_text_style letter = style;
        letter.color = rb_mouse_button_is_down(platform, (rb_mouse_button)button)
                           ? SANDBOX_YELLOW
                           : rb_color_srgb(1.0f, 1.0f, 1.0f, 0.25f);
        rb_text_draw(renderer, left + 8.0f + (f32)button * 24.0f, top + 92.0f, &letter,
                     letters[button]);
    }
    rb_text_draw(renderer, left + 8.0f, top + 122.0f, &label,
                 "input.tap T, input.click <x> <y>:\n"
                 "injected input shows here like real.");
}

static void commands_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    commands_draw_app(game, view);
    commands_draw_input(view);
    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN, 212.0f, &caption,
                 "Start with --listen <port> (or --script <file>), then send commands\n"
                 "with reborn-cmd: one JSON reply per line. Paused, the updates stop and\n"
                 "everything on game time stands still; rendering and the gallery go on.");
}

const sandbox_hall SANDBOX_HALL_COMMANDS = {
    .name = "commands",
    .title = "COMMANDS AND INPUT",
    .init = commands_init,
    .draw = commands_draw,
};
