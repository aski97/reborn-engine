/* The interface's layout, widgets and behavior (ADR 0052): nothing here draws. */
#include <reborn/ui.h>

#include <string.h>

#include <reborn/assert.h>
#include <reborn/text.h>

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

rb_rect rb_ui_rect(const rb_ui_layout *layout, rb_ui_anchor anchor, f32 x, f32 y, f32 width,
                   f32 height) {
    RB_ASSERT(layout != NULL);
    f32     u = layout->unit;
    rb_rect rect = {0.0f, 0.0f, width * u, height * u};
    switch (anchor) {
    case RB_UI_CENTER:
        rect.x = layout->center.x + (x - width * 0.5f) * u;
        rect.y = layout->center.y + (y - height * 0.5f) * u;
        break;
    case RB_UI_TOP_RIGHT:
        rect.x = layout->window.x - (x + width) * u;
        rect.y = y * u;
        break;
    }
    return rect;
}

/* ============================================================================
 * Widgets
 * ========================================================================== */

rb_ui_widget *rb_ui_add(rb_ui_list *list, const rb_ui_widget *widget) {
    RB_ASSERT(list != NULL);
    RB_ASSERT(widget != NULL);
    /* Nameless or twice the same, an agent could not ask for it. */
    RB_ASSERT(widget->name != NULL && rb_ui_find(list, widget->name) == NULL);
    RB_ASSERT(list->count < RB_UI_MAX_WIDGETS);
    rb_ui_widget *added = &list->items[list->count++];
    *added = *widget;
    return added;
}

const rb_ui_widget *rb_ui_find(const rb_ui_list *list, const char *name) {
    RB_ASSERT(list != NULL);
    RB_ASSERT(name != NULL);
    for (u32 i = 0; i < list->count; ++i) {
        if (strcmp(list->items[i].name, name) == 0) {
            return &list->items[i];
        }
    }
    return NULL;
}

const rb_ui_widget *rb_ui_at(const rb_ui_list *list, rb_vec2 point) {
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

rb_ui_response rb_ui_event(rb_ui *ui, const rb_ui_list *list, const rb_event *event) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(list != NULL);
    RB_ASSERT(event != NULL);
    rb_ui_response response = {0};
    if (event->type == RB_EVENT_MOUSE_MOVED) {
        ui->mouse = (rb_vec2){(f32)event->move.x, (f32)event->move.y};
        ui->has_mouse = true;
    } else if (event->type == RB_EVENT_MOUSE_BUTTON_PRESSED) {
        /* Where the press happened, not where the mouse is now: it may have moved since. */
        ui->mouse = (rb_vec2){(f32)event->button.x, (f32)event->button.y};
        ui->has_mouse = true;
        if (event->button.button == RB_MOUSE_BUTTON_LEFT) {
            const rb_ui_widget *widget = rb_ui_at(list, ui->mouse);
            response.taken = widget != NULL;
            response.pressed = widget != NULL && !widget->disabled ? widget : NULL;
        }
    }
    return response;
}

rb_ui_state rb_ui_state_of(const rb_ui *ui, const rb_ui_list *list, const rb_ui_widget *widget) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(list != NULL);
    RB_ASSERT(widget >= list->items && widget < list->items + list->count);
    if (widget->disabled) {
        return RB_UI_DISABLED;
    }
    /* The topmost one only: one covered by another is not what a press would reach. */
    return ui->has_mouse && rb_ui_at(list, ui->mouse) == widget ? RB_UI_HOVERED : RB_UI_IDLE;
}

void rb_ui_reply(const rb_ui_list *list, rb_command_reply *reply) {
    RB_ASSERT(list != NULL);
    rb_command_reply_begin_object(reply, "widgets");
    for (u32 i = 0; i < list->count; ++i) {
        const rb_ui_widget *widget = &list->items[i];
        rb_rect             r = widget->rect;
        rb_command_reply_begin_object(reply, widget->name);
        rb_command_reply_str(reply, "label", widget->label);
        rb_command_reply_bool(reply, "disabled", widget->disabled);
        rb_command_reply_f32(reply, "x", r.x);
        rb_command_reply_f32(reply, "y", r.y);
        rb_command_reply_f32(reply, "width", r.width);
        rb_command_reply_f32(reply, "height", r.height);
        rb_vec2 center = rb_rect_center(r);
        rb_command_reply_f32(reply, "center_x", center.x);
        rb_command_reply_f32(reply, "center_y", center.y);
        rb_command_reply_end_object(reply);
    }
    rb_command_reply_end_object(reply);
}
