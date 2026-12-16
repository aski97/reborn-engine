/* Entry point: the application layer runs the loop; the game is in orbit_game.c. */
#include <reborn/app/app.h>

#include "orbit_game.h"

int main(int argc, char **argv) {
    return rb_app_run(&orbit_game_callbacks, argc, argv);
}
