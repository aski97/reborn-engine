/* Blink's input layer (ADR 0014, 0044). */
#include "blink_input.h"

#include <stdio.h>

#include <reborn/assert.h>
#include <reborn/text.h>

#define BLINK_HUD_DESIGN_HEIGHT 180.0f /* window pixels per step of scale (ADR 0031) */

/* The labelled buttons, in HUD units: their size, and from one top to the next. */
#define BLINK_BUTTON_WIDTH       80.0f
#define BLINK_BUTTON_HEIGHT      14.0f
#define BLINK_BUTTON_STEP        20.0f
#define BLINK_MENU_TOP           (-24.0f) /* the title's first button */
#define BLINK_GAME_OVER_MENU_TOP 52.0f

/* The shop's rows, HUD units from the center: the first item's middle, then one to the next. */
#define BLINK_SHOP_TOP (-34.0f)
#define BLINK_SHOP_ROW 24.0f

f32 blink_shop_row(blink_item item) {
    RB_ASSERT(item > BLINK_ITEM_NONE && item < BLINK_ITEM_COUNT);
    return BLINK_SHOP_TOP + BLINK_SHOP_ROW * (f32)(item - 1);
}

f32 blink_hud_unit(rb_vec2 window) {
    return rb_text_pixel_scale(window.y, BLINK_HUD_DESIGN_HEIGHT);
}

/* The shop's buttons, narrower, right of the items' names; HUD units from the center. */
#define BLINK_SHOP_BUTTON_WIDTH 56.0f
#define BLINK_SHOP_BUTTON_X     76.0f

/*
 * A labelled button, its middle `x` and its top `top` HUD units from the
 * window's center, `width` wide; blink.state names it by its label. Returns
 * it, for the fields a caller changes.
 */
static blink_button *add_button_at(blink_buttons *out, rb_vec2 center, f32 u, f32 x, f32 top,
                                   f32 width, const char *label, blink_action action) {
    RB_ASSERT(out->count < BLINK_MAX_BUTTONS);
    blink_button *button = &out->items[out->count++];
    *button = (blink_button){
        .rect = {center.x + (x - width * 0.5f) * u, center.y + top * u, width * u,
                 BLINK_BUTTON_HEIGHT * u},
        .key = label,
        .action = action,
    };
    snprintf(button->label, sizeof(button->label), "%s", label);
    return button;
}

/* A labelled button centered on x, its top `top` HUD units below the window's center. */
static void add_button(blink_buttons *out, rb_vec2 center, f32 u, f32 top, const char *label,
                       blink_action action) {
    add_button_at(out, center, u, 0.0f, top, BLINK_BUTTON_WIDTH, label, action);
}

/*
 * An item's button on its row: BUY and the price while for sale (dim when
 * locked or too dear: the rules would refuse it), ON or OFF once owned.
 * blink.state names it by the item.
 */
static void add_item_button(blink_buttons *out, const blink_state *state, rb_vec2 center, f32 u,
                            blink_item item) {
    f32               row = blink_shop_row(item);
    blink_item_status status = blink_item_status_of(state, item);
    u32               price = state->tuning.items[item].price;
    blink_button     *button = add_button_at(
        out, center, u, BLINK_SHOP_BUTTON_X, row - BLINK_BUTTON_HEIGHT * 0.5f,
        BLINK_SHOP_BUTTON_WIDTH, "", (blink_action){.type = BLINK_ACTION_SHOP, .item = item});
    button->key = blink_item_name(item);
    switch (status) {
    case BLINK_ITEM_ON:
    case BLINK_ITEM_OFF:
        snprintf(button->label, sizeof(button->label), "%s",
                 status == BLINK_ITEM_ON ? "ON" : "OFF");
        break;
    case BLINK_ITEM_FOR_SALE:
    case BLINK_ITEM_TOO_DEAR:
    case BLINK_ITEM_LOCKED:
        snprintf(button->label, sizeof(button->label), "BUY %u", price);
        button->dim = status != BLINK_ITEM_FOR_SALE;
        break;
    }
}

void blink_input_buttons(const blink_state *state, rb_vec2 window, blink_buttons *out) {
    RB_ASSERT(state != NULL && out != NULL);
    out->count = 0;
    const f32 u = blink_hud_unit(window);
    /* Whole pixels, as the view's anchors: the edges stay sharp. */
    const rb_vec2 center = {(f32)(u32)(window.x * 0.5f), (f32)(u32)(window.y * 0.5f)};
    if (state->phase == BLINK_PHASE_TITLE) {
        if (state->page == BLINK_PAGE_MENU) {
            add_button(out, center, u, BLINK_MENU_TOP, "PLAY",
                       (blink_action){.type = BLINK_ACTION_START});
            add_button(out, center, u, BLINK_MENU_TOP + BLINK_BUTTON_STEP, "SHOP",
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_SHOP});
            add_button(out, center, u, BLINK_MENU_TOP + 2.0f * BLINK_BUTTON_STEP, "LEGEND",
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_LEGEND});
            add_button(out, center, u, BLINK_MENU_TOP + 3.0f * BLINK_BUTTON_STEP, "CREDITS",
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_CREDITS});
        } else {
            if (state->page == BLINK_PAGE_SHOP) {
                for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
                    add_item_button(out, state, center, u, (blink_item)item);
                }
            }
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
            .key = "pause",
            .action = {.type = BLINK_ACTION_PAUSE},
        };
    } else if (blink_resumable(state)) {
        add_button(out, center, u, 4.0f, "RESUME", (blink_action){.type = BLINK_ACTION_RESUME});
    } else if (state->phase == BLINK_PHASE_GAME_OVER &&
               state->phase_time >= state->tuning.restart_delay) {
        /* With CLICK OR SPACE: before it, a click still meant for the last square stays harmless.
         */
        add_button(out, center, u, BLINK_GAME_OVER_MENU_TOP, "MENU",
                   (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_MENU});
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

/* A key's action: Space, Esc, S, L, C. */
static bool translate_key(rb_key key, const blink_state *state, blink_action *out) {
    switch (key) {
    case RB_KEY_SPACE:
        *out = (blink_action){.type = BLINK_ACTION_START};
        return true;
    case RB_KEY_ESCAPE:
        /* Back: from a title's page or the game over to the menu, else the pause's. */
        if ((state->phase == BLINK_PHASE_TITLE && state->page != BLINK_PAGE_MENU) ||
            state->phase == BLINK_PHASE_GAME_OVER) {
            *out = (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_MENU};
            return true;
        }
        *out = (blink_action){.type = blink_resumable(state) ? BLINK_ACTION_RESUME
                                                             : BLINK_ACTION_PAUSE};
        return true;
    case RB_KEY_S:
    case RB_KEY_L:
    case RB_KEY_C: {
        blink_page page = key == RB_KEY_S   ? BLINK_PAGE_SHOP
                          : key == RB_KEY_L ? BLINK_PAGE_LEGEND
                                            : BLINK_PAGE_CREDITS;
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
