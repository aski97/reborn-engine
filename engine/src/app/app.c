/* Application layer: startup, game loop, shutdown (ADR 0011). */
#include <reborn/app.h>

#include <reborn/assert.h>
#include <reborn/clock.h>
#include <reborn/file.h>
#include <reborn/log.h>
#include <reborn/version.h>

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "app/app_failure.h"
#include "app/app_state.h"
#include "app/frame_timing.h"
#include "audio/audio_internal.h"
#include "file/file_internal.h"
#include "memory/memory_internal.h"
#include "platform/platform_os.h"
#include "renderer/renderer_internal.h"

/*
 * Longest frame delta the simulation sees. Longer gaps (suspend, a debugger
 * break, the Win32 modal loop while dragging) are dropped instead of being
 * replayed as a burst of steps; it also bounds the steps per frame, so an
 * update slower than its step slows the game down instead of spiralling.
 */
#define APP_MAX_FRAME_DELTA_NS (250 * RB_NS_PER_MS)

#define APP_MAX_UPDATE_RATE 1000u

/* ============================================================================
 * Configuration
 * ========================================================================== */

rb_app_config rb_app_default_config(void) {
    return (rb_app_config){
        .log = {.console_level = RB_LOG_LEVEL_INFO, .file_level = RB_LOG_LEVEL_INFO},
        .log_root = RB_FILE_ROOT_SAVES,
        .window = {.title = "Reborn", .width = 1280, .height = 720},
#if defined(RB_DEBUG)
        .renderer = {.validation = true, .vsync = RB_VSYNC_ON},
#else
        .renderer = {.validation = false, .vsync = RB_VSYNC_ON},
#endif
        .audio = {.backend = NULL, .latency_ms = RB_AUDIO_LATENCY_MS_DEFAULT},
        .update_rate = 60,
        /* The present paces frames with vsync (ADR 0013, X2). */
        .max_fps = RB_APP_FPS_UNCAPPED,
        .state_size = 0,
        .state_align = _Alignof(max_align_t),
        .persistent_reserve = RB_MIB(256),
        .frame_reserve = RB_MIB(64),
    };
}

/*
 * Every field as configure left it, before validation: whatever happens next,
 * the log shows what the engine received (one day from a file).
 */
static void app_log_config(const rb_app_config *config) {
    char cap[16] = "uncapped";
    if (config->max_fps != RB_APP_FPS_UNCAPPED) {
        snprintf(cap, sizeof(cap), "%u fps", config->max_fps);
    }
    char state[32];
    char persistent[32];
    char frame[32];
    RB_LOG_INFO("Config: window \"%s\" %ux%u",
                config->window.title != NULL ? config->window.title : "(no title)",
                config->window.width, config->window.height);
    RB_LOG_INFO("Config: %u updates/s, frame cap %s", config->update_rate, cap);
    RB_LOG_INFO("Config: renderer validation %s, vsync %s",
                config->renderer.validation ? "on" : "off", rb_vsync_name(config->renderer.vsync));
    RB_LOG_INFO("Config: audio backend %s, latency %u ms",
                config->audio.backend != NULL ? config->audio.backend : "auto",
                config->audio.latency_ms);
    RB_LOG_INFO("Config: state %s aligned to %zu, arenas %s persistent + %s frame reserved",
                rb_memory_format_size(state, sizeof(state), config->state_size),
                config->state_align,
                rb_memory_format_size(persistent, sizeof(persistent), config->persistent_reserve),
                rb_memory_format_size(frame, sizeof(frame), config->frame_reserve));
    if (config->log.file_path != NULL) {
        RB_LOG_INFO("Config: log console %s, file \"%s\" %s",
                    rb_log_level_name(config->log.console_level), config->log.file_path,
                    rb_log_level_name(config->log.file_level));
    } else {
        RB_LOG_INFO("Config: log console %s, no file",
                    rb_log_level_name(config->log.console_level));
    }
}

/* Values may one day come from a file: logged and refused, not asserted. */
bool rb_app_config_validate(const rb_app_config *config) {
    RB_ASSERT(config != NULL);
    bool ok = true;
    /* Above the bound a step would round to under a microsecond, or to 0 ns. */
    if (config->update_rate == 0 || config->update_rate > APP_MAX_UPDATE_RATE) {
        RB_LOG_ERROR("App config: update_rate %u is outside 1..%u", config->update_rate,
                     APP_MAX_UPDATE_RATE);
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
    if ((u32)config->renderer.vsync >= RB_VSYNC_COUNT) {
        RB_LOG_ERROR("App config: renderer vsync %d is not an rb_vsync",
                     (int)config->renderer.vsync);
        ok = false;
    }
    if (!rb_audio_config_validate(&config->audio)) {
        ok = false;
    }
    if (config->window.title == NULL || config->window.width == 0 || config->window.height == 0) {
        RB_LOG_ERROR("App config: the main window needs a title and a non-zero size");
        ok = false;
    }
    return ok;
}

/* ============================================================================
 * Startup and shutdown
 * ========================================================================== */

/*
 * Everything up to the game's init. On failure, whatever was started is
 * stopped again: the caller only has to report.
 */
static bool app_startup(rb_app *app, const rb_app_config *config) {
    if (!rb_arena_create(&app->persistent, config->persistent_reserve)) {
        return false;
    }
    if (!rb_arena_create(&app->frame, config->frame_reserve)) {
        rb_arena_destroy(&app->persistent);
        return false;
    }
    app->platform = rb_platform_startup(rb_arena_allocator(&app->persistent));
    if (app->platform != NULL) {
        app->window = rb_window_create(app->platform, &config->window);
        if (rb_window_is_valid(app->platform, app->window)) {
            app->renderer = rb_renderer_startup(rb_arena_allocator(&app->persistent),
                                                &config->renderer, app->platform, app->window);
            if (app->renderer != NULL) {
                app->audio =
                    rb_audio_startup(rb_arena_allocator(&app->persistent), &config->audio, NULL);
                if (app->audio != NULL) {
                    app->state =
                        rb_arena_push(&app->persistent, config->state_size, config->state_align);
                    if (app->state != NULL) {
                        return true;
                    }
                    rb_audio_shutdown(app->audio);
                }
                rb_renderer_shutdown(app->renderer);
            }
            rb_window_destroy(app->platform, app->window);
        }
        rb_platform_shutdown(app->platform);
    }
    rb_arena_destroy(&app->frame);
    rb_arena_destroy(&app->persistent);
    return false;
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
 * exist to read their peaks (ADR 0012). A leak is logged, not fatal: the run
 * itself went fine.
 */
static void app_log_memory(const rb_app *app) {
    rb_memory_log_report();
    app_log_arena("persistent", &app->persistent);
    app_log_arena("frame", &app->frame);
}

static void app_shutdown(rb_app *app) {
    rb_app_commands_stop(app);
    rb_audio_shutdown(app->audio);
    rb_renderer_shutdown(app->renderer);
    rb_window_destroy(app->platform, app->window);
    rb_platform_shutdown(app->platform);
    app_log_memory(app);
    rb_arena_destroy(&app->frame);
    rb_arena_destroy(&app->persistent);
}

/* ============================================================================
 * Loop
 * ========================================================================== */

/* No default: -Wswitch then flags a reason added to the enum but not here. */
static const char *app_quit_reason_text(app_quit_reason reason) {
    switch (reason) {
    case APP_QUIT_NONE:
        return "none";
    case APP_QUIT_WINDOW_CLOSED:
        return "main window close requested";
    case APP_QUIT_GAME_REQUESTED:
        return "requested by the game";
    case APP_QUIT_COMMAND:
        return "quit command";
    }
    return "unknown";
}

void rb_app_request_quit(rb_app *app, app_quit_reason reason) {
    RB_ASSERT(reason != APP_QUIT_NONE);
    if (!rb_app_quit_requested(app)) {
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
            rb_app_request_quit(app, APP_QUIT_WINDOW_CLOSED);
        }
    }
}

/* The input as of now: the input's age in the frame statistics counts from here (ADR 0037). */
static void app_pump(rb_app *app) {
    rb_platform_pump(app->platform);
    app->last_pump_ns = rb_time_now();
}

/* Without the injected input: that waits for a step (ADR 0023). */
void rb_app_pump_events(rb_app *app) {
    app_pump(app);
    app_deliver_events(app);
}

/*
 * One fixed step: pump, events, update (ADR 0011, D1). Pumping per step, not
 * per frame, makes rb_key_was_pressed cover exactly the time since the
 * previous update: a frame with two steps does not report a press twice, a
 * frame with none does not lose it.
 */
void rb_app_step(rb_app *app) {
    app_pump(app);
    /* After the pump, which clears the edges, and before the events go out (ADR 0023, B1). */
    rb_app_input_apply(app);
    app_deliver_events(app);
    /* Every event of the step was still delivered; only the update is skipped. */
    if (rb_app_quit_requested(app)) {
        return;
    }
    app->callbacks->update(app->state, app, app->step_dt);
    ++app->step_count;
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
    rb_step_clock_init(&clock, step_ns, APP_MAX_FRAME_DELTA_NS, now);
    rb_frame_pacer_init(&pacer, frame_ns, now);
    rb_frame_stats_init(&app->frame_stats, RB_NS_PER_S, now);
    u64 frame_start = now;
    /* Before the first pump, the input is as old as the loop. */
    app->last_pump_ns = now;
    RB_LOG_DEBUG("Loop started");

    while (!rb_app_quit_requested(app)) {
        /* What the frame statistics need (ADR 0025): a few clock reads per frame. */
        rb_frame_sample sample = {0};
        u64             steps_before = app->step_count;
        rb_arena_reset(&app->frame);
        /* Other threads' log records (ADR 0033): at most a frame late. */
        rb_log_drain();
        /* What the audio thread reported: the device that plays (ADR 0036). */
        rb_audio_update(app->audio);
        /* Before the steps: a pause, a step or a quit takes effect in this very frame. */
        rb_app_commands_run(app);
        if (rb_app_quit_requested(app)) {
            break;
        }

        /*
         * Late sampling (ADR 0037): the frame's waits (the GPU, a free image)
         * before the pump, so no wait ages the input the frame draws. The
         * swapchain is then sized from the previous pump: a resize this pump
         * sees is applied at the next begin.
         */
        bool late = app->input_sampling == RB_APP_INPUT_SAMPLING_LATE;
        bool visible = late && app_begin_frame(app, &sample);

        u64 update_start = rb_time_now();
        if (app->paused) {
            /* The window stays responsive and can be closed; the game's time stands still. */
            rb_step_clock_hold(&clock, rb_time_now());
            rb_app_pump_events(app);
        } else {
            rb_step_clock_advance(&clock, rb_time_now());
            while (!rb_app_quit_requested(app) && rb_step_clock_consume(&clock)) {
                rb_app_step(app);
            }
        }
        sample.update_ns = rb_time_now() - update_start;
        if (!late && !rb_app_quit_requested(app)) {
            visible = app_begin_frame(app, &sample);
        }
        /* A frame begun before a step asked to quit holds an image: it is still ended. */
        if (rb_app_quit_requested(app) && !visible) {
            break;
        }

        if (visible) {
            u64 render_start = rb_time_now();
            if (app->callbacks->render != NULL) {
                app->callbacks->render(app->state, app, rb_step_clock_alpha(&clock));
            }
            u64 render_end = rb_time_now();
            sample.render_ns = render_end - render_start;
            sample.rendered = true;
            sample.input_age_ns = render_end - app->last_pump_ns;
            rb_renderer_end_frame(app->renderer);
        }
        ++app->frame_count;
        if (rb_app_quit_requested(app)) {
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
    if (!app_startup(&app, config)) {
        RB_LOG_FATAL("App startup failed");
        return 1;
    }
    /* Before init, which registers the game's commands. */
    if (!rb_app_commands_start(&app, options)) {
        RB_LOG_FATAL("App startup failed: commands");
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
    if (!rb_app_quit_requested(&app)) {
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
 * Where relative paths go (ADR 0032, 0046): the user's from the current
 * directory, the game's assets from the folder next to the executable, the
 * saves from the player's folder. A failure logs itself and is no reason to
 * stop: a game without assets or saves never needs them; it shows as "?".
 */
static void app_log_folders(void) {
    static const rb_file_root roots[] = {RB_FILE_ROOT_CURRENT, RB_FILE_ROOT_ASSETS,
                                         RB_FILE_ROOT_SAVES};
    char                      folders[RB_ARRAY_COUNT(roots)][RB_FILE_PATH_MAX];
    for (usize i = 0; i < RB_ARRAY_COUNT(roots); ++i) {
        if (rb_file_root_path(roots[i], folders[i], sizeof(folders[i])) == 0) {
            memcpy(folders[i], "?", 2);
        }
    }
    RB_LOG_INFO("Folders: current %s, assets %s, saves %s", folders[0], folders[1], folders[2]);
}

/*
 * From the command line on: everything rb_app_run does after the version
 * check. `console`: someone can read stdout and stderr.
 */
static int app_run_args(const rb_app_callbacks *callbacks, int argc, char **argv, bool console) {
    /* Before configure: a mistyped option stops the run before anything starts. */
    rb_app_options     options;
    rb_app_args_result args = rb_app_parse_args(argc, argv, &options);
    if (args != RB_APP_ARGS_RUN) {
        return args == RB_APP_ARGS_HELP ? 0 : 1;
    }
    /* Before anything can read a save: made absolute against the folder the run starts in. */
    if (options.save_dir != NULL && !rb_file_set_saves_dir(options.save_dir)) {
        return 1;
    }

    /* Before the logger, so configure can choose its outputs; its own logs go to stderr. */
    rb_app_config config = rb_app_default_config();
    if (callbacks->configure != NULL && !callbacks->configure(&config)) {
        RB_LOG_FATAL("App configure failed");
        return 1;
    }

    /* The full path from here on: what the log says of itself is where to find it. */
    char log_path[RB_FILE_PATH_MAX];
    if (config.log.file_path != NULL) {
        bool prepared = rb_file_prepare_path(config.log_root, config.log.file_path, log_path);
        config.log.file_path = prepared ? log_path : NULL;
    }
    /* A file that cannot be opened is no reason to stop: the console is added anyway. */
    if (!rb_log_startup(&config.log)) {
        RB_LOG_WARN("Logger startup failed: continuing with the console only");
        /* Nobody is sent to read a file that is not there. */
        config.log.file_path = NULL;
    }
    rb_app_failure failure = {0};
    rb_log_add_sink(rb_app_failure_sink, &failure, RB_LOG_LEVEL_ERROR);
    RB_LOG_INFO("Reborn Engine v%s", rb_version_string());
    app_log_folders();

    int code = app_run_logged(callbacks, &config, &options);

    RB_LOG_INFO("Exiting with code %d", code);
    rb_log_remove_sink(rb_app_failure_sink, &failure);
    rb_log_shutdown();
    /*
     * Without a console a failed start would look like a double click that did
     * nothing. With one, a script or an agent may be waiting for the exit code:
     * a box would hold it until someone clicked.
     */
    if (code != 0 && !console) {
        char text[RB_PLATFORM_ERROR_TEXT_MAX];
        rb_app_failure_text(&failure, config.window.title, config.log.file_path, text,
                            sizeof(text));
        rb_platform_show_error(config.window.title != NULL ? config.window.title : "Reborn", text);
    }
    return code;
}

int rb_app_run_checked(const rb_app_callbacks *callbacks, int argc, char **argv,
                       u32 header_version) {
    RB_ASSERT(callbacks != NULL);
    RB_ASSERT(argc >= 0 && (argc == 0 || argv != NULL));
    /* Before the first line anything may write. */
    bool console = rb_platform_console_attach();

    /*
     * First, before reading the callbacks: with other headers even the layout
     * of rb_app_callbacks and rb_app_config may differ. The logger is not
     * started yet, so this goes to stderr only.
     */
    if (header_version != RB_VERSION_NUMBER) {
        RB_LOG_FATAL("Version mismatch: game built with headers %u.%u.%u, engine library %s",
                     header_version >> 22, (header_version >> 12) & 0x3ffu, header_version & 0xfffu,
                     rb_version_string());
        return 1;
    }
    RB_ASSERT(callbacks->update != NULL);

    /*
     * On Windows main's argv is in the ANSI code page: a path in it would not be
     * UTF-8 (ADR 0032, E1). The copy lives until the run ends: the options point
     * into it.
     */
    int    utf8_argc = argc;
    char **utf8_argv = rb_platform_args_utf8(argc, argv, &utf8_argc);
    int    code = app_run_args(callbacks, utf8_argc, utf8_argv, console);
    rb_platform_args_free(argv, utf8_argv);
    return code;
}

/* ============================================================================
 * Accessors
 * ========================================================================== */

rb_platform_state *rb_app_platform(rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->platform;
}

rb_window rb_app_window(const rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->window;
}

rb_vec2 rb_app_get_window_pixels(const rb_app *app) {
    RB_ASSERT(app != NULL);
    rb_window_size size = rb_window_get_size(app->platform, app->window);
    return (rb_vec2){(f32)size.pixel_width, (f32)size.pixel_height};
}

rb_renderer *rb_app_renderer(rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->renderer;
}

rb_audio *rb_app_audio(rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->audio;
}

rb_arena *rb_app_persistent_arena(rb_app *app) {
    RB_ASSERT(app != NULL);
    return &app->persistent;
}

rb_arena *rb_app_frame_arena(rb_app *app) {
    RB_ASSERT(app != NULL);
    return &app->frame;
}

/* The heap today; the game does not depend on it, so the source can change (ADR 0012, D1). */
rb_allocator rb_app_allocator(rb_app *app) {
    RB_ASSERT(app != NULL);
    return rb_heap_allocator();
}

void rb_app_quit(rb_app *app) {
    RB_ASSERT(app != NULL);
    rb_app_request_quit(app, APP_QUIT_GAME_REQUESTED);
}

bool rb_app_is_paused(const rb_app *app) {
    RB_ASSERT(app != NULL);
    return app->paused;
}

bool rb_app_real_input(const rb_app *app) {
    RB_ASSERT(app != NULL);
    return !rb_platform_common_of_const(app->platform)->input.real_input_off;
}

u64 rb_app_step_index(const rb_app *app) {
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
