/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * User interface: how widgets behave, never how they look. The engine knows
 * where each one is, which one the mouse is on or holds down, whether an event
 * presses it and what that press stands for; drawing is the game's, so every
 * game (and tool) has a look of its own on the same behavior.
 *
 * Nothing is built once and kept in step: the game lists the widgets its state
 * shows, every time it needs them, and gives the list to the functions below.
 * The same list is tested against the input and drawn, so what is seen and what
 * is pressed always agree. Only what lasts between events (where the mouse is,
 * the widget it holds) lives in an rb_ui.
 *
 *   // The list, from the game's state:
 *   rb_ui_layout layout = rb_ui_layout_make(window, 180.0f);
 *   rb_ui_list   list = {0};
 *   rb_ui_list_add(&list, &(rb_ui_widget){
 *       .rect = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER, 0.0f, -17.0f, 80.0f, 14.0f),
 *       .label = "PLAY", .name = "PLAY", .action = MY_PLAY});
 *
 *   // on_event: the interface first, then the game.
 *   rb_ui_response response = rb_ui_handle_event(&ui, &list, event);
 *   if (response.pressed != NULL) {
 *       my_do(response.pressed->action);
 *   } else if (!response.taken) {
 *       my_game_event(event);
 *   }
 *
 *   // render, the game's own look:
 *   for (u32 i = 0; i < list.count; ++i) {
 *       my_draw_widget(&list.items[i], rb_ui_get_state(&ui, &list, &list.items[i]));
 *   }
 *
 * Buttons are the only kind of widget. Nothing is allocated. No global state:
 * callable at any time, an rb_ui by one thread at a time. Pointer parameters
 * must not be NULL (RB_ASSERT in debug builds).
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

/** What a rectangle is placed from. */
typedef enum rb_ui_anchor {
    RB_UI_ANCHOR_CENTER,    /* its middle, from the window's: x rightward, y downward */
    RB_UI_ANCHOR_TOP_RIGHT, /* its top right corner, from the window's: x leftward, y downward */
} rb_ui_anchor;

/** The rectangle `width` by `height` units at `x`, `y` units from `anchor`, in window pixels. */
RB_API rb_rect rb_ui_layout_rect(const rb_ui_layout *layout, rb_ui_anchor anchor, f32 x, f32 y,
                                 f32 width, f32 height);

/* ============================================================================
 * Widgets
 * ========================================================================== */

/* Longest label, the '\0' included: snprintf into it cuts a longer one. */
#define RB_UI_LABEL_MAX 32u

/** A button: what it is, not what it looks like. */
typedef struct rb_ui_widget {
    rb_rect     rect;                   /* window pixels: where a press is its */
    char        label[RB_UI_LABEL_MAX]; /* what it says; empty when the game draws an icon */
    const char *name; /* its identity, unique in the list, whatever its label says now: what an
                         agent asks for. A string that outlives the list */
    bool disabled;    /* shown, but a press does nothing now */
    u32  action;      /* the game's own number for what a press does */
} rb_ui_widget;

/* What one screen shows: more asks for a list that scrolls, not for more room. */
#define RB_UI_MAX_WIDGETS 32u

/**
 * The widgets one screen shows, in drawing order: where two overlap, the later
 * is on top. Zeroed, it is empty.
 */
typedef struct rb_ui_list {
    rb_ui_widget items[RB_UI_MAX_WIDGETS];
    u32          count;
} rb_ui_list;

/**
 * Appends a copy of `widget`.
 *
 * @param widget its name not NULL and not in the list yet, and the list not
 *     full (RB_ASSERT)
 * @return the copy, to finish filling it
 */
RB_API rb_ui_widget *rb_ui_list_add(rb_ui_list *list, const rb_ui_widget *widget);

/** The widget called `name`, NULL if it does not show. */
RB_API const rb_ui_widget *rb_ui_list_find(const rb_ui_list *list, const char *name);

/** The topmost widget under `point` (window pixels, edges included), NULL if none. */
RB_API const rb_ui_widget *rb_ui_list_at(const rb_ui_list *list, rb_vec2 point);

/* ============================================================================
 * Behavior
 * ========================================================================== */

/** What the interface remembers between events. Zeroed, it has seen no mouse yet. */
typedef struct rb_ui {
    rb_vec2 mouse; /* window pixels */
    bool    has_mouse;
    bool    mouse_taken; /* the left button went down on a widget and is still down */
    u64     held;        /* that widget's name, hashed: the list is made again meanwhile. 0: none */
} rb_ui;

/** What an event did to the interface. */
typedef struct rb_ui_response {
    const rb_ui_widget *pressed; /* in the list given: what to do now; NULL: nothing */
    bool                taken;   /* the event was the interface's: not for the game beneath */
} rb_ui_response;

/**
 * Takes in `event`. The mouse is followed; the left button going down over a
 * widget holds it, and coming up over the same one presses it. Released
 * anywhere else, or canceled (the window lost the focus), it presses nothing.
 *
 * Both events of the left button are taken when it went down on a widget, a
 * disabled one too, which is never pressed: the game beneath does not mistake
 * them for its own. Other events are never taken.
 */
RB_API rb_ui_response rb_ui_handle_event(rb_ui *ui, const rb_ui_list *list, const rb_event *event);

/** What a game draws a widget by. */
typedef enum rb_ui_state {
    RB_UI_STATE_IDLE,
    RB_UI_STATE_HOVERED, /* the mouse is on it and a press would act */
    RB_UI_STATE_HELD,    /* the mouse is on it, its button down: the release will press it */
    RB_UI_STATE_DISABLED,
} rb_ui_state;

/** How `widget`, one of `list`'s (RB_ASSERT), stands now. */
RB_API rb_ui_state rb_ui_get_state(const rb_ui *ui, const rb_ui_list *list,
                                   const rb_ui_widget *widget);

/**
 * Writes a "widgets" object into a command's reply: each widget by name with
 * its label, disabled, rectangle and center in window pixels, where an agent
 * clicks.
 */
RB_API void rb_ui_list_reply(const rb_ui_list *list, rb_command_reply *reply);

#endif /* RB_UI_UI_H */
