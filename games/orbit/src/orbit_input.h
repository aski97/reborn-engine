/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's input layer: platform events become the game's actions (instants:
 * start, pause) and, once per step, its controls (what is held: a turn key, the
 * mouse's direction). The rules never see a key or a mouse, and a test or a
 * replay feeds them the same actions and controls. Pure: the state, the camera
 * and the window's size come in, the input remembers only what the events told
 * it. The player's settings come in too, and are changed here, on their page or
 * by F11: they are not the rules'.
 */
#ifndef ORBIT_INPUT_H
#define ORBIT_INPUT_H

#include <reborn/renderer/camera2d.h>
#include <reborn/platform/platform.h>
#include <reborn/ui/ui.h>

#include "orbit_rules.h"
#include "orbit_settings.h"

/*
 * The HUD's measures, shared with the view: the distance from the window's
 * edges, and the pause button's side, in HUD units (orbit_hud_layout).
 */
#define ORBIT_HUD_MARGIN 6.0f
#define ORBIT_PAUSE_SIDE 13.0f

/* The mouse this close to the ring's center gives no direction to aim at, world units. */
#define ORBIT_AIM_DEAD_ZONE 0.4f

/* Zeroed, nothing is held and the mouse has not been seen. */
typedef struct orbit_input {
    rb_ui   ui;     /* the mouse and the keys on the buttons */
    u32     left;   /* a bit per counterclockwise key held: the left arrow, A */
    u32     right;  /* a bit per clockwise key held: the right arrow, D */
    bool    aiming; /* the mouse moved after the last turn key: it leads */
    rb_vec2 mouse;  /* where it aims, window pixels: not where it pressed a button */
} orbit_input;

/*
 * The buttons on screen, widgets of the engine's: the pause button has no
 * label, the view draws its two bars. Each one's `action` is an index into
 * `actions`, what a press stands for; a slider's and a check box's is the
 * orbit_setting it changes.
 */
typedef struct orbit_buttons {
    rb_ui_list   list;
    orbit_action actions[RB_UI_MAX_WIDGETS];
    rb_rect      below; /* the menu's column under its last button, for the view's record */
} orbit_buttons;

/* The HUD's units for a window of `window` pixels, the buttons' and the view's. */
rb_ui_layout orbit_hud_layout(rb_vec2 window);

/* The settings, a row each on their page, from the top. */
typedef enum orbit_setting {
    ORBIT_SETTING_VOLUME,
    ORBIT_SETTING_SHAKE,
    ORBIT_SETTING_VSYNC,
    ORBIT_SETTING_FULLSCREEN,
    ORBIT_SETTING_COUNT,
} orbit_setting;

/*
 * A setting's row, cut into its parts, in window pixels: the view draws the
 * first and the last, the input lays the slider or the check box in the middle.
 */
typedef struct orbit_settings_row {
    rb_rect label;
    rb_rect control;
    rb_rect value;
} orbit_settings_row;

orbit_settings_row orbit_settings_row_make(const rb_ui_layout *layout, orbit_setting setting);

/*
 * The buttons `state` shows in a window of `window` pixels: PLAY, LEGEND,
 * SETTINGS and CREDITS on the title's menu, BACK on its pages, over it on the
 * settings a slider or a check box a row; the pause button in a game, RESUME and
 * SETTINGS while paused; MENU at game over, once a click may restart. The title
 * and the pause take the arrows, Enter and Space; in a game the arrows turn the
 * arc, and at game over Space plays again. The view draws this list, the engine
 * tests the presses against it.
 */
void orbit_input_buttons(const orbit_state *state, const orbit_settings *settings, rb_vec2 window,
                         orbit_buttons *out);

/*
 * Takes in `event`: a turn key or the mouse updates what is held (a turn key
 * gives the lead to the keys, a mouse move or press to the mouse). `target` is
 * the window in pixels, where the buttons are. True with `out` set when the
 * event is also an action: the left button on a button, its action, elsewhere a
 * click; Space or Enter, on the title and in the pause, the action of the button
 * with the focus, else a start, but not from the title's pages; L and C the
 * legend and the credits on the title (again: the menu); P a pause toggle; Escape
 * the same in a game, the menu outside one, the pause from its settings; the
 * window losing the focus or minimized a pause. Repeats of a held key are not
 * actions, nor is what changes `settings`: on their page, and F11 the fullscreen
 * anywhere.
 */
bool orbit_input_event(orbit_input *input, const rb_event *event, const orbit_state *state,
                       orbit_settings *settings, rb_vec2 target, orbit_action *out);

/*
 * The controls for the next step: aiming at the mouse's angle about `center`
 * when the mouse leads and lies outside ORBIT_AIM_DEAD_ZONE; else the keys,
 * clockwise minus counterclockwise (both held: still). The mouse is mapped
 * through `camera` for the window as it is now, `target` pixels: resized under
 * a still mouse, the aim stays under it.
 */
orbit_controls orbit_input_controls(const orbit_input *input, const rb_camera2d *camera,
                                    rb_vec2 target, rb_vec2 center);

#endif /* ORBIT_INPUT_H */
