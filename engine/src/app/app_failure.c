/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Why a run could not start: the log's sink that keeps it, the text that tells it. */
#include "app/app_failure.h"

#include <stdio.h>

#include <reborn/core/assert.h>

#include "core/log_internal.h"
#include "core/utf8.h"

void rb_app_failure_sink(const rb_log_record *record, void *user) {
    rb_app_failure *failure = user;
    if (failure->settled) {
        return;
    }
    failure->settled = record->level == RB_LOG_LEVEL_FATAL;
    if (!failure->settled || failure->reason[0] == '\0') {
        rb_utf8_copy(failure->reason, sizeof(failure->reason), record->message);
    }
}

void rb_app_failure_watch(rb_app_failure *failure) {
    RB_ASSERT(failure != NULL);
    rb_log_add_sink(rb_log_console_sink, NULL, RB_LOG_LEVEL_TRACE);
    rb_log_add_sink(rb_app_failure_sink, failure, RB_LOG_LEVEL_ERROR);
}

bool rb_app_failure_start_logger(rb_app_failure *failure, const rb_log_config *config) {
    RB_ASSERT(failure != NULL);
    rb_log_remove_sink(rb_log_console_sink, NULL);
    bool started = rb_log_startup(config);
    *failure = (rb_app_failure){0};
    return started;
}

void rb_app_failure_unwatch(rb_app_failure *failure) {
    RB_ASSERT(failure != NULL);
    rb_log_remove_sink(rb_app_failure_sink, failure);
    /* Still the watch's own only when the logger never started; its shutdown removed the other. */
    rb_log_remove_sink(rb_log_console_sink, NULL);
}

void rb_app_failure_text(const rb_app_failure *failure, rb_string title, rb_string log_path,
                         char *out, usize size) {
    RB_ASSERT(failure != NULL && out != NULL && size > 0);
    rb_string game = title.data != NULL ? title : RB_STRING("The game");
    snprintf(out, size, RB_STRING_FMT " could not start.%s%s%s" RB_STRING_FMT, RB_STRING_ARG(game),
             failure->reason[0] != '\0' ? "\n\n" : "", failure->reason,
             log_path.data != NULL ? "\n\nThe details are in its log:\n" : "",
             RB_STRING_ARG(log_path));
}
