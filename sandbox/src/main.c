/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Entry point. The application layer does the rest: version check, logger,
 * systems, loop (ADR 0011); the game is in game.c.
 */
#include <reborn/app/app.h>

#include "game.h"

int main(int argc, char **argv) {
    return rb_app_run(&SANDBOX_GAME, argc, argv);
}
