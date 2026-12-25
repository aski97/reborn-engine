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
    return (rb_rect){
        .x = left    ? x * u
             : right ? layout->window.x - (x + width) * u
                     : layout->center.x + (x - width * 0.5f) * u,
        .y = top      ? y * u
             : bottom ? layout->window.y - (y + height) * u
                      : layout->center.y + (y - height * 0.5f) * u,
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

rb_ui_widget *rb_ui_list_add(rb_ui_list *list, const rb_ui_widget *widget) {
    RB_ASSERT(list != NULL);
    RB_ASSERT(widget != NULL);
    /* Nameless or twice the same, an agent could not ask for it. */
    RB_ASSERT(widget->name.length > 0 && rb_ui_list_find(list, widget->name) == NULL);
    RB_ASSERT(list->count < RB_UI_MAX_WIDGETS);
    rb_ui_widget *added = &list->items[list->count++];
    *added = *widget;
    return added;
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
        if (rb_rect_contains(list->items[i - 1].rect, point)) {
            return &list->items[i - 1];
        }
    }
    return NULL;
}

/* ============================================================================
 * Behavior
 * ========================================================================== */

static void ui_mouse_at(rb_ui *ui, i32 x, i32 y) {
    ui->mouse = (rb_vec2){(f32)x, (f32)y};
    ui->has_mouse = true;
}

static bool ui_is_held(const rb_ui *ui, const rb_ui_widget *widget) {
    return ui->held != 0 && ui->held == rb_hash_string(widget->name);
}

rb_ui_response rb_ui_handle_event(rb_ui *ui, const rb_ui_list *list, const rb_event *event) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(list != NULL);
    RB_ASSERT(event != NULL);
    rb_ui_response response = {0};
    if (event->type == RB_EVENT_MOUSE_MOVED) {
        ui_mouse_at(ui, event->move.x, event->move.y);
        return response;
    }
    if (event->type != RB_EVENT_MOUSE_BUTTON_PRESSED &&
        event->type != RB_EVENT_MOUSE_BUTTON_RELEASED) {
        return response;
    }
    /* Where it happened, not where the mouse is now: it may have moved since. */
    ui_mouse_at(ui, event->button.x, event->button.y);
    if (event->button.button != RB_MOUSE_BUTTON_LEFT) {
        return response;
    }
    const rb_ui_widget *widget = rb_ui_list_at(list, ui->mouse);
    bool                enabled = widget != NULL && !widget->disabled;
    if (event->type == RB_EVENT_MOUSE_BUTTON_PRESSED) {
        ui->mouse_taken = widget != NULL;
        ui->held = enabled ? rb_hash_string(widget->name) : 0;
        response.taken = ui->mouse_taken;
    } else {
        response.taken = ui->mouse_taken;
        if (enabled && ui_is_held(ui, widget) && !event->button.canceled) {
            response.pressed = widget;
        }
        ui->mouse_taken = false;
        ui->held = 0;
    }
    return response;
}

rb_ui_state rb_ui_get_state(const rb_ui *ui, const rb_ui_list *list, const rb_ui_widget *widget) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(list != NULL);
    RB_ASSERT(widget >= list->items && widget < list->items + list->count);
    if (widget->disabled) {
        return RB_UI_STATE_DISABLED;
    }
    /* The topmost one only: one covered by another is not what a press would reach. */
    if (!ui->has_mouse || rb_ui_list_at(list, ui->mouse) != widget) {
        return RB_UI_STATE_IDLE;
    }
    /* While one is held the others do not light up: the release will not press them. */
    if (ui->mouse_taken) {
        return ui_is_held(ui, widget) ? RB_UI_STATE_HELD : RB_UI_STATE_IDLE;
    }
    return RB_UI_STATE_HOVERED;
}

void rb_ui_list_reply(const rb_ui_list *list, rb_command_reply *reply) {
    RB_ASSERT(list != NULL);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_object_begin(json, RB_STRING("widgets"));
    for (u32 i = 0; i < list->count; ++i) {
        const rb_ui_widget *widget = &list->items[i];
        rb_rect             r = widget->rect;
        rb_json_write_object_begin(json, widget->name);
        rb_json_write_string(json, RB_STRING("label"),
                             widget->label.data != NULL ? widget->label : RB_STRING(""));
        rb_json_write_bool(json, RB_STRING("disabled"), widget->disabled);
        rb_json_write_f32(json, RB_STRING("x"), r.x);
        rb_json_write_f32(json, RB_STRING("y"), r.y);
        rb_json_write_f32(json, RB_STRING("width"), r.width);
        rb_json_write_f32(json, RB_STRING("height"), r.height);
        rb_vec2 center = rb_rect_center(r);
        rb_json_write_f32(json, RB_STRING("center_x"), center.x);
        rb_json_write_f32(json, RB_STRING("center_y"), center.y);
        rb_json_write_object_end(json);
    }
    rb_json_write_object_end(json);
}
