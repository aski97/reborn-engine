/*
 * The overlay (ADR 0025, 0031, 0034), in window pixels over the gallery: what
 * belongs to the screen, not to a hall. L turns it on and off. Bottom left the
 * engine's numbers above a frame-time graph, top right the HUD scale a game
 * would use for the window's height.
 */
#include "sandbox.h"

#include <stdio.h>

#include <reborn/clock.h>
#include <reborn/memory.h>

/* 16-pixel glyphs: the builtin font twice, sharp in any window. */
#define HUD_TEXT   16.0f
#define HUD_MARGIN 16.0f

/* ============================================================================
 * Frame-time graph
 * ========================================================================== */

#define GRAPH_BAR_WIDTH 3.0f /* plus a 1-pixel gap */
#define GRAPH_MAX_MS    40.0f
#define GRAPH_PX_PER_MS 4.0f /* 40 ms fill 160 pixels */
#define GRAPH_PADDING   8.0f
#define GRAPH_HEIGHT    (GRAPH_MAX_MS * GRAPH_PX_PER_MS + 2.0f * GRAPH_PADDING)

/*
 * The time since the previous frame started. It includes the wait for vsync,
 * so it is the interval the player sees: a stutter is one tall bar, which an
 * average over a second would hide. Measured with the overlay off too, so it
 * shows the last two seconds as soon as L turns it on.
 */
static void hud_record_frame_time(sandbox_hud *hud) {
    u64 now = rb_time_now();
    if (hud->last_render != 0) {
        hud->frame_ms[hud->frame_next] = (f32)(rb_time_to_seconds(now - hud->last_render) * 1000.0);
        hud->frame_next = (hud->frame_next + 1) % SANDBOX_GRAPH_FRAMES;
    }
    hud->last_render = now;
}

/* A frame within the budget of a 60 Hz monitor is green; up to two frames' time, yellow; red. */
static rb_color hud_frame_color(f32 ms) {
    if (ms <= 1000.0f / 60.0f + 1.0f) {
        return SANDBOX_GREEN;
    }
    if (ms <= 2000.0f / 60.0f + 1.0f) {
        return SANDBOX_YELLOW;
    }
    return SANDBOX_RED;
}

/* One bar per frame, oldest on the left, clipped at GRAPH_MAX_MS, lines at 60 and 30 fps. */
static void hud_draw_frame_graph(const sandbox_hud *hud, rb_renderer *renderer, f32 window_height) {
    const f32 width = (f32)SANDBOX_GRAPH_FRAMES * (GRAPH_BAR_WIDTH + 1.0f);
    const f32 height = GRAPH_MAX_MS * GRAPH_PX_PER_MS;
    const f32 left = HUD_MARGIN + GRAPH_PADDING;
    const f32 bottom = window_height - HUD_MARGIN - GRAPH_PADDING;

    rb_renderer_draw_quad(renderer, HUD_MARGIN, bottom - height - GRAPH_PADDING,
                          width + 2.0f * GRAPH_PADDING, GRAPH_HEIGHT,
                          rb_color_srgb(0.0f, 0.0f, 0.0f, 0.85f));
    for (u32 i = 0; i < SANDBOX_GRAPH_FRAMES; ++i) {
        /* frame_next is the oldest slot: start there and wrap around. */
        f32 ms = hud->frame_ms[(hud->frame_next + i) % SANDBOX_GRAPH_FRAMES];
        if (ms <= 0.0f) {
            continue;
        }
        f32 bar = (ms < GRAPH_MAX_MS ? ms : GRAPH_MAX_MS) * GRAPH_PX_PER_MS;
        rb_renderer_draw_quad(renderer, left + (f32)i * (GRAPH_BAR_WIDTH + 1.0f), bottom - bar,
                              GRAPH_BAR_WIDTH, bar, hud_frame_color(ms));
    }
    /* Over the bars, so a bar crossing a line still shows where the budget ends. */
    rb_color line = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.4f);
    rb_renderer_draw_quad(renderer, left, bottom - (1000.0f / 60.0f) * GRAPH_PX_PER_MS, width, 1.0f,
                          line);
    rb_renderer_draw_quad(renderer, left, bottom - (1000.0f / 30.0f) * GRAPH_PX_PER_MS, width, 1.0f,
                          line);
}

/* ============================================================================
 * Stats panel
 * ========================================================================== */

#define STATS_LINE   18.0f /* 16-pixel glyphs, 2 pixels apart */
#define STATS_ROWS   12u
#define STATS_COLUMN 416.0f /* 26 glyphs */
#define STATS_GAP    32.0f
#define STATS_VALUE  80.0f /* a value column: 4 glyphs and a space */

/*
 * At most 4 characters, so the columns line up: "0", "720B", "7.6K", "52K",
 * "15M". Up a unit from 1000, so "1000K" never shows: it reads "1.0M".
 */
static void hud_format_bytes(char *buf, usize size, usize bytes) {
    static const char units[] = {'K', 'M', 'G'};
    if (bytes < 1000) {
        snprintf(buf, size, bytes == 0 ? "0" : "%zuB", bytes);
        return;
    }
    f64 value = (f64)bytes / 1024.0;
    u32 unit = 0;
    while (value >= 1000.0 && unit + 1 < RB_ARRAY_COUNT(units)) {
        value /= 1024.0;
        ++unit;
    }
    snprintf(buf, size, value < 10.0 ? "%.1f%c" : "%.0f%c", value, units[unit]);
}

/* Milliseconds in 4 characters too: "0.04", "16.7", "123"; "-" before the first window. */
static void hud_format_ms(char *buf, usize size, f64 ms, bool known) {
    if (!known) {
        snprintf(buf, size, "-");
    } else {
        snprintf(buf, size, ms < 1.0 ? "%.2f" : ms < 100.0 ? "%.1f" : "%.0f", ms);
    }
}

/* A row of ms: average, 99th percentile (frames only), maximum. */
static void hud_ms_row(const sandbox_table *table, u32 row, const char *label, f64 avg,
                       const f64 *p99, f64 max, bool known) {
    char a[16];
    char b[16];
    char c[16];
    hud_format_ms(a, sizeof(a), avg, known);
    hud_format_ms(b, sizeof(b), p99 != NULL ? *p99 : 0.0, known);
    hud_format_ms(c, sizeof(c), max, known);
    sandbox_table_row(table, row, label, a, p99 != NULL ? b : NULL, c);
}

/* A row of bytes: used, peak and, for arenas, committed. */
static void hud_bytes_row(const sandbox_table *table, u32 row, const char *label, usize used,
                          usize peak, const usize *committed) {
    char a[16];
    char b[16];
    char c[16];
    hud_format_bytes(a, sizeof(a), used);
    hud_format_bytes(b, sizeof(b), peak);
    if (committed != NULL) {
        hud_format_bytes(c, sizeof(c), *committed);
    }
    sandbox_table_row(table, row, label, a, b, committed != NULL ? c : NULL);
}

/*
 * Left half: the frame (ADR 0025). Times run from a frame's start to the next
 * one's, waits included: with vsync they sit at the refresh period. Work is
 * what the frame costs without its waits; update and render are parts of it.
 * Input: the age of the input a frame shows when it is handed over (ADR 0037).
 * Then the GPU, the swapchain and the validation counts.
 */
static void hud_draw_stats_frame(rb_app *app, const sandbox_table *table) {
    rb_app_frame_stats stats = rb_app_get_frame_stats(app);
    bool               known = stats.frames > 0;
    char               line[64];

    sandbox_table_text(table, 0, &table->title, false, "FRAME");
    snprintf(line, sizeof(line), "%.0f fps  %.0f steps/s", stats.fps, stats.steps_per_second);
    sandbox_table_text(table, 0, &table->value, true, known ? line : "-");
    sandbox_table_row(table, 1, "ms", "avg", "1%", "max");
    hud_ms_row(table, 2, "frame", stats.frame_avg_ms, &stats.frame_p99_ms, stats.frame_max_ms,
               known);
    hud_ms_row(table, 3, "work", stats.work_avg_ms, NULL, stats.work_max_ms, known);
    hud_ms_row(table, 4, "update", stats.update_avg_ms, NULL, stats.update_max_ms, known);
    hud_ms_row(table, 5, "render", stats.render_avg_ms, NULL, stats.render_max_ms, known);
    hud_ms_row(table, 6, "input", stats.input_age_avg_ms, NULL, stats.input_age_max_ms, known);

    rb_renderer     *renderer = rb_app_renderer(app);
    rb_renderer_info info = rb_renderer_get_info(renderer);
    sandbox_table_text(table, 7, &table->title, false, "GPU");
    sandbox_table_text(table, 7, &table->value, true, info.gpu_type);
    /* Cut to the column: driver names run to 40 characters and more. */
    snprintf(line, sizeof(line), "%.26s", info.gpu_name);
    sandbox_table_text(table, 8, &table->value, false, line);
    sandbox_table_text(table, 9, &table->value, false, info.present_mode);
    snprintf(line, sizeof(line), "vsync %s", rb_vsync_name(info.vsync));
    sandbox_table_text(table, 9, &table->value, true, line);
    snprintf(line, sizeof(line), "%ux%u, %u images", info.width, info.height, info.image_count);
    sandbox_table_text(table, 10, &table->value, false, line);

    rb_renderer_validation_stats validation = rb_renderer_get_validation_stats(renderer);
    sandbox_table_text(table, 11, &table->label, false, "validation");
    rb_text_style counts = table->value;
    if (validation.enabled) {
        snprintf(line, sizeof(line), "%u err  %u warn", validation.errors, validation.warnings);
        /* Red at the first error: it is a bug, in the engine or the game. */
        if (validation.errors > 0) {
            counts.color = SANDBOX_RED;
        }
    } else {
        snprintf(line, sizeof(line), "off");
    }
    sandbox_table_text(table, 11, &counts, true, line);
}

/*
 * Right half: memory (ADR 0012, 0025). Tags count the bytes asked for, by
 * subsystem; arenas also show the pages committed for them; the process is
 * the RAM the OS gives the whole program, the GPU driver's share included,
 * which no tag sees.
 */
static void hud_draw_stats_memory(rb_app *app, const sandbox_table *table) {
    sandbox_table_text(table, 0, &table->title, false, "MEMORY");
    sandbox_table headers = *table;
    headers.value = table->label;
    headers.value.align_x = RB_TEXT_RIGHT;
    sandbox_table_row(&headers, 0, "", "used", "peak", "comm");

    u32 row = 1;
    for (u32 tag = 0; tag < RB_MEMORY_TAG_COUNT; ++tag, ++row) {
        rb_memory_stats stats = rb_memory_get_stats((rb_memory_tag)tag);
        hud_bytes_row(table, row, rb_memory_tag_name((rb_memory_tag)tag), stats.live_bytes,
                      stats.peak_bytes, NULL);
    }
    const rb_arena *persistent = rb_app_persistent_arena(app);
    const rb_arena *frame = rb_app_frame_arena(app);
    hud_bytes_row(table, row++, "persistent", persistent->pos, persistent->peak,
                  &persistent->committed);
    hud_bytes_row(table, row++, "frame arena", frame->pos, frame->peak, &frame->committed);
    rb_process_memory process;
    if (rb_process_get_memory(&process)) {
        hud_bytes_row(table, row, "process", process.resident_bytes, process.peak_resident_bytes,
                      NULL);
    } else {
        sandbox_table_row(table, row, "process", "-", "-", NULL);
    }
}

/*
 * Above the frame-time graph: the engine's numbers, refreshed once a second.
 * Opaque: over a hall, even a tenth of its text showing through reads as
 * clutter. Titles white, labels gray, values light blue.
 */
static void hud_draw_stats(const sandbox_state *game, rb_app *app, f32 window_height) {
    rb_renderer *renderer = rb_app_renderer(app);
    /* One row per memory tag, the arenas and the process after the header. */
    u32       rows = RB_MEMORY_TAG_COUNT + 4 > STATS_ROWS ? RB_MEMORY_TAG_COUNT + 4 : STATS_ROWS;
    const f32 width = 8.0f + 2.0f * STATS_COLUMN + STATS_GAP + 8.0f;
    const f32 height = 8.0f + (f32)rows * STATS_LINE + 6.0f;
    const f32 bottom = window_height - HUD_MARGIN - GRAPH_HEIGHT - 8.0f;
    const f32 top = bottom - height;
    rb_renderer_draw_quad(renderer, HUD_MARGIN, top, width, height,
                          rb_color_srgb(0.0f, 0.0f, 0.0f, 1.0f));

    rb_text_style value = sandbox_style(game->font, HUD_TEXT, SANDBOX_BLUE);
    value.align_x = RB_TEXT_RIGHT;
    sandbox_table table = {.renderer = renderer,
                           .title = sandbox_style(game->font, HUD_TEXT, SANDBOX_WHITE),
                           .label = sandbox_style(game->font, HUD_TEXT, SANDBOX_GRAY),
                           .value = value,
                           .left = HUD_MARGIN + 8.0f,
                           .top = top + 8.0f,
                           .line = STATS_LINE,
                           .column = STATS_COLUMN,
                           .cell = STATS_VALUE};
    hud_draw_stats_frame(app, &table);
    table.left += STATS_COLUMN + STATS_GAP;
    hud_draw_stats_memory(app, &table);
}

/* ============================================================================
 * HUD scale
 * ========================================================================== */

#define HUD_DESIGN_HEIGHT 180.0f /* Blink's and Orbit's: x4 in a 1280x720 window */

/*
 * Top right (ADR 0031): "HUD x4" in the builtin font at the scale
 * rb_text_pixel_scale gives the window's height, as a game's HUD draws its
 * text, and under it the division the scale comes from. Resized, the window
 * changes it in whole steps only: 899 pixels high is still x4.
 */
static void hud_draw_scale(const sandbox_state *game, rb_renderer *renderer, rb_vec2 window) {
    f32  scale = rb_text_pixel_scale(window.y, HUD_DESIGN_HEIGHT);
    char title[16];
    char division[48];
    snprintf(title, sizeof(title), "HUD x%.0f", (double)scale);
    snprintf(division, sizeof(division), "%.0f / %.0f = %.2f", (double)window.y,
             (double)HUD_DESIGN_HEIGHT, (double)(window.y / HUD_DESIGN_HEIGHT));

    /* The font's own height times the scale: each font pixel a square of whole pixels. */
    rb_text_style big = sandbox_style(game->font, SANDBOX_FONT_SIZE * scale, SANDBOX_YELLOW);
    rb_text_style small = sandbox_style(game->font, HUD_TEXT, SANDBOX_BLUE);
    rb_vec2       title_size = rb_text_measure(&big, title);
    rb_vec2       division_size = rb_text_measure(&small, division);
    f32           width = title_size.x > division_size.x ? title_size.x : division_size.x;
    f32           left = window.x - HUD_MARGIN - 8.0f - width - 8.0f;
    rb_renderer_draw_quad(renderer, left, HUD_MARGIN, 8.0f + width + 8.0f,
                          8.0f + title_size.y + 8.0f + division_size.y + 8.0f,
                          rb_color_srgb(0.0f, 0.0f, 0.0f, 0.85f));
    rb_text_draw(renderer, left + 8.0f, HUD_MARGIN + 8.0f, &big, title);
    rb_text_draw(renderer, left + 8.0f, HUD_MARGIN + 8.0f + title_size.y + 8.0f, &small, division);
}

/* ============================================================================
 * Entry points
 * ========================================================================== */

void sandbox_hud_on_event(sandbox_state *game, const rb_event *ev) {
    if (ev->type == RB_EVENT_KEY_PRESSED && !ev->key.repeat && ev->key.key == RB_KEY_L) {
        game->hud.overlay = !game->hud.overlay;
        RB_LOG_INFO("Overlay: %s (L)", game->hud.overlay ? "on" : "off");
    }
}

void sandbox_hud_render(sandbox_state *game, rb_app *app) {
    hud_record_frame_time(&game->hud);
    if (!game->hud.overlay || game->font == NULL) {
        return;
    }
    rb_window_size size = rb_window_get_size(rb_app_platform(app), rb_app_window(app));
    rb_vec2        window = {(f32)size.pixel_width, (f32)size.pixel_height};
    rb_renderer   *renderer = rb_app_renderer(app);
    /* In window pixels: the gallery leaves its camera set. */
    rb_renderer_set_camera(renderer, NULL);
    hud_draw_frame_graph(&game->hud, renderer, window.y);
    hud_draw_stats(game, app, window.y);
    hud_draw_scale(game, renderer, window);
}
