/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What a window backend implements (win32_platform.c, xlib_platform.c), one
 * per build, chosen by CMake. platform.c calls it and keeps what is the same
 * everywhere: the state's memory, the window slots, the checks on what the
 * application passes. A backend never sees a stale window here.
 *
 * Besides these, a backend implements rb_platform_pump, and reports what the
 * OS says through platform_internal.h.
 */
#ifndef RB_PLATFORM_PLATFORM_BACKEND_H
#define RB_PLATFORM_PLATFORM_BACKEND_H

#include "platform/platform_internal.h"
#include "platform/window_native.h"

/* sizeof(struct rb_platform_state), which only the backend knows. */
extern const usize RB_PLATFORM_BACKEND_STATE_SIZE;

/*
 * Connects to the window system. `state` is zeroed, its common part already
 * initialized. False on failure (logged), with nothing left open.
 */
bool rb_platform_backend_startup(rb_platform_state *state);

/* Every window is already closed; the state is freed afterwards. */
void rb_platform_backend_shutdown(rb_platform_state *state);

/*
 * Opens and shows the window of the slot `id`, calling
 * rb_platform_common_window_opened before the first event about it. `desc` has
 * a size above zero. False on failure (logged), with nothing left open.
 */
bool rb_platform_backend_open_window(rb_platform_state *state, u32 id, const rb_window_desc *desc);

/*
 * Closes the window of the slot `id` and clears the backend's slot. The
 * application asked for it: no event about the window may follow.
 */
void rb_platform_backend_close_window(rb_platform_state *state, u32 id);

rb_window_native rb_platform_backend_get_window_native(const rb_platform_state *state, u32 id);

#endif /* RB_PLATFORM_PLATFORM_BACKEND_H */
