/*
 * Orbit's input layer (ADR 0014, ADR 0030): platform events become the game's
 * actions (instants: start, pause) and, once per step, its controls (what is
 * held: a turn key, the mouse's direction). The rules never see a key or a
 * mouse, and a test or a replay feeds them the same actions and controls.
 * Pure: the camera and the window's size come in, the input remembers only
 * what the events told it.
 */
#ifndef ORBIT_INPUT_H
#define ORBIT_INPUT_H

#include <reborn/camera2d.h>
#include <reborn/platform.h>

#include "orbit_rules.h"

/* The mouse this close to the ring's center gives no direction to aim at, world units. */
#define ORBIT_AIM_DEAD_ZONE 0.4f

/* Zeroed, nothing is held and the mouse has not been seen. */
typedef struct orbit_input {
    u32     left;      /* a bit per counterclockwise key held: the left arrow, A */
    u32     right;     /* a bit per clockwise key held: the right arrow, D */
    bool    aiming;    /* the mouse moved after the last turn key: it leads */
    rb_vec2 mouse;     /* where the mouse was last, world units */
    bool    has_mouse; /* `mouse` was set */
} orbit_input;

/*
 * Takes in `event`: a turn key or the mouse updates what is held (a turn key
 * gives the lead to the keys, a mouse move or press to the mouse, mapped
 * through `camera` for a window of `target` pixels). True with `out` set when
 * the event is also an action: Space or Enter a start, the left button a
 * click, P or Escape a pause toggle, the window losing the focus a pause.
 * Repeats of a held key are not actions.
 */
bool orbit_input_event(orbit_input *input, const rb_event *event, const rb_camera2d *camera,
                       rb_vec2 target, orbit_action *out);

/*
 * The controls for the next step: aiming at the mouse's angle about `center`
 * when the mouse leads and lies outside ORBIT_AIM_DEAD_ZONE; else the keys,
 * clockwise minus counterclockwise (both held: still).
 */
orbit_controls orbit_input_controls(const orbit_input *input, rb_vec2 center);

#endif /* ORBIT_INPUT_H */
