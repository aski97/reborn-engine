/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Entry point: the application layer runs the loop; the sandbox's side of it is in game.c. */
#include <reborn/app/app.h>

#include "game.h"

int main(int argc, char **argv) {
    return rb_app_run(&SANDBOX_GAME, argc, argv);
}
