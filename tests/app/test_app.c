/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Application configuration: defaults, validation, and runs that stop before
 * any system starts, so no window is needed.
 */
#include "rb_test.h"

#include <reborn/core/file.h>

#include <stdio.h>
#include <string.h>

#include "app/app_internal.h"

/* ============================================================================
 * Validation
 * ========================================================================== */

RB_TEST(app, default_config_is_valid) {
    rb_app_config config = rb_app_config_make();
    RB_EXPECT(rb_app_config_validate(&config));
    RB_EXPECT_EQ_UINT(config.update_rate, 60);
    RB_EXPECT_EQ_UINT(config.max_fps, RB_APP_FPS_UNCAPPED);
    RB_EXPECT_EQ_UINT(config.state_size, 0);
    RB_EXPECT_EQ_INT(config.log.console_level, RB_LOG_LEVEL_INFO);
    RB_EXPECT(config.log.file_path.data == NULL);
    RB_EXPECT_EQ_UINT(config.log.previous_files, 5);
    RB_EXPECT_EQ_INT(config.renderer.vsync, RB_VSYNC_ON);
    RB_EXPECT(config.audio.backend.data == NULL);
    RB_EXPECT_EQ_UINT(config.audio.latency_ms, RB_AUDIO_LATENCY_MS_DEFAULT);
#if defined(RB_DEBUG)
    RB_EXPECT(config.renderer.validation);
#else
    RB_EXPECT(!config.renderer.validation);
#endif
}

RB_TEST(app, state_macro_takes_size_and_alignment_from_the_type) {
    typedef struct aligned_state {
        _Alignas(64) u8 bytes[100];
    } aligned_state;
    rb_app_config config = rb_app_config_make();
    RB_APP_STATE(&config, aligned_state);
    RB_EXPECT_EQ_UINT(config.state_size, sizeof(aligned_state));
    RB_EXPECT_EQ_UINT(config.state_align, 64);
    RB_EXPECT(rb_app_config_validate(&config));
}

RB_TEST(app, update_rate_must_be_in_range) {
    rb_app_config config = rb_app_config_make();
    config.update_rate = 0;
    RB_EXPECT(!rb_app_config_validate(&config));
    config.update_rate = 1001;
    RB_EXPECT(!rb_app_config_validate(&config));
    config.update_rate = 1000;
    RB_EXPECT(rb_app_config_validate(&config));
}

RB_TEST(app, audio_latency_is_zero_or_in_range) {
    rb_app_config config = rb_app_config_make();
    config.audio.latency_ms = 0;
    RB_EXPECT(rb_app_config_validate(&config));
    config.audio.latency_ms = RB_AUDIO_LATENCY_MS_MIN - 1;
    RB_EXPECT(!rb_app_config_validate(&config));
    config.audio.latency_ms = RB_AUDIO_LATENCY_MS_MAX + 1;
    RB_EXPECT(!rb_app_config_validate(&config));
    config.audio.latency_ms = RB_AUDIO_LATENCY_MS_MAX;
    RB_EXPECT(rb_app_config_validate(&config));
}

RB_TEST(app, renderer_backend_must_exist) {
    rb_app_config config = rb_app_config_make();
    RB_EXPECT(config.renderer.backend.data == NULL);
    config.renderer.backend = RB_STRING("null");
    RB_EXPECT(rb_app_config_validate(&config));
    config.renderer.backend = RB_STRING("paper");
    RB_EXPECT(!rb_app_config_validate(&config));
}

RB_TEST(app, audio_backend_must_exist_on_the_platform) {
    rb_app_config config = rb_app_config_make();
    config.audio.backend = RB_STRING("null");
    RB_EXPECT(rb_app_config_validate(&config));
    config.audio.backend = RB_STRING("no-such-backend");
    RB_EXPECT(!rb_app_config_validate(&config));
}

/* A value from a game's config, not a bug: refused before the renderer would assert on it. */
RB_TEST(app, vsync_must_be_an_rb_vsync) {
    rb_app_config config = rb_app_config_make();
    config.renderer.vsync = RB_VSYNC_OFF;
    RB_EXPECT(rb_app_config_validate(&config));
    config.renderer.vsync = RB_VSYNC_COUNT;
    RB_EXPECT(!rb_app_config_validate(&config));
}

RB_TEST(app, state_alignment_must_be_a_power_of_two) {
    rb_app_config config = rb_app_config_make();
    config.state_align = 0;
    RB_EXPECT(!rb_app_config_validate(&config));
    config.state_align = 24;
    RB_EXPECT(!rb_app_config_validate(&config));
}

RB_TEST(app, arenas_and_window_need_sizes) {
    rb_app_config config = rb_app_config_make();
    config.frame_reserve = 0;
    RB_EXPECT(!rb_app_config_validate(&config));

    config = rb_app_config_make();
    config.window.title = RB_STRING_NONE;
    RB_EXPECT(!rb_app_config_validate(&config));

    config = rb_app_config_make();
    config.window.height = 0;
    RB_EXPECT(!rb_app_config_validate(&config));
}

RB_TEST(app, uncapped_frame_rate_is_valid) {
    rb_app_config config = rb_app_config_make();
    config.max_fps = RB_APP_FPS_UNCAPPED;
    RB_EXPECT(rb_app_config_validate(&config));
}

/* ============================================================================
 * Runs that stop before startup
 * ========================================================================== */

static u32 g_configure_calls;
static u32 g_init_calls;

static bool count_init(void *state, rb_app *app) {
    (void)state;
    (void)app;
    ++g_init_calls;
    return true;
}

static void no_update(void *state, rb_app *app, f64 dt) {
    (void)state;
    (void)app;
    (void)dt;
}

static bool refuse_configure(rb_app_config *config) {
    (void)config;
    ++g_configure_calls;
    return false;
}

static bool break_configure(rb_app_config *config) {
    config->update_rate = 0;
    return true;
}

RB_TEST(app, failed_configure_stops_before_init) {
    g_init_calls = 0;
    int code = rb_app_run(
        &(rb_app_callbacks){.configure = refuse_configure, .init = count_init, .update = no_update},
        0, NULL);
    RB_EXPECT_EQ_INT(code, 1);
    RB_EXPECT_EQ_UINT(g_init_calls, 0);
}

RB_TEST(app, invalid_config_stops_before_init) {
    g_init_calls = 0;
    int code = rb_app_run(
        &(rb_app_callbacks){.configure = break_configure, .init = count_init, .update = no_update},
        0, NULL);
    RB_EXPECT_EQ_INT(code, 1);
    RB_EXPECT_EQ_UINT(g_init_calls, 0);
}

/* With other headers even the callbacks' layout may differ: nothing of the game may run. */
RB_TEST(app, version_mismatch_stops_before_configure) {
    g_configure_calls = 0;
    int code =
        rb_app_run_checked(&(rb_app_callbacks){.configure = refuse_configure, .update = no_update},
                           0, NULL, RB_VERSION_NUMBER + 1);
    RB_EXPECT_EQ_INT(code, 1);
    RB_EXPECT_EQ_UINT(g_configure_calls, 0);
}

#define TEST_LOG_FILE "logs/game.log.jsonl"

static bool log_to_file_then_break(rb_app_config *config) {
    config->log.file_path = RB_STRING(TEST_LOG_FILE);
    config->update_rate = 0;
    return true;
}

/*
 * The logger starts after configure, with its outputs; the configuration as
 * received is logged before validation, then the failure: all in the file,
 * which is beside the saves unless configure says otherwise.
 */
RB_TEST(app, run_logs_beside_the_saves) {
    static const char path[] = "test_app_log/" TEST_LOG_FILE;
    remove(path);
    char *argv[] = {"game", "--save-dir", "test_app_log"};
    int   code = rb_app_run(
        &(rb_app_callbacks){.configure = log_to_file_then_break, .update = no_update}, 3, argv);
    RB_EXPECT_EQ_INT(code, 1);

    FILE *file = fopen(path, "rb");
    RB_REQUIRE(file != NULL);
    static char text[8192];
    usize       size = fread(text, 1, sizeof(text) - 1, file);
    fclose(file);
    remove(path);
    text[size] = '\0';
    const char *received = strstr(text, "Config: 0 updates/s");
    const char *refused = strstr(text, "App config is invalid");
    RB_EXPECT(received != NULL);
    RB_EXPECT(refused != NULL);
    RB_EXPECT(received < refused);
    RB_EXPECT(strstr(text, "Exiting with code 1") != NULL);
}

static bool log_to_current_then_break(rb_app_config *config) {
    config->log.file_path = RB_STRING("test_app_current.jsonl");
    config->log_root = RB_FILE_ROOT_CURRENT;
    config->update_rate = 0;
    return true;
}

static bool g_config_says_no_file;

static void look_for_no_file(const rb_log_record *record, void *user) {
    RB_UNUSED(user);
    if (rb_test_contains(record->message, "Config: log")) {
        g_config_says_no_file = rb_test_contains(record->message, "no file");
    }
}

static bool log_to_a_folder_then_break(rb_app_config *config) {
    config->log.file_path = RB_STRING(".");
    config->log_root = RB_FILE_ROOT_CURRENT;
    config->update_rate = 0;
    return true;
}

/* The path is also what the error box sends the player to. */
RB_TEST(app, a_log_that_cannot_be_opened_is_not_announced) {
    g_config_says_no_file = false;
    RB_REQUIRE(rb_log_add_sink(look_for_no_file, NULL, RB_LOG_LEVEL_INFO));
    rb_app_run(&(rb_app_callbacks){.configure = log_to_a_folder_then_break, .update = no_update}, 0,
               NULL);
    rb_log_remove_sink(look_for_no_file, NULL);
    RB_EXPECT(g_config_says_no_file);
}

RB_TEST(app, log_root_moves_the_log) {
    remove("test_app_current.jsonl");
    rb_app_run(&(rb_app_callbacks){.configure = log_to_current_then_break, .update = no_update}, 0,
               NULL);
    /* remove fails on a file that is not there. */
    RB_EXPECT_EQ_INT(remove("test_app_current.jsonl"), 0);
}

/* ============================================================================
 * Command line
 * ========================================================================== */

static rb_app_args_result parse(int argc, char **argv, rb_app_options *options) {
    return rb_app_parse_args(argc, argv, options);
}

RB_TEST(app_args, none_is_a_plain_run) {
    rb_app_options options;
    RB_EXPECT_EQ_INT(parse(0, NULL, &options), RB_APP_ARGS_RUN);
    RB_EXPECT(options.script_path.data == NULL);
    RB_EXPECT(!options.listen);
    char *argv[] = {"game"};
    RB_EXPECT_EQ_INT(parse(1, argv, &options), RB_APP_ARGS_RUN);
}

RB_TEST(app_args, script_and_listen) {
    rb_app_options options;
    char          *argv[] = {"game", "--listen", "7777", "--script", "a b.txt"};
    RB_REQUIRE_EQ_INT(parse(5, argv, &options), RB_APP_ARGS_RUN);
    RB_EXPECT_EQ_STR(options.script_path, "a b.txt");
    RB_EXPECT(options.listen);
    RB_EXPECT_EQ_UINT(options.port, 7777);

    char *any_port[] = {"game", "--listen", "0"};
    RB_REQUIRE_EQ_INT(parse(3, any_port, &options), RB_APP_ARGS_RUN);
    RB_EXPECT(options.listen);
    RB_EXPECT_EQ_UINT(options.port, 0);
}

RB_TEST(app_args, save_dir) {
    rb_app_options options;
    char          *argv[] = {"game", "--save-dir", "saves dir"};
    RB_REQUIRE_EQ_INT(parse(3, argv, &options), RB_APP_ARGS_RUN);
    RB_EXPECT_EQ_STR(options.save_dir, "saves dir");
    char *none[] = {"game"};
    RB_REQUIRE_EQ_INT(parse(1, none, &options), RB_APP_ARGS_RUN);
    RB_EXPECT(options.save_dir.data == NULL);
}

RB_TEST(app_args, mistakes_are_refused) {
    rb_app_options options;
    char          *unknown[] = {"game", "--lsten", "7777"};
    RB_EXPECT_EQ_INT(parse(3, unknown, &options), RB_APP_ARGS_INVALID);
    char *no_folder[] = {"game", "--save-dir"};
    RB_EXPECT_EQ_INT(parse(2, no_folder, &options), RB_APP_ARGS_INVALID);
    char *empty_folder[] = {"game", "--save-dir", ""};
    RB_EXPECT_EQ_INT(parse(3, empty_folder, &options), RB_APP_ARGS_INVALID);
    char *no_file[] = {"game", "--script"};
    RB_EXPECT_EQ_INT(parse(2, no_file, &options), RB_APP_ARGS_INVALID);
    char *no_port[] = {"game", "--listen"};
    RB_EXPECT_EQ_INT(parse(2, no_port, &options), RB_APP_ARGS_INVALID);
    const char *bad_ports[] = {"65536", "-1", "77x", "", "123456"};
    for (u32 i = 0; i < RB_ARRAY_COUNT(bad_ports); ++i) {
        char *bad[] = {"game", "--listen", (char *)bad_ports[i]};
        RB_EXPECT_EQ_INT(parse(3, bad, &options), RB_APP_ARGS_INVALID);
    }
}

RB_TEST(app_args, help) {
    rb_app_options options;
    char          *argv[] = {"game", "--script", "s.txt", "--help"};
    RB_EXPECT_EQ_INT(parse(4, argv, &options), RB_APP_ARGS_HELP);
}

/* --save-dir moves the saves root before configure: a game's code never sees the player's. */
RB_TEST(app, save_dir_moves_the_saves_root_before_configure) {
    char *argv[] = {"game", "--save-dir", "test_app_saves/"};
    int   code = rb_app_run(&(rb_app_callbacks){.configure = refuse_configure, .update = no_update},
                            3, argv);
    RB_EXPECT_EQ_INT(code, 1);
    char      data[RB_FILE_PATH_MAX];
    rb_string root = rb_file_root_path(RB_FILE_ROOT_SAVES, data, sizeof(data));
    RB_REQUIRE(root.length > 16);
    RB_EXPECT_EQ_STR(rb_string_slice(root, root.length - 16, 16), "/test_app_saves/");
}

/* A bad option stops the run before configure: nothing of the game runs, exit code 1. */
RB_TEST(app, unknown_option_stops_before_configure) {
    g_configure_calls = 0;
    char *argv[] = {"game", "--nope"};
    int   code = rb_app_run(&(rb_app_callbacks){.configure = refuse_configure, .update = no_update},
                            2, argv);
    RB_EXPECT_EQ_INT(code, 1);
    RB_EXPECT_EQ_UINT(g_configure_calls, 0);
}
