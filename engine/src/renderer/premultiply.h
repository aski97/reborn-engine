/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Premultiplied alpha: a texture's pixels as the GPU averages them right.
 *
 * Between an opaque orange pixel and a transparent one the linear filter gives
 * half of each color, and images usually hold black where nothing shows: the
 * sprite's edge gets dark. With every color multiplied by its alpha beforehand a
 * transparent pixel weighs nothing, whatever color it holds, and the result is
 * already faded: the blending adds it as it is.
 */
#ifndef RB_RENDERER_PREMULTIPLY_H
#define RB_RENDERER_PREMULTIPLY_H

#include <reborn/core/defines.h>

/*
 * `count` RGBA pixels, sRGB with straight alpha, into `out` with their colors
 * multiplied by their alpha: as light, then encoded in sRGB again, since the GPU
 * decodes a pixel before it averages. `out` is only written: it may be memory
 * that is slow to read. The two do not overlap.
 */
void rb_premultiply_pixels(const u8 *pixels, usize count, u8 *out);

#endif /* RB_RENDERER_PREMULTIPLY_H */
