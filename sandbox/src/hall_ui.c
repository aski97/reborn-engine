/*
 * Hall 2.2, user interface (ADR 0052): a small window with a HUD in it. The
 * engine says where each widget is, which one the mouse is on or holds and what
 * a press does: it acts at the release, and letting go elsewhere takes it back;
 * the look is the hall's, and LOOK changes it: the same list, the same
 * behavior, drawn another way. The list is made again for every draw and every
 * click, from what the hall keeps. SIZE changes the small window: the widgets
 * stay at its middle and its corner, the unit steps by whole pixels. The cross
 * lies over ADD: where two overlap, the one added last answers.
 */
#include "sandbox.h"

#include <stdio.h>

#include <reborn/log.h>

/* Where the small window is in the hall, and the height a unit of one is for. */
#define UI_LEFT          SANDBOX_HALL_MARGIN
#define UI_TOP           48.0f
#define UI_DESIGN_HEIGHT 120.0f
#define UI_TEXT_X        440.0f

static const rb_vec2 ui_sizes[] = {{400.0f, 250.0f}, {260.0f, 250.0f}, {400.0f, 130.0f}};

/* What a press does: each widget's `action`. */
typedef enum ui_action {
    UI_ADD,
    UI_CLEAR,
    UI_LOOK,
    UI_CROSS,
    UI_SIZE,
} ui_action;

static rb_ui_layout ui_layout(const sandbox_ui *hall) {
    return rb_ui_layout_make(ui_sizes[hall->size], UI_DESIGN_HEIGHT);
}

static void ui_list(const sandbox_ui *hall, rb_ui_list *out) {
    rb_ui_layout layout = ui_layout(hall);
    out->count = 0;
    rb_ui_widget *add = rb_ui_add(
        out, &(rb_ui_widget){.rect = rb_ui_rect(&layout, RB_UI_CENTER, 0.0f, -24.0f, 80.0f, 14.0f),
                             .name = "add",
                             .action = UI_ADD});
    snprintf(add->label, sizeof(add->label), "ADD %u", hall->count + 1);
    rb_ui_add(out,
              &(rb_ui_widget){.rect = rb_ui_rect(&layout, RB_UI_CENTER, 0.0f, -4.0f, 80.0f, 14.0f),
                              .label = "CLEAR",
                              .name = "clear",
                              .disabled = hall->count == 0,
                              .action = UI_CLEAR});
    rb_ui_add(out,
              &(rb_ui_widget){.rect = rb_ui_rect(&layout, RB_UI_CENTER, 0.0f, 16.0f, 80.0f, 14.0f),
                              .label = "LOOK",
                              .name = "look",
                              .action = UI_LOOK});
    rb_ui_add(
        out, &(rb_ui_widget){.rect = rb_ui_rect(&layout, RB_UI_CENTER, 32.0f, -24.0f, 10.0f, 10.0f),
                             .label = "x",
                             .name = "cross",
                             .action = UI_CROSS});
    rb_ui_add(
        out, &(rb_ui_widget){.rect = rb_ui_rect(&layout, RB_UI_TOP_RIGHT, 6.0f, 6.0f, 44.0f, 12.0f),
                             .label = "SIZE",
                             .name = "size",
                             .action = UI_SIZE});
}

/* The mouse in the small window's pixels, as a game has it in its own window's. */
static rb_vec2 ui_mouse(const sandbox_view *view) {
    return (rb_vec2){view->mouse.x - UI_LEFT, view->mouse.y - UI_TOP};
}

/* The gallery already turned the event into a point of the hall: the left button there. */
static rb_ui_response ui_button(sandbox_ui *hall, const rb_ui_list *list, const sandbox_view *view,
                                rb_event_type type, bool canceled) {
    rb_vec2 at = ui_mouse(view);
    return rb_ui_event(&hall->ui, list,
                       &(rb_event){.type = type,
                                   .button = {.button = RB_MOUSE_BUTTON_LEFT,
                                              .x = (i32)at.x,
                                              .y = (i32)at.y,
                                              .canceled = canceled}});
}

static void ui_click(sandbox_state *game, const sandbox_view *view) {
    sandbox_ui *hall = &game->ui;
    rb_ui_list  list;
    ui_list(hall, &list);
    rb_ui_response response = ui_button(hall, &list, view, RB_EVENT_MOUSE_BUTTON_PRESSED, false);
    if (!response.taken) {
        hall->last = "beside them all";
    } else if (hall->ui.held == 0) {
        hall->last = "a disabled one: nothing";
    } else {
        hall->last = "held: let go to press";
    }
}

static void ui_release(sandbox_state *game, const sandbox_view *view, bool canceled) {
    sandbox_ui *hall = &game->ui;
    rb_ui_list  list;
    ui_list(hall, &list);
    bool           held = hall->ui.held != 0;
    rb_ui_response response =
        ui_button(hall, &list, view, RB_EVENT_MOUSE_BUTTON_RELEASED, canceled);
    if (response.pressed == NULL) {
        if (held) {
            hall->last = canceled ? "focus lost: nothing" : "let go elsewhere: nothing";
        }
        return;
    }
    switch (response.pressed->action) {
    case UI_ADD:
        ++hall->count;
        hall->last = "add";
        break;
    case UI_CLEAR:
        hall->count = 0;
        hall->last = "clear";
        break;
    case UI_LOOK:
        hall->rounded = !hall->rounded;
        hall->last = "look";
        break;
    case UI_SIZE:
        hall->size = (hall->size + 1) % RB_ARRAY_COUNT(ui_sizes);
        hall->last = "size";
        break;
    case UI_CROSS:
    default:
        hall->last = "the cross, not add";
        break;
    }
    RB_LOG_INFO("Widget \"%s\" pressed", response.pressed->name);
}

/* ============================================================================
 * Two looks for the same widgets
 * ========================================================================== */

/* Flat rectangles; returns the label's color. */
static rb_color ui_look_flat(rb_renderer *renderer, rb_rect r, rb_ui_state state) {
    rb_color face = state == RB_UI_HOVERED    ? SANDBOX_YELLOW
                    : state == RB_UI_HELD     ? rb_color_srgb(0.75f, 0.5f, 0.1f, 1.0f)
                    : state == RB_UI_DISABLED ? rb_color_srgb(0.2f, 0.2f, 0.25f, 1.0f)
                                              : rb_color_srgb(0.25f, 0.45f, 0.75f, 1.0f);
    rb_renderer_draw_quad(renderer, r.x, r.y, r.width, r.height, face);
    rb_renderer_draw_quad(renderer, r.x, r.y + r.height - 1.0f, r.width, 1.0f,
                          rb_color_srgb(0.0f, 0.0f, 0.0f, 0.5f));
    return state == RB_UI_HOVERED || state == RB_UI_HELD ? rb_color_srgb(0.1f, 0.1f, 0.1f, 1.0f)
           : state == RB_UI_DISABLED                     ? rb_color_srgb(0.45f, 0.45f, 0.5f, 1.0f)
                                                         : SANDBOX_WHITE;
}

/* Rounded ends: two discs and what lies between. Opaque, so where they overlap does not show. */
static void ui_draw_pill(rb_renderer *renderer, rb_rect r, f32 inset, rb_color color) {
    f32 radius = r.height * 0.5f - inset;
    f32 middle = r.y + r.height * 0.5f;
    f32 left = r.x + inset + radius;
    f32 right = r.x + r.width - inset - radius;
    rb_renderer_draw_circle(
        renderer, &(rb_circle){.center = {left, middle}, .radius = radius, .color = color});
    rb_renderer_draw_circle(
        renderer, &(rb_circle){.center = {right, middle}, .radius = radius, .color = color});
    rb_renderer_draw_quad(renderer, left, middle - radius, right - left, 2.0f * radius, color);
}

static rb_color ui_look_rounded(rb_renderer *renderer, rb_rect r, rb_ui_state state) {
    rb_color line = state == RB_UI_HOVERED || state == RB_UI_HELD ? SANDBOX_GREEN
                    : state == RB_UI_DISABLED ? rb_color_srgb(0.3f, 0.3f, 0.3f, 1.0f)
                                              : SANDBOX_WHITE;
    ui_draw_pill(renderer, r, 0.0f, line);
    ui_draw_pill(renderer, r, 1.0f,
                 state == RB_UI_HELD ? rb_color_srgb(0.12f, 0.35f, 0.18f, 1.0f)
                                     : rb_color_srgb(0.05f, 0.12f, 0.10f, 1.0f));
    return line;
}

static void ui_draw(const sandbox_state *game, const sandbox_view *view) {
    const sandbox_ui *hall = &game->ui;
    rb_renderer      *renderer = view->renderer;
    rb_ui_layout      layout = ui_layout(hall);
    rb_ui_list        list;
    ui_list(hall, &list);
    rb_ui ui = hall->ui;
    ui.mouse = ui_mouse(view);
    ui.has_mouse = view->mouse_inside;

    sandbox_draw_panel(renderer, UI_LEFT, UI_TOP, layout.window.x, layout.window.y);
    for (u32 i = 0; i < list.count; ++i) {
        const rb_ui_widget *widget = &list.items[i];
        rb_ui_state         state = rb_ui_state_of(&ui, &list, widget);
        rb_rect             r = widget->rect;
        r.x += UI_LEFT;
        r.y += UI_TOP;
        rb_color ink =
            hall->rounded ? ui_look_rounded(renderer, r, state) : ui_look_flat(renderer, r, state);
        if (view->font != NULL) {
            rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE * layout.unit, ink);
            style.align_x = RB_TEXT_CENTER;
            style.align_y = RB_TEXT_MIDDLE;
            rb_vec2 middle = rb_rect_center(r);
            rb_text_draw(renderer, middle.x, middle.y, &style, widget->label);
        }
    }
    if (view->font == NULL) {
        return;
    }

    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    char          line[64];
    snprintf(line, sizeof(line), "window %.0fx%.0f", (double)layout.window.x,
             (double)layout.window.y);
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP, &value, line);
    snprintf(line, sizeof(line), "a unit is %.0f pixel%s", (double)layout.unit,
             layout.unit > 1.0f ? "s" : "");
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 12.0f, &value, line);

    const rb_ui_widget *under = ui.has_mouse ? rb_ui_at(&list, ui.mouse) : NULL;
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 40.0f, &label, "under the mouse");
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 52.0f, &value,
                 under != NULL ? under->name : "nothing");
    if (under != NULL) {
        snprintf(line, sizeof(line), "%.0fx%.0f at %.0f,%.0f", (double)under->rect.width,
                 (double)under->rect.height, (double)under->rect.x, (double)under->rect.y);
        rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 64.0f, &value, line);
    }
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 92.0f, &label, "last press");
    rb_text_draw(renderer, UI_TEXT_X, UI_TOP + 104.0f, &value,
                 hall->last != NULL ? hall->last : "none");
    rb_text_draw(renderer, UI_LEFT, UI_TOP + 258.0f, &label,
                 "The engine: where, which one, what a press does.");
    rb_text_draw(renderer, UI_LEFT, UI_TOP + 270.0f, &label,
                 "Each game: the look. LOOK changes it, nothing else.");
}

const sandbox_hall sandbox_hall_ui = {
    .name = "ui",
    .title = "USER INTERFACE",
    .keys = "click the widgets",
    .draw = ui_draw,
    .click = ui_click,
    .release = ui_release,
};
