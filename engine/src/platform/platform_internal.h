/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * State and helpers shared by every platform backend.
 *
 * Each backend defines its own `struct rb_platform` and must embed
 * rb_platform_common as its FIRST member:
 *
 *   struct rb_platform {
 *       rb_platform_common common;   // must stay first
 *       HINSTANCE          instance;  // backend fields
 *   };
 *
 * C guarantees that a pointer to a struct, converted, points to its first
 * member: the OS-independent code in platform.c relies on it to reach the
 * shared part without knowing the backend's struct.
 */
#ifndef RB_PLATFORM_PLATFORM_INTERNAL_H
#define RB_PLATFORM_PLATFORM_INTERNAL_H

#include <reborn/platform/platform.h>

#include "core/containers/handle_pool.h"
#include "core/containers/ring.h"

/* Sized so that it never fills in practice: a full queue means a stalled frame. */
#define RB_EVENT_QUEUE_CAPACITY 256u

/*
 * What the engine knows about a window. The OS reports every change, so it is
 * current as of the last pump.
 */
typedef struct rb_window_state {
    u32                id; /* the window in this slot; 0: none */
    rb_window_size     size;
    rb_window_position position;
    bool               focused;
    bool               minimized;
    bool               fullscreen;
} rb_window_state;

/*
 * Keyboard and mouse as of the last pump. Global: one keyboard and one mouse,
 * whichever window has them. The edge arrays (pressed, released) and the wheel
 * are cleared at the start of every pump.
 */
typedef struct rb_input_state {
    bool              keys_down[RB_KEY_COUNT];
    bool              keys_pressed[RB_KEY_COUNT];  /* went down during the last pump */
    bool              keys_released[RB_KEY_COUNT]; /* went up during the last pump */
    bool              buttons_down[RB_MOUSE_BUTTON_COUNT];
    bool              buttons_pressed[RB_MOUSE_BUTTON_COUNT];
    bool              buttons_released[RB_MOUSE_BUTTON_COUNT];
    u32               mouse_window; /* handle of the window of the last mouse event, 0 if none */
    rb_mouse_position mouse_position;
    rb_mouse_wheel    wheel; /* sum of the last pump */
    /*
     * Held because of an injection: the OS does not know about them, so focus
     * loss and the OS's own corrections must not release them.
     */
    bool keys_injected[RB_KEY_COUNT];
    bool buttons_injected[RB_MOUSE_BUTTON_COUNT];
    /* The backends' reports of keys, buttons, moves and wheel are dropped. */
    bool real_input_off;
} rb_input_state;

typedef struct rb_platform_common {
    /* Where the state came from: shutdown frees it there. */
    rb_allocator allocator;

    rb_handle_pool  window_pool;
    u16             window_generations[RB_PLATFORM_MAX_WINDOWS];
    u32             window_free_slots[RB_PLATFORM_MAX_WINDOWS];
    rb_window_state window_states[RB_PLATFORM_MAX_WINDOWS]; /* indexed by rb_handle_index */

    rb_ring  event_ring;
    rb_event events[RB_EVENT_QUEUE_CAPACITY];
    /* Events lost because the queue was full, since startup. */
    u32 dropped_events;
    /* The last push was dropped: a burst of drops logs one warning, not one per event. */
    bool dropping_events;

    rb_input_state input;
} rb_platform_common;

RB_INLINE rb_platform_common *rb_platform_common_of(rb_platform *state) {
    return (rb_platform_common *)(void *)state;
}

RB_INLINE const rb_platform_common *rb_platform_common_of_const(const rb_platform *state) {
    return (const rb_platform_common *)(const void *)state;
}

bool rb_platform_common_init(rb_platform_common *common);

/* Drops the event, counts it and warns once per burst when the queue is full. */
void rb_platform_common_push_event(rb_platform_common *common, const rb_event *event);

bool rb_platform_common_poll_event(rb_platform_common *common, rb_event *out);

/* ============================================================================
 * Window state
 *
 * Backends report what the OS says through these; they update the state and
 * queue an event only on a real change, so redundant OS messages (WM_SIZE with
 * the same size, ConfigureNotify for a move) produce nothing. The state changes
 * even when the queue is full, so queries stay right if an event is dropped.
 * `id` must be a live window handle.
 * ========================================================================== */

/* Initial state of a new window: `size` and `position`, nothing else true. No event. */
void rb_platform_common_window_opened(rb_platform_common *common, u32 id, rb_window_size size,
                                      rb_window_position position);

/*
 * Forgets the window, before its slot is freed. If it had the keyboard, the
 * input state is cleared without events: the application destroyed it and
 * needs no releases for a window that no longer exists.
 */
void rb_platform_common_window_closed(rb_platform_common *common, u32 id);

/* The player asked to close it: the window stays until the application destroys it. */
void rb_platform_common_window_close_requested(rb_platform_common *common, u32 id);
void rb_platform_common_window_resized(rb_platform_common *common, u32 id, rb_window_size size);
void rb_platform_common_window_moved(rb_platform_common *common, u32 id,
                                     rb_window_position position);
/* Losing focus first releases every held key and button (rb_platform_common_release_input). */
void rb_platform_common_window_focused(rb_platform_common *common, u32 id, bool focused);
void rb_platform_common_window_minimized(rb_platform_common *common, u32 id, bool minimized);
/* No event of its own: the resize that comes with it is what the application acts on. */
void rb_platform_common_window_fullscreen(rb_platform_common *common, u32 id, bool fullscreen);

/* NULL for stale or zero handles. */
const rb_window_state *rb_platform_common_get_window_state(const rb_platform_common *common,
                                                           u32                       id);

/* ============================================================================
 * Requests from inside the engine
 * ========================================================================== */

/* The largest side a window can be asked for: past it X11's events cannot name every point. */
#define RB_WINDOW_SIDE_MAX 32767u

/*
 * Asks for another size of the window's client area, in pixels, for who drives
 * a game from outside. Each side from 1 to RB_WINDOW_SIDE_MAX (RB_ASSERT).
 *
 * The system may give another: Windows limits it to about the screen's, at
 * once; on Linux the window manager decides, and the size changes in one of the
 * next pumps. A maximized window becomes a normal one on Windows. The new size
 * comes with RB_EVENT_WINDOW_RESIZED.
 *
 * False, and nothing done, for a window fullscreen, minimized or gone.
 */
bool rb_window_set_size(rb_platform *state, rb_window window, u32 width, u32 height);

/* ============================================================================
 * Input (platform/input.c)
 *
 * Backends report what the OS says, already mapped to engine values; the
 * common code keeps the state, decides what is a repeat and which events to
 * queue. `id` must be a live window handle.
 * ========================================================================== */

/* Start of a pump: clears the edges (pressed / released) and the wheel sum. */
void rb_platform_common_begin_pump(rb_platform_common *common);

/*
 * A press of a key already down is a repeat; a release of a key not down (it
 * went down before the window had focus) sends nothing. `key` must be a named
 * key: backends drop RB_KEY_UNKNOWN. These four drop the report while real
 * input is off.
 */
void rb_platform_common_key(rb_platform_common *common, u32 id, rb_key key, bool down);

void rb_platform_common_mouse_button(rb_platform_common *common, u32 id, rb_mouse_button button,
                                     bool down, rb_mouse_position position);
/* Sends nothing when neither the window nor the position changed. */
void rb_platform_common_mouse_moved(rb_platform_common *common, u32 id, rb_mouse_position position);
void rb_platform_common_mouse_wheel(rb_platform_common *common, u32 id, rb_mouse_wheel delta);

/*
 * Releases every key and button held by the devices, with events to window
 * `id`: the releases will reach another window or client, never this one.
 * Injected ones stay down: focus has nothing to do with them.
 */
void rb_platform_common_release_input(rb_platform_common *common, u32 id);

/* ============================================================================
 * Injected input
 *
 * The same state changes and events as the backends' reports, whatever real
 * input does. Injected keys and buttons are marked until they go up. The
 * devices can act on a marked one too: a real release lets it go, and a real
 * press of a key makes it a real one.
 * ========================================================================== */

void rb_platform_common_inject_key(rb_platform_common *common, u32 id, rb_key key, bool down);
void rb_platform_common_inject_mouse_button(rb_platform_common *common, u32 id,
                                            rb_mouse_button button, bool down,
                                            rb_mouse_position position);
void rb_platform_common_inject_mouse_moved(rb_platform_common *common, u32 id,
                                           rb_mouse_position position);
void rb_platform_common_inject_mouse_wheel(rb_platform_common *common, u32 id,
                                           rb_mouse_wheel delta);

/*
 * Turning real input off first releases what the devices hold (events to
 * window `id`): their releases would be dropped, leaving keys down for good.
 */
void rb_platform_common_set_real_input(rb_platform_common *common, u32 id, bool enabled);

/*
 * The key or button `text` names, as rb_key_name / rb_mouse_button_name spell
 * it, ignoring case, a space or '_' alike ("left_ctrl"). RB_KEY_UNKNOWN / false
 * when nothing matches.
 */
rb_key rb_key_from_name(rb_string text);
bool   rb_mouse_button_from_name(rb_string text, rb_mouse_button *out);

/*
 * A key's or button's name as the commands spell it, "Left Ctrl" -> "left_ctrl":
 * the functions above read it back. Written into `out`, cut at `size` bytes.
 */
rb_string rb_input_name_token(rb_string name, char *out, usize size);

#endif /* RB_PLATFORM_PLATFORM_INTERNAL_H */
