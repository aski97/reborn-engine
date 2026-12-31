/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Numbers in files: the order of their bytes, at an address that is not aligned. */
#include "rb_test.h"

#include <string.h>

#include "core/bytes.h"

static const u8 BYTES[5] = {0x00, 0x12, 0x34, 0xAB, 0xCD};

RB_TEST(bytes, little_endian_has_the_lowest_byte_first) {
    RB_EXPECT_EQ_UINT(rb_bytes_read_u16_le(BYTES + 1), 0x3412u);
    RB_EXPECT_EQ_UINT(rb_bytes_read_u32_le(BYTES + 1), 0xCDAB3412u);
}

RB_TEST(bytes, big_endian_has_the_highest_byte_first) {
    RB_EXPECT_EQ_UINT(rb_bytes_read_u16_be(BYTES + 1), 0x1234u);
    RB_EXPECT_EQ_UINT(rb_bytes_read_u32_be(BYTES + 1), 0x1234ABCDu);
}

RB_TEST(bytes, what_is_written_is_read_back) {
    u8 out[5] = {0};
    rb_bytes_write_u16_le(out + 1, 0x3412u);
    RB_EXPECT(memcmp(out, BYTES, 3) == 0);
    rb_bytes_write_u32_le(out + 1, 0xCDAB3412u);
    RB_EXPECT(memcmp(out, BYTES, 5) == 0);
    memset(out, 0, sizeof(out));
    rb_bytes_write_u16_be(out + 1, 0x1234u);
    RB_EXPECT(memcmp(out, BYTES, 3) == 0);
    rb_bytes_write_u32_be(out + 1, 0x1234ABCDu);
    RB_EXPECT(memcmp(out, BYTES, 5) == 0);
}
