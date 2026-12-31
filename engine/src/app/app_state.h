/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The application's state, shared by the loop (app.c) and the engine's
 * commands (the other app_*.c). Engine code only: games see rb_app as opaque.
 */
#ifndef RB_APP_APP_STATE_H
#define RB_APP_APP_STATE_H

#include <reborn/app/app.h>

#include "app/app_internal.h"
#include "app/frame_stats.h"
#include "app/input_queue.h"
#include "command/command_internal.h"
#include "command/command_server.h"

/* Why the loop ends. */
typedef enum rb_app_quit_reason {
    RB_APP_QUIT_REASON_NONE,           /* still running */
    RB_APP_QUIT_REASON_WINDOW_CLOSED,  /* close requested on the main window */
    RB_APP_QUIT_REASON_GAME_REQUESTED, /* rb_app_quit */
    RB_APP_QUIT_REASON_COMMAND,        /* the quit command */
} rb_app_quit_reason;

/* A screen.capture whose file a thread is writing (app_screen.c). */
typedef struct rb_app_capture rb_app_capture;

struct rb_app {
    const rb_app_callbacks *callbacks;
    void                   *state;
    rb_arena                persistent;
    rb_arena                frame;
    rb_platform            *platform;
    rb_window               window;
    rb_renderer            *renderer;
    rb_audio               *audio;
    rb_assets              *assets;
    rb_app_quit_reason      quit_reason;
    f64                     step_dt; /* seconds per fixed step */
    /*
     * What the commands answer with and the log's lines carry
     * (rb_log_set_frame). Frames count loop iterations, rendered or not.
     */
    u64 frame_count;
    u64 step_count;

    /* Commands. */
    bool              paused;
    rb_commands      *commands; /* from the persistent arena: large */
    bool              listening;
    rb_command_server server;
    bool              has_script; /* lines left to run */
    rb_command_script script;
    bool              script_waiting;
    u64               script_wait_until; /* the step count that ends the wait */
    bool              running_script;    /* the command running came from the script */
    /*
     * What the connection's last line is answered after, one or the other: its
     * next lines wait for it (rb_command_reply_defer).
     */
    bool            connection_waiting;
    u64             connection_wait_until; /* the step count that ends the wait */
    rb_app_capture *capture;               /* NULL: none */

    rb_input_queue input_queue;

    /* Frame statistics, fed by the loop. */
    rb_frame_stats frame_stats;

    /* Input latency: when the loop pumps, and when it last did. */
    rb_app_input_sampling input_sampling;
    u64                   last_pump_ns;
};

RB_INLINE bool rb_app_is_quit_requested(const rb_app *app) {
    return app->quit_reason != RB_APP_QUIT_REASON_NONE;
}

/* Only the first request counts: it is the one that ends the loop. */
void rb_app_request_quit(rb_app *app, rb_app_quit_reason reason);

/* A step without its injected input and its update: the pump, then the events delivered. */
void rb_app_pump_events(rb_app *app);

/* One fixed step: pump, events, update. */
void rb_app_step(rb_app *app);

/*
 * The registry with the engine's commands, the script and the server, as the
 * options ask. False on failure (logged): a missing script, a port in use.
 */
bool rb_app_commands_start(rb_app *app, const rb_app_options *options);
void rb_app_commands_stop(rb_app *app);

/* Once per frame, before the steps: the script's next lines, then what the server received. */
void rb_app_commands_run(rb_app *app);

/*
 * A table of the engine's own commands into the registry. Refused only for a
 * mistake in the table itself: asserted, not returned.
 */
void rb_app_commands_add(rb_app *app, const rb_command_desc *descs, u32 count);

/* The screen.* commands (app_screen.c), into the registry. */
void rb_app_screen_commands_add(rb_app *app);

/* Whether the file of `app->capture` is written, or has failed. */
bool rb_app_capture_is_over(const rb_app *app);

/* The answer to its line; the capture is then freed. Waits for the file if it is not over. */
void rb_app_capture_finish(rb_app *app, rb_command_reply *reply);

/* At the end of the run: waits for the file, if one is being written, with nobody to answer. */
void rb_app_capture_drop(rb_app *app);

/* stats, memory.stats, thread.stats (app_stats.c), into the registry. */
void rb_app_stats_commands_add(rb_app *app);

/* renderer.info, renderer.vsync (app_renderer.c), into the registry. */
void rb_app_renderer_commands_add(rb_app *app);

/* The audio.* commands (app_audio.c), into the registry. */
void rb_app_audio_commands_add(rb_app *app);

/* assets.list (app_assets.c), into the registry. */
void rb_app_asset_commands_add(rb_app *app);

/* The input.* commands (app_input.c), into the registry. */
void rb_app_input_commands_add(rb_app *app);

/* The window.* commands (app_window.c), into the registry. */
void rb_app_window_commands_add(rb_app *app);

/* Right after a step's pump: the injections due by this step. */
void rb_app_input_apply(rb_app *app);

#endif /* RB_APP_APP_STATE_H */
