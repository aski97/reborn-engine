/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Where Orbit's buttons are in each state, what keys and clicks ask for, what turns the arc. */
#include "orbit_input.h"

#include <reborn/core/assert.h>

/* ============================================================================
 * Buttons
 * ========================================================================== */

#define ORBIT_HUD_DESIGN_HEIGHT 180.0f /* window pixels per step of scale */

/*
 * The labelled buttons, in HUD units: their size, what lies between two in a
 * column, and the columns' tops from the window's center.
 */
#define ORBIT_BUTTON_WIDTH  80.0f
#define ORBIT_BUTTON_HEIGHT 12.0f
#define ORBIT_BUTTON_GAP    3.0f
#define ORBIT_MENU_TOP   (-6.0f) /* the title's first: the record under the last fits in the ring */
#define ORBIT_BACK_TOP   64.0f
#define ORBIT_RESUME_TOP 8.0f /* clear of a ball waiting at the center */
#define ORBIT_OVER_TOP   44.0f

/* The settings' rows, HUD units: the first one's middle, from the center; their parts. */
#define ORBIT_SETTINGS_TOP   (-24.0f)
#define ORBIT_SETTINGS_ROW   24.0f
#define ORBIT_SETTINGS_WIDTH 216.0f
#define ORBIT_SETTINGS_LABEL 88.0f /* FULLSCREEN and a gap */
#define ORBIT_SETTINGS_VALUE 24.0f /* three digits */
#define ORBIT_SETTINGS_GAP   8.0f
#define ORBIT_SETTINGS_BOX   40.0f               /* the check box: room for ON or OFF */
#define ORBIT_SETTINGS_THUMB ORBIT_BUTTON_HEIGHT /* a disc */
#define ORBIT_SETTINGS_STEP  5.0f                /* percent */

rb_ui_layout orbit_hud_layout(rb_vec2 window) {
    return rb_ui_layout_make(window, ORBIT_HUD_DESIGN_HEIGHT);
}

orbit_settings_row orbit_settings_row_make(const rb_ui_layout *layout, orbit_setting setting) {
    RB_ASSERT(layout != NULL);
    RB_ASSERT(setting < ORBIT_SETTING_COUNT);
    rb_rect row = rb_ui_layout_rect(layout, RB_UI_ANCHOR_CENTER, 0.0f,
                                    ORBIT_SETTINGS_TOP + ORBIT_SETTINGS_ROW * (f32)setting,
                                    ORBIT_SETTINGS_WIDTH, ORBIT_BUTTON_HEIGHT);
    rb_rect label = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, ORBIT_SETTINGS_LABEL, 0.0f);
    rb_rect value =
        rb_ui_layout_cut(layout, &row, RB_UI_SIDE_RIGHT, ORBIT_SETTINGS_VALUE, ORBIT_SETTINGS_GAP);
    if (setting == ORBIT_SETTING_VSYNC || setting == ORBIT_SETTING_FULLSCREEN) {
        row.width = ORBIT_SETTINGS_BOX * layout->unit;
    }
    return (orbit_settings_row){.label = label, .control = row, .value = value};
}

/* A button in `rect`, standing for `action`; orbit.state names it by `name`. */
static rb_ui_widget *add_button_in(orbit_buttons *out, rb_rect rect, rb_string name,
                                   orbit_action action) {
    u32 index = out->list.count;
    out->actions[index] = action;
    return rb_ui_list_add_button(&out->list, rect, name, index);
}

/*
 * Where labelled buttons go, one under the other: from `top` HUD units below
 * the window's center down to the design's bottom.
 */
static rb_rect button_column(const rb_ui_layout *layout, f32 top) {
    const f32 height = ORBIT_HUD_DESIGN_HEIGHT * 0.5f - top;
    return rb_ui_layout_rect(layout, RB_UI_ANCHOR_CENTER, 0.0f, top + height * 0.5f,
                             ORBIT_BUTTON_WIDTH, height);
}

/* A labelled button at the top of `column`, cut from it. */
static void add_button(orbit_buttons *out, const rb_ui_layout *layout, rb_rect *column,
                       rb_string label, orbit_action action) {
    rb_rect rect =
        rb_ui_layout_cut(layout, column, RB_UI_SIDE_TOP, ORBIT_BUTTON_HEIGHT, ORBIT_BUTTON_GAP);
    add_button_in(out, rect, label, action)->label = label;
}

static orbit_action page_action(orbit_page page) {
    return (orbit_action){.type = ORBIT_ACTION_PAGE, .page = page};
}

/* A percentage's slider, its action the setting itself. */
static void add_slider(orbit_buttons *out, const rb_ui_layout *layout, orbit_setting setting,
                       rb_string name, u32 percent) {
    rb_ui_widget *slider =
        rb_ui_list_add_slider(&out->list, orbit_settings_row_make(layout, setting).control, name,
                              (u32)setting, (f32)percent, 0.0f, 100.0f);
    slider->step = ORBIT_SETTINGS_STEP;
    slider->thumb_width = ORBIT_SETTINGS_THUMB * layout->unit;
}

/* What is on or off, its action the setting itself. */
static void add_check_box(orbit_buttons *out, const rb_ui_layout *layout, orbit_setting setting,
                          rb_string name, bool on) {
    rb_ui_list_add_check_box(&out->list, orbit_settings_row_make(layout, setting).control, name,
                             (u32)setting, on)
        ->label = on ? RB_STRING("ON") : RB_STRING("OFF");
}

/* The settings' page: what each row changes. */
static void add_settings(orbit_buttons *out, const rb_ui_layout *layout,
                         const orbit_settings *settings) {
    add_slider(out, layout, ORBIT_SETTING_VOLUME, RB_STRING("volume"), settings->volume);
    add_slider(out, layout, ORBIT_SETTING_SHAKE, RB_STRING("shake"), settings->shake);
    add_check_box(out, layout, ORBIT_SETTING_VSYNC, RB_STRING("vsync"), settings->vsync);
    add_check_box(out, layout, ORBIT_SETTING_FULLSCREEN, RB_STRING("fullscreen"),
                  settings->fullscreen);
}

/*
 * The pause and RESUME each do one thing, unlike the keys: two presses within a
 * step are both read against this state, and a toggle would undo itself.
 */
void orbit_input_buttons(const orbit_state *state, const orbit_settings *settings, rb_vec2 window,
                         orbit_buttons *out) {
    RB_ASSERT(state != NULL && settings != NULL && out != NULL);
    out->list.count = 0;
    out->list.keys = RB_UI_KEYS_NONE;
    out->below = (rb_rect){0};
    const rb_ui_layout layout = orbit_hud_layout(window);
    rb_rect            column;
    if (state->phase == ORBIT_PHASE_TITLE || orbit_is_resumable(state)) {
        out->list.keys = RB_UI_KEYS_ARROWS;
    }
    if (state->phase == ORBIT_PHASE_TITLE && state->page == ORBIT_PAGE_MENU) {
        column = button_column(&layout, ORBIT_MENU_TOP);
        add_button(out, &layout, &column, RB_STRING("PLAY"),
                   (orbit_action){.type = ORBIT_ACTION_START});
        add_button(out, &layout, &column, RB_STRING("LEGEND"), page_action(ORBIT_PAGE_LEGEND));
        add_button(out, &layout, &column, RB_STRING("SETTINGS"), page_action(ORBIT_PAGE_SETTINGS));
        add_button(out, &layout, &column, RB_STRING("CREDITS"), page_action(ORBIT_PAGE_CREDITS));
        out->below = column;
    } else if (state->phase == ORBIT_PHASE_TITLE || orbit_is_on_settings(state)) {
        if (orbit_is_on_settings(state)) {
            add_settings(out, &layout, settings);
        }
        column = button_column(&layout, ORBIT_BACK_TOP);
        add_button(out, &layout, &column, RB_STRING("BACK"), page_action(ORBIT_PAGE_MENU));
    } else if (orbit_is_resumable(state)) {
        column = button_column(&layout, ORBIT_RESUME_TOP);
        add_button(out, &layout, &column, RB_STRING("RESUME"),
                   (orbit_action){.type = ORBIT_ACTION_RESUME});
        add_button(out, &layout, &column, RB_STRING("SETTINGS"), page_action(ORBIT_PAGE_SETTINGS));
    } else if (orbit_is_in_game(state)) {
        add_button_in(out,
                      rb_ui_layout_rect(&layout, RB_UI_ANCHOR_TOP_RIGHT, ORBIT_HUD_MARGIN,
                                        ORBIT_HUD_MARGIN, ORBIT_PAUSE_SIDE, ORBIT_PAUSE_SIDE),
                      RB_STRING("pause"), (orbit_action){.type = ORBIT_ACTION_PAUSE});
    } else if (orbit_has_restart_delay_passed(state)) {
        /* Not before a click may restart: one still meant for the game would press it. */
        column = button_column(&layout, ORBIT_OVER_TOP);
        add_button(out, &layout, &column, RB_STRING("MENU"), page_action(ORBIT_PAGE_MENU));
    }
}

/* ============================================================================
 * Events
 * ========================================================================== */

/* A turn key's bit in `left` or `right`, 0 for any other key. */
static u32 orbit_left_bit(rb_key key) {
    return key == RB_KEY_LEFT ? 1u : key == RB_KEY_A ? 2u : 0u;
}

static u32 orbit_right_bit(rb_key key) {
    return key == RB_KEY_RIGHT ? 1u : key == RB_KEY_D ? 2u : 0u;
}

static void orbit_aim_at(orbit_input *input, i32 x, i32 y) {
    input->mouse = (rb_vec2){(f32)x, (f32)y};
    input->aiming = true;
}

/*
 * Held keys as bits, set by presses and cleared by releases: the platform
 * releases every held key before it reports a lost focus, so none stays
 * stuck. Two keys on one side are two bits: letting go of one keeps turning.
 */
static void orbit_key(orbit_input *input, rb_key key, bool down) {
    u32 left = orbit_left_bit(key);
    u32 right = orbit_right_bit(key);
    if (down) {
        input->left |= left;
        input->right |= right;
        if (left != 0 || right != 0) {
            input->aiming = false;
        }
    } else {
        input->left &= ~left;
        input->right &= ~right;
    }
}

static bool orbit_key_action(rb_key key, const orbit_state *state, orbit_action *out) {
    switch (key) {
    case RB_KEY_SPACE:
    case RB_KEY_ENTER:
        /* The same keys press the pages' widgets: no game starts when the focus is on nothing. */
        if (state->phase == ORBIT_PHASE_TITLE && state->page != ORBIT_PAGE_MENU) {
            return false;
        }
        *out = (orbit_action){.type = ORBIT_ACTION_START};
        return true;
    case RB_KEY_L:
    case RB_KEY_C: {
        orbit_page page = key == RB_KEY_L ? ORBIT_PAGE_LEGEND : ORBIT_PAGE_CREDITS;
        *out = page_action(state->page == page ? ORBIT_PAGE_MENU : page);
        return state->phase == ORBIT_PHASE_TITLE;
    }
    case RB_KEY_ESCAPE:
        /* Back: from a page or the game over to the menu or the pause, else the pause's. */
        if (!orbit_is_in_game(state) || orbit_is_on_settings(state)) {
            *out = page_action(ORBIT_PAGE_MENU);
            return true;
        }
        *out = (orbit_action){.type = ORBIT_ACTION_TOGGLE_PAUSE};
        return true;
    case RB_KEY_P:
        *out = (orbit_action){.type = ORBIT_ACTION_TOGGLE_PAUSE};
        return true;
    default:
        return false;
    }
}

/* Whether the response was a setting's, which it changes; the other widgets are buttons. */
static bool change_setting(const rb_ui_response *response, orbit_settings *settings) {
    if (response->changed != NULL) {
        /* Whole already: the sliders go by whole steps. */
        u32 percent = (u32)response->value;
        if (response->changed->action == ORBIT_SETTING_VOLUME) {
            settings->volume = percent;
        } else {
            settings->shake = percent;
        }
        return true;
    }
    if (response->pressed != NULL && response->pressed->kind == RB_UI_WIDGET_CHECK_BOX) {
        if (response->pressed->action == ORBIT_SETTING_VSYNC) {
            settings->vsync = !settings->vsync;
        } else {
            settings->fullscreen = !settings->fullscreen;
        }
        return true;
    }
    return false;
}

bool orbit_input_event(orbit_input *input, const rb_event *event, const orbit_state *state,
                       orbit_settings *settings, rb_vec2 target, orbit_action *out) {
    RB_ASSERT(input != NULL);
    RB_ASSERT(event != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(settings != NULL);
    RB_ASSERT(out != NULL);
    orbit_buttons buttons;
    orbit_input_buttons(state, settings, target, &buttons);
    rb_ui_response response = rb_ui_handle_event(&input->ui, &buttons.list, event);
    if (event->type == RB_EVENT_KEY_PRESSED && !event->key.repeat) {
        /* Held even when it moved the focus: down in the pause, it turns once the game goes on. */
        orbit_key(input, event->key.key, true);
    }
    if (change_setting(&response, settings)) {
        return false;
    }
    if (response.taken) {
        /* The mouse's press was the button's, not a direction to aim at. */
        if (response.pressed != NULL) {
            *out = buttons.actions[response.pressed->action];
        }
        return response.pressed != NULL;
    }
    switch (event->type) {
    case RB_EVENT_KEY_PRESSED:
        /* A held key repeats: it is held already, and only the first press is an action. */
        if (event->key.repeat) {
            return false;
        }
        if (event->key.key == RB_KEY_F11) {
            /* Anywhere in the game, the same setting as on its page. */
            settings->fullscreen = !settings->fullscreen;
            return false;
        }
        return orbit_key_action(event->key.key, state, out);
    case RB_EVENT_KEY_RELEASED:
        orbit_key(input, event->key.key, false);
        return false;
    case RB_EVENT_MOUSE_MOVED:
        orbit_aim_at(input, event->move.x, event->move.y);
        return false;
    case RB_EVENT_MOUSE_BUTTON_PRESSED:
        orbit_aim_at(input, event->button.x, event->button.y);
        if (event->button.button != RB_MOUSE_BUTTON_LEFT) {
            return false;
        }
        *out = (orbit_action){.type = ORBIT_ACTION_CLICK};
        return true;
    case RB_EVENT_WINDOW_FOCUS_LOST:
    case RB_EVENT_WINDOW_MINIMIZED:
        /* The player looked away: the game waits, and only the player resumes it. */
        *out = (orbit_action){.type = ORBIT_ACTION_PAUSE};
        return true;
    default:
        return false;
    }
}

orbit_controls orbit_input_controls(const orbit_input *input, const rb_camera2d *camera,
                                    rb_vec2 target, rb_vec2 center) {
    RB_ASSERT(input != NULL);
    RB_ASSERT(camera != NULL);
    if (input->aiming) {
        rb_vec2 mouse = rb_camera2d_screen_to_world(camera, target, input->mouse);
        rb_vec2 offset = rb_vec2_sub(mouse, center);
        /* Near the center the angle jumps with every pixel: the arc holds still there. */
        if (rb_vec2_length(offset) < ORBIT_AIM_DEAD_ZONE) {
            return (orbit_controls){0};
        }
        return (orbit_controls){.aiming = true, .aim = rb_vec2_angle(offset)};
    }
    f32 turn = (input->right != 0 ? 1.0f : 0.0f) - (input->left != 0 ? 1.0f : 0.0f);
    return (orbit_controls){.turn = turn};
}
