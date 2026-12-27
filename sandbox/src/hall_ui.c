/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 2.2, user interface: a small window with a HUD in it. The engine says
 * where each widget is, which one has the focus or is held, and which one a
 * click chose: at the release, so letting go elsewhere takes the press back.
 * How they look is no part of that, and LOOK changes it: Reborn's own look, from a
 * painted sheet (look.h), then two the hall draws with plain shapes; the same list,
 * the same behavior. The list is made again for every draw and every event, from what
 * the hall keeps. The cross lies over ADD: where two overlap, the one added last
 * answers. Enter gives the widgets the arrows, starting on the one pressed last, by
 * the mouse too; an arrow goes to the nearest that way, CLEAR passed over while
 * there is nothing to clear.
 *
 * SIZE changes the small window, and everything finds its place again, the unit
 * stepping by whole pixels. The nine anchors: SIZE at the top right corner, a
 * square at the other corners and at the sides, the panel in the middle. The
 * panel is cut into rows, columns and a grid, which has the cells it has room
 * for; ADD lights one. The title is what fits of a longer one.
 */
#include "look.h"
#include "sandbox.h"

#include <reborn/core/log.h>

/* Where the small window is in the hall, and the height a unit of one is for. */
#define UI_LEFT          SANDBOX_HALL_MARGIN
#define UI_TOP           48.0f
#define UI_DESIGN_HEIGHT 120.0f
#define UI_TEXT_X        440.0f

static const rb_vec2 UI_SIZES[] = {{400.0f, 250.0f}, {260.0f, 250.0f}, {400.0f, 130.0f}};

/* What a press does: each widget's `action`. */
typedef enum ui_action {
    UI_ACTION_ADD,
    UI_ACTION_CLEAR,
    UI_ACTION_LOOK,
    UI_ACTION_CROSS,
    UI_ACTION_SIZE,
} ui_action;

/* The looks, in the order LOOK shows them. */
typedef enum ui_look {
    UI_LOOK_REBORN,
    UI_LOOK_FLAT,
    UI_LOOK_ROUNDED,
    UI_LOOK_COUNT,
} ui_look;

static rb_ui_layout ui_layout(const sandbox_ui *hall) {
    return rb_ui_layout_make(UI_SIZES[hall->size], UI_DESIGN_HEIGHT);
}

/*
 * The panel at the small window's middle, as large as leaves room around it for
 * the other anchors, and what is cut from it: a title, a row, a row of two
 * columns, a grid in the rest.
 */
typedef struct ui_parts {
    rb_rect panel;
    rb_rect title;
    rb_rect add;
    rb_rect cross; /* over ADD's right end */
    rb_rect clear;
    rb_rect look;
    rb_rect grid;
} ui_parts;

static ui_parts ui_cut_panel(const rb_ui_layout *layout) {
    ui_parts parts;
    parts.panel = rb_ui_layout_rect(layout, RB_UI_ANCHOR_CENTER, 0.0f, 0.0f,
                                    layout->window.x / layout->unit - 32.0f,
                                    layout->window.y / layout->unit - 36.0f);
    rb_rect rest = parts.panel;
    /* A margin is a strip nobody uses. */
    for (rb_ui_side side = RB_UI_SIDE_LEFT; side <= RB_UI_SIDE_BOTTOM; ++side) {
        rb_ui_layout_cut(layout, &rest, side, 4.0f, 0.0f);
    }
    parts.title = rb_ui_layout_cut(layout, &rest, RB_UI_SIDE_TOP, 8.0f, 4.0f);
    parts.add = rb_ui_layout_cut(layout, &rest, RB_UI_SIDE_TOP, 14.0f, 4.0f);
    rb_rect row = rb_ui_layout_cut(layout, &rest, RB_UI_SIDE_TOP, 14.0f, 4.0f);
    parts.clear = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT,
                                   (row.width / layout->unit - 4.0f) * 0.5f, 4.0f);
    parts.look = row;
    parts.grid = rest;

    rb_rect end = parts.add;
    rb_ui_layout_cut(layout, &end, RB_UI_SIDE_TOP, 2.0f, 0.0f);
    rb_ui_layout_cut(layout, &end, RB_UI_SIDE_RIGHT, 2.0f, 0.0f);
    rb_rect corner = rb_ui_layout_cut(layout, &end, RB_UI_SIDE_TOP, 10.0f, 0.0f);
    parts.cross = rb_ui_layout_cut(layout, &corner, RB_UI_SIDE_RIGHT, 10.0f, 0.0f);
    return parts;
}

static void ui_list(const sandbox_ui *hall, const sandbox_view *view, rb_ui_list *out) {
    rb_ui_layout layout = ui_layout(hall);
    ui_parts     parts = ui_cut_panel(&layout);
    out->count = 0;
    out->keys = view->keys;
    rb_ui_list_add_button(out, parts.add, RB_STRING("add"), UI_ACTION_ADD)->label =
        rb_string_format(view->frame, "ADD %u", hall->count + 1);
    rb_ui_widget *clear =
        rb_ui_list_add_button(out, parts.clear, RB_STRING("clear"), UI_ACTION_CLEAR);
    clear->label = RB_STRING("CLEAR");
    clear->disabled = hall->count == 0;
    rb_ui_list_add_button(out, parts.look, RB_STRING("look"), UI_ACTION_LOOK)->label =
        RB_STRING("LOOK");
    rb_ui_list_add_button(out, parts.cross, RB_STRING("cross"), UI_ACTION_CROSS)->label =
        RB_STRING("x");
    rb_rect size = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_TOP_RIGHT, 4.0f, 4.0f, 44.0f, 12.0f);
    rb_ui_list_add_button(out, size, RB_STRING("size"), UI_ACTION_SIZE)->label = RB_STRING("SIZE");
}

/* The mouse in the small window's pixels, as a game has it in its own window's. */
static rb_vec2 ui_mouse(const sandbox_view *view) {
    return (rb_vec2){view->mouse.x - UI_LEFT, view->mouse.y - UI_TOP};
}

/* What a press does, the mouse's or a key's. */
static void ui_press(sandbox_ui *hall, const rb_ui_widget *widget) {
    hall->pressed = widget->name;
    switch (widget->action) {
    case UI_ACTION_ADD:
        ++hall->count;
        hall->last = RB_STRING("add");
        break;
    case UI_ACTION_CLEAR:
        hall->count = 0;
        hall->last = RB_STRING("clear");
        break;
    case UI_ACTION_LOOK:
        hall->look = (hall->look + 1) % UI_LOOK_COUNT;
        hall->last = RB_STRING("look");
        break;
    case UI_ACTION_SIZE:
        hall->size = (hall->size + 1) % RB_ARRAY_COUNT(UI_SIZES);
        hall->last = RB_STRING("size");
        break;
    case UI_ACTION_CROSS:
    default:
        hall->last = RB_STRING("the cross, not add");
        break;
    }
    RB_LOG_INFO("Widget \"" RB_STRING_FMT "\" pressed", RB_STRING_ARG(widget->name));
}

static void ui_click(sandbox_state *game, const sandbox_view *view) {
    sandbox_ui *hall = &game->ui;
    rb_ui_list  list;
    ui_list(hall, view, &list);
    rb_ui_response response =
        sandbox_ui_button(&hall->ui, &list, RB_EVENT_MOUSE_BUTTON_PRESSED, ui_mouse(view), false);
    if (!response.taken) {
        hall->last = RB_STRING("beside them all");
    } else if (hall->ui.held == 0) {
        hall->last = RB_STRING("a disabled one: nothing");
    } else {
        hall->last = RB_STRING("held: let go to press");
    }
}

static void ui_release(sandbox_state *game, const sandbox_view *view, bool canceled) {
    sandbox_ui *hall = &game->ui;
    rb_ui_list  list;
    ui_list(hall, view, &list);
    bool           held = hall->ui.held != 0;
    rb_ui_response response = sandbox_ui_button(&hall->ui, &list, RB_EVENT_MOUSE_BUTTON_RELEASED,
                                                ui_mouse(view), canceled);
    if (response.pressed == NULL) {
        if (held) {
            hall->last = canceled ? RB_STRING("focus lost: nothing")
                                  : RB_STRING("let go elsewhere: nothing");
        }
        return;
    }
    ui_press(hall, response.pressed);
}

/* The mouse takes the focus back from the keys as soon as it moves. */
static void ui_move(sandbox_state *game, const sandbox_view *view) {
    rb_ui_list list;
    ui_list(&game->ui, view, &list);
    rb_vec2 mouse = ui_mouse(view);
    rb_ui_handle_event(
        &game->ui.ui, &list,
        &(rb_event){.type = RB_EVENT_MOUSE_MOVED, .move = {(i32)mouse.x, (i32)mouse.y}});
}

static bool ui_key(sandbox_state *game, const sandbox_view *view, const rb_event *ev) {
    rb_ui_list list;
    ui_list(&game->ui, view, &list);
    rb_ui_response response = rb_ui_handle_event(&game->ui.ui, &list, ev);
    if (response.pressed != NULL) {
        ui_press(&game->ui, response.pressed);
    }
    /* Until the keys are the widgets', only the Enter that gives them comes here. */
    if (view->keys == RB_UI_KEYS_NONE && game->ui.pressed.length > 0) {
        rb_ui_set_focus(&game->ui.ui, game->ui.pressed);
    }
    return response.taken;
}

/* ============================================================================
 * The hall's own two looks for the same widgets
 * ========================================================================== */

/* Flat rectangles; returns the label's color. */
static rb_color ui_look_flat(rb_renderer *renderer, rb_rect r, rb_ui_state state) {
    rb_color face = state == RB_UI_STATE_FOCUSED    ? SANDBOX_YELLOW
                    : state == RB_UI_STATE_HELD     ? rb_color_srgb(0.75f, 0.5f, 0.1f, 1.0f)
                    : state == RB_UI_STATE_DISABLED ? rb_color_srgb(0.2f, 0.2f, 0.25f, 1.0f)
                                                    : rb_color_srgb(0.25f, 0.45f, 0.75f, 1.0f);
    rb_renderer_draw_quad(renderer, r.x, r.y, r.width, r.height, face);
    rb_renderer_draw_quad(renderer, r.x, r.y + r.height - 1.0f, r.width, 1.0f,
                          rb_color_srgb(0.0f, 0.0f, 0.0f, 0.5f));
    return state == RB_UI_STATE_FOCUSED || state == RB_UI_STATE_HELD
               ? rb_color_srgb(0.1f, 0.1f, 0.1f, 1.0f)
           : state == RB_UI_STATE_DISABLED ? rb_color_srgb(0.45f, 0.45f, 0.5f, 1.0f)
                                           : SANDBOX_WHITE;
}

/* Round ends and a rim. */
static rb_color ui_look_rounded(rb_renderer *renderer, rb_rect r, rb_ui_state state) {
    rb_color line = state == RB_UI_STATE_FOCUSED || state == RB_UI_STATE_HELD ? SANDBOX_GREEN
                    : state == RB_UI_STATE_DISABLED ? rb_color_srgb(0.3f, 0.3f, 0.3f, 1.0f)
                                                    : SANDBOX_WHITE;
    rb_renderer_draw_sprite(renderer,
                            &(rb_sprite){.rect = r,
                                         .color = state == RB_UI_STATE_HELD
                                                      ? rb_color_srgb(0.12f, 0.35f, 0.18f, 1.0f)
                                                      : rb_color_srgb(0.05f, 0.12f, 0.10f, 1.0f),
                                         .corner_radius = r.height * 0.5f,
                                         .border_width = 1.0f,
                                         .border_color = line});
    return line;
}

/* From the small window's pixels to the hall's. */
static rb_rect ui_in_hall(rb_rect r) {
    return (rb_rect){r.x + UI_LEFT, r.y + UI_TOP, r.width, r.height};
}

/* What is no widget: the squares at the anchors, the panel, its title, its grid. */
static void ui_draw_layout(const sandbox_ui *hall, const rb_ui_layout *layout,
                           const sandbox_look *look, const sandbox_view *view) {
    static const rb_ui_anchor anchors[] = {
        RB_UI_ANCHOR_TOP_LEFT,    RB_UI_ANCHOR_TOP,    RB_UI_ANCHOR_LEFT,        RB_UI_ANCHOR_RIGHT,
        RB_UI_ANCHOR_BOTTOM_LEFT, RB_UI_ANCHOR_BOTTOM, RB_UI_ANCHOR_BOTTOM_RIGHT};
    for (u32 i = 0; i < RB_ARRAY_COUNT(anchors); ++i) {
        /* 4 from each edge; along a side, in its middle. */
        bool    top_or_bottom = anchors[i] == RB_UI_ANCHOR_TOP || anchors[i] == RB_UI_ANCHOR_BOTTOM;
        bool    side = anchors[i] == RB_UI_ANCHOR_LEFT || anchors[i] == RB_UI_ANCHOR_RIGHT;
        rb_rect r = rb_ui_layout_rect(layout, anchors[i], top_or_bottom ? 0.0f : 4.0f,
                                      side ? 0.0f : 4.0f, 8.0f, 8.0f);
        rb_renderer_draw_sprite(view->renderer,
                                &(rb_sprite){.rect = ui_in_hall(r), .color = SANDBOX_YELLOW});
    }

    const rb_string name = RB_STRING("ONE PANEL, CUT INTO ROWS, COLUMNS AND A GRID");
    ui_parts        parts = ui_cut_panel(layout);
    rb_rect         panel = ui_in_hall(parts.panel);
    if (hall->look == UI_LOOK_REBORN) {
        sandbox_look_draw_panel(look, panel, name);
    } else {
        rb_renderer_draw_sprite(view->renderer,
                                &(rb_sprite){.rect = panel,
                                             .color = rb_color_srgb(0.0f, 0.0f, 0.0f, 0.5f),
                                             .border_width = 1.0f,
                                             .border_color = SANDBOX_GRAY});
        if (view->font != NULL) {
            rb_text_style style =
                sandbox_style(view->font, SANDBOX_FONT_SIZE * layout->unit, SANDBOX_GRAY);
            rb_rect title = ui_in_hall(parts.title);
            rb_text_draw(view->renderer, title.x, title.y, &style,
                         rb_text_fit(&style, name, title.width));
        }
    }
    const f32 cell = 10.0f;
    u32       index = 0;
    while (parts.grid.height >= cell * layout->unit) {
        rb_rect row = rb_ui_layout_cut(layout, &parts.grid, RB_UI_SIDE_TOP, cell, 2.0f);
        while (row.width >= cell * layout->unit) {
            rb_rect r = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, cell, 2.0f);
            bool    lit = index++ < hall->count;
            rb_renderer_draw_sprite(
                view->renderer,
                &(rb_sprite){.rect = ui_in_hall(r),
                             .color = lit ? SANDBOX_GREEN : rb_color_srgb(1.0f, 1.0f, 1.0f, 0.1f)});
        }
    }
}

static void ui_draw(const sandbox_state *game, const sandbox_view *view) {
    const sandbox_ui *hall = &game->ui;
    rb_renderer      *renderer = view->renderer;
    rb_ui_layout      layout = ui_layout(hall);
    rb_ui_list        list;
    ui_list(hall, view, &list);
    rb_ui ui = hall->ui;
    ui.mouse = ui_mouse(view);
    ui.has_mouse = view->mouse_inside;

    sandbox_draw_panel(renderer, UI_LEFT, UI_TOP, layout.window.x, layout.window.y);
    sandbox_look look = {
        .renderer = renderer, .font = view->font, .sheet = game->look_sheet, .unit = layout.unit};
    ui_draw_layout(hall, &layout, &look, view);
    rb_string focused = RB_STRING("nothing");
    for (u32 i = 0; i < list.count; ++i) {
        const rb_ui_widget *widget = &list.items[i];
        rb_ui_state         state = rb_ui_get_state(&ui, &list, widget);
        rb_rect             r = ui_in_hall(widget->rect);
        focused = state == RB_UI_STATE_FOCUSED ? widget->name : focused;
        if (hall->look == UI_LOOK_REBORN) {
            rb_ui_widget placed = *widget;
            placed.rect = r;
            sandbox_look_draw_widget(&look, &placed, state);
            continue;
        }
        rb_color ink = hall->look == UI_LOOK_ROUNDED ? ui_look_rounded(renderer, r, state)
                                                     : ui_look_flat(renderer, r, state);
        if (view->font != NULL) {
            rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE * layout.unit, ink);
            style.align_x = RB_TEXT_ALIGN_CENTER;
            style.align_y = RB_TEXT_ALIGN_MIDDLE;
            rb_vec2 middle = rb_rect_center(r);
            rb_text_draw(renderer, middle.x, middle.y, &style, widget->label);
        }
    }
    if (view->font == NULL) {
        return;
    }

    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_string     line = rb_string_format(view->frame, "window %.0fx%.0f", (double)layout.window.x,
                                          (double)layout.window.y);
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP, &value, line);
    line = rb_string_format(view->frame, "a unit is %.0f pixel%s", (double)layout.unit,
                            layout.unit > 1.0f ? "s" : "");
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 12.0f, &value, line);

    const rb_ui_widget *under = ui.has_mouse ? rb_ui_list_at(&list, ui.mouse) : NULL;
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 40.0f, &label, RB_STRING("under the mouse"));
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 52.0f, &value,
                 under != NULL ? under->name : RB_STRING("nothing"));
    if (under != NULL) {
        line = rb_string_format(view->frame, "%.0fx%.0f at %.0f,%.0f", (double)under->rect.width,
                                (double)under->rect.height, (double)under->rect.x,
                                (double)under->rect.y);
        rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 64.0f, &value, line);
    }
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 92.0f, &label, RB_STRING("last press"));
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 104.0f, &value,
                 hall->last.data != NULL ? hall->last : RB_STRING("none"));
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 132.0f, &label, RB_STRING("with the focus"));
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 144.0f, &value, focused);
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 172.0f, &label,
                 RB_STRING("Nine anchors: seven\nsquares, SIZE, the\npanel."));
    rb_text_draw(renderer, UI_LEFT, UI_TOP + 258.0f, &label,
                 RB_STRING("The engine: where, which one, what a press does."));
    rb_text_draw(
        renderer, UI_LEFT, UI_TOP + 270.0f, &label,
        RB_STRING("Each game: the look. LOOK changes only that: Reborn's own, flat, rounded."));
}

const sandbox_hall SANDBOX_HALL_UI = {
    .name = RB_STRING("ui"),
    .title = RB_STRING("USER INTERFACE"),
    .keys = RB_STRING("the mouse, or Enter"),
    .draw = ui_draw,
    .widgets_key = ui_key,
    .click = ui_click,
    .move = ui_move,
    .release = ui_release,
};
