/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Full application runs: each opens the main window for a few milliseconds, so they need a display;
 * not a GPU, the renderer is the null one.
 */
#include "rb_test.h"

#include <stdio.h>
#include <string.h>

#include <reborn/app/app.h>
#include <reborn/core/file.h>
#include <reborn/core/thread.h>

#include "app/app_state.h"
#include "renderer/renderer_state.h"

/* ============================================================================
 * Recorder
 *
 * Callbacks cannot return anything to the test, and the state dies with the
 * run: what they see is written here.
 * ========================================================================== */

#define TRACE_CAPACITY 16

typedef struct test_state {
    _Alignas(64) u64 value;
} test_state;

typedef struct recorder {
    bool  init_result;
    u32   quit_after_updates; /* 0: quit from init */
    u32   quit_after_renders; /* 0: never */
    char  trace[TRACE_CAPACITY + 1];
    usize trace_len;
    u32   updates;
    u32   renders;
    f64   dt;
    bool  state_was_zeroed;
    bool  state_was_aligned;
    bool  state_in_persistent_arena;
    /* Only render pushes: the position it finds is 0 if the arena is reset per frame. */
    usize max_frame_pos_at_render;
    bool  alpha_in_range;
    /*
     * init allocates this many bytes with rb_app_get_allocator (0: none); shutdown frees them if
     * asked.
     */
    usize          game_block_size;
    bool           free_game_block;
    void          *game_block;
    rb_window_size window_size;
    rb_vec2        window_pixels;
} recorder;

static recorder g_rec;

static void reset_recorder(bool init_result, u32 quit_after_updates) {
    g_rec = (recorder){0};
    g_rec.init_result = init_result;
    g_rec.quit_after_updates = quit_after_updates;
    g_rec.alpha_in_range = true;
}

static void trace(char phase) {
    if (g_rec.trace_len < TRACE_CAPACITY) {
        g_rec.trace[g_rec.trace_len++] = phase;
    }
}

/* ============================================================================
 * Callbacks
 * ========================================================================== */

static bool test_configure(rb_app_config *config) {
    trace('c');
    config->window.title = RB_STRING("reborn_tests");
    config->window.width = 320;
    config->window.height = 200;
    config->update_rate = 1000;
    config->max_fps = RB_APP_FPS_UNCAPPED;
    config->renderer.backend = RB_STRING("null");
    RB_APP_STATE(config, test_state);
    return true;
}

static bool test_init(void *state, rb_app *app) {
    trace('i');
    test_state *s = state;
    rb_arena   *persistent = rb_app_get_persistent_arena(app);
    g_rec.state_was_zeroed = s->value == 0;
    g_rec.state_was_aligned = ((usize)state % 64) == 0;
    g_rec.state_in_persistent_arena =
        (u8 *)state >= persistent->base && (u8 *)state < persistent->base + persistent->pos;
    g_rec.window_size = rb_window_get_size(rb_app_get_platform(app), rb_app_get_window(app));
    g_rec.window_pixels = rb_app_get_window_pixels(app);
    if (g_rec.game_block_size > 0) {
        g_rec.game_block =
            rb_alloc(rb_app_get_allocator(app), g_rec.game_block_size, 8, RB_MEMORY_TAG_GAME);
    }
    if (g_rec.quit_after_updates == 0) {
        rb_app_quit(app);
    }
    return g_rec.init_result;
}

static void test_update(void *state, rb_app *app, f64 dt) {
    (void)state;
    trace('u');
    RB_LOG_INFO("test update");
    g_rec.dt = dt;
    if (++g_rec.updates == g_rec.quit_after_updates) {
        rb_app_quit(app);
        rb_app_quit(app);
    }
}

static void test_render(void *state, rb_app *app, f64 alpha) {
    (void)state;
    RB_LOG_INFO("test render");
    ++g_rec.renders;
    if (alpha < 0.0 || alpha >= 1.0) {
        g_rec.alpha_in_range = false;
    }
    rb_arena *frame = rb_app_get_frame_arena(app);
    if (frame->pos > g_rec.max_frame_pos_at_render) {
        g_rec.max_frame_pos_at_render = frame->pos;
    }
    (void)rb_arena_push(frame, 64, 8);
    if (g_rec.renders == g_rec.quit_after_renders) {
        rb_app_quit(app);
    }
}

static void test_shutdown(void *state, rb_app *app) {
    (void)state;
    trace('s');
    if (g_rec.free_game_block) {
        rb_free(rb_app_get_allocator(app), g_rec.game_block, g_rec.game_block_size, 8,
                RB_MEMORY_TAG_GAME);
        g_rec.game_block = NULL;
    }
}

static const rb_app_callbacks TEST_CALLBACKS = {
    .configure = test_configure,
    .init = test_init,
    .update = test_update,
    .render = test_render,
    .shutdown = test_shutdown,
};

/* ============================================================================
 * Tests
 * ========================================================================== */

RB_TEST(app_run, phases_run_in_order_until_quit) {
    reset_recorder(true, 3);
    RB_EXPECT_EQ_INT(rb_app_run(&TEST_CALLBACKS, 0, NULL), 0);
    RB_EXPECT_EQ_STR(g_rec.trace, "ciuuus");
    RB_EXPECT_EQ_UINT(g_rec.updates, 3);
    RB_EXPECT_NEAR(g_rec.dt, 0.001, 1e-12);
}

RB_TEST(app_run, state_is_zeroed_aligned_and_persistent) {
    reset_recorder(true, 1);
    RB_REQUIRE_EQ_INT(rb_app_run(&TEST_CALLBACKS, 0, NULL), 0);
    RB_EXPECT(g_rec.state_was_zeroed);
    RB_EXPECT(g_rec.state_was_aligned);
    RB_EXPECT(g_rec.state_in_persistent_arena);
}

/* Pixels, not the logical units the window was asked in: they differ on a scaled monitor. */
RB_TEST(app_run, window_pixels_are_the_main_windows) {
    reset_recorder(true, 1);
    RB_REQUIRE_EQ_INT(rb_app_run(&TEST_CALLBACKS, 0, NULL), 0);
    RB_EXPECT(g_rec.window_pixels.x > 0.0f && g_rec.window_pixels.y > 0.0f);
    RB_EXPECT_EQ_UINT((u32)g_rec.window_pixels.x, g_rec.window_size.pixel_width);
    RB_EXPECT_EQ_UINT((u32)g_rec.window_pixels.y, g_rec.window_size.pixel_height);
}

/*
 * Ends after a number of renders, not of updates: on a loaded machine one slow
 * frame may hold the time of every update of a short run, and the loop then
 * quits before a second render. The update count only stops a run that never
 * renders.
 */
RB_TEST(app_run, frame_arena_is_reset_every_frame) {
    reset_recorder(true, 10000);
    g_rec.quit_after_renders = 5;
    RB_REQUIRE_EQ_INT(rb_app_run(&TEST_CALLBACKS, 0, NULL), 0);
    RB_REQUIRE_EQ_UINT(g_rec.renders, 5);
    RB_EXPECT_EQ_UINT(g_rec.max_frame_pos_at_render, 0);
    RB_EXPECT(g_rec.alpha_in_range);
}

RB_TEST(app_run, failed_init_skips_loop_and_shutdown) {
    reset_recorder(false, 3);
    RB_EXPECT_EQ_INT(rb_app_run(&TEST_CALLBACKS, 0, NULL), 1);
    RB_EXPECT_EQ_STR(g_rec.trace, "ci");
}

static bool configure_too_large_a_state(rb_app_config *config) {
    bool ok = test_configure(config);
    config->state_size = config->persistent_reserve + 1;
    return ok;
}

/* The state is made after every system has started: all of them must stop again. */
RB_TEST(app_run, failed_startup_stops_what_had_started) {
    reset_recorder(true, 1);
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.configure = configure_too_large_a_state;
    RB_EXPECT_EQ_INT(rb_app_run(&callbacks, 0, NULL), 1);
    RB_EXPECT_EQ_STR(g_rec.trace, "c");
    for (u32 tag = 0; tag < RB_MEMORY_TAG_COUNT; ++tag) {
        RB_EXPECT_EQ_UINT(rb_memory_get_stats((rb_memory_tag)tag).live_blocks, 0);
    }
}

RB_TEST(app_run, quit_from_init_still_shuts_down) {
    reset_recorder(true, 0);
    RB_EXPECT_EQ_INT(rb_app_run(&TEST_CALLBACKS, 0, NULL), 0);
    RB_EXPECT_EQ_STR(g_rec.trace, "cis");
}

/* ============================================================================
 * Phase logging
 * ========================================================================== */

/*
 * Phase lines are DEBUG, the quit reason INFO: release builds compile DEBUG
 * out, engine and tests alike (same RB_LOG_MIN_LEVEL), and keep only the quit.
 * An expression, not #if: the levels are enum constants, unknown to the preprocessor.
 */
#define PHASES_LOGGED (RB_LOG_MIN_LEVEL <= RB_LOG_LEVEL_DEBUG)

/* The engine's phase lines, in order, one letter each; anything else is ignored. */
typedef struct phase_log {
    char  letters[TRACE_CAPACITY + 1];
    usize len;
} phase_log;

static void capture_phases(const rb_log_record *record, void *user) {
    static const struct {
        const char *message;
        char        letter;
    } phases[] = {{"Game init", 'i'},
                  {"Loop started", 'l'},
                  {"Quit: requested by the game", 'q'},
                  {"Quit: main window close requested", 'w'},
                  {"Game shutdown", 's'}};
    phase_log *log = user;
    for (usize i = 0; i < RB_ARRAY_COUNT(phases); ++i) {
        if (rb_string_equals(record->message, rb_string_from_cstr(phases[i].message)) &&
            log->len < TRACE_CAPACITY) {
            log->letters[log->len++] = phases[i].letter;
        }
    }
}

RB_TEST(app_run, phases_and_quit_reason_are_logged_once) {
    reset_recorder(true, 2);
    phase_log log = {0};
    RB_REQUIRE(rb_log_add_sink(capture_phases, &log, RB_LOG_LEVEL_TRACE));
    int code = rb_app_run(&TEST_CALLBACKS, 0, NULL);
    rb_log_remove_sink(capture_phases, &log);
    RB_EXPECT_EQ_INT(code, 0);
    RB_EXPECT_EQ_STR(log.letters, PHASES_LOGGED ? "ilqs" : "q");
}

RB_TEST(app_run, quit_from_init_is_logged_before_any_loop) {
    reset_recorder(true, 0);
    phase_log log = {0};
    RB_REQUIRE(rb_log_add_sink(capture_phases, &log, RB_LOG_LEVEL_TRACE));
    int code = rb_app_run(&TEST_CALLBACKS, 0, NULL);
    rb_log_remove_sink(capture_phases, &log);
    RB_EXPECT_EQ_INT(code, 0);
    RB_EXPECT_EQ_STR(log.letters, PHASES_LOGGED ? "iqs" : "q");
}

/* ============================================================================
 * The frame and the step of a record
 * ========================================================================== */

/* The records of the callbacks, checked one by one against the counts they should carry. */
typedef struct frame_log {
    u64  updates;
    u64  renders;
    bool wrong;
    u64  first_frame; /* of the run's first record */
    u64  first_step;
    bool any;
    u64  last_frame;
    u64  last_step;
} frame_log;

static void capture_frames(const rb_log_record *record, void *user) {
    frame_log *log = user;
    if (!log->any) {
        log->any = true;
        log->first_frame = record->frame;
        log->first_step = record->step;
    }
    if (rb_string_equals(record->message, RB_STRING("test update"))) {
        /* The step being run counts from 1, as `input.click` answers. */
        log->wrong = log->wrong || record->step != ++log->updates;
    } else if (rb_string_equals(record->message, RB_STRING("test render"))) {
        /* Every frame of this run is rendered: they count from 0. */
        log->wrong = log->wrong || record->frame != log->renders++ || record->step != log->updates;
    }
    log->last_frame = record->frame;
    log->last_step = record->step;
}

RB_TEST(app_run, records_carry_the_frame_and_the_step) {
    /* Twice: the second run must not start from the numbers of the first. */
    for (int run = 0; run < 2; ++run) {
        reset_recorder(true, 1000000);
        g_rec.quit_after_renders = 5;
        frame_log log = {0};
        RB_REQUIRE(rb_log_add_sink(capture_frames, &log, RB_LOG_LEVEL_INFO));
        int code = rb_app_run(&TEST_CALLBACKS, 0, NULL);
        rb_log_remove_sink(capture_frames, &log);
        RB_EXPECT_EQ_INT(code, 0);
        RB_EXPECT(!log.wrong);
        RB_EXPECT_EQ_UINT(log.renders, 5);
        RB_EXPECT(log.updates > 0);
        RB_EXPECT_EQ_UINT(log.first_frame, 0);
        RB_EXPECT_EQ_UINT(log.first_step, 0);
        RB_EXPECT_EQ_UINT(log.last_frame, 5);
        RB_EXPECT_EQ_UINT(log.last_step, log.updates);
    }
}

/* ============================================================================
 * Memory report
 * ========================================================================== */

typedef struct memory_log {
    u32  leak_lines;
    u32  arena_lines;
    char leak[256];
} memory_log;

static void capture_memory(const rb_log_record *record, void *user) {
    memory_log *log = user;
    if (rb_test_starts_with(record->message, "Memory leak")) {
        ++log->leak_lines;
        snprintf(log->leak, sizeof(log->leak), RB_STRING_FMT, RB_STRING_ARG(record->message));
    } else if (rb_test_starts_with(record->message, "Arena ")) {
        ++log->arena_lines;
    }
}

RB_TEST(app_run, game_memory_freed_in_shutdown_is_not_a_leak) {
    reset_recorder(true, 1);
    g_rec.game_block_size = 4096;
    g_rec.free_game_block = true;
    memory_log log = {0};
    RB_REQUIRE(rb_log_add_sink(capture_memory, &log, RB_LOG_LEVEL_TRACE));
    int code = rb_app_run(&TEST_CALLBACKS, 0, NULL);
    rb_log_remove_sink(capture_memory, &log);
    RB_EXPECT_EQ_INT(code, 0);
    RB_EXPECT_EQ_UINT(log.leak_lines, 0);
    RB_EXPECT_EQ_UINT(log.arena_lines, 2);
    rb_memory_stats game = rb_memory_get_stats(RB_MEMORY_TAG_GAME);
    RB_EXPECT_EQ_UINT(game.alloc_count, 1);
    RB_EXPECT_EQ_UINT(game.live_blocks, 0);
    /* The platform state went back too, through the persistent arena. */
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_PLATFORM).live_blocks, 0);
}

RB_TEST(app_run, game_memory_left_at_shutdown_is_reported) {
    reset_recorder(true, 1);
    g_rec.game_block_size = 4096;
    memory_log log = {0};
    RB_REQUIRE(rb_log_add_sink(capture_memory, &log, RB_LOG_LEVEL_TRACE));
    int code = rb_app_run(&TEST_CALLBACKS, 0, NULL);
    rb_log_remove_sink(capture_memory, &log);
    /* Reported, not fatal: the run itself went fine. */
    RB_EXPECT_EQ_INT(code, 0);
    RB_EXPECT_EQ_UINT(log.leak_lines, 1);
    RB_EXPECT_EQ_STR(log.leak, "Memory leak (game): 1 block, 4 KiB never freed");
    rb_free(rb_heap_allocator(), g_rec.game_block, g_rec.game_block_size, 8, RB_MEMORY_TAG_GAME);
}

/* ============================================================================
 * Files in the background
 * ========================================================================== */

#define SAVED_AT_SHUTDOWN "test_app_run_saved.txt"

static void shutdown_saving(void *state, rb_app *app) {
    (void)state;
    (void)app;
    rb_file_write(RB_STRING(SAVED_AT_SHUTDOWN), "last", 4,
                  &(rb_file_write_desc){.background = true});
}

/* A game that saves on its way out: the run waits for the file, and ends the thread. */
RB_TEST(app_run, files_in_the_background_are_written_before_the_run_returns) {
    remove(SAVED_AT_SHUTDOWN);
    reset_recorder(true, 1);
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.shutdown = shutdown_saving;
    RB_EXPECT_EQ_INT(rb_app_run(&callbacks, 0, NULL), 0);
    RB_EXPECT_EQ_UINT(rb_thread_get_count(), 0);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_FILE).live_blocks, 0);
    /* C's own fopen: the engine's read would wait for the file itself. */
    char  text[8] = {0};
    FILE *file = fopen(SAVED_AT_SHUTDOWN, "rb");
    RB_REQUIRE(file != NULL);
    RB_EXPECT_EQ_UINT(fread(text, 1, sizeof(text), file), 4);
    fclose(file);
    RB_EXPECT_EQ_STR(text, "last");
    remove(SAVED_AT_SHUTDOWN);
}

#define SAVED_AT_CONFIGURE "test_app_run_configured.txt"

static bool configure_saving_then_failing(rb_app_config *config) {
    test_configure(config);
    rb_file_write(RB_STRING(SAVED_AT_CONFIGURE), "early", 5,
                  &(rb_file_write_desc){.background = true});
    return false;
}

static bool configure_saving_an_invalid_config(rb_app_config *config) {
    configure_saving_then_failing(config);
    config->update_rate = 0;
    return true;
}

/* A run that stops before it starts anything keeps the promise too. */
RB_TEST(app_run, files_in_the_background_are_written_when_the_start_stops_at_configure) {
    bool (*const configures[])(rb_app_config *) = {configure_saving_then_failing,
                                                   configure_saving_an_invalid_config};
    for (usize i = 0; i < RB_ARRAY_COUNT(configures); ++i) {
        remove(SAVED_AT_CONFIGURE);
        reset_recorder(true, 1);
        rb_app_callbacks callbacks = TEST_CALLBACKS;
        callbacks.configure = configures[i];
        RB_EXPECT_EQ_INT(rb_app_run(&callbacks, 0, NULL), 1);
        RB_EXPECT_EQ_UINT(rb_thread_get_count(), 0);
        RB_EXPECT_EQ_INT(remove(SAVED_AT_CONFIGURE), 0); /* it was there */
    }
}

/* ============================================================================
 * Commands
 * ========================================================================== */

/*
 * Each test writes its own file, named after it: ctest runs tests in parallel
 * processes from the same folder, and a shared name would be overwritten.
 */
static int run_script(const rb_app_callbacks *callbacks, const char *name, const char *text) {
    char path[128];
    snprintf(path, sizeof(path), "test_app_run_%s.txt", name);
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return -1;
    }
    fputs(text, file);
    fclose(file);
    char *argv[] = {"reborn_tests", "--script", path};
    int   code = rb_app_run(callbacks, 3, argv);
    remove(path);
    return code;
}

/* Paused from the first frame: the updates are exactly the steps asked for. */
RB_TEST(app_run, script_steps_exactly_while_paused) {
    reset_recorder(true, 1000);
    RB_EXPECT_EQ_INT(run_script(&TEST_CALLBACKS, "steps", "pause\nstep 5\nstep\nquit\n"), 0);
    RB_EXPECT_EQ_UINT(g_rec.updates, 6);
    RB_EXPECT_EQ_STR(g_rec.trace, "ciuuuuuus");
}

RB_TEST(app_run, script_wait_lets_steps_run) {
    reset_recorder(true, 1000);
    RB_EXPECT_EQ_INT(run_script(&TEST_CALLBACKS, "wait", "wait 20\nquit\n"), 0);
    RB_EXPECT(g_rec.updates >= 20);
    RB_EXPECT(g_rec.updates < 1000);
}

RB_TEST(app_run, missing_script_fails_the_run) {
    reset_recorder(true, 1000);
    char *argv[] = {"reborn_tests", "--script", "no/such/script.txt"};
    RB_EXPECT_EQ_INT(rb_app_run(&TEST_CALLBACKS, 3, argv), 1);
    RB_EXPECT_EQ_STR(g_rec.trace, "c");
}

static u32 g_game_command_calls;

static void cmd_count(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)state;
    (void)app;
    (void)args;
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("calls"), ++g_game_command_calls);
}

static bool init_with_command(void *state, rb_app *app) {
    (void)state;
    g_game_command_calls = 0;
    return rb_app_register_command(app, &(rb_command_desc){.name = RB_STRING("test.count"),
                                                           .summary = RB_STRING("counts"),
                                                           .fn = cmd_count});
}

static bool init_with_command_table(void *state, rb_app *app) {
    (void)state;
    g_game_command_calls = 0;
    static const rb_command_desc table[] = {{.name = RB_STRING("test.one"), .fn = cmd_count},
                                            {.name = RB_STRING("test.two"), .fn = cmd_count}};
    return rb_app_register_commands(app, table, RB_ARRAY_COUNT(table));
}

RB_TEST(app_run, a_game_registers_a_table_of_commands) {
    reset_recorder(true, 1000);
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.init = init_with_command_table;
    RB_EXPECT_EQ_INT(run_script(&callbacks, "table", "test.one\ntest.two\nquit\n"), 0);
    RB_EXPECT_EQ_UINT(g_game_command_calls, 2);
}

RB_TEST(app_run, game_commands_run_from_the_script) {
    reset_recorder(true, 1000);
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.init = init_with_command;
    RB_EXPECT_EQ_INT(
        run_script(&callbacks, "game", "test.count\n# a comment\n\ntest.count\nquit\n"), 0);
    RB_EXPECT_EQ_UINT(g_game_command_calls, 2);
}

/* ============================================================================
 * Input injection
 * ========================================================================== */

/* What the updates saw of Space, step by step. */
static char g_space_trace[TRACE_CAPACITY + 1];

static void update_space(void *state, rb_app *app, f64 dt) {
    (void)state;
    (void)dt;
    const rb_platform *platform = rb_app_get_platform(app);
    usize              len = strlen(g_space_trace);
    if (len < TRACE_CAPACITY) {
        /* P pressed, R released, D held, - nothing. */
        char c = rb_key_was_pressed(platform, RB_KEY_SPACE)    ? 'P'
                 : rb_key_was_released(platform, RB_KEY_SPACE) ? 'R'
                 : rb_key_is_down(platform, RB_KEY_SPACE)      ? 'D'
                                                               : '-';
        g_space_trace[len] = c;
        g_space_trace[len + 1] = '\0';
    }
}

/* The edges survive the step's pump: the update reads them in the steps the replies named. */
RB_TEST(app_run, injected_tap_is_pressed_then_released_in_the_next_steps) {
    reset_recorder(true, 1000);
    g_space_trace[0] = '\0';
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.update = update_space;
    RB_EXPECT_EQ_INT(run_script(&callbacks, "tap", "pause\ninput.tap space\nstep 3\nquit\n"), 0);
    RB_EXPECT_EQ_STR(g_space_trace, "PR-");
}

RB_TEST(app_run, injected_key_stays_down_until_released) {
    reset_recorder(true, 1000);
    g_space_trace[0] = '\0';
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.update = update_space;
    RB_EXPECT_EQ_INT(run_script(&callbacks, "hold",
                                "pause\ninput.real off\ninput.key space down\nstep 2\n"
                                "input.key space up\nstep\nquit\n"),
                     0);
    RB_EXPECT_EQ_STR(g_space_trace, "PDR");
}

/* ============================================================================
 * Input sampling
 * ========================================================================== */

/* The sampling at init, and the renders seen with each. */
static rb_app_input_sampling g_sampling_at_init;
static u32                   g_late_renders;
static u32                   g_early_renders;

static bool init_sampling(void *state, rb_app *app) {
    g_sampling_at_init = rb_app_get_input_sampling(app);
    g_late_renders = 0;
    g_early_renders = 0;
    return test_init(state, app);
}

static void render_sampling(void *state, rb_app *app, f64 alpha) {
    test_render(state, app, alpha);
    if (rb_app_get_input_sampling(app) == RB_APP_INPUT_SAMPLING_LATE) {
        ++g_late_renders;
    } else {
        ++g_early_renders;
    }
}

static int run_sampling_script(const char *name, const char *text) {
    g_sampling_at_init = RB_APP_INPUT_SAMPLING_EARLY;
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.init = init_sampling;
    callbacks.render = render_sampling;
    return run_script(&callbacks, name, text);
}

/* Late by default; the command switches it, and the loop draws either way. */
RB_TEST(app_run, input_sampling_starts_late_and_the_command_switches_it) {
    reset_recorder(true, 1000000);
    RB_EXPECT_EQ_INT(run_sampling_script("sampling", "wait 50\ninput.sampling early\nwait 50\n"
                                                     "input.sampling late\nwait 50\nquit\n"),
                     0);
    RB_EXPECT_EQ_INT(g_sampling_at_init, RB_APP_INPUT_SAMPLING_LATE);
    RB_EXPECT(g_late_renders > 0);
    RB_EXPECT(g_early_renders > 0);
}

/*
 * The script runs before the first frame begins: every render is early, a bad
 * word changes nothing.
 */
RB_TEST(app_run, input_sampling_keeps_its_value_on_a_bad_word) {
    reset_recorder(true, 1000000);
    RB_EXPECT_EQ_INT(run_sampling_script("sampling_bad", "input.sampling early\n"
                                                         "input.sampling soon\nwait 50\nquit\n"),
                     0);
    RB_EXPECT_EQ_UINT(g_late_renders, 0);
    RB_EXPECT(g_early_renders > 0);
}

/* ============================================================================
 * Where a draw is allowed
 * ========================================================================== */

/* Read from the renderer's state: a draw where it is not allowed would stop the test. */
static u32 g_updates_in_frame; /* late sampling: the frame has already begun */
static u32 g_updates_off_frame;
static u32 g_updates_allowed;
static u32 g_renders_refused;

static void update_watching_draws(void *state, rb_app *app, f64 dt) {
    const rb_renderer *renderer = rb_app_get_renderer(app);
    if (renderer->in_frame) {
        ++g_updates_in_frame;
    } else {
        ++g_updates_off_frame;
    }
    g_updates_allowed += renderer->draws_allowed ? 1u : 0u;
    test_update(state, app, dt);
}

static void render_watching_draws(void *state, rb_app *app, f64 alpha) {
    g_renders_refused += rb_app_get_renderer(app)->draws_allowed ? 0u : 1u;
    test_render(state, app, alpha);
}

/* With either sampling: a draw in an update must not depend on it to be noticed. */
RB_TEST(app_run, draws_are_allowed_in_render_only) {
    reset_recorder(true, 1000000);
    g_updates_in_frame = 0;
    g_updates_off_frame = 0;
    g_updates_allowed = 0;
    g_renders_refused = 0;
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.update = update_watching_draws;
    callbacks.render = render_watching_draws;
    RB_EXPECT_EQ_INT(
        run_script(&callbacks, "draws", "wait 50\ninput.sampling early\nwait 50\nquit\n"), 0);
    RB_EXPECT(g_updates_in_frame > 0);
    RB_EXPECT(g_updates_off_frame > 0);
    RB_EXPECT(g_rec.renders > 0);
    RB_EXPECT_EQ_UINT(g_updates_allowed, 0);
    RB_EXPECT_EQ_UINT(g_renders_refused, 0);
}

/* ============================================================================
 * Textures changed by an update
 * ========================================================================== */

static rb_texture g_update_texture;
static u32        g_update_textures_left; /* old ones still valid after their destruction */

/* Late sampling runs the updates inside the frame, already begun: they may destroy all the same. */
static void update_replacing_a_texture(void *state, rb_app *app, f64 dt) {
    static const u8 pixel[4] = {255, 255, 255, 255};
    rb_renderer    *renderer = rb_app_get_renderer(app);
    rb_texture      old = g_update_texture;
    rb_texture_destroy(renderer, old);
    g_update_textures_left += rb_texture_is_valid(renderer, old) ? 1u : 0u;
    g_update_texture =
        rb_texture_create(renderer, &(rb_texture_desc){.width = 1, .height = 1, .pixels = pixel});
    test_update(state, app, dt);
}

static void render_the_texture(void *state, rb_app *app, f64 alpha) {
    rb_renderer_draw_sprite(rb_app_get_renderer(app),
                            &(rb_sprite){.rect = {0.0f, 0.0f, 10.0f, 10.0f},
                                         .texture = g_update_texture,
                                         .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f)});
    test_render(state, app, alpha);
}

RB_TEST(app_run, an_update_replaces_the_texture_the_frames_draw) {
    reset_recorder(true, 1000000);
    g_rec.quit_after_renders = 5;
    g_update_texture = (rb_texture){0};
    g_update_textures_left = 0;
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.update = update_replacing_a_texture;
    callbacks.render = render_the_texture;
    RB_EXPECT_EQ_INT(rb_app_run(&callbacks, 0, NULL), 0);
    RB_EXPECT(g_rec.updates > 1);
    RB_EXPECT_EQ_UINT(g_update_textures_left, 0);
}

/* ============================================================================
 * Statistics
 * ========================================================================== */

static bool g_stats_have_the_draws;

/* Three shapes, two of them alike in a row; until the first window of statistics closes. */
static void render_until_the_statistics(void *state, rb_app *app, f64 alpha) {
    rb_renderer *renderer = rb_app_get_renderer(app);
    rb_color     white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, 10.0f, 10.0f, white);
    rb_renderer_draw_quad(renderer, 10.0f, 0.0f, 10.0f, 10.0f, white);
    rb_renderer_draw_circle(renderer, &(rb_circle){.radius = 5.0f, .color = white});
    test_render(state, app, alpha);
    if (rb_app_get_frame_stats(app).frames > 0) {
        rb_string reply =
            rb_commands_run(app->commands, RB_STRING("stats"), RB_STRING("test"), state, app);
        g_stats_have_the_draws =
            reply.data != NULL && rb_test_contains(reply, "\"draws\":3,\"batches\":2");
        rb_app_quit(app);
    }
}

/* Batches that break change no pixel: these numbers alone would show it. */
RB_TEST(app_run, the_statistics_have_the_draws_and_batches_of_a_frame) {
    reset_recorder(true, 1000000);
    g_stats_have_the_draws = false;
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.render = render_until_the_statistics;
    RB_EXPECT_EQ_INT(rb_app_run(&callbacks, 0, NULL), 0);
    RB_EXPECT(g_stats_have_the_draws);
}

/* ============================================================================
 * Renderer commands
 * ========================================================================== */

static bool init_asking_renderer_info(void *state, rb_app *app) {
    rb_window_size size = rb_window_get_size(rb_app_get_platform(app), rb_app_get_window(app));
    char           expected[512];
    snprintf(expected, sizeof(expected),
             "\"result\":{\"backend\":\"null\",\"gpu\":{\"name\":\"none\",\"type\":\"none\"},"
             "\"present_mode\":\"none\",\"vsync\":\"on\","
             "\"swapchain\":{\"width\":%u,\"height\":%u,\"images\":0},"
             "\"textures\":{\"count\":1,\"bytes\":0},\"buffers\":{\"count\":0,\"bytes\":0},"
             "\"validation\":{\"enabled\":false,\"errors\":0,\"warnings\":0}}",
             size.pixel_width, size.pixel_height);
    /* One, so that its count is not mistaken for another of the zeros. */
    static const u8 pixels[4];
    rb_texture      texture = rb_texture_create(
        app->renderer, &(rb_texture_desc){.width = 1, .height = 1, .pixels = pixels});
    rb_string reply =
        rb_commands_run(app->commands, RB_STRING("renderer.info"), RB_STRING("test"), state, app);
    rb_texture_destroy(app->renderer, texture);
    RB_EXPECT(reply.data != NULL && rb_test_contains(reply, expected));
    return test_init(state, app);
}

/* On the null renderer the reply is the same on every machine: all of it is checked. */
RB_TEST(app_run, renderer_info_replies_what_the_renderer_runs_on) {
    reset_recorder(true, 0);
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.init = init_asking_renderer_info;
    RB_EXPECT_EQ_INT(rb_app_run(&callbacks, 0, NULL), 0);
    RB_EXPECT_EQ_STR(g_rec.trace, "cis");
}

/* ============================================================================
 * Assets
 * ========================================================================== */

static bool init_asking_for_an_image_twice(void *state, rb_app *app) {
    rb_assets *assets = rb_app_get_assets(app);
    rb_assets_load_texture(assets, RB_STRING("images/rgba.png"), NULL);
    rb_assets_load_texture(assets, RB_STRING("images/rgba.png"), NULL);
    rb_string reply =
        rb_commands_run(app->commands, RB_STRING("assets.list"), RB_STRING("test"), state, app);
    RB_EXPECT(reply.data != NULL &&
              rb_test_contains(reply, "\"result\":{\"count\":1,\"assets\":[{\"path\":"
                                      "\"images/rgba.png\",\"kind\":\"texture\",\"filter\":"
                                      "\"nearest\",\"bytes\":12288,\"requests\":2}]}"));
    return test_init(state, app);
}

/* Loaded in init and never given back, as a game does: nothing is left at the end. */
RB_TEST(app_run, assets_list_replies_what_is_loaded) {
    reset_recorder(true, 0);
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.init = init_asking_for_an_image_twice;
    RB_EXPECT_EQ_INT(rb_app_run(&callbacks, 0, NULL), 0);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_ASSET).live_blocks, 0);
}

static bool init_loading_within_a_temp_scope(void *state, rb_app *app) {
    rb_assets    *assets = rb_app_get_assets(app);
    rb_string     path = RB_STRING("images/rgba.png");
    rb_arena     *arena = rb_app_get_persistent_arena(app);
    rb_arena_temp scratch = rb_arena_temp_begin(arena);
    rb_texture    first = rb_assets_load_texture(assets, path, NULL);
    rb_arena_temp_end(scratch);
    u8 *over = rb_arena_push(arena, 256, 1);
    if (over != NULL) {
        memset(over, 'x', 256);
    }
    RB_EXPECT(first.id != 0);
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(assets, path, NULL).id, first.id);
    return test_init(state, app);
}

/* A game reads a level with scratch memory: what it loads meanwhile stays loaded. */
RB_TEST(app_run, assets_outlive_a_temp_scope_of_the_games_arena) {
    reset_recorder(true, 0);
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.init = init_loading_within_a_temp_scope;
    RB_EXPECT_EQ_INT(rb_app_run(&callbacks, 0, NULL), 0);
}

/* ============================================================================
 * Vsync at run time
 * ========================================================================== */

/* The vsync each render saw asked for. */
static u32      g_vsync_off_renders;
static rb_vsync g_last_vsync;

static void render_vsync(void *state, rb_app *app, f64 alpha) {
    test_render(state, app, alpha);
    g_last_vsync = rb_renderer_get_info(rb_app_get_renderer(app)).vsync;
    g_vsync_off_renders += g_last_vsync == RB_VSYNC_OFF ? 1u : 0u;
}

/* Off, then a bad word that changes nothing, then on again. */
RB_TEST(app_run, renderer_vsync_switches_it_while_running) {
    reset_recorder(true, 1000000);
    g_vsync_off_renders = 0;
    g_last_vsync = RB_VSYNC_COUNT;
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.render = render_vsync;
    RB_EXPECT_EQ_INT(run_script(&callbacks, "vsync",
                                "renderer.vsync off\nwait 20\nrenderer.vsync maybe\nwait 20\n"
                                "renderer.vsync on\nwait 20\nquit\n"),
                     0);
    RB_EXPECT(g_vsync_off_renders > 0);
    RB_EXPECT_EQ_INT(g_last_vsync, RB_VSYNC_ON);
}

static u32  g_fullscreen_renders;
static bool g_last_fullscreen;

static void render_fullscreen(void *state, rb_app *app, f64 alpha) {
    test_render(state, app, alpha);
    g_last_fullscreen = rb_window_is_fullscreen(rb_app_get_platform(app), rb_app_get_window(app));
    g_fullscreen_renders += g_last_fullscreen ? 1u : 0u;
}

/* On, then a bad word that changes nothing, then off again. */
RB_TEST(app_run, window_fullscreen_switches_it_while_running) {
    reset_recorder(true, 1000000);
    g_fullscreen_renders = 0;
    g_last_fullscreen = true;
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.render = render_fullscreen;
    RB_EXPECT_EQ_INT(run_script(&callbacks, "fullscreen",
                                "window.fullscreen on\nwait 20\nwindow.fullscreen maybe\nwait 20\n"
                                "window.fullscreen off\nwait 20\nquit\n"),
                     0);
#if defined(RB_PLATFORM_WINDOWS)
    const bool obeyed = true;
#else
    const bool obeyed = false; /* up to the window manager, and the container has none */
#endif
    RB_EXPECT(g_fullscreen_renders > 0 || !obeyed);
    RB_EXPECT(!g_last_fullscreen);
}

static rb_window_size g_last_size;

static void render_size(void *state, rb_app *app, f64 alpha) {
    test_render(state, app, alpha);
    g_last_size = rb_window_get_size(rb_app_get_platform(app), rb_app_get_window(app));
}

/* What is refused changes nothing: the last size asked for stays. */
RB_TEST(app_run, window_size_changes_it_while_running) {
    reset_recorder(true, 1000000);
    g_last_size = (rb_window_size){0};
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.render = render_size;
    RB_EXPECT_EQ_INT(run_script(&callbacks, "size",
                                "window.size 640 300\nwait 20\nwindow.size 500\nwindow.size 0 300\n"
                                "window.size 32768 300\nwindow.size wide 300\nwait 20\nquit\n"),
                     0);
    RB_EXPECT_EQ_UINT(g_last_size.pixel_width, 640);
    RB_EXPECT_EQ_UINT(g_last_size.pixel_height, 300);
}

static void expect_reply(rb_app *app, void *state, rb_string line, const char *part) {
    rb_string reply = rb_commands_run(app->commands, line, RB_STRING("test"), state, app);
    RB_EXPECT(reply.data != NULL && rb_test_contains(reply, part));
}

static bool init_asking_for_sizes(void *state, rb_app *app) {
    expect_reply(app, state, RB_STRING("window.size"), "\"fullscreen\":false,\"width\":");
    expect_reply(app, state, RB_STRING("window.size 500"), "a width and a height, or neither");
    expect_reply(app, state, RB_STRING("window.size 500 0"), "each side from 1 to 32767 pixels");
#if defined(RB_PLATFORM_WINDOWS)
    /* At once here; a Linux window manager answers later, and the container has none. */
    expect_reply(app, state, RB_STRING("window.size 500 400"), "\"width\":500,\"height\":400");
    rb_window_set_fullscreen(rb_app_get_platform(app), rb_app_get_window(app), true);
    expect_reply(app, state, RB_STRING("window.size 640 300"), "fullscreen or minimized");
    rb_window_set_fullscreen(rb_app_get_platform(app), rb_app_get_window(app), false);
    expect_reply(app, state, RB_STRING("window.size"), "\"width\":500,\"height\":400");
#endif
    return test_init(state, app);
}

RB_TEST(app_run, window_size_replies_the_size_or_why_not) {
    reset_recorder(true, 0);
    rb_app_callbacks callbacks = TEST_CALLBACKS;
    callbacks.init = init_asking_for_sizes;
    RB_EXPECT_EQ_INT(rb_app_run(&callbacks, 0, NULL), 0);
}
