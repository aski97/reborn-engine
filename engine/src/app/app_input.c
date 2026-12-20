/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The engine's input commands: keys and mouse injected into the next step, real
 * input turned on or off, when the loop reads the input, and what the engine
 * sees.
 */
#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <math.h>

#include "app/app_state.h"

/*
 * Real positions go beyond the window only while a button is held outside it,
 * by a few screens at most: a coordinate this large is a typo.
 */
#define APP_INPUT_COORD_MAX 1000000.0f

/* ============================================================================
 * Arguments
 * ========================================================================== */

static bool input_arg_key(const rb_command_args *args, u32 index, rb_key *out,
                          rb_command_reply *reply) {
    *out = rb_key_from_name(args->values[index]);
    if (*out == RB_KEY_UNKNOWN) {
        rb_command_reply_error(
            reply, "unknown key \"" RB_STRING_FMT "\" (e.g. a, 1, space, f1, left_ctrl)",
            RB_STRING_ARG(args->values[index]));
        return false;
    }
    return true;
}

static bool input_arg_button(const rb_command_args *args, u32 index, rb_mouse_button *out,
                             rb_command_reply *reply) {
    if (!rb_mouse_button_from_name(args->values[index], out)) {
        rb_command_reply_error(reply,
                               "unknown button \"" RB_STRING_FMT "\" (left, right, middle, x1, x2)",
                               RB_STRING_ARG(args->values[index]));
        return false;
    }
    return true;
}

/* In the usage's order, which the error repeats; the first word sets the flag. */
static const rb_string DOWN_UP[] = {RB_STRING("down"), RB_STRING("up")};
static const rb_string ON_OFF[] = {RB_STRING("on"), RB_STRING("off")};

static const rb_string SAMPLING_NAMES[] = {
    [RB_APP_INPUT_SAMPLING_LATE] = RB_STRING("late"),
    [RB_APP_INPUT_SAMPLING_EARLY] = RB_STRING("early"),
};

/* "down" or "up", as a key's or a button's new state. */
static bool input_arg_down(const rb_command_args *args, u32 index, bool *down,
                           rb_command_reply *reply) {
    u32 choice;
    if (!rb_command_arg_choice(args, index, DOWN_UP, RB_ARRAY_COUNT(DOWN_UP), &choice, reply)) {
        return false;
    }
    *down = choice == 0;
    return true;
}

/* Window pixels; decimals, as a game's command may give them, round to the nearest one. */
static bool input_arg_position(const rb_command_args *args, u32 index, rb_mouse_position *out,
                               rb_command_reply *reply) {
    f32 x;
    f32 y;
    if (!rb_command_arg_f32(args, index, &x, reply) ||
        !rb_command_arg_f32(args, index + 1, &y, reply)) {
        return false;
    }
    if (fabsf(x) > APP_INPUT_COORD_MAX || fabsf(y) > APP_INPUT_COORD_MAX) {
        rb_command_reply_error(reply, "position %g %g is too far from the window", (f64)x, (f64)y);
        return false;
    }
    *out = (rb_mouse_position){(i32)floorf(x + 0.5f), (i32)floorf(y + 0.5f)};
    return true;
}

/* ============================================================================
 * Queueing
 * ========================================================================== */

/* The step that sees input queued now: the next one to run (its count once it ran). */
static u64 input_next_step(const rb_app *app) {
    return app->step_count + 1;
}

static bool input_check_room(rb_app *app, u32 count, rb_command_reply *reply) {
    if (!rb_input_queue_has_room(&app->input_queue, count)) {
        rb_command_reply_error(reply, "%u injections already wait for their step: step first",
                               app->input_queue.count);
        return false;
    }
    return true;
}

static void input_push(rb_app *app, rb_injected_input input) {
    rb_input_queue_push(&app->input_queue, &input);
}

/* ============================================================================
 * Commands
 * ========================================================================== */

static void cmd_key(void *state, rb_app *app, const rb_command_args *args,
                    rb_command_reply *reply) {
    (void)state;
    rb_key key;
    bool   down;
    if (!input_arg_key(args, 0, &key, reply) || !input_arg_down(args, 1, &down, reply) ||
        !input_check_room(app, 1, reply)) {
        return;
    }
    u64 step = input_next_step(app);
    input_push(
        app, (rb_injected_input){.step = step, .type = RB_INJECTED_KEY, .key = key, .down = down});
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("step"), step);
}

/* Held for one step, so a game reading rb_key_is_down sees it down at least once. */
static void cmd_tap(void *state, rb_app *app, const rb_command_args *args,
                    rb_command_reply *reply) {
    (void)state;
    rb_key key;
    if (!input_arg_key(args, 0, &key, reply) || !input_check_room(app, 2, reply)) {
        return;
    }
    u64 step = input_next_step(app);
    input_push(
        app, (rb_injected_input){.step = step, .type = RB_INJECTED_KEY, .key = key, .down = true});
    input_push(app, (rb_injected_input){
                        .step = step + 1, .type = RB_INJECTED_KEY, .key = key, .down = false});
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, RB_STRING("step"), step);
    rb_json_write_u64(json, RB_STRING("release_step"), step + 1);
}

static void cmd_button(void *state, rb_app *app, const rb_command_args *args,
                       rb_command_reply *reply) {
    (void)state;
    if (args->count == 3) {
        rb_command_reply_error(reply, "x and y go together");
        return;
    }
    rb_mouse_button   button;
    bool              down;
    rb_mouse_position position = {0};
    bool              has_position = args->count == 4;
    if (!input_arg_button(args, 0, &button, reply) || !input_arg_down(args, 1, &down, reply) ||
        (has_position && !input_arg_position(args, 2, &position, reply)) ||
        !input_check_room(app, has_position ? 2 : 1, reply)) {
        return;
    }
    u64 step = input_next_step(app);
    /* A real mouse gets there before it presses: games tracking the pointer see the move. */
    if (has_position) {
        input_push(
            app, (rb_injected_input){.step = step, .type = RB_INJECTED_MOVE, .position = position});
    }
    input_push(app, (rb_injected_input){.step = step,
                                        .type = RB_INJECTED_BUTTON,
                                        .button = button,
                                        .down = down,
                                        .has_position = has_position,
                                        .position = position});
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("step"), step);
}

static void cmd_click(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)state;
    rb_mouse_position position;
    rb_mouse_button   button = RB_MOUSE_BUTTON_LEFT;
    if (!input_arg_position(args, 0, &position, reply) ||
        (args->count == 3 && !input_arg_button(args, 2, &button, reply)) ||
        !input_check_room(app, 3, reply)) {
        return;
    }
    u64 step = input_next_step(app);
    input_push(app,
               (rb_injected_input){.step = step, .type = RB_INJECTED_MOVE, .position = position});
    input_push(app, (rb_injected_input){.step = step,
                                        .type = RB_INJECTED_BUTTON,
                                        .button = button,
                                        .down = true,
                                        .has_position = true,
                                        .position = position});
    input_push(app, (rb_injected_input){.step = step + 1,
                                        .type = RB_INJECTED_BUTTON,
                                        .button = button,
                                        .down = false,
                                        .has_position = true,
                                        .position = position});
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, RB_STRING("step"), step);
    rb_json_write_u64(json, RB_STRING("release_step"), step + 1);
}

static void cmd_mouse(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)state;
    rb_mouse_position position;
    if (!input_arg_position(args, 0, &position, reply) || !input_check_room(app, 1, reply)) {
        return;
    }
    u64 step = input_next_step(app);
    input_push(app,
               (rb_injected_input){.step = step, .type = RB_INJECTED_MOVE, .position = position});
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("step"), step);
}

static void cmd_wheel(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)state;
    rb_mouse_wheel wheel = {0};
    if (!rb_command_arg_f32(args, 0, &wheel.y, reply) ||
        (args->count == 2 && !rb_command_arg_f32(args, 1, &wheel.x, reply)) ||
        !input_check_room(app, 1, reply)) {
        return;
    }
    u64 step = input_next_step(app);
    input_push(app, (rb_injected_input){.step = step, .type = RB_INJECTED_WHEEL, .wheel = wheel});
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("step"), step);
}

/* At once, not at the next step: the pumps of a paused frame read the devices too. */
static void cmd_real(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    rb_platform_common *common = rb_platform_common_of(app->platform);
    if (args->count == 1) {
        u32 choice;
        if (!rb_command_arg_choice(args, 0, ON_OFF, RB_ARRAY_COUNT(ON_OFF), &choice, reply)) {
            return;
        }
        bool on = choice == 0;
        if (on == common->input.real_input_off) {
            rb_platform_common_set_real_input(common, app->window.id, on);
            if (on) {
                RB_LOG_INFO("Real input on");
            } else {
                /* A warning: someone at the keyboard will wonder why nothing answers. */
                RB_LOG_WARN("Real input off: keyboard and mouse ignored until \"input.real on\"");
            }
        }
    }
    rb_json_write_bool(rb_command_reply_get_json(reply), RB_STRING("real"),
                       !common->input.real_input_off);
}

/* Commands run before the frame begins: the change applies to this very frame. */
static void cmd_sampling(void *state, rb_app *app, const rb_command_args *args,
                         rb_command_reply *reply) {
    (void)state;
    if (args->count == 1) {
        u32 sampling;
        if (!rb_command_arg_choice(args, 0, SAMPLING_NAMES, RB_ARRAY_COUNT(SAMPLING_NAMES),
                                   &sampling, reply)) {
            return;
        }
        rb_app_set_input_sampling(app, (rb_app_input_sampling)sampling);
    }
    rb_json_write_string(rb_command_reply_get_json(reply), RB_STRING("sampling"),
                         SAMPLING_NAMES[rb_app_get_input_sampling(app)]);
}

/* Who holds a key or a button: an agent can tell its own from the ones someone presses. */
static rb_string input_holder(bool injected) {
    return injected ? RB_STRING("injected") : RB_STRING("real");
}

static void cmd_state(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)state;
    (void)args;
    const rb_input_state *input = &rb_platform_common_of(app->platform)->input;
    char                  token_data[32];
    rb_json_writer       *json = rb_command_reply_get_json(reply);
    rb_json_write_object_begin(json, RB_STRING("keys"));
    for (u32 key = 0; key < RB_KEY_COUNT; ++key) {
        if (input->keys_down[key]) {
            rb_string token =
                rb_input_name_token(rb_key_name((rb_key)key), token_data, sizeof(token_data));
            rb_json_write_string(json, token, input_holder(input->keys_injected[key]));
        }
    }
    rb_json_write_object_end(json);
    rb_json_write_object_begin(json, RB_STRING("buttons"));
    for (u32 button = 0; button < RB_MOUSE_BUTTON_COUNT; ++button) {
        if (input->buttons_down[button]) {
            rb_string token = rb_input_name_token(rb_mouse_button_name((rb_mouse_button)button),
                                                  token_data, sizeof(token_data));
            rb_json_write_string(json, token, input_holder(input->buttons_injected[button]));
        }
    }
    rb_json_write_object_end(json);
    rb_json_write_object_begin(json, RB_STRING("mouse"));
    rb_json_write_i64(json, RB_STRING("x"), input->mouse_position.x);
    rb_json_write_i64(json, RB_STRING("y"), input->mouse_position.y);
    rb_json_write_bool(json, RB_STRING("in_window"), input->mouse_window == app->window.id);
    rb_json_write_object_end(json);
    rb_json_write_bool(json, RB_STRING("real"), !input->real_input_off);
    rb_json_write_u64(json, RB_STRING("waiting"), app->input_queue.count);
    rb_json_write_u64(json, RB_STRING("next_step"), input_next_step(app));
}

static const rb_command_desc APP_INPUT_COMMANDS[] = {
    {RB_STRING("input.key"), RB_STRING("<key> <down|up>"),
     RB_STRING("press or release a key in the next step"), 2, 2, cmd_key},
    {RB_STRING("input.tap"), RB_STRING("<key>"),
     RB_STRING("press a key in the next step, release it in the one after"), 1, 1, cmd_tap},
    {RB_STRING("input.button"), RB_STRING("<button> <down|up> [<x> <y>]"),
     RB_STRING("press or release a mouse button in the next step, at a point if given"), 2, 4,
     cmd_button},
    {RB_STRING("input.click"), RB_STRING("<x> <y> [button]"),
     RB_STRING("move there and press (left) in the next step, release in the one after"), 2, 3,
     cmd_click},
    {RB_STRING("input.mouse"), RB_STRING("<x> <y>"),
     RB_STRING("move the mouse in the next step (window pixels)"), 2, 2, cmd_mouse},
    {RB_STRING("input.wheel"), RB_STRING("<dy> [dx]"),
     RB_STRING("turn the wheel in the next step (notches, + up and right)"), 1, 2, cmd_wheel},
    {RB_STRING("input.real"), RB_STRING("[on|off]"),
     RB_STRING("turn keyboard and mouse on or off at once (no argument: as now)"), 0, 1, cmd_real},
    {RB_STRING("input.sampling"), RB_STRING("[late|early]"),
     RB_STRING(
         "read the input after the frame's waits (late) or before them (no argument: as now)"),
     0, 1, cmd_sampling},
    {RB_STRING("input.state"), RB_STRING_NONE,
     RB_STRING("keys and buttons down, mouse, real input, injections waiting"), 0, 0, cmd_state},
};

/* ============================================================================
 * Registration and each step
 * ========================================================================== */

void rb_app_input_commands_add(rb_app *app) {
    rb_app_commands_add(app, APP_INPUT_COMMANDS, RB_ARRAY_COUNT(APP_INPUT_COMMANDS));
}

void rb_app_input_apply(rb_app *app) {
    rb_input_queue_apply(&app->input_queue, rb_platform_common_of(app->platform), app->window.id,
                         input_next_step(app));
}
