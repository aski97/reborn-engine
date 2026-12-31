/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The application's side of the command system: the engine's own options and
 * commands, and the script and server run once per frame.
 */
#include <reborn/app/app.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <inttypes.h>
#include <stdio.h>

#include "app/app_state.h"

/* step's upper bound: about half an hour of game at 60 steps per second, in one frame. */
#define APP_MAX_STEPS_PER_COMMAND 100000u

/*
 * wait's from a connection: 30 seconds at 60 steps per second, half of what
 * reborn-cmd waits for a reply, for a game that runs slower.
 */
#define APP_MAX_WAIT_STEPS 1800u

/* ============================================================================
 * Command line
 * ========================================================================== */

/* For --help. Not a diagnostic: the output the user asked for, on stdout. */
static const char APP_USAGE[] =
    "Options:\n"
    "  --script <file>   run the file's commands, one per line; replies on stdout\n"
    "  --listen <port>   accept commands on 127.0.0.1:<port> (0: any free port, logged)\n"
    "  --save-dir <dir>  keep this run's saves and log there, not in the player's folder\n"
    "  --help            print this and exit\n";

/* Errors are logged before the logger starts: they reach stderr, which is what a typo needs. */
rb_app_args_result rb_app_parse_args(int argc, char **argv, rb_app_options *options) {
    RB_ASSERT(options != NULL);
    *options = (rb_app_options){0};
    for (int i = 1; i < argc; ++i) {
        rb_string arg = rb_string_from_cstr(argv[i]);
        bool      has_value = i + 1 < argc;
        rb_string value = has_value ? rb_string_from_cstr(argv[i + 1]) : RB_STRING_NONE;
        if (rb_string_equals(arg, RB_STRING("--help"))) {
            fputs(APP_USAGE, stdout);
            return RB_APP_ARGS_HELP;
        }
        if (rb_string_equals(arg, RB_STRING("--script"))) {
            if (!has_value) {
                RB_LOG_FATAL("--script needs a file");
                return RB_APP_ARGS_INVALID;
            }
            options->script_path = value;
            ++i;
        } else if (rb_string_equals(arg, RB_STRING("--listen"))) {
            u64 port = 0;
            if (!rb_string_parse_u64(value, UINT16_MAX, &port)) {
                RB_LOG_FATAL("--listen needs a port from 0 to 65535");
                return RB_APP_ARGS_INVALID;
            }
            options->listen = true;
            options->port = (u16)port;
            ++i;
        } else if (rb_string_equals(arg, RB_STRING("--save-dir"))) {
            if (value.length == 0) {
                RB_LOG_FATAL("--save-dir needs a folder");
                return RB_APP_ARGS_INVALID;
            }
            options->save_dir = value;
            ++i;
        } else {
            RB_LOG_FATAL("Unknown option \"" RB_STRING_FMT "\" (--help lists them)",
                         RB_STRING_ARG(arg));
            return RB_APP_ARGS_INVALID;
        }
    }
    return RB_APP_ARGS_RUN;
}

/* ============================================================================
 * Engine commands
 * ========================================================================== */

static void cmd_help(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    const rb_commands *commands = app->commands;
    rb_json_writer    *json = rb_command_reply_get_json(reply);
    if (args->count == 1) {
        const rb_command_desc *desc = rb_commands_find(commands, args->values[0]);
        if (desc == NULL) {
            rb_command_reply_error(reply, "unknown command \"" RB_STRING_FMT "\"",
                                   RB_STRING_ARG(args->values[0]));
            return;
        }
        rb_json_write_string(json, RB_STRING("name"), desc->name);
        rb_json_write_string(json, RB_STRING("usage"),
                             desc->usage.data != NULL ? desc->usage : RB_STRING(""));
        rb_json_write_string(json, RB_STRING("summary"),
                             desc->summary.data != NULL ? desc->summary : RB_STRING(""));
        return;
    }
    rb_json_write_object_begin(json, RB_STRING("commands"));
    for (u32 i = 0; i < commands->count; ++i) {
        const rb_command_desc *desc = &commands->table[i];
        rb_json_write_object_begin(json, desc->name);
        rb_json_write_string(json, RB_STRING("usage"),
                             desc->usage.data != NULL ? desc->usage : RB_STRING(""));
        rb_json_write_string(json, RB_STRING("summary"),
                             desc->summary.data != NULL ? desc->summary : RB_STRING(""));
        rb_json_write_object_end(json);
    }
    rb_json_write_object_end(json);
}

static void cmd_status(void *state, rb_app *app, const rb_command_args *args,
                       rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, RB_STRING("frame"), app->frame_count);
    rb_json_write_u64(json, RB_STRING("step"), app->step_count);
    rb_json_write_bool(json, RB_STRING("paused"), app->paused);
    /* The game's own time: steps times their length, whatever the wall clock did. */
    rb_json_write_f64(json, RB_STRING("game_time"), (f64)app->step_count * app->step_dt);
    rb_json_write_f64(json, RB_STRING("step_seconds"), app->step_dt);
    rb_window_size size = rb_window_get_size(app->platform, app->window);
    rb_json_write_object_begin(json, RB_STRING("window"));
    rb_json_write_u64(json, RB_STRING("width"), size.pixel_width);
    rb_json_write_u64(json, RB_STRING("height"), size.pixel_height);
    rb_json_write_bool(json, RB_STRING("minimized"),
                       rb_window_is_minimized(app->platform, app->window));
    rb_json_write_object_end(json);
}

static void app_pause(rb_app *app, bool paused) {
    if (app->paused != paused) {
        app->paused = paused;
        RB_LOG_INFO("%s at step %" PRIu64, paused ? "Paused" : "Resumed", app->step_count);
    }
}

static void cmd_pause(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)state;
    (void)args;
    app_pause(app, true);
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("step"), app->step_count);
}

static void cmd_resume(void *state, rb_app *app, const rb_command_args *args,
                       rb_command_reply *reply) {
    (void)state;
    (void)args;
    app_pause(app, false);
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("step"), app->step_count);
}

static void cmd_step(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    u32 count = 1;
    if (args->count == 1 && !rb_command_arg_u32(args, 0, &count, reply)) {
        return;
    }
    if (count == 0 || count > APP_MAX_STEPS_PER_COMMAND) {
        rb_command_reply_error(reply, "count must be from 1 to %u", APP_MAX_STEPS_PER_COMMAND);
        return;
    }
    app_pause(app, true);
    u64 before = app->step_count;
    for (u32 i = 0; i < count && !rb_app_is_quit_requested(app); ++i) {
        /*
         * Each step gets a fresh frame arena, as if it had a frame of its own:
         * thousands of steps in one frame must not pile up the game's scratch
         * memory. Nothing of this frame holds frame memory yet: the commands
         * run before anything else.
         */
        rb_arena_reset(&app->frame);
        rb_app_step(app);
    }
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, RB_STRING("ran"), app->step_count - before);
    rb_json_write_u64(json, RB_STRING("step"), app->step_count);
}

static void cmd_quit(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    (void)args;
    (void)reply;
    rb_app_request_quit(app, RB_APP_QUIT_REASON_COMMAND);
}

static void cmd_wait(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    u32 steps;
    if (!rb_command_arg_u32(args, 0, &steps, reply)) {
        return;
    }
    if (app->paused && steps > 0) {
        rb_command_reply_error(reply, "paused: the wait would never end (resume first, or step)");
        return;
    }
    if (!app->running_script) {
        if (steps > APP_MAX_WAIT_STEPS) {
            rb_command_reply_error(reply, "at most %u steps from a connection: wait again for more",
                                   APP_MAX_WAIT_STEPS);
            return;
        }
        /* Answered when it is over (app_answer_connection), at once for 0. */
        app->connection_wait_until = app->step_count + steps;
        app->connection_waiting = true;
        rb_command_reply_defer(reply);
        return;
    }
    app->script_wait_until = app->step_count + steps;
    app->script_waiting = steps > 0;
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("until_step"),
                      app->script_wait_until);
}

static const rb_command_desc APP_COMMANDS[] = {
    {RB_STRING("help"), RB_STRING("[name]"), RB_STRING("the commands, or one of them"), 0, 1,
     cmd_help},
    {RB_STRING("status"), RB_STRING_NONE, RB_STRING("frame, step, pause, game time, window"), 0, 0,
     cmd_status},
    {RB_STRING("pause"), RB_STRING_NONE, RB_STRING("stop the updates; events and rendering go on"),
     0, 0, cmd_pause},
    {RB_STRING("resume"), RB_STRING_NONE, RB_STRING("start the updates again"), 0, 0, cmd_resume},
    {RB_STRING("step"), RB_STRING("[count]"), RB_STRING("pause, then run count steps (1) at once"),
     0, 1, cmd_step},
    {RB_STRING("quit"), RB_STRING_NONE, RB_STRING("end the run"), 0, 0, cmd_quit},
    {RB_STRING("wait"), RB_STRING("<steps>"),
     RB_STRING("the next line after this many steps; from a connection it replies then, 1800 at "
               "most"),
     1, 1, cmd_wait},
};

/* ============================================================================
 * Start and stop
 * ========================================================================== */

void rb_app_commands_add(rb_app *app, const rb_command_desc *descs, u32 count) {
    RB_ASSERT(app != NULL);
    bool added = rb_commands_add_all(app->commands, descs, count, false);
    RB_ASSERT(added);
    (void)added;
}

bool rb_app_commands_start(rb_app *app, const rb_app_options *options) {
    RB_ASSERT(app != NULL && options != NULL);
    app->commands = rb_arena_push(&app->persistent, sizeof(rb_commands), _Alignof(rb_commands));
    if (app->commands == NULL) {
        return false;
    }
    if (!rb_commands_init(app->commands, rb_arena_allocator(&app->persistent))) {
        return false;
    }
    rb_app_commands_add(app, APP_COMMANDS, RB_ARRAY_COUNT(APP_COMMANDS));
    rb_app_asset_commands_add(app);
    rb_app_audio_commands_add(app);
    rb_app_input_commands_add(app);
    rb_app_screen_commands_add(app);
    rb_app_stats_commands_add(app);
    rb_app_renderer_commands_add(app);
    rb_app_window_commands_add(app);
    if (options->script_path.data != NULL) {
        if (!rb_command_script_load(&app->script, rb_heap_allocator(), options->script_path)) {
            return false;
        }
        app->has_script = true;
    }
    if (options->listen) {
        if (!rb_command_server_start(&app->server, options->port)) {
            return false;
        }
        app->listening = true;
    }
    return true;
}

void rb_app_commands_stop(rb_app *app) {
    RB_ASSERT(app != NULL);
    rb_app_capture_drop(app);
    if (app->listening) {
        rb_command_server_stop(&app->server);
        app->listening = false;
    }
    /* Kept until here, not freed when its last line ran: one place that frees it. */
    rb_command_script_unload(&app->script);
    app->has_script = false;
    if (app->commands != NULL) {
        rb_commands_deinit(app->commands);
    }
}

bool rb_app_register_commands(rb_app *app, const rb_command_desc *descs, u32 count) {
    RB_ASSERT(app != NULL);
    return rb_commands_add_all(app->commands, descs, count, true);
}

bool rb_app_register_command(rb_app *app, const rb_command_desc *desc) {
    RB_ASSERT(desc != NULL);
    return rb_app_register_commands(app, desc, 1);
}

/* ============================================================================
 * Each frame
 * ========================================================================== */

/* Until a wait, the end, or a quit. Replies go to stdout, the log to stderr and its file. */
static void app_run_script(rb_app *app) {
    if (app->script_waiting) {
        if (app->step_count < app->script_wait_until) {
            return;
        }
        app->script_waiting = false;
    }
    rb_string line;
    while (!app->script_waiting && !rb_app_is_quit_requested(app) &&
           rb_command_script_next(&app->script, &line)) {
        char from[32];
        snprintf(from, sizeof(from), "script:%u", app->script.line_number);
        app->running_script = true;
        rb_string reply =
            rb_commands_run(app->commands, line, rb_string_from_cstr(from), app->state, app);
        app->running_script = false;
        if (reply.data != NULL) {
            fwrite(reply.data, 1, reply.length, stdout);
            /* A reader on a pipe sees each reply now, not when the buffer fills. */
            fflush(stdout);
        }
    }
    if (!app->script_waiting && app->script.position >= app->script.text.length) {
        app->has_script = false;
        RB_LOG_INFO("Script finished at line %u", app->script.line_number);
    }
}

/* The connection's last line, if it was to be answered later. False: not yet. */
static bool app_answer_connection(rb_app *app) {
    if (app->capture != NULL) {
        if (!rb_app_capture_is_over(app)) {
            return false;
        }
        rb_app_capture_finish(app, rb_commands_deferred_begin(app->commands));
    } else if (app->connection_waiting) {
        /* A wait may last long: the next client must not wait for one that has left. */
        if (!rb_command_server_poll(&app->server)) {
            app->connection_waiting = false;
            rb_commands_deferred_drop(app->commands);
            return true;
        }
        bool over = app->step_count >= app->connection_wait_until;
        if (!over && !app->paused) {
            return false;
        }
        app->connection_waiting = false;
        rb_command_reply *reply = rb_commands_deferred_begin(app->commands);
        if (over) {
            rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("step"), app->step_count);
        } else {
            rb_command_reply_error(reply, "paused at step %" PRIu64 ", %" PRIu64 " before the end",
                                   app->step_count, app->connection_wait_until - app->step_count);
        }
    } else {
        return true;
    }
    rb_command_server_reply(&app->server, rb_commands_deferred_end(app->commands));
    return true;
}

static void app_run_server(rb_app *app) {
    while (app_answer_connection(app)) {
        rb_string              line = RB_STRING_NONE;
        rb_command_server_next next = rb_command_server_next_line(&app->server, &line);
        if (next == RB_COMMAND_SERVER_NEXT_NONE) {
            return;
        }
        rb_string from = RB_STRING("socket");
        rb_string reply = next == RB_COMMAND_SERVER_NEXT_LINE
                              ? rb_commands_run(app->commands, line, from, app->state, app)
                              : rb_commands_reject_long_line(app->commands, from);
        if (reply.data != NULL) {
            rb_command_server_reply(&app->server, reply);
        }
    }
}

void rb_app_commands_run(rb_app *app) {
    RB_ASSERT(app != NULL);
    if (app->has_script) {
        app_run_script(app);
    }
    if (app->listening && !rb_app_is_quit_requested(app)) {
        app_run_server(app);
    }
}
