/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The overlay, in window pixels over the gallery: what belongs to the screen,
 * not to a hall. L turns it on and off. Bottom left, the engine's numbers above
 * a frame-time graph.
 */
#include "look.h"
#include "sandbox.h"

#include <reborn/core/clock.h>
#include <reborn/core/memory.h>

/* 16-pixel glyphs: the builtin font twice, sharp in any window. */
#define HUD_TEXT   16.0f
#define HUD_MARGIN 16.0f
/* Its panels' pixels are as large as the text's. */
#define HUD_UNIT (HUD_TEXT / SANDBOX_FONT_SIZE)

/* Opaque: over a hall, even a tenth of its text showing through reads as clutter. */
static void hud_draw_panel(const sandbox_state *game, rb_renderer *renderer, rb_rect rect) {
    sandbox_look look = {
        .renderer = renderer, .font = game->font, .sheet = game->look_sheet, .unit = HUD_UNIT};
    sandbox_look_draw_panel(&look, rect, RB_STRING_NONE);
}

/* ============================================================================
 * Frame-time graph
 * ========================================================================== */

#define GRAPH_BAR_WIDTH 3.0f /* plus a 1-pixel gap */
#define GRAPH_MS_MAX    40.0f
#define GRAPH_PX_PER_MS 4.0f /* 40 ms fill 160 pixels */
#define GRAPH_PADDING   8.0f
#define GRAPH_HEIGHT    (GRAPH_MS_MAX * GRAPH_PX_PER_MS + 2.0f * GRAPH_PADDING)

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

/* Green within the budget of a 60 Hz monitor, yellow up to twice it, red beyond; a ms of slack. */
static rb_color hud_frame_color(f32 ms) {
    if (ms <= 1000.0f / 60.0f + 1.0f) {
        return SANDBOX_GREEN;
    }
    if (ms <= 2000.0f / 60.0f + 1.0f) {
        return SANDBOX_YELLOW;
    }
    return SANDBOX_RED;
}

/* One bar per frame, oldest on the left, clipped at GRAPH_MS_MAX, lines at 60 and 30 fps. */
static void hud_draw_frame_graph(const sandbox_state *game, rb_renderer *renderer,
                                 f32 window_height) {
    const sandbox_hud *hud = &game->hud;
    const f32          width = (f32)SANDBOX_GRAPH_FRAMES * (GRAPH_BAR_WIDTH + 1.0f);
    const f32          height = GRAPH_MS_MAX * GRAPH_PX_PER_MS;
    const f32          left = HUD_MARGIN + GRAPH_PADDING;
    const f32          bottom = window_height - HUD_MARGIN - GRAPH_PADDING;

    hud_draw_panel(game, renderer,
                   (rb_rect){HUD_MARGIN, bottom - height - GRAPH_PADDING,
                             width + 2.0f * GRAPH_PADDING, GRAPH_HEIGHT});
    for (u32 i = 0; i < SANDBOX_GRAPH_FRAMES; ++i) {
        /* frame_next is the oldest slot: start there and wrap around. */
        f32 ms = hud->frame_ms[(hud->frame_next + i) % SANDBOX_GRAPH_FRAMES];
        if (ms <= 0.0f) {
            continue;
        }
        f32 bar = (ms < GRAPH_MS_MAX ? ms : GRAPH_MS_MAX) * GRAPH_PX_PER_MS;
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
#define STATS_ROWS   13u
#define STATS_COLUMN 416.0f /* 26 glyphs */
#define STATS_GAP    32.0f
#define STATS_VALUE  80.0f /* a value column: 4 glyphs and a space */

/*
 * At most 4 characters, so the columns line up: "0", "720B", "7.6K", "52K",
 * "15M". Up a unit from 1000, so "1000K" never shows: it reads "1.0M".
 */
static rb_string hud_format_bytes(rb_arena *frame, usize bytes) {
    static const char units[] = {'K', 'M', 'G'};
    if (bytes < 1000) {
        return bytes == 0 ? RB_STRING("0") : rb_string_format(frame, "%zuB", bytes);
    }
    f64 value = (f64)bytes / 1024.0;
    u32 unit = 0;
    while (value >= 1000.0 && unit + 1 < RB_ARRAY_COUNT(units)) {
        value /= 1024.0;
        ++unit;
    }
    return rb_string_format(frame, value < 10.0 ? "%.1f%c" : "%.0f%c", value, units[unit]);
}

/* Milliseconds in 4 characters too: "0.04", "16.7", "123"; "-" before the first window. */
static rb_string hud_format_ms(rb_arena *frame, f64 ms, bool known) {
    if (!known) {
        return RB_STRING("-");
    }
    return rb_string_format(frame, ms < 1.0 ? "%.2f" : ms < 100.0 ? "%.1f" : "%.0f", ms);
}

/* A row of ms: average, 99th percentile (frames only), maximum. */
static void hud_ms_row(rb_arena *frame, const sandbox_table *table, u32 row, rb_string label,
                       f64 avg, const f64 *p99, f64 max, bool known) {
    sandbox_table_row(table, row, label, hud_format_ms(frame, avg, known),
                      p99 != NULL ? hud_format_ms(frame, *p99, known) : RB_STRING_NONE,
                      hud_format_ms(frame, max, known));
}

/* A row of bytes: used, peak and, for arenas, committed. */
static void hud_bytes_row(rb_arena *frame, const sandbox_table *table, u32 row, rb_string label,
                          usize used, usize peak, const usize *committed) {
    sandbox_table_row(table, row, label, hud_format_bytes(frame, used),
                      hud_format_bytes(frame, peak),
                      committed != NULL ? hud_format_bytes(frame, *committed) : RB_STRING_NONE);
}

/*
 * Left half: the frame. Times run from a frame's start to the next one's, waits
 * included: with vsync they sit at the refresh period. Work is what the frame
 * costs without its waits; update and render are parts of it. Input: the age of
 * the input a frame shows when it is handed over. Draws: the shapes of the last
 * frame, and the draw calls they took. Then the GPU, the swapchain
 * and the validation counts.
 */
static void hud_draw_stats_frame(rb_app *app, const sandbox_table *table) {
    rb_arena          *frame = rb_app_get_frame_arena(app);
    rb_app_frame_stats stats = rb_app_get_frame_stats(app);
    bool               known = stats.frames > 0;
    rb_string          line;

    sandbox_table_text(table, 0, &table->title, false, RB_STRING("FRAME"));
    line = rb_string_format(frame, "%.0f fps  %.0f steps/s", stats.fps, stats.steps_per_second);
    sandbox_table_text(table, 0, &table->value, true, known ? line : RB_STRING("-"));
    sandbox_table_row(table, 1, RB_STRING("ms"), RB_STRING("avg"), RB_STRING("1%"),
                      RB_STRING("max"));
    hud_ms_row(frame, table, 2, RB_STRING("frame"), stats.frame_avg_ms, &stats.frame_p99_ms,
               stats.frame_max_ms, known);
    hud_ms_row(frame, table, 3, RB_STRING("work"), stats.work_avg_ms, NULL, stats.work_max_ms,
               known);
    hud_ms_row(frame, table, 4, RB_STRING("update"), stats.update_avg_ms, NULL, stats.update_max_ms,
               known);
    hud_ms_row(frame, table, 5, RB_STRING("render"), stats.render_avg_ms, NULL, stats.render_max_ms,
               known);
    hud_ms_row(frame, table, 6, RB_STRING("input"), stats.input_age_avg_ms, NULL,
               stats.input_age_max_ms, known);
    sandbox_table_text(table, 7, &table->label, false, RB_STRING("draws"));
    line = rb_string_format(frame, "%u in %u batches", stats.draws, stats.batches);
    sandbox_table_text(table, 7, &table->value, true, known ? line : RB_STRING("-"));

    rb_renderer     *renderer = rb_app_get_renderer(app);
    rb_renderer_info info = rb_renderer_get_info(renderer);
    sandbox_table_text(table, 8, &table->title, false, RB_STRING("GPU"));
    sandbox_table_text(table, 8, &table->value, true, info.gpu_type);
    /* Cut to the column: driver names run to 40 characters and more. */
    sandbox_table_text(table, 9, &table->value, false,
                       rb_text_fit(&table->value, info.gpu_name, table->column));
    sandbox_table_text(table, 10, &table->value, false, info.present_mode);
    line =
        rb_string_format(frame, "vsync " RB_STRING_FMT, RB_STRING_ARG(rb_vsync_name(info.vsync)));
    sandbox_table_text(table, 10, &table->value, true, line);
    line = rb_string_format(frame, "%ux%u, %u images", info.width, info.height, info.image_count);
    sandbox_table_text(table, 11, &table->value, false, line);

    rb_renderer_validation_stats validation = rb_renderer_get_validation_stats(renderer);
    sandbox_table_text(table, 12, &table->label, false, RB_STRING("validation"));
    rb_text_style counts = table->value;
    if (validation.enabled) {
        line = rb_string_format(frame, "%u err  %u warn", validation.errors, validation.warnings);
        /* Red at the first error: it is a bug, in the engine or the game. */
        if (validation.errors > 0) {
            counts.color = SANDBOX_RED;
        }
    } else {
        line = RB_STRING("off");
    }
    sandbox_table_text(table, 12, &counts, true, line);
}

/* A row of the GPU's memory: "3 in 1.4M". */
static void hud_gpu_row(rb_arena *frame, const sandbox_table *table, u32 row, rb_string label,
                        u32 count, u64 bytes) {
    sandbox_table_text(table, row, &table->label, false, label);
    rb_string size = hud_format_bytes(frame, (usize)bytes);
    rb_string line = rb_string_format(frame, "%u in " RB_STRING_FMT, count, RB_STRING_ARG(size));
    sandbox_table_text(table, row, &table->value, true, line);
}

/*
 * Right half: memory. Tags count the bytes asked for, by subsystem; arenas also
 * show the pages committed for them; the process is the RAM the OS gives the
 * whole program, the GPU driver's share included, which no tag sees. Then what
 * the renderer has on the GPU: how many, and their bytes.
 */
static void hud_draw_stats_memory(rb_app *app, const sandbox_table *table) {
    rb_arena *frame = rb_app_get_frame_arena(app);
    sandbox_table_text(table, 0, &table->title, false, RB_STRING("MEMORY"));
    sandbox_table headers = *table;
    headers.value = table->label;
    headers.value.align_x = RB_TEXT_ALIGN_RIGHT;
    sandbox_table_row(&headers, 0, RB_STRING(""), RB_STRING("used"), RB_STRING("peak"),
                      RB_STRING("comm"));

    u32 row = 1;
    for (u32 tag = 0; tag < RB_MEMORY_TAG_COUNT; ++tag, ++row) {
        rb_memory_stats stats = rb_memory_get_stats((rb_memory_tag)tag);
        hud_bytes_row(frame, table, row, rb_memory_tag_name((rb_memory_tag)tag), stats.live_bytes,
                      stats.peak_bytes, NULL);
    }
    const rb_arena *persistent = rb_app_get_persistent_arena(app);
    hud_bytes_row(frame, table, row++, RB_STRING("persistent"), persistent->pos, persistent->peak,
                  &persistent->committed);
    hud_bytes_row(frame, table, row++, RB_STRING("frame arena"), frame->pos, frame->peak,
                  &frame->committed);
    rb_process_memory process;
    if (rb_process_get_memory(&process)) {
        hud_bytes_row(frame, table, row, RB_STRING("process"), process.resident_bytes,
                      process.peak_resident_bytes, NULL);
    } else {
        sandbox_table_row(table, row, RB_STRING("process"), RB_STRING("-"), RB_STRING("-"),
                          RB_STRING_NONE);
    }
    ++row;
    rb_renderer_info info = rb_renderer_get_info(rb_app_get_renderer(app));
    hud_gpu_row(frame, table, row++, RB_STRING("GPU textures"), info.texture_count,
                info.texture_bytes);
    hud_gpu_row(frame, table, row, RB_STRING("GPU buffers"), info.buffer_count, info.buffer_bytes);
}

/*
 * Above the frame-time graph: the engine's numbers, refreshed once a second.
 * Titles white, labels gray, values light blue.
 */
static void hud_draw_stats(const sandbox_state *game, rb_app *app, f32 window_height) {
    rb_renderer *renderer = rb_app_get_renderer(app);
    /* The header, a row per memory tag, the arenas, the process, the GPU's two. */
    const u32 memory_rows = 1 + RB_MEMORY_TAG_COUNT + 5;
    const u32 rows = memory_rows > STATS_ROWS ? memory_rows : STATS_ROWS;
    const f32 width = 8.0f + 2.0f * STATS_COLUMN + STATS_GAP + 8.0f;
    const f32 height = 8.0f + (f32)rows * STATS_LINE + 6.0f;
    const f32 bottom = window_height - HUD_MARGIN - GRAPH_HEIGHT - 8.0f;
    const f32 top = bottom - height;
    hud_draw_panel(game, renderer, (rb_rect){HUD_MARGIN, top, width, height});

    sandbox_table table = sandbox_table_make(renderer, game->font, HUD_TEXT);
    table.left = HUD_MARGIN + 8.0f;
    table.top = top + 8.0f;
    table.line = STATS_LINE;
    table.column = STATS_COLUMN;
    table.cell = STATS_VALUE;
    hud_draw_stats_frame(app, &table);
    table.left += STATS_COLUMN + STATS_GAP;
    hud_draw_stats_memory(app, &table);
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
    rb_vec2      window = rb_app_get_window_pixels(app);
    rb_renderer *renderer = rb_app_get_renderer(app);
    /* In window pixels: the gallery leaves its camera set. */
    rb_renderer_set_camera(renderer, NULL);
    hud_draw_frame_graph(game, renderer, window.y);
    hud_draw_stats(game, app, window.y);
}
