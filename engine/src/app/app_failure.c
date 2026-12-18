/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Why a run could not start: the log's sink that keeps it, the text that tells it. */
#include "app/app_failure.h"

#include <stdio.h>

#include <reborn/core/assert.h>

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

void rb_app_failure_text(const rb_app_failure *failure, const char *title, const char *log_path,
                         char *out, usize size) {
    RB_ASSERT(failure != NULL && out != NULL && size > 0);
    snprintf(out, size, "%s could not start.%s%s%s%s", title != NULL ? title : "The game",
             failure->reason[0] != '\0' ? "\n\n" : "", failure->reason,
             log_path != NULL ? "\n\nThe details are in its log:\n" : "",
             log_path != NULL ? log_path : "");
}
