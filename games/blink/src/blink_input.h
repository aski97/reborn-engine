/*
 * Blink's input layer (ADR 0014): platform events become the game's actions,
 * so the rules never see a mouse or a key, and a test or a replay can feed
 * them the same actions. Pure: the state (which buttons show), the camera and
 * the window's size come in.
 */
#ifndef BLINK_INPUT_H
#define BLINK_INPUT_H

#include <reborn/camera2d.h>
#include <reborn/platform.h>

#include "blink_rules.h"

/*
 * The HUD's measures (ADR 0031): window pixels per HUD unit, a whole number
 * from a design height of 180, and its margin from the window's edges, in
 * HUD units. The view draws with them, the buttons are laid out with them.
 */
#define BLINK_HUD_MARGIN 6.0f
#define BLINK_PAUSE_SIDE 12.0f /* the pause button, square, in the top right corner */
f32 blink_hud_unit(rb_vec2 window);

/*
 * The middle of an item's row in the shop (ADR 0049), in HUD units below the
 * window's center. The view draws the item's look, name and use there, the
 * input lays its button there.
 */
f32 blink_shop_row(blink_item item);

/*
 * A button on screen (ADR 0044): where, in window pixels; its label, empty for
 * the pause button's two bars; the name blink.state gives it (the label, an
 * item's name, "pause"); dim when a press does nothing now (an item locked or
 * too dear); the action a press stands for.
 */
typedef struct blink_button {
    rb_rect      rect;
    char         label[16];
    const char  *key;
    bool         dim;
    blink_action action;
} blink_button;

/* The title's menu has four, the shop one per item and BACK. */
#define BLINK_MAX_BUTTONS 8u

typedef struct blink_buttons {
    blink_button items[BLINK_MAX_BUTTONS];
    u32          count;
} blink_buttons;

/*
 * The buttons `state` shows in a window of `window` pixels, laid out in whole
 * pixels from its center: on the title's menu PLAY, SHOP, LEGEND and CREDITS,
 * on the shop an item's on its row (BUY and its price, or ON or OFF once
 * owned), on every other page BACK; the pause button in the top right corner
 * while a game can be paused (the rules keep targets out of it); RESUME while
 * it can be resumed; MENU at game over, once a click may restart. The view
 * draws this list, a press is tested against it: they always agree.
 */
void blink_input_buttons(const blink_state *state, rb_vec2 window, blink_buttons *out);

/* The button under `point` (window pixels, edges included), NULL if none. */
const blink_button *blink_button_at(const blink_buttons *buttons, rb_vec2 point);

/*
 * The action `event` stands for, if any. A left button press on a button is
 * its action, elsewhere a click at its world point (through `camera`, for a
 * window of `target` pixels). Space starts a game, Esc pauses and resumes (on
 * a title's page and at game over: the menu), S, L and C show the shop, the
 * legend and the credits on the title (again: the menu). The
 * window losing its focus or minimized pauses. False for every other event.
 */
bool blink_input_translate(const rb_event *event, const blink_state *state,
                           const rb_camera2d *camera, rb_vec2 target, blink_action *out);

#endif /* BLINK_INPUT_H */
