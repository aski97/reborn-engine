/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* What a player without a console is told when the game does not start (ADR 0050). */
#include "rb_test.h"

#include <string.h>

#include "app/app_failure.h"

static void feed(rb_app_failure *failure, rb_log_level level, const char *message) {
    rb_app_failure_sink(&(rb_log_record){.level = level, .message = message}, failure);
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

RB_TEST(app_failure, text_names_the_game_the_reason_and_the_log) {
    rb_app_failure failure = {.reason = "No GPU"};
    char           text[256];
    rb_app_failure_text(&failure, "Blink", "C:/logs/blink.log.jsonl", text, sizeof(text));
    RB_EXPECT_EQ_STR(text, "Blink could not start.\n\nNo GPU\n\n"
                           "The details are in its log:\nC:/logs/blink.log.jsonl");
}

RB_TEST(app_failure, text_leaves_out_what_is_unknown) {
    rb_app_failure failure = {0};
    char           text[256];
    rb_app_failure_text(&failure, NULL, NULL, text, sizeof(text));
    RB_EXPECT_EQ_STR(text, "The game could not start.");
}
