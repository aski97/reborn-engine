/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * OS-independent input: keyboard and mouse state derived from what the
 * backends report, the events queued for it, the public queries and the key
 * names. No OS header here.
 */
#include "platform/platform_internal.h"

#include <reborn/core/assert.h>

#include <ctype.h>
#include <string.h>

/* ============================================================================
 * Names
 * ========================================================================== */

/* Designated initializers: every other entry is RB_STRING_NONE: no key at that value. */
static const rb_string KEY_NAMES[RB_KEY_COUNT] = {
    [RB_KEY_A] = RB_STRING("A"),
    [RB_KEY_B] = RB_STRING("B"),
    [RB_KEY_C] = RB_STRING("C"),
    [RB_KEY_D] = RB_STRING("D"),
    [RB_KEY_E] = RB_STRING("E"),
    [RB_KEY_F] = RB_STRING("F"),
    [RB_KEY_G] = RB_STRING("G"),
    [RB_KEY_H] = RB_STRING("H"),
    [RB_KEY_I] = RB_STRING("I"),
    [RB_KEY_J] = RB_STRING("J"),
    [RB_KEY_K] = RB_STRING("K"),
    [RB_KEY_L] = RB_STRING("L"),
    [RB_KEY_M] = RB_STRING("M"),
    [RB_KEY_N] = RB_STRING("N"),
    [RB_KEY_O] = RB_STRING("O"),
    [RB_KEY_P] = RB_STRING("P"),
    [RB_KEY_Q] = RB_STRING("Q"),
    [RB_KEY_R] = RB_STRING("R"),
    [RB_KEY_S] = RB_STRING("S"),
    [RB_KEY_T] = RB_STRING("T"),
    [RB_KEY_U] = RB_STRING("U"),
    [RB_KEY_V] = RB_STRING("V"),
    [RB_KEY_W] = RB_STRING("W"),
    [RB_KEY_X] = RB_STRING("X"),
    [RB_KEY_Y] = RB_STRING("Y"),
    [RB_KEY_Z] = RB_STRING("Z"),
    [RB_KEY_1] = RB_STRING("1"),
    [RB_KEY_2] = RB_STRING("2"),
    [RB_KEY_3] = RB_STRING("3"),
    [RB_KEY_4] = RB_STRING("4"),
    [RB_KEY_5] = RB_STRING("5"),
    [RB_KEY_6] = RB_STRING("6"),
    [RB_KEY_7] = RB_STRING("7"),
    [RB_KEY_8] = RB_STRING("8"),
    [RB_KEY_9] = RB_STRING("9"),
    [RB_KEY_0] = RB_STRING("0"),
    [RB_KEY_ENTER] = RB_STRING("Enter"),
    [RB_KEY_ESCAPE] = RB_STRING("Escape"),
    [RB_KEY_BACKSPACE] = RB_STRING("Backspace"),
    [RB_KEY_TAB] = RB_STRING("Tab"),
    [RB_KEY_SPACE] = RB_STRING("Space"),
    [RB_KEY_MINUS] = RB_STRING("Minus"),
    [RB_KEY_EQUALS] = RB_STRING("Equals"),
    [RB_KEY_LEFT_BRACKET] = RB_STRING("Left Bracket"),
    [RB_KEY_RIGHT_BRACKET] = RB_STRING("Right Bracket"),
    [RB_KEY_BACKSLASH] = RB_STRING("Backslash"),
    [RB_KEY_SEMICOLON] = RB_STRING("Semicolon"),
    [RB_KEY_APOSTROPHE] = RB_STRING("Apostrophe"),
    [RB_KEY_GRAVE] = RB_STRING("Grave"),
    [RB_KEY_COMMA] = RB_STRING("Comma"),
    [RB_KEY_PERIOD] = RB_STRING("Period"),
    [RB_KEY_SLASH] = RB_STRING("Slash"),
    [RB_KEY_CAPS_LOCK] = RB_STRING("Caps Lock"),
    [RB_KEY_F1] = RB_STRING("F1"),
    [RB_KEY_F2] = RB_STRING("F2"),
    [RB_KEY_F3] = RB_STRING("F3"),
    [RB_KEY_F4] = RB_STRING("F4"),
    [RB_KEY_F5] = RB_STRING("F5"),
    [RB_KEY_F6] = RB_STRING("F6"),
    [RB_KEY_F7] = RB_STRING("F7"),
    [RB_KEY_F8] = RB_STRING("F8"),
    [RB_KEY_F9] = RB_STRING("F9"),
    [RB_KEY_F10] = RB_STRING("F10"),
    [RB_KEY_F11] = RB_STRING("F11"),
    [RB_KEY_F12] = RB_STRING("F12"),
    [RB_KEY_PRINT_SCREEN] = RB_STRING("Print Screen"),
    [RB_KEY_SCROLL_LOCK] = RB_STRING("Scroll Lock"),
    [RB_KEY_PAUSE] = RB_STRING("Pause"),
    [RB_KEY_INSERT] = RB_STRING("Insert"),
    [RB_KEY_HOME] = RB_STRING("Home"),
    [RB_KEY_PAGE_UP] = RB_STRING("Page Up"),
    [RB_KEY_DELETE] = RB_STRING("Delete"),
    [RB_KEY_END] = RB_STRING("End"),
    [RB_KEY_PAGE_DOWN] = RB_STRING("Page Down"),
    [RB_KEY_RIGHT] = RB_STRING("Right"),
    [RB_KEY_LEFT] = RB_STRING("Left"),
    [RB_KEY_DOWN] = RB_STRING("Down"),
    [RB_KEY_UP] = RB_STRING("Up"),
    [RB_KEY_NUM_LOCK] = RB_STRING("Num Lock"),
    [RB_KEY_KP_DIVIDE] = RB_STRING("Keypad Divide"),
    [RB_KEY_KP_MULTIPLY] = RB_STRING("Keypad Multiply"),
    [RB_KEY_KP_MINUS] = RB_STRING("Keypad Minus"),
    [RB_KEY_KP_PLUS] = RB_STRING("Keypad Plus"),
    [RB_KEY_KP_ENTER] = RB_STRING("Keypad Enter"),
    [RB_KEY_KP_1] = RB_STRING("Keypad 1"),
    [RB_KEY_KP_2] = RB_STRING("Keypad 2"),
    [RB_KEY_KP_3] = RB_STRING("Keypad 3"),
    [RB_KEY_KP_4] = RB_STRING("Keypad 4"),
    [RB_KEY_KP_5] = RB_STRING("Keypad 5"),
    [RB_KEY_KP_6] = RB_STRING("Keypad 6"),
    [RB_KEY_KP_7] = RB_STRING("Keypad 7"),
    [RB_KEY_KP_8] = RB_STRING("Keypad 8"),
    [RB_KEY_KP_9] = RB_STRING("Keypad 9"),
    [RB_KEY_KP_0] = RB_STRING("Keypad 0"),
    [RB_KEY_KP_PERIOD] = RB_STRING("Keypad Period"),
    [RB_KEY_NON_US_BACKSLASH] = RB_STRING("Non-US Backslash"),
    [RB_KEY_APPLICATION] = RB_STRING("Application"),
    [RB_KEY_LEFT_CTRL] = RB_STRING("Left Ctrl"),
    [RB_KEY_LEFT_SHIFT] = RB_STRING("Left Shift"),
    [RB_KEY_LEFT_ALT] = RB_STRING("Left Alt"),
    [RB_KEY_LEFT_SUPER] = RB_STRING("Left Super"),
    [RB_KEY_RIGHT_CTRL] = RB_STRING("Right Ctrl"),
    [RB_KEY_RIGHT_SHIFT] = RB_STRING("Right Shift"),
    [RB_KEY_RIGHT_ALT] = RB_STRING("Right Alt"),
    [RB_KEY_RIGHT_SUPER] = RB_STRING("Right Super"),
};

static const rb_string MOUSE_BUTTON_NAMES[RB_MOUSE_BUTTON_COUNT] = {
    [RB_MOUSE_BUTTON_LEFT] = RB_STRING("Left"),     [RB_MOUSE_BUTTON_RIGHT] = RB_STRING("Right"),
    [RB_MOUSE_BUTTON_MIDDLE] = RB_STRING("Middle"), [RB_MOUSE_BUTTON_X1] = RB_STRING("X1"),
    [RB_MOUSE_BUTTON_X2] = RB_STRING("X2"),
};

/*
 * The cast to u32 also rejects negative values: an enum may hold any int, and
 * a negative index would read before the array.
 */
static bool key_in_range(rb_key key) {
    return (u32)key < RB_KEY_COUNT;
}

static bool mouse_button_in_range(rb_mouse_button button) {
    return (u32)button < RB_MOUSE_BUTTON_COUNT;
}

rb_string rb_key_name(rb_key key) {
    bool known = key_in_range(key) && KEY_NAMES[key].data != NULL;
    return known ? KEY_NAMES[key] : RB_STRING("Unknown");
}

rb_string rb_mouse_button_name(rb_mouse_button button) {
    return mouse_button_in_range(button) ? MOUSE_BUTTON_NAMES[button] : RB_STRING("Unknown");
}

/*
 * A character of a name as the commands spell it. A command line splits words
 * at spaces, so "left_ctrl" is how "Left Ctrl" can be typed.
 */
static char input_name_char(char c) {
    return c == ' ' ? '_' : (char)tolower((unsigned char)c);
}

rb_string rb_input_name_token(rb_string name, char *out, usize size) {
    RB_ASSERT(out != NULL);
    usize length = name.length < size ? name.length : size;
    for (usize i = 0; i < length; ++i) {
        out[i] = input_name_char(name.data[i]);
    }
    return (rb_string){out, length};
}

/* Whether `text` names `name`: any case, a space or an '_' alike. */
static bool input_name_matches(rb_string name, rb_string text) {
    if (name.length != text.length) {
        return false;
    }
    for (usize i = 0; i < name.length; ++i) {
        if (input_name_char(name.data[i]) != input_name_char(text.data[i])) {
            return false;
        }
    }
    return true;
}

rb_key rb_key_from_name(rb_string text) {
    for (u32 key = 0; key < RB_KEY_COUNT; ++key) {
        if (KEY_NAMES[key].data != NULL && input_name_matches(KEY_NAMES[key], text)) {
            return (rb_key)key;
        }
    }
    return RB_KEY_UNKNOWN;
}

bool rb_mouse_button_from_name(rb_string text, rb_mouse_button *out) {
    RB_ASSERT(out != NULL);
    for (u32 button = 0; button < RB_MOUSE_BUTTON_COUNT; ++button) {
        if (input_name_matches(MOUSE_BUTTON_NAMES[button], text)) {
            *out = (rb_mouse_button)button;
            return true;
        }
    }
    return false;
}

/* ============================================================================
 * State updates
 *
 * One function per kind of input serves both sources: the backends' reports
 * (dropped while real input is off) and the engine's injections.
 * ========================================================================== */

/* Either key of a pair sets the bit. */
static u32 input_mods(const rb_input_state *input) {
    const bool *down = input->keys_down;
    u32         mods = RB_KEY_MOD_NONE;
    if (down[RB_KEY_LEFT_SHIFT] || down[RB_KEY_RIGHT_SHIFT]) {
        mods |= RB_KEY_MOD_SHIFT;
    }
    if (down[RB_KEY_LEFT_CTRL] || down[RB_KEY_RIGHT_CTRL]) {
        mods |= RB_KEY_MOD_CTRL;
    }
    if (down[RB_KEY_LEFT_ALT] || down[RB_KEY_RIGHT_ALT]) {
        mods |= RB_KEY_MOD_ALT;
    }
    if (down[RB_KEY_LEFT_SUPER] || down[RB_KEY_RIGHT_SUPER]) {
        mods |= RB_KEY_MOD_SUPER;
    }
    return mods;
}

void rb_platform_common_begin_pump(rb_platform_common *common) {
    rb_input_state *input = &common->input;
    memset(input->keys_pressed, 0, sizeof(input->keys_pressed));
    memset(input->keys_released, 0, sizeof(input->keys_released));
    memset(input->buttons_pressed, 0, sizeof(input->buttons_pressed));
    memset(input->buttons_released, 0, sizeof(input->buttons_released));
    input->wheel = (rb_mouse_wheel){0};
}

static void input_key(rb_platform_common *common, u32 id, rb_key key, bool down, bool injected) {
    /* An out-of-range key would write outside the arrays: a mapping table bug. */
    RB_ASSERT(key != RB_KEY_UNKNOWN && key_in_range(key));
    rb_input_state *input = &common->input;
    bool            repeat = down && input->keys_down[key];
    if (!down && !input->keys_down[key]) {
        return; /* went down before the window had focus: no press was ever sent */
    }
    if (!repeat) {
        input->keys_down[key] = down;
        if (down) {
            input->keys_pressed[key] = true;
        } else {
            input->keys_released[key] = true;
        }
        input->keys_injected[key] = down && injected;
    } else if (!injected) {
        /*
         * The keyboard repeats only a key it holds: it takes the key over. An
         * injected repeat leaves a real key real, so focus loss still releases it.
         */
        input->keys_injected[key] = false;
    }
    /* After the state change, so the modifiers include a modifier's own press. */
    rb_event event = {
        .type = down ? RB_EVENT_KEY_PRESSED : RB_EVENT_KEY_RELEASED,
        .window = {id},
        .key = {.key = key, .mods = input_mods(input), .repeat = repeat},
    };
    rb_platform_common_push_event(common, &event);
}

static void input_mouse_button(rb_platform_common *common, u32 id, rb_mouse_button button,
                               bool down, rb_mouse_position position, bool injected,
                               bool canceled) {
    RB_ASSERT(mouse_button_in_range(button));
    rb_input_state *input = &common->input;
    /*
     * Buttons do not repeat: a second press or a stray release is no news for
     * the game. But a real press takes over a button held by an injection, as
     * with keys: focus loss then releases it.
     */
    if (input->buttons_down[button] == down) {
        if (down && !injected) {
            input->buttons_injected[button] = false;
        }
        return;
    }
    input->buttons_down[button] = down;
    input->buttons_injected[button] = down && injected;
    if (down) {
        input->buttons_pressed[button] = true;
    } else {
        input->buttons_released[button] = true;
    }
    input->mouse_window = id;
    input->mouse_position = position;
    rb_event event = {
        .type = down ? RB_EVENT_MOUSE_BUTTON_PRESSED : RB_EVENT_MOUSE_BUTTON_RELEASED,
        .window = {id},
        .button = {.button = button,
                   .x = position.x,
                   .y = position.y,
                   .mods = input_mods(input),
                   .canceled = canceled},
    };
    rb_platform_common_push_event(common, &event);
}

static void input_mouse_moved(rb_platform_common *common, u32 id, rb_mouse_position position) {
    rb_input_state *input = &common->input;
    /* Win32 sends WM_MOUSEMOVE also when nothing moved (activation, cursor changes). */
    if (input->mouse_window == id && input->mouse_position.x == position.x &&
        input->mouse_position.y == position.y) {
        return;
    }
    input->mouse_window = id;
    input->mouse_position = position;
    rb_event event = {.type = RB_EVENT_MOUSE_MOVED, .window = {id}, .move = position};
    rb_platform_common_push_event(common, &event);
}

static void input_mouse_wheel(rb_platform_common *common, u32 id, rb_mouse_wheel delta) {
    rb_input_state *input = &common->input;
    input->wheel.x += delta.x;
    input->wheel.y += delta.y;
    rb_event event = {.type = RB_EVENT_MOUSE_WHEEL, .window = {id}, .wheel = delta};
    rb_platform_common_push_event(common, &event);
}

/* ---- The backends' reports ---- */

void rb_platform_common_key(rb_platform_common *common, u32 id, rb_key key, bool down) {
    if (!common->input.real_input_off) {
        input_key(common, id, key, down, false);
    }
}

void rb_platform_common_mouse_button(rb_platform_common *common, u32 id, rb_mouse_button button,
                                     bool down, rb_mouse_position position) {
    if (!common->input.real_input_off) {
        input_mouse_button(common, id, button, down, position, false, false);
    }
}

void rb_platform_common_mouse_moved(rb_platform_common *common, u32 id,
                                    rb_mouse_position position) {
    if (!common->input.real_input_off) {
        input_mouse_moved(common, id, position);
    }
}

void rb_platform_common_mouse_wheel(rb_platform_common *common, u32 id, rb_mouse_wheel delta) {
    if (!common->input.real_input_off) {
        input_mouse_wheel(common, id, delta);
    }
}

/*
 * Not through the reporting functions above: it is not the player who lets go,
 * and a button's release says so (`canceled`).
 */
void rb_platform_common_release_input(rb_platform_common *common, u32 id) {
    rb_input_state *input = &common->input;
    for (u32 key = 0; key < RB_KEY_COUNT; ++key) {
        if (input->keys_down[key] && !input->keys_injected[key]) {
            input_key(common, id, (rb_key)key, false, false);
        }
    }
    for (u32 button = 0; button < RB_MOUSE_BUTTON_COUNT; ++button) {
        if (input->buttons_down[button] && !input->buttons_injected[button]) {
            input_mouse_button(common, id, (rb_mouse_button)button, false, input->mouse_position,
                               false, true);
        }
    }
}

/* ---- Injections ---- */

void rb_platform_common_inject_key(rb_platform_common *common, u32 id, rb_key key, bool down) {
    input_key(common, id, key, down, true);
}

void rb_platform_common_inject_mouse_button(rb_platform_common *common, u32 id,
                                            rb_mouse_button button, bool down,
                                            rb_mouse_position position) {
    input_mouse_button(common, id, button, down, position, true, false);
}

void rb_platform_common_inject_mouse_moved(rb_platform_common *common, u32 id,
                                           rb_mouse_position position) {
    input_mouse_moved(common, id, position);
}

void rb_platform_common_inject_mouse_wheel(rb_platform_common *common, u32 id,
                                           rb_mouse_wheel delta) {
    input_mouse_wheel(common, id, delta);
}

void rb_platform_common_set_real_input(rb_platform_common *common, u32 id, bool enabled) {
    if (!enabled && !common->input.real_input_off) {
        rb_platform_common_release_input(common, id);
    }
    common->input.real_input_off = !enabled;
}

/* ============================================================================
 * Queries
 * ========================================================================== */

static const rb_input_state *input_of(const rb_platform *state) {
    RB_ASSERT(state != NULL);
    return &rb_platform_common_of_const(state)->input;
}

bool rb_key_is_down(const rb_platform *state, rb_key key) {
    const rb_input_state *input = input_of(state);
    return key_in_range(key) && input->keys_down[key];
}

bool rb_key_was_pressed(const rb_platform *state, rb_key key) {
    const rb_input_state *input = input_of(state);
    return key_in_range(key) && input->keys_pressed[key];
}

bool rb_key_was_released(const rb_platform *state, rb_key key) {
    const rb_input_state *input = input_of(state);
    return key_in_range(key) && input->keys_released[key];
}

u32 rb_key_get_mods(const rb_platform *state) {
    return input_mods(input_of(state));
}

bool rb_mouse_button_is_down(const rb_platform *state, rb_mouse_button button) {
    const rb_input_state *input = input_of(state);
    return mouse_button_in_range(button) && input->buttons_down[button];
}

bool rb_mouse_button_was_pressed(const rb_platform *state, rb_mouse_button button) {
    const rb_input_state *input = input_of(state);
    return mouse_button_in_range(button) && input->buttons_pressed[button];
}

bool rb_mouse_button_was_released(const rb_platform *state, rb_mouse_button button) {
    const rb_input_state *input = input_of(state);
    return mouse_button_in_range(button) && input->buttons_released[button];
}

rb_window rb_mouse_get_window(const rb_platform *state) {
    return (rb_window){input_of(state)->mouse_window};
}

rb_mouse_position rb_mouse_get_position(const rb_platform *state) {
    return input_of(state)->mouse_position;
}

rb_mouse_wheel rb_mouse_get_wheel(const rb_platform *state) {
    return input_of(state)->wheel;
}
