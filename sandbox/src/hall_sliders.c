/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 2.3, sliders and check boxes: three sliders and two boxes on the left,
 * what they set on the right, a ring of dots that changes while a slider is
 * dragged. The values are the hall's: the engine says the new one, the hall
 * keeps it. SIZE takes any value, COUNT stops at each whole number, HUE is a
 * bar with no thumb, disabled until COLOR is checked.
 *
 * Dragged, a slider follows the mouse out of the hall too. A press beside the
 * thumb brings it there; one on the thumb leaves it where it is. Enter gives the
 * widgets the arrows: left and right move a slider step by step, up and down go
 * to another widget. PAINTED is Reborn's own look (look.h), without it plain
 * shapes, the behavior staying the same: the thumb is drawn where the engine says
 * it is, which is where it is grabbed.
 */
#include "look.h"
#include "sandbox.h"

#include <reborn/core/log.h>

#define SLIDERS_TOP       52.0f
#define SLIDERS_LINE      32.0f /* from a widget to the next */
#define SLIDERS_TRACK_X   72.0f
#define SLIDERS_TRACK     200.0f
#define SLIDERS_HEIGHT    14.0f
#define SLIDERS_THUMB     10.0f
#define SLIDERS_VALUE_X   284.0f
#define SLIDERS_PICTURE_X 376.0f
#define SLIDERS_PICTURE   200.0f
#define SLIDERS_COUNT_MAX 12.0f

/* What a press or a change does: each widget's `action`. */
typedef enum sliders_action {
    SLIDERS_ACTION_SIZE,
    SLIDERS_ACTION_COUNT,
    SLIDERS_ACTION_HUE,
    SLIDERS_ACTION_COLOR,
    SLIDERS_ACTION_PAINTED,
} sliders_action;

static rb_rect sliders_track(u32 row) {
    return (rb_rect){SLIDERS_TRACK_X, SLIDERS_TOP + (f32)row * SLIDERS_LINE, SLIDERS_TRACK,
                     SLIDERS_HEIGHT};
}

static void sliders_list(const sandbox_sliders *hall, rb_ui_keys keys, rb_ui_list *out) {
    out->count = 0;
    out->keys = keys;
    rb_ui_widget *size = rb_ui_list_add_slider(out, sliders_track(0), RB_STRING("size"),
                                               SLIDERS_ACTION_SIZE, hall->size, 4.0f, 40.0f);
    size->label = RB_STRING("SIZE");
    size->thumb_width = SLIDERS_THUMB;
    rb_ui_widget *count =
        rb_ui_list_add_slider(out, sliders_track(1), RB_STRING("count"), SLIDERS_ACTION_COUNT,
                              hall->count, 1.0f, SLIDERS_COUNT_MAX);
    count->label = RB_STRING("COUNT");
    count->step = 1.0f;
    count->thumb_width = SLIDERS_THUMB;
    rb_ui_widget *hue = rb_ui_list_add_slider(out, sliders_track(2), RB_STRING("hue"),
                                              SLIDERS_ACTION_HUE, hall->hue, 0.0f, 360.0f);
    hue->label = RB_STRING("HUE");
    hue->disabled = !hall->color;
    /* A box and its label are pressed alike: the rectangle holds both. */
    rb_rect box = sliders_track(3);
    box.width = 80.0f;
    rb_ui_list_add_check_box(out, box, RB_STRING("color"), SLIDERS_ACTION_COLOR, hall->color)
        ->label = RB_STRING("COLOR");
    box.x += 100.0f;
    rb_ui_list_add_check_box(out, box, RB_STRING("painted"), SLIDERS_ACTION_PAINTED, hall->painted)
        ->label = RB_STRING("PAINTED");
}

/* ============================================================================
 * Input
 * ========================================================================== */

/* What a response asks for: the hall's to do. */
static void sliders_apply(sandbox_sliders *hall, const rb_ui_response *response) {
    if (response->changed != NULL) {
        f32 *values[] = {[SLIDERS_ACTION_SIZE] = &hall->size,
                         [SLIDERS_ACTION_COUNT] = &hall->count,
                         [SLIDERS_ACTION_HUE] = &hall->hue};
        *values[response->changed->action] = response->value;
        ++hall->changes;
    }
    if (response->pressed != NULL) {
        bool *box =
            response->pressed->action == SLIDERS_ACTION_COLOR ? &hall->color : &hall->painted;
        *box = !*box;
        RB_LOG_INFO("Check box \"" RB_STRING_FMT "\" %s", RB_STRING_ARG(response->pressed->name),
                    *box ? "checked" : "cleared");
    }
}

static void sliders_click(sandbox_state *game, const sandbox_view *view) {
    sandbox_sliders *hall = &game->sliders;
    rb_ui_list       list;
    sliders_list(hall, view->keys, &list);
    rb_ui_response response =
        sandbox_ui_button(&hall->ui, &list, RB_EVENT_MOUSE_BUTTON_PRESSED, view->mouse, false);
    const rb_ui_widget *widget = rb_ui_list_at(&list, hall->ui.mouse);
    if (widget != NULL && widget->kind == RB_UI_WIDGET_SLIDER && !widget->disabled) {
        hall->last = widget->label;
        hall->changes = 0;
    }
    sliders_apply(hall, &response);
}

static void sliders_move(sandbox_state *game, const sandbox_view *view) {
    sandbox_sliders *hall = &game->sliders;
    rb_ui_list       list;
    sliders_list(hall, view->keys, &list);
    rb_ui_response response =
        rb_ui_handle_event(&hall->ui, &list,
                           &(rb_event){.type = RB_EVENT_MOUSE_MOVED,
                                       .move = {(i32)view->mouse.x, (i32)view->mouse.y}});
    sliders_apply(hall, &response);
}

static void sliders_release(sandbox_state *game, const sandbox_view *view, bool canceled) {
    sandbox_sliders *hall = &game->sliders;
    rb_ui_list       list;
    sliders_list(hall, view->keys, &list);
    rb_ui_response response =
        sandbox_ui_button(&hall->ui, &list, RB_EVENT_MOUSE_BUTTON_RELEASED, view->mouse, canceled);
    sliders_apply(hall, &response);
}

static bool sliders_key(sandbox_state *game, const sandbox_view *view, const rb_event *ev) {
    sandbox_sliders *hall = &game->sliders;
    rb_ui_list       list;
    sliders_list(hall, view->keys, &list);
    rb_ui_response response = rb_ui_handle_event(&hall->ui, &list, ev);
    if (response.changed != NULL && !rb_string_equals(response.changed->label, hall->last)) {
        hall->last = response.changed->label;
        hall->changes = 0;
    }
    sliders_apply(hall, &response);
    return response.taken;
}

static void sliders_init(sandbox_state *game, rb_app *app) {
    (void)app;
    game->sliders.size = 20.0f;
    game->sliders.count = 6.0f;
    game->sliders.hue = 200.0f;
    game->sliders.painted = true;
}

/* ============================================================================
 * Drawing: plain shapes, or Reborn's look
 * ========================================================================== */

/* What a state is drawn in: the thumb, the filled part, the tick, the border. */
static rb_color sliders_ink(rb_ui_state state) {
    return state == RB_UI_STATE_DISABLED  ? rb_color_srgb(0.35f, 0.35f, 0.4f, 1.0f)
           : state == RB_UI_STATE_HELD    ? SANDBOX_GREEN
           : state == RB_UI_STATE_FOCUSED ? SANDBOX_YELLOW
                                          : rb_color_srgb(0.45f, 0.65f, 0.95f, 1.0f);
}

/* Where the value can stop, under the slider, in any look. */
static void sliders_draw_stops(const sandbox_view *view, const rb_ui_widget *widget) {
    if (widget->step <= 0.0f) {
        return;
    }
    rb_ui_widget stop = *widget;
    for (stop.value = stop.min; stop.value <= stop.max; stop.value += stop.step) {
        rb_rect thumb = rb_ui_slider_thumb(&stop);
        rb_renderer_draw_quad(view->renderer, rb_rect_center(thumb).x,
                              thumb.y + thumb.height + 2.0f, 1.0f, 3.0f, SANDBOX_GRAY);
    }
}

static void sliders_draw_slider(const sandbox_view *view, const rb_ui_widget *widget,
                                rb_ui_state state) {
    rb_color ink = sliders_ink(state);
    rb_rect  r = widget->rect;
    rb_rect  thumb = rb_ui_slider_thumb(widget);
    /* A thin groove under a thumb, a bar as high as the widget without one. */
    f32     height = widget->thumb_width > 0.0f ? 4.0f : r.height;
    rb_rect groove = {r.x, r.y + (r.height - height) * 0.5f, r.width, height};
    rb_rect filled = groove;
    filled.width = thumb.x + thumb.width * 0.5f - r.x;
    rb_renderer_draw_sprite(view->renderer,
                            &(rb_sprite){.rect = groove, .color = rb_color_srgb(1, 1, 1, 0.15f)});
    rb_renderer_draw_sprite(view->renderer, &(rb_sprite){.rect = filled, .color = ink});
    if (widget->thumb_width > 0.0f) {
        rb_renderer_draw_sprite(view->renderer, &(rb_sprite){.rect = thumb,
                                                             .color = ink,
                                                             .border_width = 1.0f,
                                                             .border_color = SANDBOX_WHITE});
    }
}

static void sliders_draw_box(const sandbox_view *view, const rb_ui_widget *widget,
                             rb_ui_state state) {
    rb_color ink = sliders_ink(state);
    rb_rect  r = widget->rect;
    f32      side = r.height;
    rb_renderer_draw_sprite(view->renderer,
                            &(rb_sprite){.rect = {r.x, r.y, side, side},
                                         .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.1f),
                                         .border_width = 1.0f,
                                         .border_color = ink});
    if (widget->checked) {
        rb_renderer_draw_sprite(
            view->renderer,
            &(rb_sprite){.rect = {r.x + 4.0f, r.y + 4.0f, side - 8.0f, side - 8.0f}, .color = ink});
    }
}

/* What the widgets set: COUNT dots in a ring, SIZE wide, in the HUE if it counts. */
static void sliders_draw_picture(const sandbox_sliders *hall, const sandbox_view *view) {
    sandbox_draw_panel(view->renderer, SLIDERS_PICTURE_X, SLIDERS_TOP, SLIDERS_PICTURE,
                       SLIDERS_PICTURE);
    rb_vec2  center = {SLIDERS_PICTURE_X + SLIDERS_PICTURE * 0.5f,
                       SLIDERS_TOP + SLIDERS_PICTURE * 0.5f};
    rb_color color = hall->color ? sandbox_hsv(hall->hue / 360.0f, 0.7f, 0.95f) : SANDBOX_WHITE;
    u32      count = (u32)hall->count;
    for (u32 i = 0; i < count; ++i) {
        f32     angle = 2.0f * RB_PI * (f32)i / (f32)count - RB_PI * 0.5f;
        rb_vec2 at = rb_vec2_add(center, rb_vec2_scale(rb_vec2_from_angle(angle), 70.0f));
        rb_renderer_draw_sprite(view->renderer,
                                &(rb_sprite){.rect = {at.x, at.y, hall->size, hall->size},
                                             .centered = true,
                                             .color = color,
                                             .corner_radius = hall->size * 0.5f});
    }
}

static void sliders_draw(const sandbox_state *game, const sandbox_view *view) {
    const sandbox_sliders *hall = &game->sliders;
    rb_renderer           *renderer = view->renderer;
    rb_ui_list             list;
    sliders_list(hall, view->keys, &list);
    rb_ui ui = hall->ui;
    ui.mouse = view->mouse;
    ui.has_mouse = view->mouse_inside;

    sliders_draw_picture(hall, view);
    sandbox_look look = {
        .renderer = renderer, .font = view->font, .sheet = game->look_sheet, .unit = 1.0f};
    bool dragged = false;
    for (u32 i = 0; i < list.count; ++i) {
        const rb_ui_widget *widget = &list.items[i];
        rb_ui_state         state = rb_ui_get_state(&ui, &list, widget);
        bool                slider = widget->kind == RB_UI_WIDGET_SLIDER;
        dragged = dragged || (slider && state == RB_UI_STATE_HELD);
        if (hall->painted) {
            sandbox_look_draw_widget(&look, widget, state);
        } else if (slider) {
            sliders_draw_slider(view, widget, state);
        } else {
            sliders_draw_box(view, widget, state);
        }
        if (slider) {
            sliders_draw_stops(view, widget);
        }
        /* A painted box has its label already; a slider's is the hall's, on the left. */
        if (view->font == NULL || (hall->painted && !slider)) {
            continue;
        }
        bool          off = state == RB_UI_STATE_DISABLED;
        rb_text_style text =
            sandbox_style(view->font, SANDBOX_FONT_SIZE, off ? sliders_ink(state) : SANDBOX_WHITE);
        text.align_y = RB_TEXT_ALIGN_MIDDLE;
        f32 y = widget->rect.y + widget->rect.height * 0.5f;
        f32 x = slider ? SANDBOX_HALL_MARGIN : widget->rect.x + widget->rect.height + 6.0f;
        rb_text_draw(renderer, x, y, &text, widget->label);
        if (slider) {
            rb_text_draw(renderer, SLIDERS_VALUE_X, y, &text,
                         rb_string_format(view->frame, widget->step > 0.0f ? "%.0f" : "%.2f",
                                          (double)widget->value));
        }
    }
    if (view->font == NULL) {
        return;
    }

    rb_text_style label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style value = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    f32           y = SLIDERS_TOP + 5.0f * SLIDERS_LINE;
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, y, &label, RB_STRING("last slider taken"));
    rb_string line = hall->last.data == NULL
                         ? RB_STRING("none")
                         : rb_string_format(view->frame, RB_STRING_FMT ", new values: %u%s",
                                            RB_STRING_ARG(hall->last), hall->changes,
                                            dragged ? ", still held" : "");
    rb_text_draw(renderer, SANDBOX_HALL_MARGIN, y + 12.0f, &value, line);
    rb_text_draw(
        renderer, SANDBOX_HALL_MARGIN, SLIDERS_TOP + 220.0f, &label,
        RB_STRING("The engine: which value is asked for, where the thumb is.\n"
                  "The hall: keeps the value, draws it. PAINTED changes the look only.\n"
                  "SIZE takes any value, COUNT whole ones, HUE is a bar with no thumb.\n"
                  "Dragged, a slider follows the mouse anywhere; the arrows go step by step."));
}

const sandbox_hall SANDBOX_HALL_SLIDERS = {
    .name = RB_STRING("sliders"),
    .title = RB_STRING("SLIDERS AND BOXES"),
    .keys = RB_STRING("the mouse, or Enter"),
    .init = sliders_init,
    .draw = sliders_draw,
    .widgets_key = sliders_key,
    .click = sliders_click,
    .move = sliders_move,
    .release = sliders_release,
};
