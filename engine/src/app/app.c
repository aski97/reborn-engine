/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Application layer: startup, game loop, shutdown. */
#include <reborn/app/app.h>

#include <reborn/core/assert.h>
#include <reborn/core/clock.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>
#include <reborn/core/version.h>

#include <stddef.h>
#include <stdio.h>

#include "app/app_failure.h"
#include "app/app_state.h"
#include "app/frame_timing.h"
#include "asset/assets_internal.h"
#include "audio/audio_internal.h"
#include "core/file/file_internal.h"
#include "core/file/file_writer.h"
#include "core/log_internal.h"
#include "core/memory/memory_internal.h"
#include "core/os/os_console.h"
#include "core/os/os_file.h"
#include "core/utf8.h"
#include "renderer/renderer_internal.h"

/*
 * Longest frame delta the simulation sees. Longer gaps (suspend, a debugger
 * break, the Win32 modal loop while dragging) are dropped instead of being
 * replayed as a burst of steps; it also bounds the steps per frame, so an
 * update slower than its step slows the game down instead of spiraling.
 */
#define APP_FRAME_DELTA_NS_MAX (250 * RB_NS_PER_MS)

#define APP_UPDATE_RATE_MAX 1000u

/* ============================================================================
 * Configuration
 * ========================================================================== */

rb_app_config rb_app_config_make(void) {
    return (rb_app_config){
        .log = {.console_level = RB_LOG_LEVEL_INFO,
                .file_level = RB_LOG_LEVEL_INFO,
                .previous_files = 5},
        .log_root = RB_FILE_ROOT_SAVES,
        .window = {.title = RB_STRING("Reborn"), .width = 1280, .height = 720},
#if defined(RB_DEBUG)
        .renderer = {.validation = true, .vsync = RB_VSYNC_ON},
#else
        .renderer = {.validation = false, .vsync = RB_VSYNC_ON},
#endif
        .audio = {.latency_ms = RB_AUDIO_LATENCY_MS_DEFAULT},
        .update_rate = 60,
        /* Vsync, on by default, already paces the frames. */
        .max_fps = RB_APP_FPS_UNCAPPED,
        .state_size = 0,
        .state_align = _Alignof(max_align_t),
        .persistent_reserve = RB_MIB(256),
        .frame_reserve = RB_MIB(64),
    };
}

static rb_string app_text_or(rb_string text, rb_string fallback) {
    return text.data != NULL ? text : fallback;
}

/*
 * Every field as configure left it, before validation: whatever happens next,
 * the log shows what the engine received.
 */
static void app_log_config(const rb_app_config *config) {
    char cap[16] = "uncapped";
    if (config->max_fps != RB_APP_FPS_UNCAPPED) {
        snprintf(cap, sizeof(cap), "%u fps", config->max_fps);
    }
    rb_string title = app_text_or(config->window.title, RB_STRING("(no title)"));
    rb_string renderer = app_text_or(config->renderer.backend, RB_STRING("default"));
    rb_string audio = app_text_or(config->audio.backend, RB_STRING("auto"));
    char      state[32];
    char      persistent[32];
    char      frame[32];
    RB_LOG_INFO("Config: window \"" RB_STRING_FMT "\" %ux%u", RB_STRING_ARG(title),
                config->window.width, config->window.height);
    RB_LOG_INFO("Config: %u updates/s, frame cap %s", config->update_rate, cap);
    RB_LOG_INFO("Config: renderer backend " RB_STRING_FMT ", validation %s, vsync " RB_STRING_FMT,
                RB_STRING_ARG(renderer), config->renderer.validation ? "on" : "off",
                RB_STRING_ARG(rb_vsync_name(config->renderer.vsync)));
    RB_LOG_INFO("Config: audio backend " RB_STRING_FMT ", latency %u ms", RB_STRING_ARG(audio),
                config->audio.latency_ms);
    RB_LOG_INFO("Config: state %s aligned to %zu, arenas %s persistent + %s frame reserved",
                rb_memory_format_size(state, sizeof(state), config->state_size),
                config->state_align,
                rb_memory_format_size(persistent, sizeof(persistent), config->persistent_reserve),
                rb_memory_format_size(frame, sizeof(frame), config->frame_reserve));
    if (config->log.file_path.data != NULL) {
        RB_LOG_INFO("Config: log console " RB_STRING_FMT ", file \"" RB_STRING_FMT
                    "\" " RB_STRING_FMT ", %u earlier kept",
                    RB_STRING_ARG(rb_log_level_name(config->log.console_level)),
                    RB_STRING_ARG(config->log.file_path),
                    RB_STRING_ARG(rb_log_level_name(config->log.file_level)),
                    config->log.previous_files);
    } else {
        RB_LOG_INFO("Config: log console " RB_STRING_FMT ", no file",
                    RB_STRING_ARG(rb_log_level_name(config->log.console_level)));
    }
}

/* Logged and refused, not asserted: a game may have read the values from a file. */
bool rb_app_config_validate(const rb_app_config *config) {
    RB_ASSERT(config != NULL);
    bool ok = true;
    /* At 0 the step's length divides by zero; a huge rate would round it to 0 ns. */
    if (config->update_rate == 0 || config->update_rate > APP_UPDATE_RATE_MAX) {
        RB_LOG_ERROR("App config: update_rate %u is outside 1..%u", config->update_rate,
                     APP_UPDATE_RATE_MAX);
        ok = false;
    }
    if (config->state_align == 0 || (config->state_align & (config->state_align - 1)) != 0) {
        RB_LOG_ERROR("App config: state_align %zu is not a power of two", config->state_align);
        ok = false;
    }
    if (config->persistent_reserve == 0 || config->frame_reserve == 0) {
        RB_LOG_ERROR("App config: arena reservations must be above 0");
        ok = false;
    }
    if (!rb_renderer_config_validate(&config->renderer)) {
        ok = false;
    }
    if (!rb_audio_config_validate(&config->audio)) {
        ok = false;
    }
    if (config->window.title.data == NULL || config->window.width == 0 ||
        config->window.height == 0) {
        RB_LOG_ERROR("App config: the main window needs a title and a non-zero size");
        ok = false;
    }
    return ok;
}

/* ============================================================================
 * Startup and shutdown
 * ========================================================================== */

/*
 * Everything up to the game's init, each system after those it needs. False on
 * failure (logged), at the first one that does not start: what did start is
 * left running, for app_shutdown to stop.
 */
static bool app_startup(rb_app *app, const rb_app_config *config, const rb_app_options *options) {
    if (!rb_arena_init(&app->persistent, config->persistent_reserve) ||
        !rb_arena_init(&app->frame, config->frame_reserve)) {
        return false;
    }
    rb_allocator allocator = rb_arena_allocator(&app->persistent);
    app->platform = rb_platform_startup(allocator);
    if (app->platform == NULL) {
        return false;
    }
    app->window = rb_window_create(app->platform, &config->window);
    if (!rb_window_is_valid(app->platform, app->window)) {
        return false;
    }
    app->renderer = rb_renderer_startup(allocator, &config->renderer, app->platform, app->window);
    if (app->renderer == NULL) {
        return false;
    }
    app->audio = rb_audio_startup(allocator, &config->audio, NULL);
    if (app->audio == NULL) {
        return false;
    }
    /* The heap: it copies paths while the game runs, and the game may rewind this arena. */
    app->assets = rb_assets_startup(rb_heap_allocator(), app->renderer, app->audio);
    if (app->assets == NULL) {
        return false;
    }
    app->state = rb_arena_push(&app->persistent, config->state_size, config->state_align);
    if (app->state == NULL) {
        return false;
    }
    /* Last: a command may ask for any of the systems above. */
    return rb_app_commands_start(app, options);
}

static void app_log_arena(const char *name, const rb_arena *arena) {
    char peak[32];
    char reserved[32];
    RB_LOG_INFO("Arena %s: peak %s of %s reserved", name,
                rb_memory_format_size(peak, sizeof(peak), arena->peak),
                rb_memory_format_size(reserved, sizeof(reserved), arena->reserved));
}

/*
 * Once every system has given its memory back, and while the arenas still
 * exist to read their peaks. A leak is logged, not fatal: the run itself went
 * fine.
 */
static void app_log_memory(const rb_app *app) {
    rb_memory_log_report();
    app_log_arena("persistent", &app->persistent);
    app_log_arena("frame", &app->frame);
}

/*
 * The only way down, after a run and after a startup that stopped halfway: in
 * the opposite order, skipping what never started.
 */
static void app_shutdown(rb_app *app) {
    rb_app_commands_stop(app);
    rb_assets_shutdown(app->assets); /* NULL is fine, for the audio too */
    rb_audio_shutdown(app->audio);
    if (app->renderer != NULL) {
        rb_renderer_shutdown(app->renderer);
    }
    if (app->platform != NULL) {
        /* Closes the window too. */
        rb_platform_shutdown(app->platform);
    }
    /* What the game saved last, with the window gone: nobody watches it wait for the disk. */
    rb_file_writer_stop();
    app_log_memory(app);
    rb_arena_deinit(&app->frame);
    rb_arena_deinit(&app->persistent);
}

/* ============================================================================
 * Loop
 * ========================================================================== */

/* No default: -Wswitch then flags a reason added to the enum but not here. */
static const char *app_quit_reason_text(rb_app_quit_reason reason) {
    switch (reason) {
    case RB_APP_QUIT_REASON_NONE:
        return "none";
    case RB_APP_QUIT_REASON_WINDOW_CLOSED:
        return "main window close requested";
    case RB_APP_QUIT_REASON_GAME_REQUESTED:
        return "requested by the game";
    case RB_APP_QUIT_REASON_COMMAND:
        return "quit command";
    }
    return "unknown";
}

void rb_app_request_quit(rb_app *app, rb_app_quit_reason reason) {
    RB_ASSERT(reason != RB_APP_QUIT_REASON_NONE);
    if (!rb_app_is_quit_requested(app)) {
        app->quit_reason = reason;
        RB_LOG_INFO("Quit: %s", app_quit_reason_text(reason));
    }
}

static void app_deliver_events(rb_app *app) {
    rb_event event;
    while (rb_platform_poll_event(app->platform, &event)) {
        if (app->callbacks->on_event != NULL) {
            app->callbacks->on_event(app->state, app, &event);
        }
        if (event.type == RB_EVENT_WINDOW_CLOSE_REQUESTED && event.window.id == app->window.id) {
            rb_app_request_quit(app, RB_APP_QUIT_REASON_WINDOW_CLOSED);
        }
    }
}

/* The input as of now: the input's age in the frame statistics counts from here. */
static void app_pump(rb_app *app) {
    rb_platform_pump(app->platform);
    app->last_pump_ns = rb_time_now();
}

/* Without the injected input: that waits for a step. */
void rb_app_pump_events(rb_app *app) {
    app_pump(app);
    app_deliver_events(app);
}

/*
 * Pump, events, update. Pumping per step, not per frame, makes rb_key_was_pressed
 * cover exactly the time since the previous update: a frame with two steps does
 * not report a press twice, a frame with none does not lose it.
 */
static void app_run_step(rb_app *app) {
    app_pump(app);
    /* After the pump, which clears the edges, and before the events go out. */
    rb_app_input_apply(app);
    app_deliver_events(app);
    /* Every event of the step was still delivered; only the update is skipped. */
    if (rb_app_is_quit_requested(app)) {
        return;
    }
    app->callbacks->update(app->state, app, app->step_dt);
    ++app->step_count;
}

void rb_app_step(rb_app *app) {
    /* What is logged inside belongs to the step being run, not yet counted. */
    rb_log_set_frame(app->frame_count, app->step_count + 1);
    app_run_step(app);
    rb_log_set_frame(app->frame_count, app->step_count);
}

/*
 * Nothing to show while minimized or without a swapchain: false, and the
 * simulation keeps going. Also rebuilds the swapchain after a resize. With
 * vsync, begin waits for a free image: that paces the loop.
 */
static bool app_begin_frame(rb_app *app, rb_frame_sample *sample) {
    u64  start = rb_time_now();
    bool visible = rb_renderer_begin_frame(app->renderer);
    sample->wait_ns += rb_time_now() - start;
    return visible;
}

static void app_loop(rb_app *app, const rb_app_config *config) {
    u64 step_ns = RB_NS_PER_S / config->update_rate;
    u64 frame_ns = config->max_fps == RB_APP_FPS_UNCAPPED ? 0 : RB_NS_PER_S / config->max_fps;

    u64            now = rb_time_now();
    rb_step_clock  clock;
    rb_frame_pacer pacer;
    rb_step_clock_init(&clock, step_ns, APP_FRAME_DELTA_NS_MAX, now);
    rb_frame_pacer_init(&pacer, frame_ns, now);
    rb_frame_stats_init(&app->frame_stats, RB_NS_PER_S, now);
    u64 frame_start = now;
    /* Before the first pump, the input is as old as the loop. */
    app->last_pump_ns = now;
    RB_LOG_DEBUG("Loop started");

    while (!rb_app_is_quit_requested(app)) {
        rb_frame_sample sample = {0};
        u64             steps_before = app->step_count;
        rb_arena_reset(&app->frame);
        /* Other threads' log records: at most a frame late. */
        rb_log_drain();
        /* What the audio thread reported: the device that plays. */
        rb_audio_update(app->audio);
        /* Before the steps: a pause, a step or a quit takes effect in this very frame. */
        rb_app_commands_run(app);
        if (rb_app_is_quit_requested(app)) {
            break;
        }

        /*
         * Late sampling: the frame's waits (the GPU, a free image) before the
         * pump, so no wait ages the input the frame draws. The swapchain is
         * then sized from the previous pump: a resize this pump sees is applied
         * at the next begin.
         */
        bool late = app->input_sampling == RB_APP_INPUT_SAMPLING_LATE;
        bool visible = late && app_begin_frame(app, &sample);
        if (visible) {
            /* Until render: a draw in an update stops on an assert, as with early sampling. */
            rb_renderer_set_draws_allowed(app->renderer, false);
        }

        u64 update_start = rb_time_now();
        if (app->paused) {
            /* The window stays responsive and can be closed; the game's time stands still. */
            rb_step_clock_hold(&clock, rb_time_now());
            rb_app_pump_events(app);
        } else {
            rb_step_clock_advance(&clock, rb_time_now());
            while (!rb_app_is_quit_requested(app) && rb_step_clock_consume(&clock)) {
                rb_app_step(app);
            }
        }
        sample.update_ns = rb_time_now() - update_start;
        if (!late && !rb_app_is_quit_requested(app)) {
            visible = app_begin_frame(app, &sample);
        }
        /* A frame begun before a step asked to quit holds an image: it is still ended. */
        if (rb_app_is_quit_requested(app) && !visible) {
            break;
        }

        if (visible) {
            rb_renderer_set_draws_allowed(app->renderer, true);
            u64 render_start = rb_time_now();
            if (app->callbacks->render != NULL) {
                app->callbacks->render(app->state, app, rb_step_clock_alpha(&clock));
            }
            u64 render_end = rb_time_now();
            sample.render_ns = render_end - render_start;
            sample.rendered = true;
            sample.input_age_ns = render_end - app->last_pump_ns;
            rb_renderer_end_frame(app->renderer);
            rb_renderer_frame_counts counts = rb_renderer_get_frame_counts(app->renderer);
            sample.draws = counts.draws;
            sample.batches = counts.batches;
        }
        ++app->frame_count;
        rb_log_set_frame(app->frame_count, app->step_count);
        if (rb_app_is_quit_requested(app)) {
            break;
        }

        now = rb_time_now();
        u64 wait = rb_frame_pacer_wait(&pacer, now);
        if (!visible) {
            /*
             * Even uncapped: without a render, frames before the next step are
             * empty spins. Paused, no step is due: wake once per step's time
             * for commands and window events.
             */
            u64 next_step = app->paused ? now + step_ns : rb_step_clock_next_step_at(&clock);
            if (next_step > now && next_step - now > wait) {
                wait = next_step - now;
            }
        }
        rb_time_sleep(wait);

        /* The sleep as measured, overshoot included: it is waiting, not work. */
        u64 next_start = rb_time_now();
        sample.wait_ns += next_start - now;
        sample.interval_ns = next_start - frame_start;
        sample.steps = (u32)(app->step_count - steps_before);
        rb_frame_stats_add(&app->frame_stats, &sample, next_start);
        frame_start = next_start;
    }
}

/* ============================================================================
 * Run
 * ========================================================================== */

/* Everything between logger startup and shutdown. */
static int app_run_logged(const rb_app_callbacks *callbacks, const rb_app_config *config,
                          const rb_app_options *options) {
    app_log_config(config);
    if (!rb_app_config_validate(config)) {
        RB_LOG_FATAL("App config is invalid");
        return 1;
    }

    rb_app app = {.callbacks = callbacks,
                  .step_dt = rb_time_to_seconds(RB_NS_PER_S / config->update_rate)};
    if (!app_startup(&app, config, options)) {
        RB_LOG_FATAL("App startup failed");
        app_shutdown(&app);
        return 1;
    }
    RB_LOG_INFO("App started");

    if (callbacks->init != NULL) {
        RB_LOG_DEBUG("Game init");
        if (!callbacks->init(app.state, &app)) {
            RB_LOG_FATAL("App init failed");
            app_shutdown(&app);
            return 1;
        }
    }

    /* A quit from init skips the loop entirely: no "Loop started" for a loop that never runs. */
    u64 start = rb_time_now();
    if (!rb_app_is_quit_requested(&app)) {
        app_loop(&app, config);
    }
    f64 seconds = rb_time_to_seconds(rb_time_now() - start);

    if (callbacks->shutdown != NULL) {
        RB_LOG_DEBUG("Game shutdown");
        callbacks->shutdown(app.state, &app);
    }
    RB_LOG_INFO("App stopped after %.2f s: %llu frames, %llu steps", seconds,
                (unsigned long long)app.frame_count, (unsigned long long)app.step_count);
    app_shutdown(&app);
    return 0;
}

/*
 * Where relative paths go: the user's from the current directory, the game's
 * assets from the folder next to the executable, the saves from the player's
 * folder. A failure logs itself and is no reason to stop: a game without assets
 * or saves never needs them; it shows as "?".
 */
static void app_log_folders(void) {
    static const rb_file_root roots[] = {RB_FILE_ROOT_CURRENT, RB_FILE_ROOT_ASSETS,
                                         RB_FILE_ROOT_SAVES};
    char                      data[RB_ARRAY_COUNT(roots)][RB_FILE_PATH_MAX];
    rb_string                 folders[RB_ARRAY_COUNT(roots)];
    for (usize i = 0; i < RB_ARRAY_COUNT(roots); ++i) {
        folders[i] = rb_file_root_path(roots[i], data[i], sizeof(data[i]));
        if (folders[i].data == NULL) {
            folders[i] = RB_STRING("?");
        }
    }
    RB_LOG_INFO("Folders: current " RB_STRING_FMT ", assets " RB_STRING_FMT
                ", saves " RB_STRING_FMT,
                RB_STRING_ARG(folders[0]), RB_STRING_ARG(folders[1]), RB_STRING_ARG(folders[2]));
}

/* What the error box tells of a run that could not start, filled in as the run learns it. */
typedef struct app_report {
    rb_app_failure failure;
    rb_string      title;    /* the game's; none until configure has run */
    rb_string      log_path; /* in log_path_data; none: no log file */
    char           log_path_data[RB_FILE_PATH_MAX];
} app_report;

/* From the command line on: everything rb_app_run does after the version check. */
static int app_run_args(const rb_app_callbacks *callbacks, int argc, char **argv,
                        app_report *report) {
    /* Before configure: a mistyped option stops the run before anything starts. */
    rb_app_options     options;
    rb_app_args_result args = rb_app_parse_args(argc, argv, &options);
    if (args != RB_APP_ARGS_RUN) {
        return args == RB_APP_ARGS_HELP ? 0 : 1;
    }
    /* Before anything can read a save: made absolute against the folder the run starts in. */
    if (options.save_dir.data != NULL && !rb_file_set_saves_dir(options.save_dir)) {
        return 1;
    }

    /* Before the logger, so configure can choose its outputs; its own logs go to stderr. */
    rb_app_config config = rb_app_config_make();
    bool          configured = callbacks->configure == NULL || callbacks->configure(&config);
    report->title = config.window.title;
    if (!configured) {
        RB_LOG_FATAL("App configure failed");
        return 1;
    }

    /* The full path from here on: what the log says of itself is where to find it. */
    if (config.log.file_path.data != NULL) {
        config.log.file_path =
            rb_file_prepare_path(config.log_root, config.log.file_path, report->log_path_data);
    }
    /* A file that cannot be opened is no reason to stop: the console is added anyway. */
    if (!rb_app_failure_start_logger(&report->failure, &config.log)) {
        RB_LOG_WARN("Logger startup failed: continuing with the console only");
        config.log.file_path = RB_STRING_NONE;
    }
    /* None when there is no file: the error box must not send anyone to one that is not there. */
    report->log_path = config.log.file_path;
    RB_LOG_INFO("Reborn Engine v" RB_STRING_FMT, RB_STRING_ARG(rb_version_string()));
    app_log_folders();

    int code = app_run_logged(callbacks, &config, &options);

    RB_LOG_INFO("Exiting with code %d", code);
    rb_log_shutdown();
    return code;
}

/* The version check, then the run. */
static int app_run_versioned(const rb_app_callbacks *callbacks, int argc, char **argv,
                             u32 header_version, app_report *report) {
    /*
     * First, before reading the callbacks: with other headers even the layout
     * of rb_app_callbacks and rb_app_config may differ. The logger is not
     * started yet, so this goes to stderr only.
     */
    if (header_version != RB_VERSION_NUMBER) {
        RB_LOG_FATAL(
            "Version mismatch: game built with headers %u.%u.%u, engine library " RB_STRING_FMT,
            header_version >> 22, (header_version >> 12) & 0x3ffu, header_version & 0xfffu,
            RB_STRING_ARG(rb_version_string()));
        return 1;
    }
    RB_ASSERT(callbacks->update != NULL);

    /*
     * On Windows main's argv is in the ANSI code page: a path in it would not be
     * UTF-8. The copy lives until the run ends: the options point into it.
     */
    int    utf8_argc = argc;
    char **utf8_argv = rb_os_args_utf8(argc, argv, &utf8_argc);
    int    code = app_run_args(callbacks, utf8_argc, utf8_argv, report);
    rb_os_args_free(argv, utf8_argv);
    return code;
}

int rb_app_run_checked(const rb_app_callbacks *callbacks, int argc, char **argv,
                       u32 header_version) {
    RB_ASSERT(callbacks != NULL);
    RB_ASSERT(argc >= 0 && (argc == 0 || argv != NULL));
    /* Before the first line anything may write. */
    bool console = rb_os_console_attach();
    /* A run before this one, in the same process, left its last frame. */
    rb_log_set_frame(0, 0);

    app_report report = {0};
    rb_app_failure_watch(&report.failure);
    int code = app_run_versioned(callbacks, argc, argv, header_version, &report);
    rb_app_failure_unwatch(&report.failure);
    /* What configure asked for, in a run that stopped before there was an app to shut down. */
    rb_file_writer_stop();
    /*
     * Without a console a failed start would look like a double click that did
     * nothing. With one, a script or an agent may be waiting for the exit code:
     * a box would hold it until someone clicked.
     */
    if (code != 0 && !console) {
        char text[RB_OS_ERROR_TEXT_MAX];
        rb_app_failure_text(&report.failure, report.title, report.log_path, text, sizeof(text));
        char title[128];
        rb_utf8_copy(title, sizeof(title), app_text_or(report.title, RB_STRING("Reborn")));
        rb_os_show_error(title, text);
    }
    return code;
}

/* ============================================================================
 * Accessors
 * ========================================================================== */

rb_platform *rb_app_get_platform(rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->platform;
}

rb_window rb_app_get_window(const rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->window;
}

rb_vec2 rb_app_get_window_pixels(const rb_app *app) {
    RB_ASSERT(app != NULL);
    rb_window_size size = rb_window_get_size(app->platform, app->window);
    return (rb_vec2){(f32)size.pixel_width, (f32)size.pixel_height};
}

rb_renderer *rb_app_get_renderer(rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->renderer;
}

rb_audio *rb_app_get_audio(rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->audio;
}

rb_assets *rb_app_get_assets(rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->assets;
}

rb_arena *rb_app_get_persistent_arena(rb_app *app) {
    RB_ASSERT(app != NULL);
    return &app->persistent;
}

rb_arena *rb_app_get_frame_arena(rb_app *app) {
    RB_ASSERT(app != NULL);
    return &app->frame;
}

/* The heap, which the header leaves unsaid: games do not depend on it, so it can change. */
rb_allocator rb_app_get_allocator(rb_app *app) {
    RB_ASSERT(app != NULL);
    return rb_heap_allocator();
}

void rb_app_quit(rb_app *app) {
    RB_ASSERT(app != NULL);
    rb_app_request_quit(app, RB_APP_QUIT_REASON_GAME_REQUESTED);
}

bool rb_app_is_paused(const rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->paused;
}

bool rb_app_is_real_input_enabled(const rb_app *app) {
    RB_ASSERT(app != NULL);
    return !rb_platform_common_of_const(app->platform)->input.real_input_off;
}

u64 rb_app_get_step_index(const rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->step_count;
}

void rb_app_set_input_sampling(rb_app *app, rb_app_input_sampling sampling) {
    RB_ASSERT(app != NULL);
    RB_ASSERT(sampling == RB_APP_INPUT_SAMPLING_LATE || sampling == RB_APP_INPUT_SAMPLING_EARLY);
    if (sampling != app->input_sampling) {
        app->input_sampling = sampling;
        RB_LOG_INFO("Input sampling: %s", sampling == RB_APP_INPUT_SAMPLING_LATE
                                              ? "late, after the frame's waits"
                                              : "early, before the frame's waits");
    }
}

rb_app_input_sampling rb_app_get_input_sampling(const rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->input_sampling;
}

rb_app_frame_stats rb_app_get_frame_stats(const rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->frame_stats.published;
}
