/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * User interface: how widgets behave, never how they look. The engine knows
 * where each one is, which one the mouse or the keys are on, whether an event
 * presses it or brings it to another value, and what that stands for; drawing
 * is the game's, so every game (and tool) has a look of its own on the same
 * behavior.
 *
 * Nothing is built once and kept in step: the game lists the widgets its state
 * shows, every time it needs them, and gives the list to the functions below.
 * The same list is tested against the input and drawn, so what is seen and what
 * is pressed always agree. Only what lasts between events (where the mouse is,
 * the widget it holds, the one the keys are on) lives in an rb_ui.
 *
 *   // The list, from the game's state:
 *   rb_ui_layout layout = rb_ui_layout_make(window, 180.0f);
 *   rb_ui_list   list = {0};
 *   rb_rect rect = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER, 0.0f, -17.0f, 80.0f, 14.0f);
 *   rb_ui_list_add_button(&list, rect, RB_STRING("play"), MY_PLAY)->label = RB_STRING("PLAY");
 *   list.keys = RB_UI_KEYS_ARROWS;   // a menu; left at zero while the game is played
 *
 *   // on_event: the interface first, then the game.
 *   rb_ui_response response = rb_ui_handle_event(&ui, &list, event);
 *   if (response.pressed != NULL) {
 *       my_do(response.pressed->action);
 *   } else if (response.changed != NULL) {
 *       my_set(response.changed->action, response.value);
 *   } else if (!response.taken) {
 *       my_game_event(event);
 *   }
 *
 *   // render, the game's own look:
 *   for (u32 i = 0; i < list.count; ++i) {
 *       my_draw_widget(&list.items[i], rb_ui_get_state(&ui, &list, &list.items[i]));
 *   }
 *
 * Widgets are buttons, check boxes and sliders. Nothing is allocated. No global
 * state: callable at any time, an rb_ui by one thread at a time. Pointer
 * parameters must not be NULL (RB_ASSERT in debug builds).
 */
#ifndef RB_UI_UI_H
#define RB_UI_UI_H

#include <reborn/command/command.h>
#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/platform/platform.h>

/* ============================================================================
 * Layout
 * ========================================================================== */

/**
 * A window as a HUD measures it: in units of a whole number of pixels
 * (rb_text_pixel_scale), from anchors at whole pixels, so bitmap text and the
 * widgets' edges stay sharp.
 */
typedef struct rb_ui_layout {
    rb_vec2 window; /* pixels */
    rb_vec2 center; /* the window's middle, rounded down to a whole pixel */
    f32     unit;   /* pixels per unit: a whole number, at least 1 */
} rb_ui_layout;

/**
 * Measures a window.
 *
 * @param window its size in pixels
 * @param design_height how many units high the design is, above 0 (RB_ASSERT):
 *     with 180 a unit is 4 pixels at 720, 6 at 1080
 */
RB_API rb_ui_layout rb_ui_layout_make(rb_vec2 window, f32 design_height);

/**
 * What a rectangle is placed from: the point of the window, and the same point
 * of the rectangle. From an edge, a distance goes inward: 6, 6 is a margin of 6
 * in every corner. From the middle, x goes rightward and y downward.
 */
typedef enum rb_ui_anchor {
    RB_UI_ANCHOR_CENTER,
    RB_UI_ANCHOR_TOP_LEFT,
    RB_UI_ANCHOR_TOP, /* the middle of that edge, as the other sides */
    RB_UI_ANCHOR_TOP_RIGHT,
    RB_UI_ANCHOR_LEFT,
    RB_UI_ANCHOR_RIGHT,
    RB_UI_ANCHOR_BOTTOM_LEFT,
    RB_UI_ANCHOR_BOTTOM,
    RB_UI_ANCHOR_BOTTOM_RIGHT,
} rb_ui_anchor;

/**
 * The rectangle `width` by `height` units at `x`, `y` units from `anchor`, in
 * window pixels. Rows, columns and grids are cut from one (rb_ui_layout_cut).
 */
RB_API rb_rect rb_ui_layout_rect(const rb_ui_layout *layout, rb_ui_anchor anchor, f32 x, f32 y,
                                 f32 width, f32 height);

/** A side of a rectangle. */
typedef enum rb_ui_side {
    RB_UI_SIDE_LEFT,
    RB_UI_SIDE_TOP,
    RB_UI_SIDE_RIGHT,
    RB_UI_SIDE_BOTTOM,
} rb_ui_side;

/**
 * Cuts a strip off `rect`, along a side: what is left stays in `rect`, for the
 * next cut. Cut from the top it gives rows, from the left columns, each row cut
 * again the cells of a grid; what no cut took has the room that remains.
 *
 *   rb_rect row = rb_ui_layout_cut(&layout, &panel, RB_UI_SIDE_TOP, 20.0f, 2.0f);
 *   rb_rect icon = rb_ui_layout_cut(&layout, &row, RB_UI_SIDE_LEFT, 16.0f, 4.0f);
 *   rb_rect price = rb_ui_layout_cut(&layout, &row, RB_UI_SIDE_RIGHT, 40.0f, 4.0f);
 *   // `row` is now the name's, `panel` what lies under the row
 *
 * With too little room a strip keeps its size and goes past the opposite side.
 * The next ones from the same side follow it, none over another; one from the
 * opposite side may cover those already cut. `rect` stays empty.
 *
 * @param rect in window pixels, as the strip returned
 * @param size the strip's width (left, right) or height (top, bottom) in units,
 *     at least 0 (RB_ASSERT)
 * @param gap units left empty after the strip, at least 0 (RB_ASSERT)
 */
RB_API rb_rect rb_ui_layout_cut(const rb_ui_layout *layout, rb_rect *rect, rb_ui_side side,
                                f32 size, f32 gap);

/* ============================================================================
 * Widgets
 * ========================================================================== */

/** What a widget does when it is used. */
typedef enum rb_ui_widget_kind {
    RB_UI_WIDGET_BUTTON,
    RB_UI_WIDGET_CHECK_BOX, /* pressed as a button is; the game flips what it shows */
    RB_UI_WIDGET_SLIDER,    /* never pressed: changed, by a drag or a key */
} rb_ui_widget_kind;

/**
 * A widget: what it is, not what it looks like. What it shows is a copy of the
 * game's state, which only the game changes.
 *
 * Made by the function of its kind (rb_ui_list_add_button...), which asks for
 * what it cannot do without; the rest starts at zero, for the game to set.
 */
typedef struct rb_ui_widget {
    rb_ui_widget_kind kind;

    rb_rect   rect;  /* window pixels: where a press is its; a slider's thumb runs along it */
    rb_string label; /* what it says; none when the game draws an icon */
    rb_string name;  /* its identity, unique in the list, whatever its label says now: what an
                        agent asks for */
    bool disabled;   /* shown, but a press does nothing now */
    u32  action;     /* the game's own number for what a press or a change does */

    bool checked; /* a check box's */

    /*
     * A slider's, in the game's own measure. A value outside the limits shows at
     * the nearest; the mouse and the keys give one that is a whole number of
     * steps from `min`, or a limit.
     */
    f32 value;
    f32 min;         /* at the left end */
    f32 max;         /* at the right end, above min (RB_ASSERT) */
    f32 step;        /* at least 0 (RB_ASSERT). 0: any value; a key goes by twentieths */
    f32 thumb_width; /* pixels, at least 0 (RB_ASSERT). 0: a bar that fills, with nothing to grab */
} rb_ui_widget;

/* What one screen shows: more asks for a list that scrolls, not for more room. */
#define RB_UI_MAX_WIDGETS 32u

/**
 * The keys a screen gives its widgets: some move among them, Enter and Space
 * press. Those keys are then no longer the game's.
 */
typedef enum rb_ui_keys {
    RB_UI_KEYS_NONE, /* the mouse alone: a button beside a game played with the arrows */
    RB_UI_KEYS_ARROWS,
    RB_UI_KEYS_ARROWS_AND_WASD, /* for a game that walks with either */
} rb_ui_keys;

/**
 * The widgets one screen shows, in drawing order: where two overlap, the later
 * is on top. Zeroed, it is empty and takes no key.
 *
 * Made again at each use, its labels composed in the frame arena: the texts of
 * its widgets must live as long as the list.
 */
typedef struct rb_ui_list {
    rb_ui_widget items[RB_UI_MAX_WIDGETS];
    u32          count;
    rb_ui_keys   keys;
} rb_ui_list;

/**
 * Appends a button.
 *
 * @param list not full (RB_ASSERT)
 * @param name not empty, nor in the list yet (RB_ASSERT)
 * @return the widget in the list, to set what else it has: `label`, `disabled`
 */
RB_API rb_ui_widget *rb_ui_list_add_button(rb_ui_list *list, rb_rect rect, rb_string name,
                                           u32 action);

/** Appends a check box, as rb_ui_list_add_button does a button. */
RB_API rb_ui_widget *rb_ui_list_add_check_box(rb_ui_list *list, rb_rect rect, rb_string name,
                                              u32 action, bool checked);

/**
 * Appends a slider, as rb_ui_list_add_button does a button. It takes any value
 * and has no thumb until `step` and `thumb_width` are set:
 *
 *   rb_ui_widget *slider = rb_ui_list_add_slider(&list, track, RB_STRING("volume"), MY_VOLUME,
 *                                                volume, 0.0f, 100.0f);
 *   slider->step = 5.0f;
 *   slider->thumb_width = 6.0f * layout.unit;
 *
 * @param max above `min` (RB_ASSERT)
 */
RB_API rb_ui_widget *rb_ui_list_add_slider(rb_ui_list *list, rb_rect rect, rb_string name,
                                           u32 action, f32 value, f32 min, f32 max);

/** The widget called `name`, NULL if it does not show. */
RB_API const rb_ui_widget *rb_ui_list_find(const rb_ui_list *list, rb_string name);

/** The topmost widget under `point` (window pixels, edges included), NULL if none. */
RB_API const rb_ui_widget *rb_ui_list_at(const rb_ui_list *list, rb_vec2 point);

/**
 * Where a slider's thumb is, in window pixels: `thumb_width` wide at a whole
 * pixel, as high as the slider. It never goes past the ends of a slider at whole
 * pixels and at least as wide. What is left of its middle is the part of a bar
 * to fill.
 *
 * @param slider a widget of that kind (RB_ASSERT)
 */
RB_API rb_rect rb_ui_slider_thumb(const rb_ui_widget *slider);

/* ============================================================================
 * Behavior
 * ========================================================================== */

/** What the interface remembers between events. Zeroed, it has seen no input yet. */
typedef struct rb_ui {
    rb_vec2 mouse; /* window pixels */
    bool    has_mouse;
    bool    mouse_leads; /* the mouse was used after the keys: the focus is what it is on */
    bool    mouse_taken; /* the left button went down on a widget and is still down */
    u64     held;        /* that widget's name, hashed: the list is made again meanwhile. 0: none */
    f32     grab;        /* a slider held: how far right of the thumb's middle it was taken */
    f32     drag_x;      /* a slider held: the mouse's x it was last brought to */
    u64     focused;     /* the widget the keys went to, its name hashed. 0: none */
    rb_key  key;         /* the last key taken, while it is down: its repeats are taken too */
} rb_ui;

/** What an event did to the interface. */
typedef struct rb_ui_response {
    const rb_ui_widget *pressed; /* in the list given: what to do now; NULL: nothing */
    const rb_ui_widget *changed; /* in the list given: the slider that moved; NULL: none */
    f32                 value;   /* the new value of `changed`, for the game to keep */
    bool                taken;   /* the event was the interface's: not for the game beneath */
} rb_ui_response;

/**
 * Takes in `event`. The mouse is followed; the left button going down over a
 * widget holds it, and coming up over the same one presses it. Released
 * anywhere else, or canceled (the window lost the focus), it presses nothing.
 *
 * A slider changes at once, and at every move until the release, wherever the
 * mouse goes: pressed beside its thumb, the thumb comes there; on it, nothing
 * moves until the mouse does. Canceled, it keeps the last value given.
 *
 * Both events of the left button are taken when it went down on a widget, a
 * disabled one too, which is never pressed: the game beneath does not mistake
 * them for its own. So are the mouse's moves while a slider is held.
 *
 * With the list's `keys` one widget at most has the focus, of whichever was used
 * last. The mouse, once it moves or presses: the widget it is on, or none. The
 * keys, any of them, and before anything is used: where the mouse had it, or
 * where the keys left it on this screen, or the first enabled widget, unless
 * rb_ui_set_focus names another.
 *
 * An arrow moves the focus to the nearest enabled widget that way, if any; left
 * and right bring a slider to its next step instead. Enter and Space press at
 * once. A key held goes on moving, never pressing. While the mouse holds a widget
 * they do nothing.
 *
 * Those keys are taken, except when Enter or Space finds nothing with the focus
 * (the mouse beside every widget): it is the game's. So are the releases, any
 * key with Ctrl, Alt or Super, and the repeats of one pressed before the screen
 * took keys. Other events are never taken.
 */
RB_API rb_ui_response rb_ui_handle_event(rb_ui *ui, const rb_ui_list *list, const rb_event *event);

/**
 * Gives the focus to the keys, on the widget called `name`: for a screen that
 * opens on another than its first, as a menu on what was chosen last. Called
 * when the screen opens, not each time its list is made: from there the keys
 * move it, and the mouse takes it as soon as it is used.
 *
 * Nothing shows until a list has `keys`. One where that widget is missing or
 * disabled starts from its first enabled one.
 *
 * @param name not empty (RB_ASSERT); not kept
 */
RB_API void rb_ui_set_focus(rb_ui *ui, rb_string name);

/** What a game draws a widget by. */
typedef enum rb_ui_state {
    RB_UI_STATE_IDLE,
    RB_UI_STATE_FOCUSED, /* the mouse or the keys are on it: a press would act. One at most */
    RB_UI_STATE_HELD,    /* the mouse is on it, its button down: the release will press it. A
                            slider: being dragged, wherever the mouse is */
    RB_UI_STATE_DISABLED,
} rb_ui_state;

/** How `widget`, one of `list`'s (RB_ASSERT), stands now. */
RB_API rb_ui_state rb_ui_get_state(const rb_ui *ui, const rb_ui_list *list,
                                   const rb_ui_widget *widget);

/**
 * Writes into a command's reply "focused", the name of the widget in
 * RB_UI_STATE_FOCUSED ("" if none), and a "widgets" object: each widget by name
 * with its label, disabled, rectangle and center in window pixels, where an
 * agent clicks; `checked` for a check box; for a slider `value`, `min`, `max`,
 * `step` and `thumb_width`: from half a thumb inside one end to half inside the
 * other, a click gives the values in between, except on the thumb, where it
 * changes nothing.
 */
RB_API void rb_ui_list_reply(const rb_ui *ui, const rb_ui_list *list, rb_command_reply *reply);

#endif /* RB_UI_UI_H */
