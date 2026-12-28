/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The engine's window commands: the main window made fullscreen and back.
 */
#include "app/app_state.h"

/*
 * The reply is what the window is now: on Linux the window manager answers
 * later, so after a change it may still be the old one.
 */
static void cmd_window_fullscreen(void *state, rb_app *app, const rb_command_args *args,
                                  rb_command_reply *reply) {
    (void)state;
    if (args->count == 1) {
        static const rb_string ON_OFF[] = {RB_STRING("on"), RB_STRING("off")};
        u32                    choice;
        if (!rb_command_arg_choice(args, 0, ON_OFF, RB_ARRAY_COUNT(ON_OFF), &choice, reply)) {
            return;
        }
        rb_window_set_fullscreen(app->platform, app->window, choice == 0);
    }
    rb_window_size  size = rb_window_get_size(app->platform, app->window);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_bool(json, RB_STRING("fullscreen"),
                       rb_window_is_fullscreen(app->platform, app->window));
    rb_json_write_u64(json, RB_STRING("width"), size.pixel_width);
    rb_json_write_u64(json, RB_STRING("height"), size.pixel_height);
}

static const rb_command_desc APP_WINDOW_COMMANDS[] = {
    {RB_STRING("window.fullscreen"), RB_STRING("[on|off]"),
     RB_STRING("whether the window has the whole monitor, changed with an argument; its size in "
               "pixels (on Linux both follow some steps later)"),
     0, 1, cmd_window_fullscreen},
};

void rb_app_window_commands_add(rb_app *app) {
    rb_app_commands_add(app, APP_WINDOW_COMMANDS, RB_ARRAY_COUNT(APP_WINDOW_COMMANDS));
}
