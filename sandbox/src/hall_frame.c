/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 5.1, frame timing: when a frame is shown and how old its input is, two
 * settings that act on each other.
 *
 * Y turns vsync on and off: the hall shows the present mode the surface gave
 * and the frame's time, a refresh period with vsync on, what the frame costs
 * with it off. The bars sweep across fast: a frame shown while the monitor is
 * halfway through reading the image cuts them in two, offset (the tear). A
 * compositor (Windows' in a window, most Linux desktops) shows whole frames, so
 * they tear only where nothing composes the window. F11, in any hall, gives the
 * window the whole monitor: there the system often stops composing it. The row
 * says what the window is, not what was asked.
 *
 * The square is drawn where the last pump saw the mouse, its corner on the
 * system cursor's tip. The OS draws its cursor as the monitor reads the image,
 * outside any game's queue: moved fast, the square trails it by what the
 * frame's journey costs. I switches the loop between reading the input after
 * the frame's waits (late, the default) and before them (early), when the gap
 * and the input's age grow.
 */
#include "sandbox.h"

#include <math.h>

#define FRAME_BARS_TOP    44.0f
#define FRAME_BARS_HEIGHT 104.0f
#define FRAME_BARS        8u
#define FRAME_BAR_WIDTH   24.0f
#define FRAME_SWEEPS      2.0f /* across the hall, per second of game time */

#define FRAME_ROWS_TOP (FRAME_BARS_TOP + FRAME_BARS_HEIGHT + 12.0f)
#define FRAME_ROW      24.0f
#define FRAME_VALUE_X  (SANDBOX_HALL_MARGIN + 112.0f)
#define FRAME_NOTE_X   (SANDBOX_HALL_MARGIN + 320.0f) /* right of the longest mode name */

#define FRAME_SQUARE_PIXELS 24.0f /* on screen, whatever the zoom: about the cursor's size */

static void frame_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)game;
    if (key == RB_KEY_Y) {
        rb_renderer *renderer = rb_app_get_renderer(app);
        bool         on = rb_renderer_get_info(renderer).vsync == RB_VSYNC_ON;
        rb_renderer_set_vsync(renderer, on ? RB_VSYNC_OFF : RB_VSYNC_ON);
    } else if (key == RB_KEY_I) {
        bool late = rb_app_get_input_sampling(app) == RB_APP_INPUT_SAMPLING_LATE;
        rb_app_set_input_sampling(app,
                                  late ? RB_APP_INPUT_SAMPLING_EARLY : RB_APP_INPUT_SAMPLING_LATE);
    }
}

static void frame_draw_bars(const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;
    const f32    width = SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN;
    const f32    spacing = width / (f32)FRAME_BARS;
    sandbox_draw_panel(renderer, left, FRAME_BARS_TOP, width, FRAME_BARS_HEIGHT);
    f32 offset = sandbox_game_phase(view->app, view->alpha, 1) * FRAME_SWEEPS * width;
    rb_renderer_set_clip(renderer, &(rb_rect){left, FRAME_BARS_TOP, width, FRAME_BARS_HEIGHT});
    for (u32 i = 0; i < FRAME_BARS; ++i) {
        /* A bar leaving on the right comes back on the left: drawn at both, cut by the panel. */
        f32 x = left + fmodf(offset + (f32)i * spacing, width);
        rb_renderer_draw_quad(renderer, x, FRAME_BARS_TOP, FRAME_BAR_WIDTH, FRAME_BARS_HEIGHT,
                              SANDBOX_WHITE);
        rb_renderer_draw_quad(renderer, x - width, FRAME_BARS_TOP, FRAME_BAR_WIDTH,
                              FRAME_BARS_HEIGHT, SANDBOX_WHITE);
    }
    rb_renderer_set_clip(renderer, NULL);
}

/* A label, a large value and a note, which may be empty. */
static void frame_draw_row(const sandbox_view *view, u32 row, rb_string label, rb_string value,
                           rb_color color, rb_string note) {
    f32           y = FRAME_ROWS_TOP + (f32)row * FRAME_ROW;
    rb_text_style small = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style large = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, color);
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN, y + 4.0f, &small, label);
    rb_text_draw(view->renderer, FRAME_VALUE_X, y, &large, value);
    rb_text_draw(view->renderer, FRAME_NOTE_X, y + 4.0f, &small, note);
}

static void frame_draw_text(const sandbox_view *view) {
    rb_renderer_info   info = rb_renderer_get_info(view->renderer);
    rb_app_frame_stats stats = rb_app_get_frame_stats(view->app);
    bool               on = info.vsync == RB_VSYNC_ON;
    bool               late = rb_app_get_input_sampling(view->app) == RB_APP_INPUT_SAMPLING_LATE;
    rb_string          frames = RB_STRING("-"); /* before the first second */
    rb_string          age = RB_STRING("-");
    if (stats.frames > 0) {
        frames = rb_string_format(view->frame, "%.0f fps  %.2f ms  max %.2f", stats.fps,
                                  stats.frame_avg_ms, stats.frame_max_ms);
        age = rb_string_format(view->frame, "%.1f ms  max %.1f", stats.input_age_avg_ms,
                               stats.input_age_max_ms);
    }
    frame_draw_row(view, 0, RB_STRING("vsync (Y)"), on ? RB_STRING("ON") : RB_STRING("OFF"),
                   on ? SANDBOX_GREEN : SANDBOX_YELLOW,
                   on ? RB_STRING("each frame waits for the refresh")
                      : RB_STRING("each frame shown when ready"));
    frame_draw_row(view, 1, RB_STRING("present mode"), info.present_mode, SANDBOX_BLUE,
                   RB_STRING("what the surface gave"));
    frame_draw_row(view, 2, RB_STRING("frames"), frames, SANDBOX_BLUE, RB_STRING(""));
    frame_draw_row(view, 3, RB_STRING("input (I)"), late ? RB_STRING("LATE") : RB_STRING("EARLY"),
                   late ? SANDBOX_GREEN : SANDBOX_YELLOW,
                   late ? RB_STRING("read after the frame's waits")
                        : RB_STRING("read before them: they age it"));
    frame_draw_row(view, 4, RB_STRING("input age"), age, SANDBOX_BLUE, RB_STRING(""));

    rb_platform   *platform = rb_app_get_platform(view->app);
    bool           full = rb_window_is_fullscreen(platform, rb_app_get_window(view->app));
    rb_window_size size = rb_window_get_size(platform, rb_app_get_window(view->app));
    frame_draw_row(
        view, 5, RB_STRING("screen (F11)"), full ? RB_STRING("FULLSCREEN") : RB_STRING("WINDOW"),
        full ? SANDBOX_GREEN : SANDBOX_YELLOW,
        rb_string_format(view->frame, "%ux%u pixels", size.pixel_width, size.pixel_height));

    rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN, FRAME_ROWS_TOP + 6.0f * FRAME_ROW + 6.0f,
                 &caption,
                 RB_STRING("Move the mouse fast: the square trails the system cursor.\n"
                           "The bars tear with vsync off, where nothing composes the window."));
}

static void frame_draw(const sandbox_state *game, const sandbox_view *view) {
    (void)game;
    frame_draw_bars(view);
    if (view->font != NULL) {
        frame_draw_text(view);
    }
    if (view->mouse_inside) {
        f32 side = FRAME_SQUARE_PIXELS / view->zoom;
        rb_renderer_draw_quad(view->renderer, view->mouse.x, view->mouse.y, side, side,
                              SANDBOX_RED);
    }
}

const sandbox_hall SANDBOX_HALL_FRAME = {
    .name = RB_STRING("frame"),
    .title = RB_STRING("FRAME TIMING"),
    .keys = RB_STRING("Y vsync  I input early/late  F11 fullscreen"),
    .draw = frame_draw,
    .key = frame_key,
};
