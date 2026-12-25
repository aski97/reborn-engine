/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Entry point: the application layer runs the loop; the game is in seedling_game.c. */
#include <reborn/app/app.h>

#include "seedling_game.h"

int main(int argc, char **argv) {
    return rb_app_run(&SEEDLING_GAME_CALLBACKS, argc, argv);
}
