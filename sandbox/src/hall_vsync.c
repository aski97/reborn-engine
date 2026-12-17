/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 5.5, vsync (ADR 0039). Y asks the renderer for the other vsync while
 * the sandbox runs; the hall shows what was asked for, the present mode the
 * surface gave, and the frame rate. With vsync on the frames last a refresh
 * period; off, they last what they cost.
 *
 * The bars sweep across on the wall clock, fast: a frame shown while the
 * monitor is halfway through reading the image cuts them in two, offset (the
 * tear). A compositor (Windows' in a window, most Linux desktops) shows whole
 * frames, so they tear only where nothing composes the window.
 */
#include "sandbox.h"

#include <reborn/core/clock.h>

#include <math.h>
#include <stdio.h>

#define VSYNC_BARS_TOP    44.0f
#define VSYNC_BARS_HEIGHT 150.0f
#define VSYNC_BARS        8u
#define VSYNC_BAR_WIDTH   24.0f
#define VSYNC_SWEEP_NS    (600u * RB_NS_PER_MS)          /* a bar crosses the hall in 0.6 s */
#define VSYNC_NOTE_X      (SANDBOX_HALL_MARGIN + 320.0f) /* right of the longest mode name */

static void vsync_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)game;
    (void)dt;
    if (rb_key_was_pressed(rb_app_get_platform(app), RB_KEY_Y)) {
        rb_renderer *renderer = rb_app_get_renderer(app);
        bool         on = rb_renderer_get_info(renderer).vsync == RB_VSYNC_ON;
        rb_renderer_set_vsync(renderer, on ? RB_VSYNC_OFF : RB_VSYNC_ON);
    }
}

static void vsync_draw_bars(const sandbox_state *game, rb_renderer *renderer) {
    const f32 left = SANDBOX_HALL_MARGIN;
    const f32 width = SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN;
    const f32 spacing = width / (f32)VSYNC_BARS;
    sandbox_draw_panel(renderer, left, VSYNC_BARS_TOP, width, VSYNC_BARS_HEIGHT);
    f32 offset = sandbox_phase(game->start, VSYNC_SWEEP_NS) * width;
    for (u32 i = 0; i < VSYNC_BARS; ++i) {
        /* Wrapped into the panel: a bar leaving on the right comes back on the left, cut in two. */
        f32 x = fmodf(offset + (f32)i * spacing, width);
        f32 inside = fminf(VSYNC_BAR_WIDTH, width - x);
        rb_renderer_draw_quad(renderer, left + x, VSYNC_BARS_TOP, inside, VSYNC_BARS_HEIGHT,
                              SANDBOX_WHITE);
        if (inside < VSYNC_BAR_WIDTH) {
            rb_renderer_draw_quad(renderer, left, VSYNC_BARS_TOP, VSYNC_BAR_WIDTH - inside,
                                  VSYNC_BARS_HEIGHT, SANDBOX_WHITE);
        }
    }
}

static void vsync_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    vsync_draw_bars(game, renderer);
    if (view->font == NULL) {
        return;
    }
    const f32          left = SANDBOX_HALL_MARGIN;
    const f32          top = VSYNC_BARS_TOP + VSYNC_BARS_HEIGHT + 12.0f;
    rb_renderer_info   info = rb_renderer_get_info(renderer);
    rb_app_frame_stats stats = rb_app_get_frame_stats(view->app);
    bool               on = info.vsync == RB_VSYNC_ON;
    rb_text_style      label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style      mode =
        sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, on ? SANDBOX_GREEN : SANDBOX_YELLOW);
    rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    char          line[96];

    rb_text_draw(renderer, left, top + 4.0f, &label, "vsync");
    rb_text_draw(renderer, left + 112.0f, top, &mode, on ? "ON" : "OFF");
    rb_text_draw(renderer, VSYNC_NOTE_X, top + 4.0f, &label,
                 on ? "each frame waits for the refresh" : "each frame shown when ready");

    rb_text_draw(renderer, left, top + 28.0f, &label, "present mode");
    rb_text_draw(renderer, left + 112.0f, top + 24.0f, &value, info.present_mode);
    rb_text_draw(renderer, VSYNC_NOTE_X, top + 28.0f, &label, "what the surface gave");

    rb_text_draw(renderer, left, top + 52.0f, &label, "frames");
    if (stats.frames > 0) {
        snprintf(line, sizeof(line), "%.0f fps  %.2f ms  max %.2f", stats.fps, stats.frame_avg_ms,
                 stats.frame_max_ms);
    } else {
        snprintf(line, sizeof(line), "-");
    }
    rb_text_draw(renderer, left + 112.0f, top + 48.0f, &value, line);

    rb_text_draw(renderer, left, top + 76.0f, &label,
                 "Y switches vsync: off, the frame rate shows what a frame costs.");
    rb_text_draw(renderer, left, top + 88.0f, &label,
                 "The bars tear where nothing composes the window (fullscreen).");
}

const sandbox_hall SANDBOX_HALL_VSYNC = {
    .name = "vsync",
    .title = "VSYNC",
    .keys = "Y vsync on/off",
    .update = vsync_update,
    .draw = vsync_draw,
};
