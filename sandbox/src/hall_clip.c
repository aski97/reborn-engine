/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 2.5, drawn inside a box: a list of eight rows that scrolls in room for
 * five, its first and last rows cut in the middle of a letter; beside it a ring, a
 * farmer who turns and a line of large text, all of them larger than their box.
 * C takes the clip off: the same draws come out.
 */
#include "sandbox.h"

#include <reborn/core/log.h>
#include <reborn/renderer/sprite_sheet.h>

#include <math.h>

#define CLIP_TOP    112.0f
#define CLIP_HEIGHT 120.0f
#define CLIP_ROWS   8u
#define CLIP_ROW    24.0f /* five in the box */
#define CLIP_ICON   16.0f

/* There and back, and a turn, in seconds of game time. */
#define CLIP_PERIOD_S 10u

static const rb_rect CLIP_LIST = {SANDBOX_HALL_MARGIN, CLIP_TOP, 240.0f, CLIP_HEIGHT};
static const rb_rect CLIP_SHAPES = {384.0f, CLIP_TOP, 192.0f, CLIP_HEIGHT};

static const rb_sprite_sheet CLIP_SHEET = {
    .columns = 12, .cell_width = 16.0f, .cell_height = 16.0f};

#define CLIP_FARMER 6u  /* standing */
#define CLIP_FIRST  12u /* of the plants, one a row */

static void clip_init(sandbox_state *game, rb_app *app) {
    game->clip.sheet =
        rb_assets_load_texture(rb_app_get_assets(app), RB_STRING("images/seedling.png"), NULL);
}

/* Every row, wherever it falls: what is out of the box is the clip's business. */
static void clip_draw_list(const sandbox_view *view, rb_texture sheet, f32 scrolled) {
    rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    style.align_y = RB_TEXT_ALIGN_MIDDLE;
    for (u32 i = 0; i < CLIP_ROWS; ++i) {
        f32 top = CLIP_LIST.y + CLIP_ROW * (f32)i - scrolled;
        f32 middle = top + CLIP_ROW * 0.5f;
        rb_renderer_draw_quad(view->renderer, CLIP_LIST.x, top, CLIP_LIST.width, CLIP_ROW,
                              i % 2 == 0 ? rb_color_srgb(0.16f, 0.22f, 0.32f, 1.0f)
                                         : rb_color_srgb(0.12f, 0.16f, 0.24f, 1.0f));
        rb_renderer_draw_sprite(
            view->renderer,
            &(rb_sprite){
                .rect = {CLIP_LIST.x + 8.0f, middle - CLIP_ICON * 0.5f, CLIP_ICON, CLIP_ICON},
                .texture = sheet,
                .source = rb_sprite_sheet_cell_region(&CLIP_SHEET, CLIP_FIRST + i),
                .color = SANDBOX_WHITE});
        if (view->font != NULL) {
            rb_text_draw(view->renderer, CLIP_LIST.x + 32.0f, middle, &style,
                         rb_string_format(view->frame, "Row %u of %u", i + 1, CLIP_ROWS));
        }
        rb_renderer_draw_circle(
            view->renderer,
            &(rb_circle){.center = {CLIP_LIST.x + CLIP_LIST.width - 16.0f, middle},
                         .radius = 6.0f,
                         .color = sandbox_hsv((f32)i / (f32)CLIP_ROWS, 0.7f, 1.0f)});
    }
}

static void clip_draw_shapes(const sandbox_view *view, rb_texture sheet, f32 phase) {
    rb_vec2 middle = rb_rect_center(CLIP_SHAPES);
    rb_renderer_draw_circle(
        view->renderer,
        &(rb_circle){.center = middle, .radius = 84.0f, .thickness = 12.0f, .color = SANDBOX_BLUE});
    rb_renderer_draw_sprite(
        view->renderer,
        &(rb_sprite){.rect = {middle.x, middle.y, 128.0f, 128.0f},
                     .centered = true,
                     .rotation = phase * 2.0f * RB_PI,
                     .texture = sheet,
                     .source = rb_sprite_sheet_cell_region(&CLIP_SHEET, CLIP_FARMER),
                     .color = SANDBOX_WHITE});
    if (view->font != NULL) {
        rb_text_style style = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
        style.align_x = RB_TEXT_ALIGN_CENTER;
        style.align_y = RB_TEXT_ALIGN_BOTTOM;
        f32 x = roundf(middle.x + 24.0f * sinf(phase * 2.0f * RB_PI));
        rb_text_draw(view->renderer, x, CLIP_SHAPES.y + CLIP_SHAPES.height - 4.0f, &style,
                     RB_STRING("CUT IN A LETTER"));
    }
}

static void clip_draw_box(const sandbox_view *view, rb_rect box) {
    rb_renderer_draw_sprite(
        view->renderer,
        &(rb_sprite){.rect = {box.x - 1.0f, box.y - 1.0f, box.width + 2.0f, box.height + 2.0f},
                     .border_width = 1.0f,
                     .border_color = SANDBOX_YELLOW});
}

static void clip_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    f32          phase = sandbox_game_phase(view->app, view->alpha, CLIP_PERIOD_S);
    f32          grown = 0.5f - 0.5f * cosf(phase * 2.0f * RB_PI);
    f32          scrolled = roundf((CLIP_ROW * (f32)CLIP_ROWS - CLIP_HEIGHT) * grown);

    sandbox_draw_panel(renderer, CLIP_SHAPES.x, CLIP_SHAPES.y, CLIP_SHAPES.width,
                       CLIP_SHAPES.height);
    rb_renderer_set_clip(renderer, game->clip.off ? NULL : &CLIP_LIST);
    clip_draw_list(view, game->clip.sheet, scrolled);
    rb_renderer_set_clip(renderer, game->clip.off ? NULL : &CLIP_SHAPES);
    clip_draw_shapes(view, game->clip.sheet, phase);
    rb_renderer_set_clip(renderer, NULL);
    clip_draw_box(view, CLIP_LIST);
    clip_draw_box(view, CLIP_SHAPES);

    sandbox_caption(
        view, SANDBOX_HALL_MARGIN, 312.0f, RB_TEXT_ALIGN_LEFT,
        RB_STRING("Every row is drawn whole, every shape too: the clip shows what is in"));
    sandbox_caption(view, SANDBOX_HALL_MARGIN, 324.0f, RB_TEXT_ALIGN_LEFT,
                    RB_STRING("the box. A list that scrolls is this and a place to scroll to."));
}

static void clip_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)app;
    if (key == RB_KEY_C) {
        game->clip.off = !game->clip.off;
        RB_LOG_INFO("The clip on the boxes: %s (C)", game->clip.off ? "off" : "on");
    }
}

const sandbox_hall SANDBOX_HALL_CLIP = {
    .name = RB_STRING("clip"),
    .title = RB_STRING("DRAWN INSIDE A BOX"),
    .keys = RB_STRING("C clip on/off"),
    .init = clip_init,
    .draw = clip_draw,
    .key = clip_key,
};
