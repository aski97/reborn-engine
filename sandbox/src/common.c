/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Helpers the halls, the gallery and the HUD share: colors, clocks, textures, text
 * styles, panels, tables and level meters.
 */
#include "sandbox.h"

#include <reborn/core/clock.h>
#include <reborn/image/image.h>

#include <math.h>

rb_color sandbox_hsv(f32 h, f32 s, f32 v) {
    /* The hue wheel is six sectors, each fading one channel between the other two. */
    f32 h6 = h * 6.0f;
    u32 sector = (u32)h6;
    f32 f = h6 - (f32)sector; /* how far into the sector */
    f32 p = v * (1.0f - s);
    f32 q = v * (1.0f - s * f);
    f32 t = v * (1.0f - s * (1.0f - f));
    switch (sector % 6) {
    case 0:
        return rb_color_srgb(v, t, p, 1.0f);
    case 1:
        return rb_color_srgb(q, v, p, 1.0f);
    case 2:
        return rb_color_srgb(p, v, t, 1.0f);
    case 3:
        return rb_color_srgb(p, q, v, 1.0f);
    case 4:
        return rb_color_srgb(t, p, v, 1.0f);
    default:
        return rb_color_srgb(v, p, q, 1.0f);
    }
}

f32 sandbox_phase(u64 start, u64 period) {
    /* Integer modulo first: the elapsed nanoseconds would lose precision as a float. */
    u64 phase = (rb_time_now() - start) % period;
    return (f32)((f64)phase / (f64)period);
}

/*
 * The steps run so far, plus `alpha`, render's fraction of the next one, so the
 * motion stays smooth between steps on any monitor. Paused, neither the steps
 * nor alpha change: what moves on game time stands still.
 */
f32 sandbox_game_phase(rb_app *app, f64 alpha, u32 seconds) {
    u64 period = (u64)seconds * SANDBOX_UPDATE_RATE;
    u64 step = rb_app_get_step_index(app) % period;
    return (f32)(((f64)step + alpha) / (f64)period);
}

rb_texture sandbox_load_texture(rb_renderer *renderer, rb_string path, rb_texture_filter filter) {
    rb_image_data file;
    if (!rb_image_load(path, &(rb_image_load_desc){.root = RB_FILE_ROOT_ASSETS}, &file)) {
        return (rb_texture){0};
    }
    rb_texture texture = rb_texture_create(renderer, &(rb_texture_desc){.width = file.image.width,
                                                                        .height = file.image.height,
                                                                        .pixels = file.image.pixels,
                                                                        .filter = filter});
    rb_image_data_free(&file);
    return texture;
}

rb_text_style sandbox_style(const rb_font *font, f32 size, rb_color color) {
    return (rb_text_style){.font = font, .size = size, .color = color};
}

void sandbox_draw_panel(rb_renderer *renderer, f32 x, f32 y, f32 width, f32 height) {
    rb_renderer_draw_quad(renderer, x, y, width, height, rb_color_srgb(0.0f, 0.0f, 0.0f, 0.5f));
}

rb_string sandbox_cut(rb_string text, usize length) {
    return text.length > length ? rb_string_slice(text, 0, length) : text;
}

rb_vec2 sandbox_view_to_screen(const sandbox_view *view, rb_vec2 point) {
    return rb_camera2d_world_to_screen(&view->camera, view->target, point);
}

sandbox_table sandbox_table_make(rb_renderer *renderer, const rb_font *font, f32 size) {
    sandbox_table table = {.renderer = renderer,
                           .title = sandbox_style(font, size, SANDBOX_WHITE),
                           .label = sandbox_style(font, size, SANDBOX_GRAY),
                           .value = sandbox_style(font, size, SANDBOX_BLUE)};
    table.value.align_x = RB_TEXT_ALIGN_RIGHT;
    return table;
}

void sandbox_table_row(const sandbox_table *table, u32 row, rb_string label, rb_string a,
                       rb_string b, rb_string c) {
    f32       y = table->top + (f32)row * table->line;
    rb_string values[3] = {a, b, c};
    rb_text_draw(table->renderer, table->left, y, &table->label, label);
    for (u32 i = 0; i < 3; ++i) {
        if (values[i].data != NULL) {
            f32 right = table->left + table->column - (f32)(2 - i) * table->cell;
            rb_text_draw(table->renderer, right, y, &table->value, values[i]);
        }
    }
}

void sandbox_table_text(const sandbox_table *table, u32 row, const rb_text_style *style, bool right,
                        rb_string text) {
    rb_text_style aligned = *style;
    aligned.align_x = right ? RB_TEXT_ALIGN_RIGHT : RB_TEXT_ALIGN_LEFT;
    f32 x = right ? table->left + table->column : table->left;
    rb_text_draw(table->renderer, x, table->top + (f32)row * table->line, &aligned, text);
}

/* In full scales a second: a peak stays in sight for a moment. */
#define SANDBOX_METER_FALL   1.5f
#define SANDBOX_METER_HEIGHT 6.0f

f32 sandbox_meter_update(f32 meter, f32 peak, f32 dt) {
    return fmaxf(peak, meter - SANDBOX_METER_FALL * dt);
}

void sandbox_draw_meter(rb_renderer *renderer, f32 x, f32 y, f32 width, f32 meter) {
    rb_renderer_draw_quad(renderer, x, y, width, SANDBOX_METER_HEIGHT,
                          rb_color_srgb(1.0f, 1.0f, 1.0f, 0.15f));
    rb_renderer_draw_quad(renderer, x, y, width * fminf(meter, 1.0f), SANDBOX_METER_HEIGHT,
                          meter >= 1.0f ? SANDBOX_RED : SANDBOX_GREEN);
}

rb_ui_response sandbox_ui_button(rb_ui *ui, const rb_ui_list *list, rb_event_type type, rb_vec2 at,
                                 bool canceled) {
    return rb_ui_handle_event(ui, list,
                              &(rb_event){.type = type,
                                          .button = {.button = RB_MOUSE_BUTTON_LEFT,
                                                     .x = (i32)at.x,
                                                     .y = (i32)at.y,
                                                     .canceled = canceled}});
}
