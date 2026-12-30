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
 *       my_set(response.changed->action, response.value);   // a panel: response.scroll
 *   } else if (!response.taken) {
 *       my_game_event(event);
 *   }
 *
 *   // render, the game's own look:
 *   for (u32 i = 0; i < list.count; ++i) {
 *       my_draw_widget(&list.items[i], rb_ui_get_state(&ui, &list, &list.items[i]));
 *   }
 *
 * Widgets are buttons, check boxes, sliders and panels that scroll, which hold
 * the others (rb_ui_list_scroll_begin). Nothing is allocated. No global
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
 * From the middle its corner is rounded to a whole pixel, as an odd size would
 * put it between two.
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
    RB_UI_WIDGET_SCROLL,    /* a panel larger inside than out. Never pressed: changed, by the wheel,
                               by a drag of a bar, or by the keys going to a widget it hides */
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

    /* A scroll panel's, in window pixels: worked out by rb_ui_list_scroll_begin, to read. */
    rb_rect view;       /* where its contents show, the bars left out: what to clip them to */
    rb_rect content;    /* all of them, where they are now: around the view, or as large */
    rb_vec2 scroll;     /* how far they are scrolled, within what they can be */
    f32     bar_width;  /* as given */
    f32     wheel_step; /* as given, or what stands for 0 */
    bool    open;       /* between its begin and its end */

    u32 panel; /* the scroll panel it is in: its place in the list, from 1. 0: none */
} rb_ui_widget;

/* What one screen lists, the rows its panels hide too. */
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

/** What a panel that scrolls is made of, in window pixels. Zeroed, it has nothing to scroll. */
typedef struct rb_ui_scroll_desc {
    /*
     * How large what is inside is. It scrolls the way it is larger than the panel,
     * both if need be; 0 is as large as what shows of it, so never that way.
     */
    rb_vec2 content;
    rb_vec2 scroll;    /* how far right and down it is; past the end, it shows at the end */
    f32     bar_width; /* at least 0 (RB_ASSERT): a bar's, on the right and at the bottom, taken
                          from the panel only when there is something to scroll. 0: no bars */
    f32 wheel_step;    /* at least 0 (RB_ASSERT): for a notch of the wheel. 0: a quarter of the
                          view */
} rb_ui_scroll_desc;

/**
 * Appends a panel that scrolls, as rb_ui_list_add_button does a button: the
 * widgets added from here to rb_ui_list_scroll_end are inside it. All of them are
 * added, wherever they fall: those out of its view are neither pressed nor given
 * the focus by the mouse, and the keys that go to one bring it in view. They
 * count too among the list's RB_UI_MAX_WIDGETS. To disable the panel, set
 * `disabled` on the list's last widget just after this call.
 *
 *   rb_rect rows = rb_ui_list_scroll_begin(
 *       &list, panel, RB_STRING("seeds"), MY_SEEDS,
 *       &(rb_ui_scroll_desc){.content = {0.0f, 20.0f * layout.unit * (f32)count},
 *                            .scroll = my_scroll,
 *                            .bar_width = 6.0f * layout.unit});
 *   for (u32 i = 0; i < count; ++i) {
 *       rb_rect row = rb_ui_layout_cut(&layout, &rows, RB_UI_SIDE_TOP, 20.0f, 0.0f);
 *       rb_ui_list_add_button(&list, row, names[i], i);
 *   }
 *   rb_ui_list_scroll_end(&list);
 *
 *   // on_event: the game keeps how far it is, as a slider's value
 *   if (response.changed != NULL && response.changed->action == MY_SEEDS) {
 *       my_scroll = response.scroll;
 *   }
 *
 *   // render: what is inside, cut to the view
 *   const rb_ui_widget *panel = rb_ui_list_get_panel(&list, widget);
 *   rb_renderer_set_clip(renderer, panel != NULL ? &panel->view : NULL);
 *
 * @param list with no other panel open (RB_ASSERT): one is not put inside another
 * @param rect the panel, bars included
 * @param desc not kept
 * @return where all that is inside goes, at a whole number of pixels from the view: to
 *     cut the widgets from
 */
RB_API rb_rect rb_ui_list_scroll_begin(rb_ui_list *list, rb_rect rect, rb_string name, u32 action,
                                       const rb_ui_scroll_desc *desc);

/** Closes the panel open (RB_ASSERT): what is added next is outside it. */
RB_API void rb_ui_list_scroll_end(rb_ui_list *list);

/** The panel that `widget`, one of `list`'s, is in; NULL if none. */
RB_API const rb_ui_widget *rb_ui_list_get_panel(const rb_ui_list *list, const rb_ui_widget *widget);

/** The widget called `name`, NULL if it is not listed. */
RB_API const rb_ui_widget *rb_ui_list_find(const rb_ui_list *list, rb_string name);

/**
 * The topmost widget under `point` (window pixels, edges included), NULL if none.
 * One in a panel is there only where the panel shows it.
 */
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

/** One of the two ways of a plane. */
typedef enum rb_ui_axis {
    RB_UI_AXIS_X, /* left and right */
    RB_UI_AXIS_Y, /* up and down */
} rb_ui_axis;

/** A scroll panel's bar, in window pixels. */
typedef struct rb_ui_bar {
    rb_rect track; /* all of it, beside the view */
    rb_rect thumb; /* the piece to grab: as long to the track as the view to the contents, but
                      never shorter than it is wide */
} rb_ui_bar;

/**
 * Where a panel's bar along `axis` is, to draw it: the one along Y is on the
 * right, the one along X at the bottom.
 *
 * @param panel a scroll panel (RB_ASSERT)
 * @param out zeroed when there is none
 * @return false when there is none: nothing to scroll that way, or no `bar_width`
 */
RB_API bool rb_ui_scroll_bar(const rb_ui_widget *panel, rb_ui_axis axis, rb_ui_bar *out);

/* ============================================================================
 * Behavior
 * ========================================================================== */

/** What the interface remembers between events. Zeroed, it has seen no input yet. */
typedef struct rb_ui {
    rb_vec2    mouse; /* window pixels */
    bool       has_mouse;
    bool       mouse_leads; /* the mouse was used after the keys: the focus is what it is on */
    bool       mouse_taken; /* the left button went down on a widget and is still down */
    u64        held;    /* that widget's name, hashed: the list is made again meanwhile. 0: none */
    rb_ui_axis axis;    /* a slider or a bar held: the way it goes */
    f32        grab;    /* a slider or a bar held: how far past the thumb's middle it was taken */
    f32        drag;    /* a slider or a bar held: the mouse's place it was last brought to */
    u64        focused; /* the widget the keys went to, its name hashed. 0: none */
    rb_key     key;     /* the last key taken, while it is down: its repeats are taken too */
} rb_ui;

/** What an event did to the interface. */
typedef struct rb_ui_response {
    const rb_ui_widget *pressed; /* in the list given: what to do now; NULL: nothing */
    const rb_ui_widget *changed; /* in the list given: the slider or the panel that moved; NULL:
                                    none */
    f32     value;               /* a slider changed: its new value, for the game to keep */
    rb_vec2 scroll; /* a panel changed: how far it is now, for the game to keep; else 0 */
    bool    taken;  /* the event was the interface's: not for the game beneath */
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
 * A panel scrolls by the wheel, the mouse being on it or on what it holds, and by
 * its bars, which are dragged as a slider is. One that scrolls only sideways goes
 * by the ordinary wheel too. Disabled, it does neither; nor does the wheel do
 * anything while the mouse holds a widget.
 *
 * Both events of the left button are taken when it went down on a widget, a
 * disabled one too, which is never pressed: the game beneath does not mistake
 * them for its own. So are the mouse's moves and the wheel while a slider or a bar
 * is held, and the wheel over a panel, at its end too.
 *
 * With the list's `keys` one widget at most has the focus, of whichever was used
 * last. The mouse, once it moves, presses or scrolls: the widget it is on, or
 * none; a panel only on a bar. The keys, any of them, and before anything is used:
 * where the mouse had it, or where the keys left it on this screen, or the first
 * enabled widget that shows, unless rb_ui_set_focus names another. Never a panel.
 *
 * An arrow moves the focus to the nearest enabled widget that way, if any; left
 * and right bring a slider to its next step instead. In a panel it goes through
 * all that is inside before it goes out, and the panel scrolls just enough to show
 * the widget reached, or the one it is on when there is none that way. Enter and
 * Space press at once. On a widget its panel hides, what would act on it only
 * brings it in view. A key held goes on moving, never pressing. While the mouse
 * holds a widget they do nothing.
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
 * disabled starts from its first enabled one that shows.
 *
 * @param name not empty (RB_ASSERT); not kept
 */
RB_API void rb_ui_set_focus(rb_ui *ui, rb_string name);

/** What a game draws a widget by. */
typedef enum rb_ui_state {
    RB_UI_STATE_IDLE,
    RB_UI_STATE_FOCUSED, /* the mouse or the keys are on it: a press would act. One at most */
    RB_UI_STATE_HELD,    /* the mouse is on it, its button down: the release will press it. A
                            slider, a panel's bar: being dragged, wherever the mouse is */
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
 * changes nothing. For a panel `scroll_x` and `scroll_y`, and `scroll_max_x` and
 * `scroll_max_y`, how far they can go. A widget inside one has the panel's name as
 * `panel`, and `shown`, false when nothing of it is in view: it is to be scrolled
 * to first. Its center is that of the part that shows.
 */
RB_API void rb_ui_list_reply(const rb_ui *ui, const rb_ui_list *list, rb_command_reply *reply);

#endif /* RB_UI_UI_H */
