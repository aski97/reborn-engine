/* Entry point: the application layer runs the loop; the game is in blink_game.c. */
#include <reborn/app/app.h>

#include "blink_game.h"

int main(int argc, char **argv) {
    return rb_app_run(&BLINK_GAME_CALLBACKS, argc, argv);
}
