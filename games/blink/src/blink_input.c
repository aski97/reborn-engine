/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Where Blink's buttons are in each state, and what keys and clicks ask for. */
#include "blink_input.h"

#include <reborn/core/assert.h>

#define BLINK_HUD_DESIGN_HEIGHT 180.0f /* window pixels per step of scale */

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

rb_ui_layout blink_hud_layout(rb_vec2 window) {
    return rb_ui_layout_make(window, BLINK_HUD_DESIGN_HEIGHT);
}

/* The shop's buttons, narrower, right of the items' names; HUD units from the center. */
#define BLINK_SHOP_BUTTON_WIDTH 56.0f
#define BLINK_SHOP_BUTTON_X     76.0f

/* A button in `rect`, standing for `action`; returns it, for the fields a caller changes. */
static rb_ui_widget *add_button_in(blink_buttons *out, rb_rect rect, rb_string name,
                                   blink_action action) {
    u32 index = out->list.count;
    out->actions[index] = action;
    return rb_ui_list_add(&out->list, &(rb_ui_widget){.rect = rect, .name = name, .action = index});
}

/*
 * A labelled button centered on x, its top `top` HUD units below the window's
 * center; blink.state names it by its label.
 */
static void add_button(blink_buttons *out, const rb_ui_layout *layout, f32 top, rb_string label,
                       blink_action action) {
    rb_rect rect =
        rb_ui_layout_rect(layout, RB_UI_ANCHOR_CENTER, 0.0f, top + BLINK_BUTTON_HEIGHT * 0.5f,
                          BLINK_BUTTON_WIDTH, BLINK_BUTTON_HEIGHT);
    add_button_in(out, rect, label, action)->label = label;
}

/*
 * An item's button on its row: BUY and the price while for sale (disabled when
 * locked or too dear: the rules would refuse it), ON or OFF once owned.
 * blink.state names it by the item.
 */
static void add_item_button(blink_buttons *out, const blink_state *state,
                            const rb_ui_layout *layout, blink_item item, rb_arena *frame) {
    blink_item_status status = blink_get_item_status(state, item);
    u32               price = state->tuning.items[item].price;
    rb_rect           rect =
        rb_ui_layout_rect(layout, RB_UI_ANCHOR_CENTER, BLINK_SHOP_BUTTON_X, blink_shop_row(item),
                          BLINK_SHOP_BUTTON_WIDTH, BLINK_BUTTON_HEIGHT);
    rb_ui_widget *button = add_button_in(out, rect, blink_item_name(item),
                                         (blink_action){.type = BLINK_ACTION_SHOP, .item = item});
    switch (status) {
    case BLINK_ITEM_STATUS_ON:
    case BLINK_ITEM_STATUS_OFF:
        button->label = status == BLINK_ITEM_STATUS_ON ? RB_STRING("ON") : RB_STRING("OFF");
        break;
    case BLINK_ITEM_STATUS_FOR_SALE:
    case BLINK_ITEM_STATUS_TOO_DEAR:
    case BLINK_ITEM_STATUS_LOCKED:
        button->label = rb_string_format(frame, "BUY %u", price);
        button->disabled = status != BLINK_ITEM_STATUS_FOR_SALE;
        break;
    }
}

void blink_input_buttons(const blink_state *state, rb_vec2 window, rb_arena *frame,
                         blink_buttons *out) {
    RB_ASSERT(state != NULL && frame != NULL && out != NULL);
    out->list.count = 0;
    const rb_ui_layout layout = blink_hud_layout(window);
    if (state->phase == BLINK_PHASE_TITLE) {
        if (state->page == BLINK_PAGE_MENU) {
            add_button(out, &layout, BLINK_MENU_TOP, RB_STRING("PLAY"),
                       (blink_action){.type = BLINK_ACTION_START});
            add_button(out, &layout, BLINK_MENU_TOP + BLINK_BUTTON_STEP, RB_STRING("SHOP"),
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_SHOP});
            add_button(out, &layout, BLINK_MENU_TOP + 2.0f * BLINK_BUTTON_STEP, RB_STRING("LEGEND"),
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_LEGEND});
            add_button(out, &layout, BLINK_MENU_TOP + 3.0f * BLINK_BUTTON_STEP,
                       RB_STRING("CREDITS"),
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_CREDITS});
        } else {
            if (state->page == BLINK_PAGE_SHOP) {
                for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
                    add_item_button(out, state, &layout, (blink_item)item, frame);
                }
            }
            add_button(out, &layout, 64.0f, RB_STRING("BACK"),
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_MENU});
        }
        return;
    }
    if (blink_is_pausable(state)) {
        add_button_in(out,
                      rb_ui_layout_rect(&layout, RB_UI_ANCHOR_TOP_RIGHT, BLINK_HUD_MARGIN,
                                        BLINK_HUD_MARGIN, BLINK_PAUSE_SIDE, BLINK_PAUSE_SIDE),
                      RB_STRING("pause"), (blink_action){.type = BLINK_ACTION_PAUSE});
    } else if (blink_is_resumable(state)) {
        add_button(out, &layout, 4.0f, RB_STRING("RESUME"),
                   (blink_action){.type = BLINK_ACTION_RESUME});
    } else if (blink_has_restart_delay_passed(state)) {
        /* Not before a click may restart: one still meant for the last square would press it. */
        add_button(out, &layout, BLINK_GAME_OVER_MENU_TOP, RB_STRING("MENU"),
                   (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_MENU});
    }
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
        *out = (blink_action){.type = blink_is_resumable(state) ? BLINK_ACTION_RESUME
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

bool blink_input_translate(rb_ui *ui, const rb_event *event, const blink_state *state,
                           const rb_camera2d *camera, rb_vec2 target, rb_arena *frame,
                           blink_action *out) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(event != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(camera != NULL);
    RB_ASSERT(out != NULL);
    blink_buttons buttons;
    blink_input_buttons(state, target, frame, &buttons);
    rb_ui_response response = rb_ui_handle_event(ui, &buttons.list, event);
    if (response.pressed != NULL) {
        *out = buttons.actions[response.pressed->action];
        return true;
    }
    if (response.taken) {
        return false;
    }
    switch (event->type) {
    case RB_EVENT_MOUSE_BUTTON_PRESSED:
        if (event->button.button != RB_MOUSE_BUTTON_LEFT) {
            return false;
        }
        *out = (blink_action){
            .type = BLINK_ACTION_CLICK,
            .point = rb_camera2d_screen_to_world(
                camera, target, (rb_vec2){(f32)event->button.x, (f32)event->button.y}),
        };
        return true;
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
