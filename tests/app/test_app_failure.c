/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* What a player without a console is told when the game does not start. */
#include "rb_test.h"

#include <string.h>

#include "app/app_failure.h"

static void feed(rb_app_failure *failure, rb_log_level level, const char *message) {
    rb_app_failure_sink(&(rb_log_record){.level = level, .message = rb_string_from_cstr(message)},
                        failure);
}

RB_TEST(app_failure, the_error_before_the_fatal_is_the_reason) {
    rb_app_failure failure = {0};
    feed(&failure, RB_LOG_LEVEL_ERROR, "No GPU supports Vulkan");
    feed(&failure, RB_LOG_LEVEL_FATAL, "App startup failed");
    RB_EXPECT_EQ_STR(failure.reason, "No GPU supports Vulkan");
}

/* An error the engine got over (no audio device) comes before the one that stopped it. */
RB_TEST(app_failure, the_last_error_wins) {
    rb_app_failure failure = {0};
    feed(&failure, RB_LOG_LEVEL_ERROR, "survived");
    feed(&failure, RB_LOG_LEVEL_ERROR, "fatal one");
    feed(&failure, RB_LOG_LEVEL_FATAL, "App init failed");
    RB_EXPECT_EQ_STR(failure.reason, "fatal one");
}

/* The shutdown after a failure may log errors of its own (leaks). */
RB_TEST(app_failure, what_follows_the_fatal_changes_nothing) {
    rb_app_failure failure = {0};
    feed(&failure, RB_LOG_LEVEL_FATAL, "App init failed");
    feed(&failure, RB_LOG_LEVEL_ERROR, "Memory leak");
    feed(&failure, RB_LOG_LEVEL_FATAL, "another");
    RB_EXPECT_EQ_STR(failure.reason, "App init failed");
}

/* One byte is left for the last character, which takes two. */
RB_TEST(app_failure, a_reason_too_long_is_cut_at_a_character) {
    rb_app_failure failure = {0};
    char           message[sizeof(failure.reason) + 2];
    memset(message, 'a', sizeof(failure.reason) - 2);
    strcpy(message + sizeof(failure.reason) - 2, "\xC3\xA0");
    feed(&failure, RB_LOG_LEVEL_ERROR, message);
    RB_EXPECT_EQ_UINT(strlen(failure.reason), sizeof(failure.reason) - 2);
    RB_EXPECT_EQ_INT(failure.reason[sizeof(failure.reason) - 3], 'a');
}

/* What configure logs, before the logger starts: the game's own words, not only "failed". */
RB_TEST(app_failure, a_failure_before_the_logger_is_kept) {
    rb_app_failure failure = {0};
    rb_app_failure_watch(&failure);
    RB_LOG_ERROR("levels.json: not found");
    RB_LOG_FATAL("App configure failed");
    rb_app_failure_unwatch(&failure);
    RB_EXPECT_EQ_STR(failure.reason, "levels.json: not found");
}

/* The run goes on without its log file: what stops it later is the reason, not that. */
RB_TEST(app_failure, what_did_not_stop_the_run_is_forgotten) {
    rb_app_failure failure = {0};
    rb_app_failure_watch(&failure);
    RB_LOG_ERROR("a warning of configure's, logged as an error");
    RB_EXPECT(!rb_app_failure_start_logger(
        &failure, &(rb_log_config){.file_path = RB_STRING("no/such/folder/game.log.jsonl")}));
    RB_LOG_FATAL("App init failed");
    rb_log_shutdown();
    rb_app_failure_unwatch(&failure);
    RB_EXPECT_EQ_STR(failure.reason, "App init failed");
}

static void count_records(const rb_log_record *record, void *user) {
    (void)record;
    ++*(u32 *)user;
}

/* Nothing of the watch is left behind, started logger or not: every output is free again. */
RB_TEST(app_failure, the_watch_leaves_no_output_behind) {
    for (u32 started = 0; started < 2; ++started) {
        rb_app_failure failure = {0};
        rb_app_failure_watch(&failure);
        if (started == 1) {
            RB_EXPECT(rb_app_failure_start_logger(&failure, NULL));
            rb_log_shutdown();
        }
        rb_app_failure_unwatch(&failure);
        u32 counts[RB_LOG_MAX_SINKS] = {0};
        for (u32 i = 0; i < RB_LOG_MAX_SINKS; ++i) {
            RB_EXPECT(rb_log_add_sink(count_records, &counts[i], RB_LOG_LEVEL_ERROR));
        }
        RB_LOG_ERROR("to the counters");
        for (u32 i = 0; i < RB_LOG_MAX_SINKS; ++i) {
            rb_log_remove_sink(count_records, &counts[i]);
            RB_EXPECT_EQ_UINT(counts[i], 1);
        }
        RB_EXPECT_EQ_STR(failure.reason, "");
    }
}

RB_TEST(app_failure, text_names_the_game_the_reason_and_the_log) {
    rb_app_failure failure = {.reason = "No GPU"};
    char           text[256];
    rb_app_failure_text(&failure, RB_STRING("Blink"), RB_STRING("C:/logs/blink.log.jsonl"), text,
                        sizeof(text));
    RB_EXPECT_EQ_STR(text, "Blink could not start.\n\nNo GPU\n\n"
                           "The details are in its log:\nC:/logs/blink.log.jsonl");
}

RB_TEST(app_failure, text_leaves_out_what_is_unknown) {
    rb_app_failure failure = {0};
    char           text[256];
    rb_app_failure_text(&failure, RB_STRING_NONE, RB_STRING_NONE, text, sizeof(text));
    RB_EXPECT_EQ_STR(text, "The game could not start.");
}
