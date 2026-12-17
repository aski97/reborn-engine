/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 5.3, input latency (ADR 0037). A square drawn every frame where the
 * last pump saw the mouse, its corner on the system cursor's tip. The OS draws
 * its cursor as the monitor reads the image, outside any game's queue: moved
 * fast, the square trails it by what the frame's journey costs. I switches
 * the loop between reading the input after the frame's waits (late, the
 * default) and before them (early): the gap and the input's age grow.
 */
#include "sandbox.h"

#include <stdio.h>

#define LATENCY_SQUARE_PIXELS 24.0f /* on screen, whatever the zoom: about the cursor's size */

static void latency_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)game;
    (void)dt;
    if (rb_key_was_pressed(rb_app_get_platform(app), RB_KEY_I)) {
        bool late = rb_app_get_input_sampling(app) == RB_APP_INPUT_SAMPLING_LATE;
        rb_app_set_input_sampling(app,
                                  late ? RB_APP_INPUT_SAMPLING_EARLY : RB_APP_INPUT_SAMPLING_LATE);
    }
}

static void latency_draw(const sandbox_state *game, const sandbox_view *view) {
    (void)game;
    rb_renderer *renderer = view->renderer;
    if (view->font != NULL) {
        const f32 left = SANDBOX_HALL_MARGIN;
        bool      late = rb_app_get_input_sampling(view->app) == RB_APP_INPUT_SAMPLING_LATE;
        rb_app_frame_stats stats = rb_app_get_frame_stats(view->app);
        rb_text_style      label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        rb_text_style      mode = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE,
                                                late ? SANDBOX_GREEN : SANDBOX_YELLOW);
        rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_BLUE);
        char          line[96];

        rb_text_draw(renderer, left, 44.0f, &label, "input read");
        rb_text_draw(renderer, left + 96.0f, 40.0f, &mode, late ? "LATE" : "EARLY");
        rb_text_draw(renderer, left + 208.0f, 44.0f, &label,
                     late ? "after the frame's waits (GPU, a free image)"
                          : "before them: the waits age it");

        rb_text_draw(renderer, left, 72.0f, &label, "input age");
        if (stats.frames > 0) {
            snprintf(line, sizeof(line), "%.1f ms  max %.1f", stats.input_age_avg_ms,
                     stats.input_age_max_ms);
        } else {
            snprintf(line, sizeof(line), "-");
        }
        rb_text_draw(renderer, left + 96.0f, 68.0f, &value, line);
        rb_text_draw(renderer, left, 92.0f, &label,
                     "from the last pump to the frame handed over; the queue and the monitor");
        rb_text_draw(renderer, left, 102.0f, &label, "add the rest.");

        rb_text_draw(renderer, left, 124.0f, &label, "frame");
        snprintf(line, sizeof(line), stats.frames > 0 ? "%.1f ms" : "-", stats.frame_avg_ms);
        rb_text_draw(renderer, left + 96.0f, 120.0f, &value, line);

        rb_text_draw(renderer, left, 302.0f, &label,
                     "Move the mouse fast here: the square trails the system cursor.");
        rb_text_draw(renderer, left, 314.0f, &label,
                     "I reads the input early, then late again: the gap and the age change.");
    }
    if (view->mouse_inside) {
        f32 side = LATENCY_SQUARE_PIXELS / view->zoom;
        rb_renderer_draw_quad(renderer, view->mouse.x, view->mouse.y, side, side, SANDBOX_RED);
    }
}

const sandbox_hall SANDBOX_HALL_LATENCY = {
    .name = "latency",
    .title = "INPUT LATENCY",
    .keys = "I early/late",
    .update = latency_update,
    .draw = latency_draw,
};
