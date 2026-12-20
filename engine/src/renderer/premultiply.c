/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Premultiplied alpha: see premultiply.h. */
#include "renderer/premultiply.h"

#include <reborn/core/color.h>

#include <math.h>
#include <string.h>

/* The inverse of rb_color_srgb_to_linear, for light in [0, 1]. */
static f32 premultiply_encode(f32 light) {
    return light <= 0.0031308f ? light * 12.92f : 1.055f * powf(light, 1.0f / 2.4f) - 0.055f;
}

void rb_premultiply_pixels(const u8 *pixels, usize count, u8 *out) {
    for (usize i = 0; i < count; ++i, pixels += 4, out += 4) {
        u8 alpha = pixels[3];
        /* Nearly every pixel of a sprite is one or the other. */
        if (alpha == 255) {
            memcpy(out, pixels, 4);
            continue;
        }
        if (alpha == 0) {
            memset(out, 0, 4);
            continue;
        }
        f32 coverage = (f32)alpha / 255.0f;
        for (u32 c = 0; c < 3; ++c) {
            f32 light = rb_color_srgb_to_linear((f32)pixels[c] / 255.0f) * coverage;
            out[c] = (u8)(premultiply_encode(light) * 255.0f + 0.5f);
        }
        out[3] = alpha;
    }
}
