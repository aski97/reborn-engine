/*
 * Entry point. The application layer does the rest: version check, logger,
 * systems, loop (ADR 0011); the game is in game.c.
 */
#include <reborn/app/app.h>

#include "game.h"

int main(int argc, char **argv) {
    return rb_app_run(&sandbox_game, argc, argv);
}
