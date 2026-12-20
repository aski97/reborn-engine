/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 2.2, user interface: a small window with a HUD in it. The engine says
 * where each widget is, which one the mouse is on or holds, and which one a
 * click chose: at the release, so letting go elsewhere takes the press back.
 * The look is the hall's, and LOOK changes it: the same list, the same
 * behavior, drawn another way. The list is made again for every draw and every
 * click, from what the hall keeps. SIZE changes the small window: the widgets
 * stay at its middle and its corner, the unit steps by whole pixels. The cross
 * lies over ADD: where two overlap, the one added last answers.
 */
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

static rb_ui_layout ui_layout(const sandbox_ui *hall) {
    return rb_ui_layout_make(UI_SIZES[hall->size], UI_DESIGN_HEIGHT);
}

static void ui_list(const sandbox_ui *hall, rb_arena *frame, rb_ui_list *out) {
    rb_ui_layout layout = ui_layout(hall);
    out->count = 0;
    rb_ui_list_add(out, &(rb_ui_widget){.rect = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER,
                                                                  0.0f, -24.0f, 80.0f, 14.0f),
                                        .label = rb_string_format(frame, "ADD %u", hall->count + 1),
                                        .name = RB_STRING("add"),
                                        .action = UI_ACTION_ADD});
    rb_ui_list_add(out, &(rb_ui_widget){.rect = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER,
                                                                  0.0f, -4.0f, 80.0f, 14.0f),
                                        .label = RB_STRING("CLEAR"),
                                        .name = RB_STRING("clear"),
                                        .disabled = hall->count == 0,
                                        .action = UI_ACTION_CLEAR});
    rb_ui_list_add(out, &(rb_ui_widget){.rect = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER,
                                                                  0.0f, 16.0f, 80.0f, 14.0f),
                                        .label = RB_STRING("LOOK"),
                                        .name = RB_STRING("look"),
                                        .action = UI_ACTION_LOOK});
    rb_ui_list_add(out, &(rb_ui_widget){.rect = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER,
                                                                  32.0f, -24.0f, 10.0f, 10.0f),
                                        .label = RB_STRING("x"),
                                        .name = RB_STRING("cross"),
                                        .action = UI_ACTION_CROSS});
    rb_ui_list_add(out, &(rb_ui_widget){.rect = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_TOP_RIGHT,
                                                                  6.0f, 6.0f, 44.0f, 12.0f),
                                        .label = RB_STRING("SIZE"),
                                        .name = RB_STRING("size"),
                                        .action = UI_ACTION_SIZE});
}

/* The mouse in the small window's pixels, as a game has it in its own window's. */
static rb_vec2 ui_mouse(const sandbox_view *view) {
    return (rb_vec2){view->mouse.x - UI_LEFT, view->mouse.y - UI_TOP};
}

static void ui_click(sandbox_state *game, const sandbox_view *view) {
    sandbox_ui *hall = &game->ui;
    rb_ui_list  list;
    ui_list(hall, view->frame, &list);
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
    ui_list(hall, view->frame, &list);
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
    switch (response.pressed->action) {
    case UI_ACTION_ADD:
        ++hall->count;
        hall->last = RB_STRING("add");
        break;
    case UI_ACTION_CLEAR:
        hall->count = 0;
        hall->last = RB_STRING("clear");
        break;
    case UI_ACTION_LOOK:
        hall->rounded = !hall->rounded;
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
    RB_LOG_INFO("Widget \"" RB_STRING_FMT "\" pressed", RB_STRING_ARG(response.pressed->name));
}

/* ============================================================================
 * Two looks for the same widgets
 * ========================================================================== */

/* Flat rectangles; returns the label's color. */
static rb_color ui_look_flat(rb_renderer *renderer, rb_rect r, rb_ui_state state) {
    rb_color face = state == RB_UI_STATE_HOVERED    ? SANDBOX_YELLOW
                    : state == RB_UI_STATE_HELD     ? rb_color_srgb(0.75f, 0.5f, 0.1f, 1.0f)
                    : state == RB_UI_STATE_DISABLED ? rb_color_srgb(0.2f, 0.2f, 0.25f, 1.0f)
                                                    : rb_color_srgb(0.25f, 0.45f, 0.75f, 1.0f);
    rb_renderer_draw_quad(renderer, r.x, r.y, r.width, r.height, face);
    rb_renderer_draw_quad(renderer, r.x, r.y + r.height - 1.0f, r.width, 1.0f,
                          rb_color_srgb(0.0f, 0.0f, 0.0f, 0.5f));
    return state == RB_UI_STATE_HOVERED || state == RB_UI_STATE_HELD
               ? rb_color_srgb(0.1f, 0.1f, 0.1f, 1.0f)
           : state == RB_UI_STATE_DISABLED ? rb_color_srgb(0.45f, 0.45f, 0.5f, 1.0f)
                                           : SANDBOX_WHITE;
}

/* Round ends and a rim. */
static rb_color ui_look_rounded(rb_renderer *renderer, rb_rect r, rb_ui_state state) {
    rb_color line = state == RB_UI_STATE_HOVERED || state == RB_UI_STATE_HELD ? SANDBOX_GREEN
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

static void ui_draw(const sandbox_state *game, const sandbox_view *view) {
    const sandbox_ui *hall = &game->ui;
    rb_renderer      *renderer = view->renderer;
    rb_ui_layout      layout = ui_layout(hall);
    rb_ui_list        list;
    ui_list(hall, view->frame, &list);
    rb_ui ui = hall->ui;
    ui.mouse = ui_mouse(view);
    ui.has_mouse = view->mouse_inside;

    sandbox_draw_panel(renderer, UI_LEFT, UI_TOP, layout.window.x, layout.window.y);
    for (u32 i = 0; i < list.count; ++i) {
        const rb_ui_widget *widget = &list.items[i];
        rb_ui_state         state = rb_ui_get_state(&ui, &list, widget);
        rb_rect             r = widget->rect;
        r.x += UI_LEFT;
        r.y += UI_TOP;
        rb_color ink =
            hall->rounded ? ui_look_rounded(renderer, r, state) : ui_look_flat(renderer, r, state);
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
    rb_text_draw(renderer, UI_LEFT, UI_TOP + 258.0f, &label,
                 RB_STRING("The engine: where, which one, what a press does."));
    rb_text_draw(renderer, UI_LEFT, UI_TOP + 270.0f, &label,
                 RB_STRING("Each game: the look. LOOK changes it, nothing else."));
}

const sandbox_hall SANDBOX_HALL_UI = {
    .name = RB_STRING("ui"),
    .title = RB_STRING("USER INTERFACE"),
    .keys = RB_STRING("click the widgets"),
    .draw = ui_draw,
    .click = ui_click,
    .release = ui_release,
};
