/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Vsync's names: the same on every backend.
 */
#include <reborn/renderer/renderer.h>

rb_string rb_vsync_name(rb_vsync vsync) {
    switch (vsync) {
    case RB_VSYNC_ON:
        return RB_STRING("on");
    case RB_VSYNC_OFF:
        return RB_STRING("off");
    case RB_VSYNC_COUNT:
        break;
    }
    return RB_STRING("unknown");
}
