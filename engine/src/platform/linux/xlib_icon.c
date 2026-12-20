/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* _NET_WM_ICON data: the images as one list of values. */
#include "platform/linux/xlib_icon.h"

#include <reborn/core/assert.h>

usize rb_xlib_icon_length(const rb_image *image) {
    RB_ASSERT(image != NULL);
    return 2 + (usize)image->width * image->height;
}

void rb_xlib_icon_fill(const rb_image *image, unsigned long *out) {
    RB_ASSERT(image != NULL && out != NULL);
    *out++ = image->width;
    *out++ = image->height;
    usize pixels = (usize)image->width * image->height;
    for (usize p = 0; p < pixels; ++p) {
        const u8 *rgba = &image->pixels[p * 4];
        *out++ = (unsigned long)rgba[3] << 24 | (unsigned long)rgba[0] << 16 |
                 (unsigned long)rgba[1] << 8 | rgba[2];
    }
}
