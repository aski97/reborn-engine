/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Platform layer: windows and OS events. A game runs under the application
 * layer (reborn/app/app.h), which owns the platform and the main window and
 * pumps them; the game reaches them through rb_app_get_platform. Driving the
 * platform directly, as below, is for tools and tests.
 *
 *   rb_platform *platform = rb_platform_startup(rb_arena_allocator(&engine_arena));
 *   rb_window win = rb_window_create(
 *       platform, &(rb_window_desc){.title = RB_STRING("Reborn"), .width = 1280, .height = 720});
 *
 *   for (bool running = true; running;) {
 *       rb_platform_pump(platform);
 *       rb_event ev;
 *       while (rb_platform_poll_event(platform, &ev)) {
 *           if (ev.type == RB_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
 *       }
 *       if (rb_key_is_down(platform, RB_KEY_W)) { ... }
 *   }
 *
 *   rb_window_destroy(platform, win);
 *   rb_platform_shutdown(platform);   // frees the state through the same allocator
 *
 * No OS header may ever be included here: this file reaches game code. Pointer
 * parameters must not be NULL unless documented (RB_ASSERT in debug builds).
 */
#ifndef RB_PLATFORM_PLATFORM_H
#define RB_PLATFORM_PLATFORM_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>
#include <reborn/platform/input.h>

/* ============================================================================
 * System
 * ========================================================================== */

/** The platform's state: its windows, the events not yet read, the input. */
typedef struct rb_platform rb_platform;

/**
 * Connects to the system's windows and input.
 *
 * @param allocator kept until the shutdown: the state behind it (an arena) must
 *     outlive the platform
 * @return NULL on failure (logged), with nothing left allocated: out of memory,
 *     or the system refuses (on Linux, no X display)
 */
RB_API rb_platform *rb_platform_startup(rb_allocator allocator);

/** Destroys any window still open and frees the platform. */
RB_API void rb_platform_shutdown(rb_platform *state);

/* ============================================================================
 * Windows
 * ========================================================================== */

/* Windows open at the same time: rb_window_create fails past it. */
#define RB_PLATFORM_MAX_WINDOWS 8

/**
 * A window, by a handle that stops being valid when the window is destroyed and
 * is never given to another. A zero-initialized one is never valid.
 */
typedef struct rb_window {
    u32 id;
} rb_window;

typedef struct rb_window_desc {
    rb_string title; /* UTF-8; none: empty */
    u32       width; /* client area, without borders and title bar */
    u32       height;
} rb_window_desc;

/**
 * Opens a window and shows it.
 *
 * The system may not give it the size asked: rb_window_get_size tells. Windows
 * limits it to about the screen's, at once and with no event; on Linux the
 * window manager sizes and places it shortly after, with the events for it.
 *
 * Its icon is the program's. Windows: the one in the executable, put there by
 * reborn_add_windows_resources. Linux: `icon.png` in the assets
 * (RB_FILE_ROOT_ASSETS), up to 256x256, shrunk by the desktop. Without one the
 * window has the system's icon.
 *
 * @return a zero handle on failure (logged): a side of 0 or above 32767
 *     (Linux), a title that is not UTF-8 or is above 255 characters (Windows),
 *     RB_PLATFORM_MAX_WINDOWS open already, an OS error
 */
RB_API rb_window rb_window_create(rb_platform *state, const rb_window_desc *desc);

/**
 * Closes a window, with no event about it. Events already in the queue still
 * arrive, with a handle no longer valid. Stale or zero handles are ignored.
 */
RB_API void rb_window_destroy(rb_platform *state, rb_window window);

/** Whether the handle names a window still open. */
RB_API bool rb_window_is_valid(const rb_platform *state, rb_window window);

/**
 * A window's client area. Logical units are what rb_window_desc uses; pixels
 * are what the renderer draws to (equal on Linux, scaled by the monitor's DPI
 * on Windows). A minimized window keeps the size it had. On Windows a side can
 * be 0: a window shrunk to its title bar.
 */
typedef struct rb_window_size {
    u32 width; /* logical units */
    u32 height;
    u32 pixel_width;
    u32 pixel_height;
} rb_window_size;

/**
 * Top-left corner of the client area on the virtual screen (every monitor on
 * one plane, origin at the primary monitor's top left), in pixels: negative on
 * a monitor left of or above the primary. Kept while the window is minimized.
 */
typedef struct rb_window_position {
    i32 x;
    i32 y;
} rb_window_position;

/**
 * A window's state as of the last rb_platform_pump, which may be newer than the
 * event being handled. Stale or zero handles give a zero size and position, and
 * false.
 */
RB_API rb_window_size     rb_window_get_size(const rb_platform *state, rb_window window);
RB_API rb_window_position rb_window_get_position(const rb_platform *state, rb_window window);
RB_API bool               rb_window_is_focused(const rb_platform *state, rb_window window);
RB_API bool               rb_window_is_minimized(const rb_platform *state, rb_window window);

/**
 * Gives a window the whole monitor it is on, without borders and title bar, or
 * gives it back the place and the size it had. It stays a window among the
 * others: the monitor keeps its resolution, and Alt+Tab works as always.
 *
 * Windows does it at once, and first restores a window that is minimized. On
 * Linux it is a request to the window manager, which answers in one of the next
 * pumps, or never. When it cannot be done (logged) the window stays as it is.
 * The new size comes with RB_EVENT_WINDOW_RESIZED. Stale or zero handles are
 * ignored.
 */
RB_API void rb_window_set_fullscreen(rb_platform *state, rb_window window, bool fullscreen);

/**
 * Whether the window has the whole monitor: what it is, not what was asked. On
 * Windows it follows rb_window_set_fullscreen at once; on Linux it is as of the
 * last pump, and the desktop's own shortcuts change it too. False for stale or
 * zero handles.
 */
RB_API bool rb_window_is_fullscreen(const rb_platform *state, rb_window window);

/* ============================================================================
 * Events
 * ========================================================================== */

/** What happened. Beside each, the member of rb_event it fills. */
typedef enum rb_event_type {
    RB_EVENT_NONE = 0,
    /*
     * The user clicked X or pressed Alt+F4. The window is NOT destroyed: the
     * application decides (close it, ask to save, ignore).
     */
    RB_EVENT_WINDOW_CLOSE_REQUESTED,
    /*
     * Logical or pixel size changed (`resize`). Consecutive resizes of one window
     * are merged into the newest, so a drag does not flood the queue. A DPI change
     * alters the pixels only. Not sent on minimize: the size is kept.
     */
    RB_EVENT_WINDOW_RESIZED,
    /*
     * The client area moved on the screen (`position`). Consecutive moves of one
     * window are merged into the newest. Windows delivers a drag's moves when it
     * ends (rb_platform_pump does not return during the drag).
     */
    RB_EVENT_WINDOW_MOVED,
    /* Keyboard focus. */
    RB_EVENT_WINDOW_FOCUS_GAINED,
    RB_EVENT_WINDOW_FOCUS_LOST,
    /* Restored means "no longer minimized"; maximizing is just a resize. */
    RB_EVENT_WINDOW_MINIMIZED,
    RB_EVENT_WINDOW_RESTORED,
    /*
     * A key went down or up (`key`). Held keys are re-sent as KEY_PRESSED with
     * `repeat` set. When the window loses focus, every key and button the user
     * holds gets a release before RB_EVENT_WINDOW_FOCUS_LOST: nothing stays stuck.
     */
    RB_EVENT_KEY_PRESSED,
    RB_EVENT_KEY_RELEASED,
    /* `button`. While a button is held the window keeps the mouse, even outside it. */
    RB_EVENT_MOUSE_BUTTON_PRESSED,
    RB_EVENT_MOUSE_BUTTON_RELEASED,
    /* `move`. Consecutive moves of one window are merged into the newest. */
    RB_EVENT_MOUSE_MOVED,
    /* `wheel`. Consecutive wheel events of one window are summed. */
    RB_EVENT_MOUSE_WHEEL,
} rb_event_type;

typedef struct rb_key_event {
    rb_key key;
    u32    mods;   /* rb_key_mod bits after this event: a Shift press includes SHIFT */
    bool   repeat; /* auto-repeat of a held key: games usually skip these */
} rb_key_event;

/**
 * Client area pixels (what the renderer draws, not logical units), origin top
 * left. Negative or beyond the size while a held button keeps the mouse outside
 * the window.
 */
typedef struct rb_mouse_position {
    i32 x;
    i32 y;
} rb_mouse_position;

typedef struct rb_mouse_button_event {
    rb_mouse_button button;
    i32             x; /* where it happened, as rb_mouse_position */
    i32             y;
    u32             mods; /* rb_key_mod bits */
    /*
     * Only on a release: the player did not let go, the window lost the focus
     * (or a command turned the real input off) while the button was held. What
     * the press had begun is not to be done.
     */
    bool canceled;
} rb_mouse_button_event;

/**
 * How far the wheel turned, in notches: one click of a classic wheel is 1;
 * high-resolution wheels give fractions on Windows, whole notches on Linux.
 */
typedef struct rb_mouse_wheel {
    f32 x; /* positive: right */
    f32 y; /* positive: up, away from the user */
} rb_mouse_wheel;

/**
 * Something that happened to a window. Only the union member named after `type`
 * is meaningful; types without one carry nothing more.
 */
typedef struct rb_event {
    rb_event_type type;
    rb_window     window;
    union {
        rb_window_size        resize;   /* RB_EVENT_WINDOW_RESIZED: the new size */
        rb_window_position    position; /* RB_EVENT_WINDOW_MOVED: the new position */
        rb_key_event          key;      /* RB_EVENT_KEY_* */
        rb_mouse_button_event button;   /* RB_EVENT_MOUSE_BUTTON_* */
        rb_mouse_position     move;     /* RB_EVENT_MOUSE_MOVED: the new position */
        rb_mouse_wheel        wheel;    /* RB_EVENT_MOUSE_WHEEL */
    };
} rb_event;

/**
 * Reads what the OS has sent: the events go into the queue, the windows' and
 * the input's state are updated.
 *
 * It does not wait for messages, but on Windows it returns only at the end of a
 * drag or a resize by the user. When the queue is full the newest events are
 * dropped (logged).
 */
RB_API void rb_platform_pump(rb_platform *state);

/**
 * Takes the oldest event out of the queue.
 *
 * @return false when the queue is empty, `*out` untouched
 */
RB_API bool rb_platform_poll_event(rb_platform *state, rb_event *out);

/* ============================================================================
 * Input state
 *
 * Derived from the events, as of the last rb_platform_pump. Under the
 * application layer the pump runs once per update step, so `was_pressed` and
 * `was_released` cover exactly the time since the previous step. One keyboard
 * and one mouse for all windows. Values outside the enums give false.
 * ========================================================================== */

/**
 * Whether a key is down now, went down during the last pump, came up during it.
 * One pressed and released within the same pump gives both, and is no longer
 * down. Repeats are not presses.
 */
RB_API bool rb_key_is_down(const rb_platform *state, rb_key key);
RB_API bool rb_key_was_pressed(const rb_platform *state, rb_key key);
RB_API bool rb_key_was_released(const rb_platform *state, rb_key key);

/** The modifier keys down now, as rb_key_mod bits. */
RB_API u32 rb_key_get_mods(const rb_platform *state);

/** Whether a button is down now, went down during the last pump, came up during it. */
RB_API bool rb_mouse_button_is_down(const rb_platform *state, rb_mouse_button button);
RB_API bool rb_mouse_button_was_pressed(const rb_platform *state, rb_mouse_button button);
RB_API bool rb_mouse_button_was_released(const rb_platform *state, rb_mouse_button button);

/**
 * The window the mouse last moved or clicked in, and where in it. The mouse
 * leaving a window sends nothing: both keep their last value. A zero handle and
 * (0, 0) before the first time, and after that window is destroyed.
 */
RB_API rb_window         rb_mouse_get_window(const rb_platform *state);
RB_API rb_mouse_position rb_mouse_get_position(const rb_platform *state);

/** How far the wheel turned during the last pump. */
RB_API rb_mouse_wheel rb_mouse_get_wheel(const rb_platform *state);

#endif /* RB_PLATFORM_PLATFORM_H */
