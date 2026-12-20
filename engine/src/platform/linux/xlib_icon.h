/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * _NET_WM_ICON data. No OS header: pure functions, unit-tested without an X
 * server.
 *
 * The property is a list of 32-bit values: width, height, then each pixel as
 * 0xAARRGGBB; several images may follow one another, ours is one. Xlib takes
 * format-32 property data as an array of `long` (64 bits on 64-bit Linux), using
 * only the low 32 bits of each: an array of u32 would be read two values at a
 * time.
 */
#ifndef RB_PLATFORM_LINUX_XLIB_ICON_H
#define RB_PLATFORM_LINUX_XLIB_ICON_H

#include <reborn/image/image.h>

/*
 * A property travels in one request, and one too large for the server ends the
 * program. 256 is also the largest size in a Windows icon.
 */
#define RB_XLIB_ICON_SIDE_MAX 256u

/* How many values the image takes: 2 + width * height. */
usize rb_xlib_icon_length(const rb_image *image);

/* Writes rb_xlib_icon_length(image) values into `out`. */
void rb_xlib_icon_fill(const rb_image *image, unsigned long *out);

#endif /* RB_PLATFORM_LINUX_XLIB_ICON_H */
