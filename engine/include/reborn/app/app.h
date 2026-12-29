/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Application layer: the engine owns the game loop and calls the game back at
 * each phase of its life.
 *
 *   typedef struct game_state { f32 x; } game_state;
 *
 *   static bool game_configure(rb_app_config *config) {
 *       config->window.title = RB_STRING("My game");
 *       RB_APP_STATE(config, game_state);
 *       return true;
 *   }
 *   static void game_update(void *state, rb_app *app, f64 dt) {
 *       game_state *game = state;
 *       if (rb_key_is_down(rb_app_get_platform(app), RB_KEY_D)) game->x += (f32)(100.0 * dt);
 *   }
 *
 *   static const rb_app_callbacks game = {.configure = game_configure, .update = game_update};
 *
 *   int main(int argc, char **argv) {
 *       return rb_app_run(&game, argc, argv);
 *   }
 *
 * Phases, in order:
 *   configure   before any system starts, the logger included: change the defaults
 *   init        systems, main window, renderer and state ready
 *   loop        per frame: commands (reborn/command/command.h), then
 *               per step: on_event for each event, then update(dt);
 *               per frame: render(alpha), when there is something to show
 *   shutdown    loop over, every system still alive
 *
 * `state` is the game's own memory, allocated zeroed by the engine from the
 * size set in configure; it plays the role of `this`. Pointer parameters must
 * not be NULL (RB_ASSERT in debug builds).
 */
#ifndef RB_APP_APP_H
#define RB_APP_APP_H

#include <reborn/asset/assets.h>
#include <reborn/audio/audio.h>
#include <reborn/command/command.h>
#include <reborn/core/defines.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>
#include <reborn/core/math.h>
#include <reborn/core/memory.h>
#include <reborn/core/version.h>
#include <reborn/platform/platform.h>
#include <reborn/renderer/renderer.h>

/** The running application: its systems, its main window, the game's state. */
typedef struct rb_app rb_app;

/* ============================================================================
 * Configuration
 * ========================================================================== */

/* For rb_app_config.max_fps: no frame cap. */
#define RB_APP_FPS_UNCAPPED 0u

/**
 * How the application starts. Every field holds its default when configure is
 * called; one that is not valid stops the run (logged).
 */
typedef struct rb_app_config {
    rb_log_config log; /* console INFO, no file; with one, the 5 before it are kept */
    /*
     * The folder log.file_path is relative to; RB_FILE_ROOT_SAVES, the player's:
     * an installed game cannot write beside its executable. Games name it
     * "logs/<game>.log.jsonl"; missing folders are created.
     */
    rb_file_root       log_root;
    rb_window_desc     window;      /* main window, a title required; "Reborn", 1280x720 */
    rb_renderer_config renderer;    /* validation on in debug builds of the engine, vsync on */
    rb_audio_config    audio;       /* the platform's backends, then the null one; 30 ms */
    u32                update_rate; /* fixed steps per second, 1..1000; 60 */
    u32                max_fps;     /* frame cap on top of vsync; uncapped */
    usize              state_size;  /* game state; 0 */
    usize              state_align; /* power of two; _Alignof(max_align_t) */
    usize              persistent_reserve; /* address space of the persistent arena; 256 MiB */
    usize              frame_reserve;      /* address space of the frame arena; 64 MiB */
} rb_app_config;

/** Sets the state's size and alignment from its type: neither can be got wrong. */
#define RB_APP_STATE(config, T)                                                                    \
    ((config)->state_size = sizeof(T), (config)->state_align = _Alignof(T))

/* ============================================================================
 * Callbacks
 * ========================================================================== */

/** The game's side of the loop. Only `update` is required; a NULL callback is skipped. */
typedef struct rb_app_callbacks {
    /* Before any system starts. False aborts the run (rb_app_run returns 1). */
    bool (*configure)(rb_app_config *config);
    /*
     * Once, with every system running. False aborts the run without calling
     * shutdown: undo here whatever init did before failing.
     */
    bool (*init)(void *state, rb_app *app);
    /*
     * Each event, at the start of the step that delivers it, or of the frame
     * while paused. The engine then handles it too: a close request on the main
     * window ends the loop.
     */
    void (*on_event)(void *state, rb_app *app, const rb_event *event);
    /* Once per step; `dt` is the fixed step in seconds (1 / update_rate). */
    void (*update)(void *state, rb_app *app, f64 dt);
    /*
     * Once per frame, after the frame's steps; skipped when there is nothing to
     * show (minimized, no pixels, after a GPU error). `alpha` in [0, 1) is how
     * far the frame's time is past the last step, in steps: interpolate between
     * the previous and the current state to move smoothly between steps.
     */
    void (*render)(void *state, rb_app *app, f64 alpha);
    /* Once, after the loop, with every system still alive. Not called if init failed. */
    void (*shutdown)(void *state, rb_app *app);
} rb_app_callbacks;

/* ============================================================================
 * Run
 * ========================================================================== */

/**
 * What rb_app_run calls; call rb_app_run instead.
 *
 * @param header_version the RB_VERSION_NUMBER the game was compiled with,
 *     compared with the library's
 */
RB_API int rb_app_run_checked(const rb_app_callbacks *callbacks, int argc, char **argv,
                              u32 header_version);

/**
 * Runs the game: checks that it was compiled against this engine's headers,
 * reads the command line, calls configure, starts the logger and the engine,
 * runs the loop until a quit and shuts everything down, logger last. Do not
 * start the logger before: messages logged earlier go to stderr only.
 *
 * The engine's options:
 *   --script <file>   run the file's commands, one per line; replies on stdout
 *   --listen <port>   accept commands on 127.0.0.1:<port> (0: any free port, logged)
 *   --save-dir <dir>  keep this run's saves and log there, not in the player's folder
 *                     (RB_FILE_ROOT_SAVES): for tests and agents that play
 *   --help            print the options and exit
 *
 * Inline in the header, so it is compiled into the game: RB_VERSION_NUMBER is
 * then the game's headers' value, which the library alone cannot know.
 *
 * @param argc as main received it; 0 for none
 * @param argv as main received it; NULL for none. On Windows main's own is in
 *     the ANSI code page: the engine splits the UTF-16 command line again, so
 *     paths keep every character. Any other is taken as UTF-8
 * @return the exit code for main: 0, or 1 when the versions differ, an option
 *     is unknown or wrong, or configure, startup or init failed (logged). On
 *     Windows, started with a double click, any of them also shows an error box
 */
static inline int rb_app_run(const rb_app_callbacks *callbacks, int argc, char **argv) {
    return rb_app_run_checked(callbacks, argc, argv, RB_VERSION_NUMBER);
}

/* ============================================================================
 * Accessors (from inside a callback)
 * ========================================================================== */

/** The platform, for input and window queries (reborn/platform/platform.h). */
RB_API rb_platform *rb_app_get_platform(rb_app *app);

/** The main window. */
RB_API rb_window rb_app_get_window(const rb_app *app);

/**
 * The main window's size in pixels, as the cameras and the UI's layout take it.
 * A side can be 0: Windows lets a window shrink to its title bar.
 */
RB_API rb_vec2 rb_app_get_window_pixels(const rb_app *app);

/** The renderer of the main window, to draw in `render`. */
RB_API rb_renderer *rb_app_get_renderer(rb_app *app);

/** The audio, never NULL: without a device, the null backend plays. */
RB_API rb_audio *rb_app_get_audio(rb_app *app);

/** The game's assets, to load its images, sounds and fonts (reborn/asset/assets.h). */
RB_API rb_assets *rb_app_get_assets(rb_app *app);

/** An arena that lives until the end of the run: memory the game keeps beyond init. */
RB_API rb_arena *rb_app_get_persistent_arena(rb_app *app);

/** An arena reset at the start of every frame: scratch memory for a step or a render. */
RB_API rb_arena *rb_app_get_frame_arena(rb_app *app);

/**
 * The allocator for objects freed one at a time. Tag them RB_MEMORY_TAG_GAME
 * and free them before shutdown returns: whatever is left is logged as a leak
 * at the end of the run.
 */
RB_API rb_allocator rb_app_get_allocator(rb_app *app);

/**
 * Ends the run: no update runs after it, the current frame may still be
 * rendered, then shutdown is called. From on_event, the step's other events
 * still arrive; from init, the loop never starts.
 */
RB_API void rb_app_quit(rb_app *app);

/**
 * Whether the pause or step command has paused the game: no update runs, events
 * and render still do. Games may show it; they need not.
 */
RB_API bool rb_app_is_paused(const rb_app *app);

/** Steps run since the start: the number the step and status commands report. */
RB_API u64 rb_app_get_step_index(const rb_app *app);

/**
 * Whether keyboard and mouse reach the game: false after `input.real off`,
 * while an agent drives it with injected input alone. Games may show it;
 * injected input looks like real input to them either way.
 */
RB_API bool rb_app_is_real_input_enabled(const rb_app *app);

/**
 * When a frame reads its input. Late: after the frame's waits (the GPU, a free
 * window image), so no wait ages the input before it is drawn. Early: before
 * them, the waits added to the input's age; for comparing.
 */
typedef enum rb_app_input_sampling {
    RB_APP_INPUT_SAMPLING_LATE, /* the default */
    RB_APP_INPUT_SAMPLING_EARLY,
} rb_app_input_sampling;

/**
 * Chooses when frames read their input, as the command `input.sampling
 * [late|early]` does. Set by a command it applies to the frame about to begin,
 * set by an update to the next one.
 */
RB_API void rb_app_set_input_sampling(rb_app *app, rb_app_input_sampling sampling);

/** When frames read their input. */
RB_API rb_app_input_sampling rb_app_get_input_sampling(const rb_app *app);

/* ============================================================================
 * Frame statistics
 * ========================================================================== */

/**
 * The loop's last closed window of about a second, published once per window:
 * stable enough to read on screen. A frame is a loop iteration, rendered or not
 * (minimized). All zero before the first window closes.
 *
 * Frame times run from a frame's start to the next one's, waits included: with
 * vsync they sit at the refresh period whatever the load. Work is the frame
 * minus its waits (GPU, window image, frame cap): with vsync, the time the
 * frame really costs. Update and render are parts of the work.
 */
typedef struct rb_app_frame_stats {
    f64 seconds; /* the window's length */
    u32 frames;
    u32 steps;
    f64 fps;
    f64 steps_per_second;
    f64 frame_avg_ms;
    f64 frame_p99_ms; /* 99% of the frames took this long or less (the "1% low") */
    f64 frame_max_ms;
    f64 work_avg_ms; /* commands, steps, render, submit and present */
    f64 work_max_ms;
    f64 update_avg_ms; /* per frame: every step of it (pump, events, update) */
    f64 update_max_ms;
    f64 render_avg_ms; /* the game's render callback */
    f64 render_max_ms;
    /*
     * Over the rendered frames: from the last pump to the end of render, the
     * age of the newest input a frame shows when it is handed to the screen.
     * What follows the present (the queue, the monitor) is not in it.
     */
    f64 input_age_avg_ms;
    f64 input_age_max_ms;
    /*
     * The last rendered frame's; 0 when none was. Shapes that follow one another
     * go to the GPU in one draw call, a batch, while they are of the same kind
     * (sprites; sprites with rounded corners or a border; circles), with the same
     * texture, in the same space. Each batch has a cost, however few its shapes:
     * when they are many hundreds, drawing what is alike together makes them fewer.
     */
    u32 draws; /* shapes: a glyph of a text is one, so is each piece of a sprite cut in nine */
    u32 batches;
} rb_app_frame_stats;

/** The statistics of the last closed window. */
RB_API rb_app_frame_stats rb_app_get_frame_stats(const rb_app *app);

/* ============================================================================
 * Commands
 * ========================================================================== */

/**
 * Adds a game's commands, from init on: all of `descs`, or none if one is
 * refused. Names need the game's prefix ("blink.state"); the strings in the
 * descriptions must outlive the run (literals).
 *
 *   static const rb_command_desc my_commands[] = {...};
 *   if (!rb_app_register_commands(app, my_commands, RB_ARRAY_COUNT(my_commands))) return false;
 *
 * @return false (logged) for a bad or taken name, arguments out of range, or a
 *     full table
 */
RB_API bool rb_app_register_commands(rb_app *app, const rb_command_desc *descs, u32 count);

/** rb_app_register_commands for a single command. */
RB_API bool rb_app_register_command(rb_app *app, const rb_command_desc *desc);

#endif /* RB_APP_APP_H */
