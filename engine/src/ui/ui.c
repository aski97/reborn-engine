/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The interface's layout, widgets and behavior: nothing here draws. */
#include <reborn/ui/ui.h>

#include <reborn/core/assert.h>
#include <reborn/core/hash.h>
#include <reborn/text/text.h>

/* ============================================================================
 * Layout
 * ========================================================================== */

rb_ui_layout rb_ui_layout_make(rb_vec2 window, f32 design_height) {
    return (rb_ui_layout){
        .window = window,
        .center = {floorf(window.x * 0.5f), floorf(window.y * 0.5f)},
        .unit = rb_text_pixel_scale(window.y, design_height),
    };
}

rb_rect rb_ui_layout_rect(const rb_ui_layout *layout, rb_ui_anchor anchor, f32 x, f32 y, f32 width,
                          f32 height) {
    RB_ASSERT(layout != NULL);
    bool left = anchor == RB_UI_ANCHOR_TOP_LEFT || anchor == RB_UI_ANCHOR_LEFT ||
                anchor == RB_UI_ANCHOR_BOTTOM_LEFT;
    bool right = anchor == RB_UI_ANCHOR_TOP_RIGHT || anchor == RB_UI_ANCHOR_RIGHT ||
                 anchor == RB_UI_ANCHOR_BOTTOM_RIGHT;
    bool top = anchor == RB_UI_ANCHOR_TOP_LEFT || anchor == RB_UI_ANCHOR_TOP ||
               anchor == RB_UI_ANCHOR_TOP_RIGHT;
    bool bottom = anchor == RB_UI_ANCHOR_BOTTOM_LEFT || anchor == RB_UI_ANCHOR_BOTTOM ||
                  anchor == RB_UI_ANCHOR_BOTTOM_RIGHT;
    f32  u = layout->unit;
    /* Half of an odd size ends between two pixels, where a bitmap's edges lose their shape. */
    return (rb_rect){
        .x = left    ? x * u
             : right ? layout->window.x - (x + width) * u
                     : roundf(layout->center.x + (x - width * 0.5f) * u),
        .y = top      ? y * u
             : bottom ? layout->window.y - (y + height) * u
                      : roundf(layout->center.y + (y - height * 0.5f) * u),
        .width = width * u,
        .height = height * u,
    };
}

rb_rect rb_ui_layout_cut(const rb_ui_layout *layout, rb_rect *rect, rb_ui_side side, f32 size,
                         f32 gap) {
    RB_ASSERT(layout != NULL);
    RB_ASSERT(rect != NULL);
    RB_ASSERT(size >= 0.0f && gap >= 0.0f);
    const f32 pixels = size * layout->unit;
    const f32 taken = pixels + gap * layout->unit;
    rb_rect   strip = *rect;
    if (side == RB_UI_SIDE_LEFT || side == RB_UI_SIDE_RIGHT) {
        strip.width = pixels;
        if (side == RB_UI_SIDE_LEFT) {
            rect->x += taken;
        } else {
            strip.x += rect->width - pixels;
            /* The right edge moves in; once past the left one, it takes it along. */
            rect->x = fminf(rect->x, rect->x + rect->width - taken);
        }
        rect->width = fmaxf(rect->width - taken, 0.0f);
    } else {
        strip.height = pixels;
        if (side == RB_UI_SIDE_TOP) {
            rect->y += taken;
        } else {
            strip.y += rect->height - pixels;
            rect->y = fminf(rect->y, rect->y + rect->height - taken);
        }
        rect->height = fmaxf(rect->height - taken, 0.0f);
    }
    return strip;
}

/* ============================================================================
 * Widgets
 * ========================================================================== */

/* The place from 1 of the panel not ended yet, 0 if none: only the last one can be. */
static u32 list_open_panel(const rb_ui_list *list) {
    for (u32 i = list->count; i > 0; --i) {
        if (list->items[i - 1].kind == RB_UI_WIDGET_SCROLL) {
            return list->items[i - 1].open ? i : 0;
        }
    }
    return 0;
}

/* What every kind asks for; the rest is left at zero. */
static rb_ui_widget *list_add(rb_ui_list *list, rb_ui_widget_kind kind, rb_rect rect,
                              rb_string name, u32 action) {
    RB_ASSERT(list != NULL);
    /* Nameless or twice the same, an agent could not ask for it. */
    RB_ASSERT(name.length > 0 && rb_ui_list_find(list, name) == NULL);
    RB_ASSERT(list->count < RB_UI_MAX_WIDGETS);
    const u32     panel = list_open_panel(list); /* before the new one, still to be filled */
    rb_ui_widget *added = &list->items[list->count++];
    *added =
        (rb_ui_widget){.kind = kind, .rect = rect, .name = name, .action = action, .panel = panel};
    return added;
}

rb_ui_widget *rb_ui_list_add_button(rb_ui_list *list, rb_rect rect, rb_string name, u32 action) {
    return list_add(list, RB_UI_WIDGET_BUTTON, rect, name, action);
}

rb_ui_widget *rb_ui_list_add_check_box(rb_ui_list *list, rb_rect rect, rb_string name, u32 action,
                                       bool checked) {
    rb_ui_widget *box = list_add(list, RB_UI_WIDGET_CHECK_BOX, rect, name, action);
    box->checked = checked;
    return box;
}

rb_ui_widget *rb_ui_list_add_slider(rb_ui_list *list, rb_rect rect, rb_string name, u32 action,
                                    f32 value, f32 min, f32 max) {
    RB_ASSERT(max > min);
    rb_ui_widget *slider = list_add(list, RB_UI_WIDGET_SLIDER, rect, name, action);
    slider->value = value;
    slider->min = min;
    slider->max = max;
    return slider;
}

/* How far the contents can go: what of them the view leaves out. */
static rb_vec2 scroll_limit(const rb_ui_widget *panel) {
    return (rb_vec2){fmaxf(panel->content.width - panel->view.width, 0.0f),
                     fmaxf(panel->content.height - panel->view.height, 0.0f)};
}

rb_rect rb_ui_list_scroll_begin(rb_ui_list *list, rb_rect rect, rb_string name, u32 action,
                                const rb_ui_scroll_desc *desc) {
    RB_ASSERT(list != NULL && desc != NULL);
    RB_ASSERT(list_open_panel(list) == 0);
    RB_ASSERT(desc->bar_width >= 0.0f && desc->wheel_step >= 0.0f);
    rb_ui_widget *panel = list_add(list, RB_UI_WIDGET_SCROLL, rect, name, action);
    panel->open = true;
    panel->bar_width = desc->bar_width;

    /* A bar takes room from the other way, which may then need one in turn. */
    const f32 bar = desc->bar_width;
    bool      down = desc->content.y > rect.height;
    bool      across = desc->content.x > rect.width - (down ? bar : 0.0f);
    down = down || desc->content.y > rect.height - (across ? bar : 0.0f);
    rb_rect view = rect;
    view.width = fmaxf(rect.width - (down ? bar : 0.0f), 0.0f);
    view.height = fmaxf(rect.height - (across ? bar : 0.0f), 0.0f);
    panel->view = view;

    panel->content.width = fmaxf(desc->content.x, view.width);
    panel->content.height = fmaxf(desc->content.y, view.height);
    const rb_vec2 limit = scroll_limit(panel);
    panel->scroll.x = rb_clamp(desc->scroll.x, 0.0f, limit.x);
    panel->scroll.y = rb_clamp(desc->scroll.y, 0.0f, limit.y);
    /* Whole pixels only here: a fine wheel moves by less, and must add up. */
    panel->content.x = view.x - roundf(panel->scroll.x);
    panel->content.y = view.y - roundf(panel->scroll.y);
    panel->wheel_step = desc->wheel_step > 0.0f
                            ? desc->wheel_step
                            : (limit.y > 0.0f ? view.height : view.width) * 0.25f;
    return panel->content;
}

void rb_ui_list_scroll_end(rb_ui_list *list) {
    RB_ASSERT(list != NULL);
    const u32 open = list_open_panel(list);
    RB_ASSERT(open != 0);
    if (open != 0) {
        list->items[open - 1].open = false;
    }
}

const rb_ui_widget *rb_ui_list_get_panel(const rb_ui_list *list, const rb_ui_widget *widget) {
    RB_ASSERT(list != NULL && widget != NULL);
    return widget->panel != 0 ? &list->items[widget->panel - 1] : NULL;
}

/*
 * The part of a widget that its panel shows, all of it without one; false when
 * there is none. `out` is then at the edge of the view it is beyond.
 */
static bool list_shown_rect(const rb_ui_list *list, const rb_ui_widget *widget, rb_rect *out) {
    const rb_ui_widget *panel = rb_ui_list_get_panel(list, widget);
    const rb_rect       r = widget->rect;
    *out = r;
    if (panel == NULL) {
        return true;
    }
    const rb_rect view = panel->view;
    out->x = rb_clamp(r.x, view.x, view.x + view.width);
    out->y = rb_clamp(r.y, view.y, view.y + view.height);
    out->width = rb_clamp(r.x + r.width, view.x, view.x + view.width) - out->x;
    out->height = rb_clamp(r.y + r.height, view.y, view.y + view.height) - out->y;
    return out->width > 0.0f && out->height > 0.0f;
}

/* Whether `point` is on what shows of a widget. */
static bool list_shows_at(const rb_ui_list *list, const rb_ui_widget *widget, rb_vec2 point) {
    rb_rect shown;
    if (!list_shown_rect(list, widget, &shown) || !rb_rect_contains(shown, point)) {
        return false;
    }
    /* A rectangle has both its edges, but at the view's far ones the bars begin. */
    const rb_ui_widget *panel = rb_ui_list_get_panel(list, widget);
    return panel == NULL || (point.x < panel->view.x + panel->view.width &&
                             point.y < panel->view.y + panel->view.height);
}

const rb_ui_widget *rb_ui_list_find(const rb_ui_list *list, rb_string name) {
    RB_ASSERT(list != NULL);
    for (u32 i = 0; i < list->count; ++i) {
        if (rb_string_equals(list->items[i].name, name)) {
            return &list->items[i];
        }
    }
    return NULL;
}

const rb_ui_widget *rb_ui_list_at(const rb_ui_list *list, rb_vec2 point) {
    RB_ASSERT(list != NULL);
    for (u32 i = list->count; i > 0; --i) {
        if (list_shows_at(list, &list->items[i - 1], point)) {
            return &list->items[i - 1];
        }
    }
    return NULL;
}

/* ============================================================================
 * Sliders
 * ========================================================================== */

/* How far the thumb can go: none when it is as wide as its slider. */
static f32 slider_travel(const rb_ui_widget *slider) {
    RB_ASSERT(slider->kind == RB_UI_WIDGET_SLIDER);
    RB_ASSERT(slider->max > slider->min);
    RB_ASSERT(slider->step >= 0.0f && slider->thumb_width >= 0.0f);
    return fmaxf(slider->rect.width - slider->thumb_width, 0.0f);
}

/* The x of the thumb's middle, not rounded: a drag starts from the value's exact place. */
static f32 slider_middle(const rb_ui_widget *slider) {
    f32 part = (slider->value - slider->min) / (slider->max - slider->min);
    return slider->rect.x + slider->thumb_width * 0.5f +
           rb_clamp(part, 0.0f, 1.0f) * slider_travel(slider);
}

/* The value with the thumb's middle at `x`. */
static f32 slider_value_at(const rb_ui_widget *slider, f32 x) {
    f32 travel = slider_travel(slider);
    if (travel == 0.0f) {
        return slider->value;
    }
    f32 part = (x - slider->rect.x - slider->thumb_width * 0.5f) / travel;
    /* The limits as they are, not as the sums below would round them. */
    if (part <= 0.0f) {
        return slider->min;
    }
    if (part >= 1.0f) {
        return slider->max;
    }
    f32 value = rb_lerp(slider->min, slider->max, part);
    if (slider->step == 0.0f) {
        return value;
    }
    f32 stepped = slider->min + roundf((value - slider->min) / slider->step) * slider->step;
    /* The steps may not end on the limit, which is then one more place to stop. */
    return slider->max - value < fabsf(value - stepped) ? slider->max : fminf(stepped, slider->max);
}

/*
 * The next step to the right of the value, or to the left; a limit when there is
 * none before it. A slider of any value has no steps to stop at: it moves by a
 * twentieth from wherever it is.
 */
static f32 slider_value_beside(const rb_ui_widget *slider, bool right) {
    RB_ASSERT(slider->max > slider->min);
    RB_ASSERT(slider->step >= 0.0f);
    const f32 range = slider->max - slider->min;
    const f32 step = slider->step > 0.0f ? slider->step : range / 20.0f;
    const f32 at = (rb_clamp(slider->value, slider->min, slider->max) - slider->min) / step;
    /* A value on a step may be a hair beside it: its next one is not the step it is on. */
    const f32 hair = 1e-3f;
    f32       next = right ? at + 1.0f : at - 1.0f;
    if (slider->step > 0.0f) {
        next = right ? floorf(at + hair) + 1.0f : ceilf(at - hair) - 1.0f;
    }
    /* The limits as they are, not as the steps' sum would round them. */
    if (next >= range / step - hair) {
        return slider->max;
    }
    return next <= hair ? slider->min : slider->min + next * step;
}

rb_rect rb_ui_slider_thumb(const rb_ui_widget *slider) {
    RB_ASSERT(slider != NULL);
    rb_rect thumb = slider->rect;
    thumb.x = roundf(slider_middle(slider) - slider->thumb_width * 0.5f);
    thumb.width = slider->thumb_width;
    return thumb;
}

/* ============================================================================
 * Scroll panels
 * ========================================================================== */

/*
 * A panel's bar is a slider along its side: this one, lying on its back whichever
 * the bar, so its x is a place along the axis. False when the panel has no such bar.
 */
static bool scroll_as_slider(const rb_ui_widget *panel, rb_ui_axis axis, rb_ui_widget *out) {
    RB_ASSERT(panel->kind == RB_UI_WIDGET_SCROLL);
    const bool    across = axis == RB_UI_AXIS_X;
    const rb_vec2 limit = scroll_limit(panel);
    const rb_rect view = panel->view;
    const f32     room = across ? view.width : view.height;
    const f32     max = across ? limit.x : limit.y;
    *out = (rb_ui_widget){.kind = RB_UI_WIDGET_SLIDER,
                          .rect = {across ? view.x : view.y, 0.0f, room, panel->bar_width},
                          .value = across ? panel->scroll.x : panel->scroll.y,
                          .max = max};
    if (max <= 0.0f || panel->bar_width <= 0.0f) {
        return false;
    }
    out->thumb_width = fminf(fmaxf(roundf(room * room / (room + max)), panel->bar_width), room);
    return true;
}

bool rb_ui_scroll_bar(const rb_ui_widget *panel, rb_ui_axis axis, rb_ui_bar *out) {
    RB_ASSERT(panel != NULL && out != NULL);
    rb_ui_widget slider;
    *out = (rb_ui_bar){0};
    if (!scroll_as_slider(panel, axis, &slider)) {
        return false;
    }
    const rb_rect thumb = rb_ui_slider_thumb(&slider);
    const rb_rect view = panel->view;
    const f32     wide = panel->bar_width;
    if (axis == RB_UI_AXIS_X) {
        const f32 y = view.y + view.height;
        out->track = (rb_rect){view.x, y, view.width, wide};
        out->thumb = (rb_rect){thumb.x, y, thumb.width, wide};
    } else {
        const f32 x = view.x + view.width;
        out->track = (rb_rect){x, view.y, wide, view.height};
        out->thumb = (rb_rect){x, thumb.x, wide, thumb.width};
    }
    return true;
}

/* The bar of `panel` under `point`; false if none is. */
static bool scroll_bar_at(const rb_ui_widget *panel, rb_vec2 point, rb_ui_axis *axis) {
    rb_ui_bar bar;
    *axis = RB_UI_AXIS_X;
    if (rb_ui_scroll_bar(panel, *axis, &bar) && rb_rect_contains(bar.track, point)) {
        return true;
    }
    *axis = RB_UI_AXIS_Y;
    return rb_ui_scroll_bar(panel, *axis, &bar) && rb_rect_contains(bar.track, point);
}

/* Along one axis, the scroll nearest to `scroll` with all of the widget in view, or its start. */
static f32 scroll_to_show(f32 start, f32 size, f32 room, f32 scroll) {
    if (start < scroll || size > room) {
        return start;
    }
    return fmaxf(scroll, start + size - room);
}

/* The response to a new place asked for, if the panel can go there and is not there yet. */
static void scroll_change(const rb_ui_widget *panel, rb_vec2 scroll, rb_ui_response *response) {
    const rb_vec2 limit = scroll_limit(panel);
    scroll.x = rb_clamp(scroll.x, 0.0f, limit.x);
    scroll.y = rb_clamp(scroll.y, 0.0f, limit.y);
    if (scroll.x != panel->scroll.x || scroll.y != panel->scroll.y) {
        response->changed = panel;
        response->scroll = scroll;
    }
}

/* Asks the widget's panel, if it is in one, to go just as far as to show it. */
static void scroll_reveal(const rb_ui_list *list, const rb_ui_widget *widget,
                          rb_ui_response *response) {
    const rb_ui_widget *panel = rb_ui_list_get_panel(list, widget);
    if (panel == NULL) {
        return;
    }
    const rb_rect r = widget->rect;
    const rb_rect all = panel->content;
    const rb_vec2 to = {
        scroll_to_show(r.x - all.x, r.width, panel->view.width, panel->scroll.x),
        scroll_to_show(r.y - all.y, r.height, panel->view.height, panel->scroll.y),
    };
    scroll_change(panel, to, response);
}

/* ============================================================================
 * Focus
 * ========================================================================== */

/*
 * The widget a press begun now would act on, NULL if none. The one the keys went
 * to may not be in this list, or not work any more: then the first that does, of
 * those that show if any.
 */
static const rb_ui_widget *ui_find_focused(const rb_ui *ui, const rb_ui_list *list) {
    RB_ASSERT(list->keys <= RB_UI_KEYS_ARROWS_AND_WASD); /* a list not zeroed */
    if (list->keys == RB_UI_KEYS_NONE || ui->mouse_leads) {
        /* The topmost one only: one covered by another is not what a press would reach. */
        const rb_ui_widget *under = ui->has_mouse ? rb_ui_list_at(list, ui->mouse) : NULL;
        rb_ui_axis          axis;
        if (under == NULL || under->disabled ||
            (under->kind == RB_UI_WIDGET_SCROLL && !scroll_bar_at(under, ui->mouse, &axis))) {
            return NULL;
        }
        return under;
    }
    const rb_ui_widget *first = NULL;
    const rb_ui_widget *first_shown = NULL;
    for (u32 i = 0; i < list->count; ++i) {
        const rb_ui_widget *widget = &list->items[i];
        if (widget->disabled || widget->kind == RB_UI_WIDGET_SCROLL) {
            continue;
        }
        if (ui->focused != 0 && rb_hash_string(widget->name) == ui->focused) {
            return widget;
        }
        rb_rect shown;
        if (first == NULL) {
            first = widget;
        }
        if (first_shown == NULL && list_shown_rect(list, widget, &shown)) {
            first_shown = widget;
        }
    }
    return first_shown != NULL ? first_shown : first;
}

/*
 * The keys act on `focused`. Shown in place of one that is here but disabled, it
 * takes that one's place: enabled again, the other must not draw the focus back.
 * One of another screen stays remembered, for the return there.
 */
static void ui_settle_focus(rb_ui *ui, const rb_ui_list *list, const rb_ui_widget *focused) {
    for (u32 i = 0; i < list->count; ++i) {
        if (rb_hash_string(list->items[i].name) == ui->focused) {
            ui->focused = rb_hash_string(focused->name);
            return;
        }
    }
}

/* From one interval to another along an axis: negative while they overlap. */
static f32 focus_gap(f32 from, f32 from_size, f32 to, f32 to_size) {
    return fmaxf(to - (from + from_size), from - (to + to_size));
}

/*
 * How far `to` is from `from` going `way`, a unit vector along an axis; below 0
 * when it is not that way. A widget lies on the side where it is farther: beside
 * a row there is no "below", yet what is aside and lower is always that way for
 * one of the two arrows.
 */
static f32 focus_distance(rb_rect from, rb_rect to, rb_vec2 way) {
    const f32 pixel = 1.0f; /* less than one is a sum's rounding, not a place */
    rb_vec2   offset = rb_vec2_sub(rb_rect_center(to), rb_rect_center(from));
    bool      across = way.x != 0.0f;
    f32       ahead = across ? offset.x * way.x : offset.y * way.y;
    f32       aside = fabsf(across ? offset.y : offset.x);
    if (ahead < pixel) {
        return -1.0f;
    }
    f32 gap_x = focus_gap(from.x, from.width, to.x, to.width);
    f32 gap_y = focus_gap(from.y, from.height, to.y, to.height);
    f32 along = across ? gap_x : gap_y;
    f32 beside = fmaxf(across ? gap_y : gap_x, 0.0f);
    if (along <= -pixel) {
        /* One over the other, as a cross in a corner of a button: by their middles. */
        return gap_x <= -pixel && gap_y <= -pixel && ahead >= aside ? 0.0f : -1.0f;
    }
    along = fmaxf(along, 0.0f);
    /* What is straight ahead comes before what is nearer but aside. */
    return along + pixel > beside ? along + 2.0f * beside : -1.0f;
}

/*
 * The nearest widget that works going `way`, NULL if none; as near, the one less
 * aside. Among those in the panel of `from`, where they are; or among all others,
 * where they show: what a panel hides lies under what is around it.
 */
static const rb_ui_widget *ui_find_nearest(const rb_ui_list *list, const rb_ui_widget *from,
                                           rb_vec2 way, bool in_panel) {
    rb_rect start = from->rect;
    if (!in_panel) {
        list_shown_rect(list, from, &start);
    }
    const rb_ui_widget *best = NULL;
    f32                 best_distance = 0.0f;
    f32                 best_aside = 0.0f;
    for (u32 i = 0; i < list->count; ++i) {
        const rb_ui_widget *widget = &list->items[i];
        const bool          same = from->panel != 0 && widget->panel == from->panel;
        rb_rect             rect;
        bool                shown = list_shown_rect(list, widget, &rect);
        if (widget == from || widget->disabled || widget->kind == RB_UI_WIDGET_SCROLL ||
            same != in_panel || (!shown && !in_panel)) {
            continue;
        }
        rect = in_panel ? widget->rect : rect;
        f32 distance = focus_distance(start, rect, way);
        if (distance < 0.0f) {
            continue;
        }
        rb_vec2 offset = rb_vec2_sub(rb_rect_center(rect), rb_rect_center(start));
        f32     aside = fabsf(way.x != 0.0f ? offset.y : offset.x);
        /* Under a pixel apart they are the same: the first in the list, at every window size. */
        if (best == NULL || distance < best_distance - 1.0f ||
            (distance < best_distance + 1.0f && aside < best_aside - 1.0f)) {
            best = widget;
            best_distance = distance;
            best_aside = aside;
        }
    }
    return best;
}

/* The widget an arrow goes to: all of a panel comes before what is out of it. */
static const rb_ui_widget *ui_find_beside(const rb_ui_list *list, const rb_ui_widget *from,
                                          rb_vec2 way) {
    const rb_ui_widget *next = from->panel != 0 ? ui_find_nearest(list, from, way, true) : NULL;
    return next != NULL ? next : ui_find_nearest(list, from, way, false);
}

/* ============================================================================
 * Behavior
 * ========================================================================== */

static void ui_mouse_at(rb_ui *ui, i32 x, i32 y) {
    rb_vec2 at = {(f32)x, (f32)y};
    /*
     * The first place is only where the mouse lay when the window opened: it is
     * no move, and does not take the focus from the keys.
     */
    if (ui->has_mouse && (at.x != ui->mouse.x || at.y != ui->mouse.y)) {
        ui->mouse_leads = true;
    }
    ui->mouse = at;
    ui->has_mouse = true;
}

static bool ui_is_held(const rb_ui *ui, const rb_ui_widget *widget) {
    return ui->held != 0 && ui->held == rb_hash_string(widget->name);
}

/* What is moved by dragging: a slider, or a panel by a bar. */
static bool ui_is_dragged(const rb_ui_widget *widget) {
    return widget->kind == RB_UI_WIDGET_SLIDER || widget->kind == RB_UI_WIDGET_SCROLL;
}

/* The slider or the panel being dragged, if the list still has it and it still works; or NULL. */
static const rb_ui_widget *ui_held_drag(const rb_ui *ui, const rb_ui_list *list) {
    for (u32 i = 0; i < list->count; ++i) {
        const rb_ui_widget *widget = &list->items[i];
        if (ui_is_dragged(widget) && ui_is_held(ui, widget)) {
            return widget->disabled ? NULL : widget;
        }
    }
    return NULL;
}

/* The mouse's place the way the held thumb goes. */
static f32 ui_mouse_along(const rb_ui *ui) {
    return ui->axis == RB_UI_AXIS_X ? ui->mouse.x : ui->mouse.y;
}

/* What a drag of `widget` moves; false when a panel has no such bar any more. */
static bool ui_drag_slider(const rb_ui *ui, const rb_ui_widget *widget, rb_ui_widget *out) {
    if (widget->kind == RB_UI_WIDGET_SCROLL) {
        return scroll_as_slider(widget, ui->axis, out);
    }
    *out = *widget;
    return true;
}

/* The thumb brought to the mouse: the response has what changes, if anything. */
static void ui_bring(rb_ui *ui, const rb_ui_widget *widget, rb_ui_response *response) {
    rb_ui_widget slider;
    ui->drag = ui_mouse_along(ui);
    if (!ui_drag_slider(ui, widget, &slider)) {
        return;
    }
    f32 value = slider_value_at(&slider, ui->drag - ui->grab);
    if (widget->kind == RB_UI_WIDGET_SCROLL) {
        rb_vec2 scroll = widget->scroll;
        *(ui->axis == RB_UI_AXIS_X ? &scroll.x : &scroll.y) = value;
        scroll_change(widget, scroll, response);
    } else if (value != slider.value) {
        response->changed = widget;
        response->value = value;
    }
}

/*
 * The held thumb follows the mouse, only if it moved along its way: a value
 * between two steps stays when its thumb is just clicked. Moved since the last
 * drag, not since the last event: another button's press may have told of the new
 * place.
 */
static void ui_drag(rb_ui *ui, const rb_ui_widget *widget, rb_ui_response *response) {
    if (ui_mouse_along(ui) != ui->drag) {
        ui_bring(ui, widget, response);
    }
}

/* The left button goes down on a slider, or on a panel's bar. */
static void ui_begin_drag(rb_ui *ui, const rb_ui_widget *widget, rb_ui_response *response) {
    rb_ui_widget slider;
    ui->axis = RB_UI_AXIS_X;
    if (widget->kind == RB_UI_WIDGET_SCROLL) {
        scroll_bar_at(widget, ui->mouse, &ui->axis);
    }
    ui->grab = 0.0f;
    ui->drag = ui_mouse_along(ui);
    if (!ui_drag_slider(ui, widget, &slider)) {
        return;
    }
    const rb_rect thumb = rb_ui_slider_thumb(&slider);
    if (ui->drag >= thumb.x && ui->drag <= thumb.x + thumb.width) {
        /* Taken off its middle, the thumb must not jump under the mouse. */
        ui->grab = ui->drag - slider_middle(&slider);
    } else {
        ui_bring(ui, widget, response);
    }
}

/* The wheel over a panel, or over what it holds. */
static rb_ui_response ui_wheel(rb_ui *ui, const rb_ui_list *list, rb_mouse_wheel wheel) {
    rb_ui_response response = {0};
    if (ui_held_drag(ui, list) != NULL) {
        /* As the mouse's moves: a drag goes on out of the panel, over the game. */
        response.taken = true;
        return response;
    }
    const rb_ui_widget *panel = ui->has_mouse ? rb_ui_list_at(list, ui->mouse) : NULL;
    if (panel != NULL && panel->kind != RB_UI_WIDGET_SCROLL) {
        panel = rb_ui_list_get_panel(list, panel);
    }
    if (panel == NULL) {
        return response;
    }
    response.taken = true;
    if (ui->mouse_taken || panel->disabled) {
        return response;
    }
    /* The focus is what comes under the mouse: the keys' may be going out of view. */
    ui->mouse_leads = true;
    rb_vec2 turned = {wheel.x, -wheel.y};
    if (scroll_limit(panel).y == 0.0f) {
        /* Most mice have the one wheel. */
        turned.x += turned.y;
    }
    scroll_change(panel, rb_vec2_add(panel->scroll, rb_vec2_scale(turned, panel->wheel_step)),
                  &response);
    return response;
}

/* What a key does in `list`: a way to go, or a press; false when it is the game's. */
static bool ui_read_key(const rb_ui_list *list, const rb_key_event *key, rb_vec2 *way,
                        bool *press) {
    *way = (rb_vec2){0.0f, 0.0f};
    *press = false;
    /* Alt+Enter and the like are shortcuts of the game's or of the system's. */
    const u32 shortcut = RB_KEY_MOD_CTRL | RB_KEY_MOD_ALT | RB_KEY_MOD_SUPER;
    if (list->keys == RB_UI_KEYS_NONE || (key->mods & shortcut) != 0) {
        return false;
    }
    rb_key arrow = key->key;
    if (list->keys == RB_UI_KEYS_ARROWS_AND_WASD) {
        arrow = arrow == RB_KEY_W   ? RB_KEY_UP
                : arrow == RB_KEY_A ? RB_KEY_LEFT
                : arrow == RB_KEY_S ? RB_KEY_DOWN
                : arrow == RB_KEY_D ? RB_KEY_RIGHT
                                    : arrow;
    }
    switch (arrow) {
    case RB_KEY_UP:
        way->y = -1.0f;
        return true;
    case RB_KEY_DOWN:
        way->y = 1.0f;
        return true;
    case RB_KEY_LEFT:
        way->x = -1.0f;
        return true;
    case RB_KEY_RIGHT:
        way->x = 1.0f;
        return true;
    case RB_KEY_ENTER:
    case RB_KEY_KP_ENTER:
    case RB_KEY_SPACE:
        *press = true;
        return true;
    default:
        return false;
    }
}

static rb_ui_response ui_key_pressed(rb_ui *ui, const rb_ui_list *list, const rb_key_event *key) {
    rb_ui_response response = {0};
    rb_vec2        way;
    bool           press;
    bool           mine = ui_read_key(list, key, &way, &press);
    if (ui->mouse_taken) {
        /* The mouse is in the middle of a press: one hand at a time. */
        response.taken = mine;
        return response;
    }
    /* Pressed when it was the game's (a farmer walking), a key held stays so. */
    if (key->repeat && key->key != ui->key) {
        return response;
    }
    const rb_ui_widget *focused = ui_find_focused(ui, list);
    if (focused != NULL && focused->kind == RB_UI_WIDGET_SCROLL) {
        focused = NULL; /* the mouse on a bar: nothing the keys go on from */
    }
    if (!key->repeat) {
        ui->key = RB_KEY_UNKNOWN;
        if (ui->mouse_leads) {
            /* The keys go on from where the mouse was. */
            ui->mouse_leads = false;
            ui->focused = focused != NULL ? rb_hash_string(focused->name) : 0;
        }
    }
    if (!mine || (press && focused == NULL)) {
        return response;
    }
    response.taken = true;
    ui->key = key->key;
    if (focused == NULL) {
        /* An arrow after the mouse was beside them all: it only shows where the keys are. */
        focused = ui_find_focused(ui, list);
        if (focused != NULL) {
            scroll_reveal(list, focused, &response);
        }
        return response;
    }
    ui_settle_focus(ui, list, focused);
    const bool slides = focused->kind == RB_UI_WIDGET_SLIDER && way.x != 0.0f;
    rb_rect    shown;
    if ((press || slides) && !list_shown_rect(list, focused, &shown)) {
        /* Nothing is done to what the player does not see. */
        scroll_reveal(list, focused, &response);
        return response;
    }
    if (press) {
        if (!key->repeat && focused->kind != RB_UI_WIDGET_SLIDER) {
            response.pressed = focused;
        }
        return response;
    }
    if (slides) {
        f32 value = slider_value_beside(focused, way.x > 0.0f);
        if (value != focused->value) {
            response.changed = focused;
            response.value = value;
        }
        return response;
    }
    const rb_ui_widget *next = ui_find_beside(list, focused, way);
    if (next != NULL) {
        ui->focused = rb_hash_string(next->name);
    }
    /* With nowhere to go, the one it is on may still be cut by the panel's edge. */
    scroll_reveal(list, next != NULL ? next : focused, &response);
    return response;
}

rb_ui_response rb_ui_handle_event(rb_ui *ui, const rb_ui_list *list, const rb_event *event) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(list != NULL);
    RB_ASSERT(event != NULL);
    RB_ASSERT(list_open_panel(list) == 0); /* a begin without its end */
    rb_ui_response response = {0};
    if (event->type == RB_EVENT_KEY_PRESSED) {
        return ui_key_pressed(ui, list, &event->key);
    }
    if (event->type == RB_EVENT_KEY_RELEASED) {
        /* Never taken: the game may be waiting for it since before the screen showed. */
        if (event->key.key == ui->key) {
            ui->key = RB_KEY_UNKNOWN;
        }
        return response;
    }
    if (event->type == RB_EVENT_MOUSE_MOVED) {
        ui_mouse_at(ui, event->move.x, event->move.y);
        const rb_ui_widget *dragged = ui_held_drag(ui, list);
        if (dragged != NULL) {
            response.taken = true;
            ui_drag(ui, dragged, &response);
        }
        return response;
    }
    if (event->type == RB_EVENT_MOUSE_WHEEL) {
        return ui_wheel(ui, list, event->wheel);
    }
    if (event->type != RB_EVENT_MOUSE_BUTTON_PRESSED &&
        event->type != RB_EVENT_MOUSE_BUTTON_RELEASED) {
        return response;
    }
    /* Where it happened, not where the mouse is now: it may have moved since. */
    ui_mouse_at(ui, event->button.x, event->button.y);
    ui->mouse_leads = true;
    if (event->button.button != RB_MOUSE_BUTTON_LEFT) {
        return response;
    }
    /* What a press acts on: not all that the mouse may be on, which still takes the event. */
    const rb_ui_widget *widget = ui_find_focused(ui, list);
    if (event->type == RB_EVENT_MOUSE_BUTTON_PRESSED) {
        ui->mouse_taken = rb_ui_list_at(list, ui->mouse) != NULL;
        ui->held = widget != NULL ? rb_hash_string(widget->name) : 0;
        response.taken = ui->mouse_taken;
        if (widget != NULL && ui_is_dragged(widget)) {
            ui_begin_drag(ui, widget, &response);
        }
    } else {
        response.taken = ui->mouse_taken;
        const rb_ui_widget *dragged = ui_held_drag(ui, list);
        if (event->button.canceled) {
            /* Not the player's: what the press had begun is not to be done. */
        } else if (dragged != NULL) {
            ui_drag(ui, dragged, &response);
        } else if (widget != NULL && ui_is_held(ui, widget)) {
            response.pressed = widget;
        }
        ui->mouse_taken = false;
        ui->held = 0;
    }
    return response;
}

void rb_ui_set_focus(rb_ui *ui, rb_string name) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(name.length > 0);
    ui->focused = rb_hash_string(name);
    ui->mouse_leads = false;
}

rb_ui_state rb_ui_get_state(const rb_ui *ui, const rb_ui_list *list, const rb_ui_widget *widget) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(list != NULL);
    RB_ASSERT(widget >= list->items && widget < list->items + list->count);
    if (widget->disabled) {
        return RB_UI_STATE_DISABLED;
    }
    if (ui_is_dragged(widget) && ui_is_held(ui, widget)) {
        return RB_UI_STATE_HELD;
    }
    if (ui_find_focused(ui, list) != widget) {
        return RB_UI_STATE_IDLE;
    }
    /* While one is held the others do not light up: the release will not press them. */
    if (ui->mouse_taken) {
        return ui_is_held(ui, widget) ? RB_UI_STATE_HELD : RB_UI_STATE_IDLE;
    }
    return RB_UI_STATE_FOCUSED;
}

void rb_ui_list_reply(const rb_ui *ui, const rb_ui_list *list, rb_command_reply *reply) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(list != NULL);
    rb_json_writer     *json = rb_command_reply_get_json(reply);
    const rb_ui_widget *focused = ui_find_focused(ui, list);
    /* As it is drawn: with the mouse's button down on one, the others do not light up. */
    bool lit = focused != NULL && rb_ui_get_state(ui, list, focused) == RB_UI_STATE_FOCUSED;
    rb_json_write_string(json, RB_STRING("focused"), lit ? focused->name : RB_STRING(""));
    rb_json_write_object_begin(json, RB_STRING("widgets"));
    for (u32 i = 0; i < list->count; ++i) {
        const rb_ui_widget *widget = &list->items[i];
        rb_rect             r = widget->rect;
        rb_json_write_object_begin(json, widget->name);
        rb_json_write_string(json, RB_STRING("label"),
                             widget->label.data != NULL ? widget->label : RB_STRING(""));
        rb_json_write_bool(json, RB_STRING("disabled"), widget->disabled);
        if (widget->kind == RB_UI_WIDGET_CHECK_BOX) {
            rb_json_write_bool(json, RB_STRING("checked"), widget->checked);
        } else if (widget->kind == RB_UI_WIDGET_SLIDER) {
            rb_json_write_f32(json, RB_STRING("value"), widget->value);
            rb_json_write_f32(json, RB_STRING("min"), widget->min);
            rb_json_write_f32(json, RB_STRING("max"), widget->max);
            rb_json_write_f32(json, RB_STRING("step"), widget->step);
            rb_json_write_f32(json, RB_STRING("thumb_width"), widget->thumb_width);
        } else if (widget->kind == RB_UI_WIDGET_SCROLL) {
            const rb_vec2 limit = scroll_limit(widget);
            rb_json_write_f32(json, RB_STRING("scroll_x"), widget->scroll.x);
            rb_json_write_f32(json, RB_STRING("scroll_y"), widget->scroll.y);
            rb_json_write_f32(json, RB_STRING("scroll_max_x"), limit.x);
            rb_json_write_f32(json, RB_STRING("scroll_max_y"), limit.y);
        }
        rb_rect             shown;
        const bool          shows = list_shown_rect(list, widget, &shown);
        const rb_ui_widget *panel = rb_ui_list_get_panel(list, widget);
        if (panel != NULL) {
            rb_json_write_string(json, RB_STRING("panel"), panel->name);
            rb_json_write_bool(json, RB_STRING("shown"), shows);
        }
        rb_json_write_f32(json, RB_STRING("x"), r.x);
        rb_json_write_f32(json, RB_STRING("y"), r.y);
        rb_json_write_f32(json, RB_STRING("width"), r.width);
        rb_json_write_f32(json, RB_STRING("height"), r.height);
        rb_vec2 center = rb_rect_center(shown);
        rb_json_write_f32(json, RB_STRING("center_x"), center.x);
        rb_json_write_f32(json, RB_STRING("center_y"), center.y);
        rb_json_write_object_end(json);
    }
    rb_json_write_object_end(json);
}
