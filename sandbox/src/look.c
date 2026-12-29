/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The sheet is 64x64, its cells 16x16. Row 0: a button, which is the thumb of a
 * slider and of a scroll bar too. Rows 1 and 2: a check box, empty and checked,
 * 12x12 in its cell. In those a column for each state, in rb_ui_state's order.
 * Row 3: the panel, its title's bar, the groove of a slider and of a scroll bar and
 * what fills it, the icon's squares.
 */
#include "look.h"

#include <reborn/core/color.h>
#include <reborn/text/text.h>

#include <math.h>

#define LOOK_CELL          16.0f
#define LOOK_TEXT          8.0f  /* the builtin font's height, in units as the rest */
#define LOOK_TITLE_HEIGHT  14.0f /* the bar, without the frame above it */
#define LOOK_TITLE_MARGIN  4.0f  /* around the title's text and the squares */
#define LOOK_BOX           12.0f
#define LOOK_BOX_LABEL     6.0f /* from the box to its label */
#define LOOK_GROOVE_HEIGHT 5.0f /* how high it is under a thumb */
#define LOOK_PANEL_SLICE   2.0f

static const rb_rect LOOK_PANEL = {0.0f, 48.0f, 16.0f, 16.0f};
static const rb_rect LOOK_TITLE_BAR = {16.0f, 48.0f, 16.0f, 16.0f};
static const rb_rect LOOK_GROOVE_IDLE = {32.0f, 48.0f, 8.0f, 8.0f};
static const rb_rect LOOK_GROOVE_LIT = {40.0f, 48.0f, 8.0f, 8.0f};
static const rb_rect LOOK_FILL = {32.0f, 56.0f, 8.0f, 8.0f};
static const rb_rect LOOK_FILL_DISABLED = {40.0f, 56.0f, 8.0f, 8.0f};
static const rb_rect LOOK_ICON_SQUARES = {48.0f, 48.0f, 7.0f, 7.0f};

/* A piece of the sheet over `rect`, cut in nine by `slice`; no cuts: stretched whole. */
static void look_draw_piece(const sandbox_look *look, rb_rect rect, rb_rect source,
                            rb_sprite_slice slice) {
    /* A bar at its minimum has nothing to fill, and a negative size would be drawn mirrored. */
    if (rect.width <= 0.0f || rect.height <= 0.0f) {
        return;
    }
    /* Without the sheet a piece is a plain rectangle: dark, for the light text to read on it. */
    rb_color tint = look->sheet.id != 0 ? rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f)
                                        : rb_color_srgb(0.14f, 0.15f, 0.20f, 1.0f);
    rb_renderer_draw_sprite(look->renderer, &(rb_sprite){.rect = rect,
                                                         .texture = look->sheet,
                                                         .source = source,
                                                         .slice = slice,
                                                         .slice_scale = look->unit,
                                                         .color = tint});
}

static rb_text_style look_style(const sandbox_look *look, rb_ui_state state) {
    rb_color ink = state == RB_UI_STATE_DISABLED ? rb_color_srgb(0.36f, 0.39f, 0.47f, 1.0f)
                   : state == RB_UI_STATE_IDLE   ? rb_color_srgb(0.87f, 0.90f, 0.95f, 1.0f)
                                                 : rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    return (rb_text_style){.font = look->font, .size = LOOK_TEXT * look->unit, .color = ink};
}

/* The edge of something `size` large in the middle of `room`, on a whole pixel of the sheet. */
static f32 look_middle(const sandbox_look *look, f32 room, f32 size) {
    return floorf((room - size) * 0.5f / look->unit) * look->unit;
}

/* ============================================================================
 * Panels
 * ========================================================================== */

void sandbox_look_draw_panel(const sandbox_look *look, rb_rect rect, rb_string title) {
    const rb_sprite_slice frame = {LOOK_PANEL_SLICE, LOOK_PANEL_SLICE, LOOK_PANEL_SLICE,
                                   LOOK_PANEL_SLICE};
    look_draw_piece(look, rect, LOOK_PANEL, frame);
    if (title.length == 0) {
        return;
    }

    const f32 unit = look->unit;
    rb_rect   bar = {rect.x + unit, rect.y + unit, rect.width - 2.0f * unit,
                     LOOK_TITLE_HEIGHT * unit};
    look_draw_piece(look, bar, LOOK_TITLE_BAR, (rb_sprite_slice){.bottom = 1.0f});
    const f32 side = LOOK_ICON_SQUARES.width * unit;
    rb_rect   squares = {rect.x + rect.width - LOOK_TITLE_MARGIN * unit - side,
                         rect.y + LOOK_TITLE_MARGIN * unit, side, side};
    look_draw_piece(look, squares, LOOK_ICON_SQUARES, (rb_sprite_slice){0});
    if (look->font != NULL) {
        rb_text_style style = look_style(look, RB_UI_STATE_IDLE);
        f32           left = rect.x + LOOK_TITLE_MARGIN * unit;
        rb_text_draw(look->renderer, left, rect.y + LOOK_TITLE_MARGIN * unit, &style,
                     rb_text_fit(&style, title, squares.x - LOOK_TITLE_MARGIN * unit - left));
    }
}

/* ============================================================================
 * Widgets
 * ========================================================================== */

static void look_draw_face(const sandbox_look *look, rb_rect rect, rb_ui_state state) {
    const rb_rect source = {(f32)state * LOOK_CELL, 0.0f, LOOK_CELL, LOOK_CELL};
    look_draw_piece(look, rect, source, (rb_sprite_slice){2.0f, 2.0f, 2.0f, 2.0f});
}

static void look_draw_button(const sandbox_look *look, const rb_ui_widget *widget,
                             rb_ui_state state) {
    look_draw_face(look, widget->rect, state);
    if (look->font == NULL) {
        return;
    }
    rb_text_style style = look_style(look, state);
    style.align_x = RB_TEXT_ALIGN_CENTER;
    style.align_y = RB_TEXT_ALIGN_MIDDLE;
    rb_vec2 middle = rb_rect_center(widget->rect);
    f32     pushed = state == RB_UI_STATE_HELD ? look->unit : 0.0f;
    rb_text_draw(look->renderer, middle.x, middle.y + pushed, &style, widget->label);
}

static void look_draw_check_box(const sandbox_look *look, const rb_ui_widget *widget,
                                rb_ui_state state) {
    const rb_rect r = widget->rect;
    const f32     side = LOOK_BOX * look->unit;
    const rb_rect source = {(f32)state * LOOK_CELL, (widget->checked ? 2.0f : 1.0f) * LOOK_CELL,
                            LOOK_BOX, LOOK_BOX};
    look_draw_piece(look, (rb_rect){r.x, r.y + look_middle(look, r.height, side), side, side},
                    source, (rb_sprite_slice){0});
    if (look->font != NULL) {
        rb_text_style style = look_style(look, state);
        style.align_y = RB_TEXT_ALIGN_MIDDLE;
        rb_text_draw(look->renderer, r.x + side + LOOK_BOX_LABEL * look->unit,
                     r.y + r.height * 0.5f, &style, widget->label);
    }
}

/* A thin groove under a thumb; without one a bar as high as the widget, lit in its place. */
static void look_draw_slider(const sandbox_look *look, const rb_ui_widget *widget,
                             rb_ui_state state) {
    const rb_rect r = widget->rect;
    const f32     unit = look->unit;
    const bool    has_thumb = widget->thumb_width > 0.0f;
    const bool    lit = state == RB_UI_STATE_FOCUSED || state == RB_UI_STATE_HELD;
    const rb_rect thumb = rb_ui_slider_thumb(widget);

    rb_rect groove = r;
    if (has_thumb) {
        groove.height = LOOK_GROOVE_HEIGHT * unit;
        groove.y += look_middle(look, r.height, groove.height);
    }
    look_draw_piece(look, groove, lit && !has_thumb ? LOOK_GROOVE_LIT : LOOK_GROOVE_IDLE,
                    (rb_sprite_slice){1.0f, 1.0f, 1.0f, 1.0f});
    rb_rect filled = {groove.x + unit, groove.y + unit, 0.0f, groove.height - 2.0f * unit};
    /* Up to the thumb's middle, never over the groove's frame. */
    filled.width = fminf(thumb.x + thumb.width * 0.5f - filled.x, groove.width - 2.0f * unit);
    look_draw_piece(look, filled, state == RB_UI_STATE_DISABLED ? LOOK_FILL_DISABLED : LOOK_FILL,
                    (rb_sprite_slice){.top = 1.0f});
    if (has_thumb) {
        look_draw_face(look, thumb, state);
    }
}

/* The bars it has; what is inside is drawn by who has it, cut to its view. */
static void look_draw_scroll(const sandbox_look *look, const rb_ui_widget *widget,
                             rb_ui_state state) {
    for (rb_ui_axis axis = RB_UI_AXIS_X; axis <= RB_UI_AXIS_Y; ++axis) {
        rb_ui_bar bar;
        if (rb_ui_scroll_bar(widget, axis, &bar)) {
            look_draw_piece(look, bar.track, LOOK_GROOVE_IDLE,
                            (rb_sprite_slice){1.0f, 1.0f, 1.0f, 1.0f});
            look_draw_face(look, bar.thumb, state);
        }
    }
}

void sandbox_look_draw_widget(const sandbox_look *look, const rb_ui_widget *widget,
                              rb_ui_state state) {
    switch (widget->kind) {
    case RB_UI_WIDGET_CHECK_BOX:
        look_draw_check_box(look, widget, state);
        break;
    case RB_UI_WIDGET_SLIDER:
        look_draw_slider(look, widget, state);
        break;
    case RB_UI_WIDGET_SCROLL:
        look_draw_scroll(look, widget, state);
        break;
    case RB_UI_WIDGET_BUTTON:
    default:
        look_draw_button(look, widget, state);
        break;
    }
}
