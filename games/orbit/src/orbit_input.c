/* Orbit's input layer (ADR 0014, ADR 0030). */
#include "orbit_input.h"

#include <reborn/assert.h>

/* A turn key's bit in `left` or `right`, 0 for any other key. */
static u32 orbit_left_bit(rb_key key) {
    return key == RB_KEY_LEFT ? 1u : key == RB_KEY_A ? 2u : 0u;
}

static u32 orbit_right_bit(rb_key key) {
    return key == RB_KEY_RIGHT ? 1u : key == RB_KEY_D ? 2u : 0u;
}

static void orbit_mouse_at(orbit_input *input, const rb_camera2d *camera, rb_vec2 target, i32 x,
                           i32 y) {
    input->mouse = rb_camera2d_screen_to_world(camera, target, (rb_vec2){(f32)x, (f32)y});
    input->has_mouse = true;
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

static bool orbit_key_action(rb_key key, orbit_action *out) {
    switch (key) {
    case RB_KEY_SPACE:
    case RB_KEY_ENTER:
        *out = (orbit_action){.type = ORBIT_ACTION_START};
        return true;
    case RB_KEY_P:
    case RB_KEY_ESCAPE:
        *out = (orbit_action){.type = ORBIT_ACTION_TOGGLE_PAUSE};
        return true;
    default:
        return false;
    }
}

bool orbit_input_event(orbit_input *input, const rb_event *event, const rb_camera2d *camera,
                       rb_vec2 target, orbit_action *out) {
    RB_ASSERT(input != NULL);
    RB_ASSERT(event != NULL);
    RB_ASSERT(camera != NULL);
    RB_ASSERT(out != NULL);
    switch (event->type) {
    case RB_EVENT_KEY_PRESSED:
        /* A held key repeats: it is held already, and only the first press is an action. */
        if (event->key.repeat) {
            return false;
        }
        orbit_key(input, event->key.key, true);
        return orbit_key_action(event->key.key, out);
    case RB_EVENT_KEY_RELEASED:
        orbit_key(input, event->key.key, false);
        return false;
    case RB_EVENT_MOUSE_MOVED:
        orbit_mouse_at(input, camera, target, event->move.x, event->move.y);
        return false;
    case RB_EVENT_MOUSE_BUTTON_PRESSED:
        orbit_mouse_at(input, camera, target, event->button.x, event->button.y);
        if (event->button.button != RB_MOUSE_BUTTON_LEFT) {
            return false;
        }
        *out = (orbit_action){.type = ORBIT_ACTION_CLICK};
        return true;
    case RB_EVENT_WINDOW_FOCUS_LOST:
        /* The player looked away: the game waits, and only the player resumes it. */
        *out = (orbit_action){.type = ORBIT_ACTION_PAUSE};
        return true;
    default:
        return false;
    }
}

orbit_controls orbit_input_controls(const orbit_input *input, rb_vec2 center) {
    RB_ASSERT(input != NULL);
    if (input->aiming && input->has_mouse) {
        rb_vec2 offset = rb_vec2_sub(input->mouse, center);
        /* Near the center the angle jumps with every pixel: the arc holds still there. */
        if (rb_vec2_length(offset) < ORBIT_AIM_DEAD_ZONE) {
            return (orbit_controls){0};
        }
        return (orbit_controls){.aiming = true, .aim = rb_vec2_angle(offset)};
    }
    f32 turn = (input->right != 0 ? 1.0f : 0.0f) - (input->left != 0 ? 1.0f : 0.0f);
    return (orbit_controls){.turn = turn};
}
