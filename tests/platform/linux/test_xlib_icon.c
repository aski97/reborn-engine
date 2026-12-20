/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* _NET_WM_ICON data. Built on Linux only, no X server needed. */
#include "rb_test.h"

#include "platform/linux/xlib_icon.h"

/* Each value is a whole `unsigned long`: 64 bits here, the pixel in the low 32. */
RB_TEST(xlib_icon, fill_writes_the_size_then_argb_pixels) {
    static const u8 pixels[2 * 1 * 4] = {0x11, 0x22, 0x33, 0x44, 0xAA, 0xBB, 0xCC, 0xDD};
    rb_image        image = {2, 1, pixels};
    unsigned long   out[2 + 2];
    RB_REQUIRE(rb_xlib_icon_length(&image) == RB_ARRAY_COUNT(out));
    rb_xlib_icon_fill(&image, out);
    RB_EXPECT_EQ_UINT(out[0], 2);
    RB_EXPECT_EQ_UINT(out[1], 1);
    RB_EXPECT_EQ_UINT(out[2], 0x44112233u);
    RB_EXPECT_EQ_UINT(out[3], 0xDDAABBCCu);
}
