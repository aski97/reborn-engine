/* Blink's input layer (ADR 0014, 0044). */
#include "blink_input.h"

#include <reborn/assert.h>
#include <reborn/text.h>

#define BLINK_HUD_DESIGN_HEIGHT 180.0f /* window pixels per step of scale (ADR 0031) */

/* The labelled buttons, in HUD units: their size, and from one top to the next. */
#define BLINK_BUTTON_WIDTH  80.0f
#define BLINK_BUTTON_HEIGHT 14.0f
#define BLINK_BUTTON_STEP   20.0f

f32 blink_hud_unit(rb_vec2 window) {
    return rb_text_pixel_scale(window.y, BLINK_HUD_DESIGN_HEIGHT);
}

/* A labelled button centered on x, its top `top` HUD units below the window's center. */
static void add_button(blink_buttons *out, rb_vec2 center, f32 u, f32 top, const char *label,
                       blink_action action) {
    RB_ASSERT(out->count < BLINK_MAX_BUTTONS);
    out->items[out->count++] = (blink_button){
        .rect = {center.x - BLINK_BUTTON_WIDTH * 0.5f * u, center.y + top * u,
                 BLINK_BUTTON_WIDTH * u, BLINK_BUTTON_HEIGHT * u},
        .label = label,
        .action = action,
    };
}

void blink_input_buttons(const blink_state *state, rb_vec2 window, blink_buttons *out) {
    RB_ASSERT(state != NULL && out != NULL);
    out->count = 0;
    const f32 u = blink_hud_unit(window);
    /* Whole pixels, as the view's anchors: the edges stay sharp. */
    const rb_vec2 center = {(f32)(u32)(window.x * 0.5f), (f32)(u32)(window.y * 0.5f)};
    if (state->phase == BLINK_PHASE_TITLE) {
        if (state->page == BLINK_PAGE_MENU) {
            add_button(out, center, u, 6.0f, "PLAY", (blink_action){.type = BLINK_ACTION_START});
            add_button(out, center, u, 6.0f + BLINK_BUTTON_STEP, "LEGEND",
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_LEGEND});
            add_button(out, center, u, 6.0f + 2.0f * BLINK_BUTTON_STEP, "CREDITS",
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_CREDITS});
        } else {
            add_button(out, center, u, 64.0f, "BACK",
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_MENU});
        }
        return;
    }
    if (blink_pausable(state)) {
        f32 margin = BLINK_HUD_MARGIN * u;
        f32 side = BLINK_PAUSE_SIDE * u;
        out->items[out->count++] = (blink_button){
            .rect = {window.x - margin - side, margin, side, side},
            .label = NULL,
            .action = {.type = BLINK_ACTION_PAUSE},
        };
    } else if (blink_resumable(state)) {
        add_button(out, center, u, 4.0f, "RESUME", (blink_action){.type = BLINK_ACTION_RESUME});
    }
}

const blink_button *blink_button_at(const blink_buttons *buttons, rb_vec2 point) {
    RB_ASSERT(buttons != NULL);
    for (u32 i = 0; i < buttons->count; ++i) {
        rb_rect r = buttons->items[i].rect;
        if (point.x >= r.x && point.x <= r.x + r.width && point.y >= r.y &&
            point.y <= r.y + r.height) {
            return &buttons->items[i];
        }
    }
    return NULL;
}

/* A key's action: Space, Esc, L, C. */
static bool translate_key(rb_key key, const blink_state *state, blink_action *out) {
    switch (key) {
    case RB_KEY_SPACE:
        *out = (blink_action){.type = BLINK_ACTION_START};
        return true;
    case RB_KEY_ESCAPE:
        *out = (blink_action){.type = blink_resumable(state) ? BLINK_ACTION_RESUME
                                                             : BLINK_ACTION_PAUSE};
        return true;
    case RB_KEY_L:
    case RB_KEY_C: {
        blink_page page = key == RB_KEY_L ? BLINK_PAGE_LEGEND : BLINK_PAGE_CREDITS;
        *out = (blink_action){.type = BLINK_ACTION_PAGE,
                              .page = state->page == page ? BLINK_PAGE_MENU : page};
        return true;
    }
    default:
        return false;
    }
}

bool blink_input_translate(const rb_event *event, const blink_state *state,
                           const rb_camera2d *camera, rb_vec2 target, blink_action *out) {
    RB_ASSERT(event != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(camera != NULL);
    RB_ASSERT(out != NULL);
    switch (event->type) {
    case RB_EVENT_MOUSE_BUTTON_PRESSED: {
        if (event->button.button != RB_MOUSE_BUTTON_LEFT) {
            return false;
        }
        /* Where the press happened, not where the mouse is now: it may have moved since. */
        rb_vec2       at = {(f32)event->button.x, (f32)event->button.y};
        blink_buttons buttons;
        blink_input_buttons(state, target, &buttons);
        const blink_button *button = blink_button_at(&buttons, at);
        if (button != NULL) {
            *out = button->action;
            return true;
        }
        *out = (blink_action){
            .type = BLINK_ACTION_CLICK,
            .point = rb_camera2d_screen_to_world(camera, target, at),
        };
        return true;
    }
    case RB_EVENT_KEY_PRESSED:
        /* A held key repeats: only the first press counts. */
        if (event->key.repeat) {
            return false;
        }
        return translate_key(event->key.key, state, out);
    case RB_EVENT_WINDOW_FOCUS_LOST:
    case RB_EVENT_WINDOW_MINIMIZED:
        /* The player looked away: the rules pause a game under way, ignore it otherwise. */
        *out = (blink_action){.type = BLINK_ACTION_PAUSE};
        return true;
    default:
        return false;
    }
}
