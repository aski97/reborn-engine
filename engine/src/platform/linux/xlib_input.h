/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * X11 keycode to rb_key (ADR 0006, P1). No OS header: the table is pure data
 * and is unit-tested without an X server.
 */
#ifndef RB_PLATFORM_LINUX_XLIB_INPUT_H
#define RB_PLATFORM_LINUX_XLIB_INPUT_H

#include <reborn/platform/input.h>

/* `keycode` as in XKeyEvent. RB_KEY_UNKNOWN for keys the enum does not name. */
rb_key rb_xlib_key_from_keycode(u32 keycode);

#endif /* RB_PLATFORM_LINUX_XLIB_INPUT_H */
