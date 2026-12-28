/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Blink's input layer: platform events become the game's actions, so the rules
 * never see a mouse or a key, and a test or a replay can feed them the same
 * actions. Pure: the state (which buttons show), the camera and the window's
 * size come in. The player's settings come in too, and are changed here, on
 * their page or by F11: they are not the rules'.
 */
#ifndef BLINK_INPUT_H
#define BLINK_INPUT_H

#include <reborn/renderer/camera2d.h>
#include <reborn/platform/platform.h>
#include <reborn/ui/ui.h>

#include "blink_rules.h"
#include "blink_settings.h"

/*
 * The HUD's measures, shared with the view: the distance from the window's
 * edges, and the pause button's side, in HUD units (blink_hud_layout).
 */
#define BLINK_HUD_MARGIN 6.0f
#define BLINK_PAUSE_SIDE 12.0f /* the pause button, square, in the top right corner */

/* The HUD's units for a window of `window` pixels, the buttons' and the view's. */
rb_ui_layout blink_hud_layout(rb_vec2 window);

/*
 * An item's row in the shop, cut into its parts, in window pixels: the view
 * draws the first three, the input lays the item's button in the last.
 */
typedef struct blink_shop_row {
    rb_rect icon;
    rb_rect name;
    rb_rect use;
    rb_rect button;
} blink_shop_row;

blink_shop_row blink_shop_row_make(const rb_ui_layout *layout, blink_item item);

/* The settings, a row each on their page, from the top. */
typedef enum blink_setting {
    BLINK_SETTING_VOLUME,
    BLINK_SETTING_SHAKE,
    BLINK_SETTING_VSYNC,
    BLINK_SETTING_FULLSCREEN,
    BLINK_SETTING_COUNT,
} blink_setting;

/*
 * A setting's row, cut into its parts, in window pixels: the view draws the
 * first and the last, the input lays the slider or the check box in the middle.
 */
typedef struct blink_settings_row {
    rb_rect label;
    rb_rect control;
    rb_rect value;
} blink_settings_row;

blink_settings_row blink_settings_row_make(const rb_ui_layout *layout, blink_setting setting);

/*
 * The buttons on screen, widgets of the engine's: the pause button has no
 * label, the view draws its two bars; a disabled one is an item locked or too
 * dear. Each one's `action` is an index into `actions`, what a press stands
 * for; a slider's and a check box's is the blink_setting it changes.
 */
typedef struct blink_buttons {
    rb_ui_list   list;
    blink_action actions[RB_UI_MAX_WIDGETS];
    rb_rect      below; /* the menu's column under its last button, for the view's lines */
} blink_buttons;

/*
 * The buttons `state` shows in a window of `window` pixels, laid out in whole
 * pixels from its center: on the title's menu PLAY, SHOP, LEGEND, SETTINGS and
 * CREDITS, on the shop an item's on its row (BUY and its price, or ON or OFF
 * once owned), on the settings a slider or a check box a row, on every page
 * BACK; the pause button in the top right corner while a game can be paused
 * (the rules keep targets out of it); RESUME and SETTINGS while it can be
 * resumed; MENU at game over, once a click may restart. The title and
 * the pause take the arrows, Enter and Space; at game over Space plays again.
 * The view draws this list, the engine tests the presses against it. Its labels
 * may be composed in `frame`, the frame arena: the list lasts no longer.
 */
void blink_input_buttons(const blink_state *state, const blink_settings *settings, rb_vec2 window,
                         rb_arena *frame, blink_buttons *out);

/*
 * The action `event` stands for, if any. `ui` follows the mouse and the keys and
 * takes the presses on a button, its action if it is not disabled; a left press
 * elsewhere is a click at its world point (through `camera`, for a window of
 * `target` pixels). Space starts a game at game over, and on the title's menu
 * when no button has the focus; Esc pauses and resumes (on a title's page and at
 * game over: the menu; on the settings of a paused game: the pause); S, L and C
 * show the shop, the legend and the credits on the title (again: the menu); the
 * window losing its focus or minimized pauses. False for every other event, those
 * that change `settings` too: on their page, and F11 the fullscreen anywhere.
 * `frame` as for blink_input_buttons.
 */
bool blink_input_translate(rb_ui *ui, const rb_event *event, const blink_state *state,
                           blink_settings *settings, const rb_camera2d *camera, rb_vec2 target,
                           rb_arena *frame, blink_action *out);

#endif /* BLINK_INPUT_H */
