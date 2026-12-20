/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Why a run could not start, for a player who sees no console: the first
 * failure's reason, kept from the log, and the text that tells it.
 */
#ifndef RB_APP_APP_FAILURE_H
#define RB_APP_APP_FAILURE_H

#include <reborn/core/log.h>

typedef struct rb_app_failure {
    char reason[512]; /* a C string; empty: nothing failed */
    bool settled;     /* a FATAL record arrived: later ones are its consequences */
} rb_app_failure;

/*
 * A log sink, `user` being the rb_app_failure (zeroed), registered at ERROR.
 * Keeps the last ERROR before the first FATAL: the engine logs what went wrong
 * where it happens ("No GPU supports Vulkan"), then FATAL says only which phase
 * stopped ("App startup failed"), kept when no ERROR came before it.
 */
void rb_app_failure_sink(const rb_log_record *record, void *user);

/*
 * Watches the log with the sink above, from before the logger starts: a wrong
 * option or a configure that fails is a reason too. Until
 * rb_app_failure_start_logger the records go to the console as well, as they
 * would without a sink.
 */
void rb_app_failure_watch(rb_app_failure *failure);

/*
 * rb_log_startup while watching: its console takes the place of the one above.
 * The run got this far, so the errors until now, a log file that cannot be
 * opened included, stopped nothing: they are forgotten.
 */
bool rb_app_failure_start_logger(rb_app_failure *failure, const rb_log_config *config);

/* Ends the watch, whether the logger started or not. */
void rb_app_failure_unwatch(rb_app_failure *failure);

/*
 * What to tell the player, into `out`: the game's `title`, the reason, where
 * the log is. `title` and `log_path` may be none: unknown, no log file. A path
 * too long for `size` is cut.
 */
void rb_app_failure_text(const rb_app_failure *failure, rb_string title, rb_string log_path,
                         char *out, usize size);

#endif /* RB_APP_APP_FAILURE_H */
