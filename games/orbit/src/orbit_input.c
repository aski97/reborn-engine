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
#define ORBIT_BUTTON_WIDTH  72.0f
#define ORBIT_BUTTON_HEIGHT 14.0f
#define ORBIT_BUTTON_GAP    5.0f
#define ORBIT_MENU_TOP      (-4.0f) /* the title's first */
#define ORBIT_BACK_TOP      64.0f
#define ORBIT_RESUME_TOP    8.0f /* clear of a ball waiting at the center */
#define ORBIT_OVER_TOP      44.0f

rb_ui_layout orbit_hud_layout(rb_vec2 window) {
    return rb_ui_layout_make(window, ORBIT_HUD_DESIGN_HEIGHT);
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

/*
 * The pause and RESUME each do one thing, unlike the keys: two presses within a
 * step are both read against this state, and a toggle would undo itself.
 */
void orbit_input_buttons(const orbit_state *state, rb_vec2 window, orbit_buttons *out) {
    RB_ASSERT(state != NULL && out != NULL);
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
        add_button(out, &layout, &column, RB_STRING("CREDITS"), page_action(ORBIT_PAGE_CREDITS));
        out->below = column;
    } else if (state->phase == ORBIT_PHASE_TITLE) {
        column = button_column(&layout, ORBIT_BACK_TOP);
        add_button(out, &layout, &column, RB_STRING("BACK"), page_action(ORBIT_PAGE_MENU));
    } else if (orbit_is_resumable(state)) {
        column = button_column(&layout, ORBIT_RESUME_TOP);
        add_button(out, &layout, &column, RB_STRING("RESUME"),
                   (orbit_action){.type = ORBIT_ACTION_RESUME});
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
        *out = (orbit_action){.type = ORBIT_ACTION_START};
        return true;
    case RB_KEY_L:
    case RB_KEY_C: {
        orbit_page page = key == RB_KEY_L ? ORBIT_PAGE_LEGEND : ORBIT_PAGE_CREDITS;
        *out = page_action(state->page == page ? ORBIT_PAGE_MENU : page);
        return state->phase == ORBIT_PHASE_TITLE;
    }
    case RB_KEY_ESCAPE:
        /* Back: from a title's page or the game over to the menu, else the pause's. */
        if (!orbit_is_in_game(state)) {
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

bool orbit_input_event(orbit_input *input, const rb_event *event, const orbit_state *state,
                       rb_vec2 target, orbit_action *out) {
    RB_ASSERT(input != NULL);
    RB_ASSERT(event != NULL);
    RB_ASSERT(state != NULL);
    RB_ASSERT(out != NULL);
    orbit_buttons buttons;
    orbit_input_buttons(state, target, &buttons);
    rb_ui_response response = rb_ui_handle_event(&input->ui, &buttons.list, event);
    if (event->type == RB_EVENT_KEY_PRESSED && !event->key.repeat) {
        /* Held even when it moved the focus: down in the pause, it turns once the game goes on. */
        orbit_key(input, event->key.key, true);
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
