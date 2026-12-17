/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Why a run could not start, for a player who sees no console (ADR 0050): the
 * first failure's reason, kept from the log, and the text that tells it.
 */
#ifndef RB_APP_APP_FAILURE_H
#define RB_APP_APP_FAILURE_H

#include <reborn/core/log.h>

typedef struct rb_app_failure {
    char reason[512]; /* empty: nothing failed */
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
 * What to tell the player, into `out`: the game's `title`, the reason, where
 * the log is. `title` and `log_path` may be NULL: unknown, no log file. A path
 * too long for `size` is cut.
 */
void rb_app_failure_text(const rb_app_failure *failure, const char *title, const char *log_path,
                         char *out, usize size);

#endif /* RB_APP_APP_FAILURE_H */
