/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The native handles of a window: what the OS calls it. Internal to the
 * engine, for the code that has to hand a window to another system API (a GPU
 * API draws into it). The platform gives them out and knows nothing of who
 * uses them. Implemented by each window backend.
 */
#ifndef RB_PLATFORM_WINDOW_NATIVE_H
#define RB_PLATFORM_WINDOW_NATIVE_H

#include <reborn/platform.h>

/* Untyped: the real types need the OS headers, which stay in the files that use them. */
typedef struct rb_window_native {
    void *display; /* Win32: the HINSTANCE; Xlib: the Display * */
    u64   window;  /* Win32: the HWND; Xlib: the Window */
} rb_window_native;

/*
 * The handles of `window` into `*out`, valid until the window is destroyed.
 * False (logged), `*out` zeroed, when there is no such window.
 */
bool rb_window_get_native(const rb_platform_state *state, rb_window window, rb_window_native *out);

#endif /* RB_PLATFORM_WINDOW_NATIVE_H */
