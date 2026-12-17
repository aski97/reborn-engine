/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sandbox game: the engine's callbacks. Every engine feature is on show in a
 * hall of the gallery (gallery.c, ADR 0034), the overlay is in hud.c. Here:
 * the window and its icon, the log of every event, the font the halls share,
 * the clear color and the frame capture's booking.
 */
#include "game.h"

#include <stdio.h>

#include <reborn/core/clock.h>
#include <reborn/core/log.h>
#include <reborn/image/image.h>

#include "sandbox.h"

/* ============================================================================
 * Event logging
 * ========================================================================== */

/*
 * Modifiers as " [Ctrl+Shift]" (empty without any), so a combination reads as
 * one line in the log: "key S pressed [Ctrl]".
 */
static const char *format_mods(u32 mods, char *buf, usize size) {
    static const struct {
        u32         bit;
        const char *name;
    } names[] = {{RB_KEY_MOD_CTRL, "Ctrl"},
                 {RB_KEY_MOD_SHIFT, "Shift"},
                 {RB_KEY_MOD_ALT, "Alt"},
                 {RB_KEY_MOD_SUPER, "Super"}};
    usize used = 0;
    buf[0] = '\0';
    for (usize i = 0; i < RB_ARRAY_COUNT(names); ++i) {
        if ((mods & names[i].bit) != 0 && used < size) {
            int n =
                snprintf(buf + used, size - used, "%s%s", used == 0 ? " [" : "+", names[i].name);
            used += n > 0 ? (usize)n : 0;
        }
    }
    if (used > 0 && used < size) {
        snprintf(buf + used, size - used, "]");
    }
    return buf;
}

static void game_log_event(const sandbox_state *game, rb_app *app, const rb_event *ev) {
    u32  id = ev->window.id;
    char mods[32];
    switch (ev->type) {
    case RB_EVENT_WINDOW_CLOSE_REQUESTED:
        RB_LOG_INFO("Window 0x%08x: close requested", id);
        break;
    case RB_EVENT_WINDOW_RESIZED:
        RB_LOG_DEBUG("Window 0x%08x: resized to %ux%u logical, %ux%u pixels", id, ev->resize.width,
                     ev->resize.height, ev->resize.pixel_width, ev->resize.pixel_height);
        break;
    case RB_EVENT_WINDOW_MOVED:
        RB_LOG_DEBUG("Window 0x%08x: moved to %d,%d", id, ev->position.x, ev->position.y);
        break;
    case RB_EVENT_WINDOW_FOCUS_GAINED:
        RB_LOG_DEBUG("Window 0x%08x: focus gained", id);
        break;
    case RB_EVENT_WINDOW_FOCUS_LOST:
        RB_LOG_DEBUG("Window 0x%08x: focus lost", id);
        break;
    case RB_EVENT_WINDOW_MINIMIZED:
        RB_LOG_DEBUG("Window 0x%08x: minimized", id);
        break;
    case RB_EVENT_WINDOW_RESTORED:
        RB_LOG_DEBUG("Window 0x%08x: restored", id);
        break;
    case RB_EVENT_KEY_PRESSED:
    case RB_EVENT_KEY_RELEASED:
        RB_LOG_DEBUG("Window 0x%08x: key %s %s%s%s", id, rb_key_name(ev->key.key),
                     ev->type == RB_EVENT_KEY_PRESSED ? "pressed" : "released",
                     format_mods(ev->key.mods, mods, sizeof(mods)),
                     ev->key.repeat ? " (repeat)" : "");
        break;
    case RB_EVENT_MOUSE_BUTTON_PRESSED:
    case RB_EVENT_MOUSE_BUTTON_RELEASED: {
        rb_vec2 world = sandbox_gallery_to_world(game, app, ev->button.x, ev->button.y);
        RB_LOG_DEBUG("Window 0x%08x: mouse %s %s at %d,%d (world %.1f,%.1f)%s", id,
                     rb_mouse_button_name(ev->button.button),
                     ev->type == RB_EVENT_MOUSE_BUTTON_PRESSED ? "pressed" : "released",
                     ev->button.x, ev->button.y, (double)world.x, (double)world.y,
                     format_mods(ev->button.mods, mods, sizeof(mods)));
        break;
    }
    case RB_EVENT_MOUSE_MOVED:
        /* TRACE: one per step while the mouse moves. */
        RB_LOG_TRACE("Window 0x%08x: mouse moved to %d,%d", id, ev->move.x, ev->move.y);
        break;
    case RB_EVENT_MOUSE_WHEEL:
        RB_LOG_DEBUG("Window 0x%08x: wheel %.2f,%.2f", id, (double)ev->wheel.x,
                     (double)ev->wheel.y);
        break;
    default:
        break;
    }
}

static void game_on_event(void *state, rb_app *app, const rb_event *ev) {
    sandbox_state *game = state;
    game_log_event(game, app, ev);
    sandbox_gallery_on_event(game, app, ev);
    sandbox_hud_on_event(game, ev);
}

/* ============================================================================
 * Lifecycle
 * ========================================================================== */

/*
 * The window icon (ADR 0020): four squares in the hues of the quads hall's row,
 * with transparent gaps. Static: the pixels must outlive configure, until the
 * engine creates the window.
 */
static u8             g_icon_16[16 * 16 * 4];
static u8             g_icon_32[32 * 32 * 4];
static u8             g_icon_64[64 * 64 * 4];
static const rb_image ICONS[] = {{16, 16, g_icon_16}, {32, 32, g_icon_32}, {64, 64, g_icon_64}};

static void game_draw_icon(u32 side, u8 *pixels) {
    static const u8 colors[4][3] = {{235, 80, 80}, {240, 210, 70}, {80, 200, 110}, {80, 140, 240}};
    const u32       gap = side / 16; /* 1 pixel at 16 */
    const u32       half = side / 2;
    for (u32 y = 0; y < side; ++y) {
        for (u32 x = 0; x < side; ++x) {
            u8 *p = &pixels[(y * side + x) * 4];
            /* Quadrant 0 top left, 1 top right, 2 bottom left, 3 bottom right. */
            const u8 *color = colors[(y >= half ? 2u : 0u) + (x >= half ? 1u : 0u)];
            u32       qx = x % half;
            u32       qy = y % half;
            bool      in_gap = qx < gap || qx >= half - gap || qy < gap || qy >= half - gap;
            p[0] = color[0];
            p[1] = color[1];
            p[2] = color[2];
            p[3] = in_gap ? 0 : 255;
        }
    }
}

static bool game_configure(rb_app_config *config) {
    /* Everything, to check events by hand. The file is beside the saves: config->log_root. */
    config->log.console_level = RB_LOG_LEVEL_TRACE;
    config->log.file_path = SANDBOX_LOG_FILE;
    config->log.file_level = RB_LOG_LEVEL_TRACE;
    config->window.title = "Reborn Sandbox — città";
    game_draw_icon(16, g_icon_16);
    game_draw_icon(32, g_icon_32);
    game_draw_icon(64, g_icon_64);
    config->window.icons = ICONS;
    config->window.icon_count = RB_ARRAY_COUNT(ICONS);
    config->update_rate = SANDBOX_UPDATE_RATE;
    RB_APP_STATE(config, sandbox_state);
    return true;
}

static bool game_init(void *state, rb_app *app) {
    sandbox_state *game = state;
    game->start = rb_time_now();
    game->last_stats_log = game->start;
    /* NULL on failure (logged): the halls skip their text. */
    game->font = rb_font_create_builtin(rb_app_get_allocator(app), rb_app_get_renderer(app));
    sandbox_gallery_init(game, app);
    return true;
}

/* The renderer's shutdown would free them anyway: done here as a game unloading its assets. */
static void game_shutdown(void *state, rb_app *app) {
    sandbox_state *game = state;
    sandbox_gallery_shutdown(game, app);
    rb_font_destroy(game->font);
}

static void game_update(void *state, rb_app *app, f64 dt) {
    sandbox_state *game = state;
    rb_platform   *platform = rb_app_get_platform(app);
    sandbox_gallery_update(game, app, (f32)dt);

    /* Edges cover the time since the previous step: a tap shows both, exactly once. */
    if (rb_key_was_pressed(platform, RB_KEY_SPACE)) {
        RB_LOG_DEBUG("Query: Space was pressed this step (down: %d)",
                     rb_key_is_down(platform, RB_KEY_SPACE));
    }
    if (rb_key_was_released(platform, RB_KEY_SPACE)) {
        RB_LOG_DEBUG("Query: Space was released this step (down: %d)",
                     rb_key_is_down(platform, RB_KEY_SPACE));
    }

    /* The engine's last window, which closes about once a second too (ADR 0025). */
    u64 now = rb_time_now();
    if (now - game->last_stats_log >= RB_NS_PER_S) {
        game->last_stats_log = now;
        rb_app_frame_stats stats = rb_app_get_frame_stats(app);
        RB_LOG_DEBUG("Last %.2f s: %u frames (%.1f ms avg, %.1f 1%%, %.1f max; work %.2f ms), "
                     "%u steps",
                     stats.seconds, stats.frames, stats.frame_avg_ms, stats.frame_p99_ms,
                     stats.frame_max_ms, stats.work_avg_ms, stats.steps);
    }
}

/* ============================================================================
 * Render
 * ========================================================================== */

/* One turn of the hue wheel: slow enough to be calm, fast enough to see it move. */
#define GAME_HUE_PERIOD_NS (12 * RB_NS_PER_S)

/*
 * Two clocks on screen (ADR 0022). The clear color, the wall between the
 * halls, turns around the hue wheel on the wall clock: it shows that frames
 * keep reaching the screen, paused or not. Muted (low saturation and value)
 * so it stays easy on the eyes. The halls' animations move on game time, as a
 * game's would: the pause freezes them. The camera moves on the wall clock.
 */
static void game_render(void *state, rb_app *app, f64 alpha) {
    sandbox_state *game = state;
    f32            hue = sandbox_phase(game->start, GAME_HUE_PERIOD_NS);
    rb_renderer_set_clear_color(rb_app_get_renderer(app), game->commands.clear_fixed
                                                              ? game->commands.clear_color
                                                              : sandbox_hsv(hue, 0.5f, 0.45f));
    sandbox_gallery_render(game, app, alpha);
    sandbox_hud_render(game, app);
    /* Anywhere in the frame: the capture is taken when the frame ends, with every draw in it. */
    if (game->capture.wanted) {
        game->capture.wanted = false;
        game->capture.booked = true;
        rb_renderer_capture_frame(rb_app_get_renderer(app));
    }
}

const rb_app_callbacks SANDBOX_GAME = {
    .configure = game_configure,
    .init = game_init,
    .on_event = game_on_event,
    .update = game_update,
    .render = game_render,
    .shutdown = game_shutdown,
};
