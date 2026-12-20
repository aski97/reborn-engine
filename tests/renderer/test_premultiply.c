/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Premultiplied alpha: what stays, what fades, as light and not as bytes. */
#include "rb_test.h"

#include <string.h>

#include "renderer/premultiply.h"

RB_TEST(premultiply, opaque_pixels_stay_as_they_are) {
    u8 pixels[256 * 4];
    u8 out[256 * 4];
    for (u32 i = 0; i < 256; ++i) {
        pixels[i * 4 + 0] = (u8)i;
        pixels[i * 4 + 1] = (u8)(255 - i);
        pixels[i * 4 + 2] = 7;
        pixels[i * 4 + 3] = 255;
    }
    rb_premultiply_pixels(pixels, 256, out);
    RB_EXPECT(memcmp(out, pixels, sizeof(out)) == 0);
}

RB_TEST(premultiply, a_transparent_pixel_has_no_color) {
    static const u8 pixel[4] = {255, 128, 1, 0};
    static const u8 nothing[4] = {0};
    u8              out[4] = {9, 9, 9, 9};
    rb_premultiply_pixels(pixel, 1, out);
    RB_EXPECT(memcmp(out, nothing, 4) == 0);
}

/* Half the light of white is sRGB 188, not 128. */
RB_TEST(premultiply, half_the_light_is_not_half_the_byte) {
    static const u8 pixel[4] = {255, 0, 255, 128};
    u8              out[4];
    rb_premultiply_pixels(pixel, 1, out);
    RB_EXPECT_EQ_UINT(out[0], 188u);
    RB_EXPECT_EQ_UINT(out[1], 0u);
    RB_EXPECT_EQ_UINT(out[2], 188u);
    RB_EXPECT_EQ_UINT(out[3], 128u);
}

/* Dark colors are on the straight part of the curve: no light is lost to none. */
RB_TEST(premultiply, more_alpha_is_never_less_light) {
    for (u32 value = 0; value < 256; value += 5) {
        u8 before = 0;
        for (u32 alpha = 0; alpha < 256; ++alpha) {
            u8 pixel[4] = {(u8)value, 0, 0, (u8)alpha};
            u8 out[4];
            rb_premultiply_pixels(pixel, 1, out);
            RB_EXPECT(out[0] >= before && out[0] <= value);
            before = out[0];
        }
    }
}
