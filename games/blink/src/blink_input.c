/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Where Blink's buttons are in each state, and what keys and clicks ask for. */
#include "blink_input.h"

#include <reborn/core/assert.h>

#define BLINK_HUD_DESIGN_HEIGHT 180.0f /* window pixels per step of scale */

/* The labelled buttons, in HUD units: their size, and what lies between two in a column. */
#define BLINK_BUTTON_WIDTH       80.0f
#define BLINK_BUTTON_HEIGHT      14.0f
#define BLINK_BUTTON_GAP         4.0f
#define BLINK_MENU_TOP           (-36.0f) /* the title's first button */
#define BLINK_MENU_BELOW         2.0f     /* more than the gap, before the lines under the menu */
#define BLINK_GAME_OVER_MENU_TOP 52.0f

/* The shop's rows, HUD units: their middle and the first one's top, from the center; their parts.
 */
#define BLINK_SHOP_X            (-4.0f)
#define BLINK_SHOP_TOP          (-46.0f)
#define BLINK_SHOP_WIDTH        216.0f
#define BLINK_SHOP_ROW          24.0f
#define BLINK_SHOP_ICON         16.0f
#define BLINK_SHOP_GAP          4.0f
#define BLINK_SHOP_BUTTON_WIDTH 56.0f

/* The settings' rows, HUD units: the first one's middle, from the center; their parts. */
#define BLINK_SETTINGS_TOP   (-24.0f)
#define BLINK_SETTINGS_ROW   24.0f
#define BLINK_SETTINGS_WIDTH 216.0f
#define BLINK_SETTINGS_LABEL 88.0f /* FULLSCREEN and a gap */
#define BLINK_SETTINGS_VALUE 24.0f /* three digits */
#define BLINK_SETTINGS_GAP   8.0f
#define BLINK_SETTINGS_BOX   40.0f /* the check box: room for ON or OFF */
#define BLINK_SETTINGS_THUMB 6.0f
#define BLINK_SETTINGS_STEP  5.0f /* percent */

rb_ui_layout blink_hud_layout(rb_vec2 window) {
    return rb_ui_layout_make(window, BLINK_HUD_DESIGN_HEIGHT);
}

/* `width` units wide, from `top` units below the window's center down to the design's bottom. */
static rb_rect column_from(const rb_ui_layout *layout, f32 x, f32 top, f32 width) {
    const f32 height = BLINK_HUD_DESIGN_HEIGHT * 0.5f - top;
    return rb_ui_layout_rect(layout, RB_UI_ANCHOR_CENTER, x, top + height * 0.5f, width, height);
}

blink_shop_row blink_shop_row_make(const rb_ui_layout *layout, blink_item item) {
    RB_ASSERT(layout != NULL);
    RB_ASSERT(item > BLINK_ITEM_NONE && item < BLINK_ITEM_COUNT);
    rb_rect items = column_from(layout, BLINK_SHOP_X, BLINK_SHOP_TOP, BLINK_SHOP_WIDTH);
    /* The rows above it first. */
    rb_ui_layout_cut(layout, &items, RB_UI_SIDE_TOP, BLINK_SHOP_ROW * (f32)(item - 1), 0.0f);
    rb_rect row = rb_ui_layout_cut(layout, &items, RB_UI_SIDE_TOP, BLINK_SHOP_ROW, 0.0f);
    rb_rect icon = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, BLINK_SHOP_ICON, BLINK_SHOP_GAP);
    rb_rect side =
        rb_ui_layout_cut(layout, &row, RB_UI_SIDE_RIGHT, BLINK_SHOP_BUTTON_WIDTH, BLINK_SHOP_GAP);
    /* The button in the middle of the row's height. */
    rb_ui_layout_cut(layout, &side, RB_UI_SIDE_TOP, (BLINK_SHOP_ROW - BLINK_BUTTON_HEIGHT) * 0.5f,
                     0.0f);
    rb_rect button = rb_ui_layout_cut(layout, &side, RB_UI_SIDE_TOP, BLINK_BUTTON_HEIGHT, 0.0f);
    rb_rect name = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_TOP, BLINK_SHOP_ROW * 0.5f, 0.0f);
    return (blink_shop_row){.icon = icon, .name = name, .use = row, .button = button};
}

blink_settings_row blink_settings_row_make(const rb_ui_layout *layout, blink_setting setting) {
    RB_ASSERT(layout != NULL);
    RB_ASSERT(setting < BLINK_SETTING_COUNT);
    rb_rect row = rb_ui_layout_rect(layout, RB_UI_ANCHOR_CENTER, 0.0f,
                                    BLINK_SETTINGS_TOP + BLINK_SETTINGS_ROW * (f32)setting,
                                    BLINK_SETTINGS_WIDTH, BLINK_BUTTON_HEIGHT);
    rb_rect label = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, BLINK_SETTINGS_LABEL, 0.0f);
    rb_rect value =
        rb_ui_layout_cut(layout, &row, RB_UI_SIDE_RIGHT, BLINK_SETTINGS_VALUE, BLINK_SETTINGS_GAP);
    if (setting == BLINK_SETTING_VSYNC || setting == BLINK_SETTING_FULLSCREEN) {
        row.width = BLINK_SETTINGS_BOX * layout->unit;
    }
    return (blink_settings_row){.label = label, .control = row, .value = value};
}

/* A button in `rect`, standing for `action`; returns it, for the fields a caller changes. */
static rb_ui_widget *add_button_in(blink_buttons *out, rb_rect rect, rb_string name,
                                   blink_action action) {
    u32 index = out->list.count;
    out->actions[index] = action;
    return rb_ui_list_add_button(&out->list, rect, name, index);
}

/* Where labelled buttons go, one under the other, from `top` units below the window's center. */
static rb_rect button_column(const rb_ui_layout *layout, f32 top) {
    return column_from(layout, 0.0f, top, BLINK_BUTTON_WIDTH);
}

/* A labelled button at the top of `column`, cut from it; blink.state names it by its label. */
static void add_button(blink_buttons *out, const rb_ui_layout *layout, rb_rect *column,
                       rb_string label, blink_action action) {
    rb_rect rect =
        rb_ui_layout_cut(layout, column, RB_UI_SIDE_TOP, BLINK_BUTTON_HEIGHT, BLINK_BUTTON_GAP);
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
    rb_rect           rect = blink_shop_row_make(layout, item).button;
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

/* A percentage's slider, its action the setting itself. */
static void add_slider(blink_buttons *out, const rb_ui_layout *layout, blink_setting setting,
                       rb_string name, u32 percent) {
    rb_ui_widget *slider =
        rb_ui_list_add_slider(&out->list, blink_settings_row_make(layout, setting).control, name,
                              (u32)setting, (f32)percent, 0.0f, 100.0f);
    slider->step = BLINK_SETTINGS_STEP;
    slider->thumb_width = BLINK_SETTINGS_THUMB * layout->unit;
}

/* What is on or off, its action the setting itself. */
static void add_check_box(blink_buttons *out, const rb_ui_layout *layout, blink_setting setting,
                          rb_string name, bool on) {
    rb_ui_list_add_check_box(&out->list, blink_settings_row_make(layout, setting).control, name,
                             (u32)setting, on)
        ->label = on ? RB_STRING("ON") : RB_STRING("OFF");
}

/* The settings' page: what each row changes. */
static void add_settings(blink_buttons *out, const rb_ui_layout *layout,
                         const blink_settings *settings) {
    add_slider(out, layout, BLINK_SETTING_VOLUME, RB_STRING("volume"), settings->volume);
    add_slider(out, layout, BLINK_SETTING_SHAKE, RB_STRING("shake"), settings->shake);
    add_check_box(out, layout, BLINK_SETTING_VSYNC, RB_STRING("vsync"), settings->vsync);
    add_check_box(out, layout, BLINK_SETTING_FULLSCREEN, RB_STRING("fullscreen"),
                  settings->fullscreen);
}

/* BACK, on every page: to the menu, or to the pause. */
static void add_back(blink_buttons *out, const rb_ui_layout *layout) {
    rb_rect column = button_column(layout, 64.0f);
    add_button(out, layout, &column, RB_STRING("BACK"),
               (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_MENU});
}

void blink_input_buttons(const blink_state *state, const blink_settings *settings, rb_vec2 window,
                         rb_arena *frame, blink_buttons *out) {
    RB_ASSERT(state != NULL && settings != NULL && frame != NULL && out != NULL);
    out->list.count = 0;
    out->list.keys = RB_UI_KEYS_NONE;
    out->below = (rb_rect){0};
    const rb_ui_layout layout = blink_hud_layout(window);
    rb_rect            column;
    if (blink_is_on_settings(state)) {
        out->list.keys = RB_UI_KEYS_ARROWS;
        add_settings(out, &layout, settings);
        add_back(out, &layout);
        return;
    }
    if (state->phase == BLINK_PHASE_TITLE) {
        out->list.keys = RB_UI_KEYS_ARROWS;
        if (state->page == BLINK_PAGE_MENU) {
            column = button_column(&layout, BLINK_MENU_TOP);
            add_button(out, &layout, &column, RB_STRING("PLAY"),
                       (blink_action){.type = BLINK_ACTION_START});
            add_button(out, &layout, &column, RB_STRING("SHOP"),
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_SHOP});
            add_button(out, &layout, &column, RB_STRING("LEGEND"),
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_LEGEND});
            add_button(out, &layout, &column, RB_STRING("SETTINGS"),
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_SETTINGS});
            add_button(out, &layout, &column, RB_STRING("CREDITS"),
                       (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_CREDITS});
            rb_ui_layout_cut(&layout, &column, RB_UI_SIDE_TOP, BLINK_MENU_BELOW, 0.0f);
            out->below = column;
        } else {
            if (state->page == BLINK_PAGE_SHOP) {
                for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
                    add_item_button(out, state, &layout, (blink_item)item, frame);
                }
            }
            add_back(out, &layout);
        }
        return;
    }
    if (blink_is_pausable(state)) {
        add_button_in(out,
                      rb_ui_layout_rect(&layout, RB_UI_ANCHOR_TOP_RIGHT, BLINK_HUD_MARGIN,
                                        BLINK_HUD_MARGIN, BLINK_PAUSE_SIDE, BLINK_PAUSE_SIDE),
                      RB_STRING("pause"), (blink_action){.type = BLINK_ACTION_PAUSE});
    } else if (blink_is_resumable(state)) {
        out->list.keys = RB_UI_KEYS_ARROWS;
        column = button_column(&layout, 4.0f);
        add_button(out, &layout, &column, RB_STRING("RESUME"),
                   (blink_action){.type = BLINK_ACTION_RESUME});
        add_button(out, &layout, &column, RB_STRING("SETTINGS"),
                   (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_SETTINGS});
    } else if (blink_has_restart_delay_passed(state)) {
        /* Not before a click may restart: one still meant for the last square would press it. */
        column = button_column(&layout, BLINK_GAME_OVER_MENU_TOP);
        add_button(out, &layout, &column, RB_STRING("MENU"),
                   (blink_action){.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_MENU});
    }
}

/* A key's action: Space, Esc, S, L, C. */
static bool translate_key(rb_key key, const blink_state *state, blink_action *out) {
    switch (key) {
    case RB_KEY_SPACE:
        /* In the shop the same key buys: it must not play when the focus is on nothing. */
        if (state->phase == BLINK_PHASE_TITLE && state->page != BLINK_PAGE_MENU) {
            return false;
        }
        *out = (blink_action){.type = BLINK_ACTION_START};
        return true;
    case RB_KEY_ESCAPE:
        /* Back: from a page or the game over to the menu or the pause, else the pause's. */
        if (blink_is_on_settings(state) ||
            (state->phase == BLINK_PHASE_TITLE && state->page != BLINK_PAGE_MENU) ||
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

/* Whether the response was a setting's, which it changes; the other widgets are buttons. */
static bool change_setting(const rb_ui_response *response, blink_settings *settings) {
    if (response->changed != NULL) {
        /* Whole already: the sliders go by whole steps. */
        u32 percent = (u32)response->value;
        if (response->changed->action == BLINK_SETTING_VOLUME) {
            settings->volume = percent;
        } else {
            settings->shake = percent;
        }
        return true;
    }
    if (response->pressed != NULL && response->pressed->kind == RB_UI_WIDGET_CHECK_BOX) {
        if (response->pressed->action == BLINK_SETTING_VSYNC) {
            settings->vsync = !settings->vsync;
        } else {
            settings->fullscreen = !settings->fullscreen;
        }
        return true;
    }
    return false;
}

bool blink_input_translate(rb_ui *ui, const rb_event *event, const blink_state *state,
                           blink_settings *settings, const rb_camera2d *camera, rb_vec2 target,
                           rb_arena *frame, blink_action *out) {
    RB_ASSERT(ui != NULL);
    RB_ASSERT(event != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(settings != NULL);
    RB_ASSERT(camera != NULL);
    RB_ASSERT(out != NULL);
    blink_buttons buttons;
    blink_input_buttons(state, settings, target, frame, &buttons);
    rb_ui_response response = rb_ui_handle_event(ui, &buttons.list, event);
    if (change_setting(&response, settings)) {
        return false;
    }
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
        if (event->key.key == RB_KEY_F11) {
            /* Anywhere in the game, the same setting as on its page. */
            settings->fullscreen = !settings->fullscreen;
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
