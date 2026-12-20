/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * DEFLATE decompression of streams that are not our encoder's: zlib's, and
 * damaged ones built bit by bit. What our encoder writes is read back in
 * test_deflate.c.
 */
#include "rb_test.h"

#include <stdio.h>
#include <string.h>

#include <reborn/core/random.h>

#include "core/compression/deflate.h"

/* zlib at level 9, one block with dynamic codes: "0 squares, 1 squares, 4 squares, 9..." to 39. */
static const u8 SQUARES[] = {
    0x55, 0x90, 0xc1, 0x15, 0xc0, 0x20, 0x08, 0x43, 0x57, 0xe9, 0x00, 0x3d, 0x08, 0x02, 0xe2,
    0x38, 0x3d, 0x74, 0x80, 0xd6, 0xd7, 0xfd, 0x7b, 0xe4, 0x7b, 0x8b, 0x06, 0x92, 0x90, 0x76,
    0xac, 0xe7, 0xbb, 0xde, 0x7b, 0x9d, 0x87, 0x14, 0xb4, 0x82, 0x13, 0x03, 0x51, 0x58, 0xbd,
    0x70, 0xc7, 0xbf, 0x61, 0x3e, 0x20, 0x93, 0x50, 0x97, 0xd6, 0xf0, 0x50, 0x32, 0x66, 0xb4,
    0xa3, 0xf7, 0xa4, 0x39, 0xdd, 0xd5, 0xc9, 0x24, 0x76, 0xba, 0x1a, 0x43, 0xf2, 0x3e, 0x26,
    0x30, 0x23, 0x93, 0xd8, 0x71, 0x85, 0x9a, 0x0f, 0xf8, 0x04, 0x13, 0x04, 0x99, 0xc1, 0x9d,
    0x41, 0xb5, 0xa4, 0xcf, 0x64, 0x82, 0x19, 0x5b, 0x3b, 0x8c, 0x2d, 0x8d, 0x17, 0x89, 0xf0,
    0x58, 0xd9, 0x7a, 0x10, 0x65, 0x45, 0xd2, 0xb7, 0xf6, 0x6c, 0x2b, 0xd6, 0xd9, 0xf9, 0x0f};

static usize squares_text(char *out, usize capacity) {
    usize size = 0;
    for (u32 i = 0; i < 40; ++i) {
        size += (usize)snprintf(out + size, capacity - size, "%u squares, ", i * i);
    }
    return size;
}

/* Whether the stream is refused, nothing said to be written. */
static bool refused(const u8 *in, usize size) {
    u8    out[1024];
    usize written = 99;
    return !rb_deflate_decompress(in, size, out, sizeof(out), &written, NULL) && written == 0;
}

RB_TEST(inflate, dynamic_codes_are_read) {
    char  expected[1024];
    usize size = squares_text(expected, sizeof(expected));
    u8    out[1024];
    usize written;
    usize consumed;
    RB_REQUIRE(
        rb_deflate_decompress(SQUARES, sizeof(SQUARES), out, sizeof(out), &written, &consumed));
    RB_REQUIRE_EQ_UINT(written, size);
    RB_EXPECT_EQ_UINT(consumed, sizeof(SQUARES));
    RB_EXPECT(memcmp(out, expected, size) == 0);
}

/* A stored block, not last, then a fixed one with "a": the second starts at a whole byte. */
RB_TEST(inflate, blocks_of_different_kinds_follow_each_other) {
    static const u8 in[] = {0x00, 0x03, 0x00, 0xFC, 0xFF, 'x', 'y', 'z', 0x4B, 0x04, 0x00, 0x77};
    u8              out[8];
    usize           written;
    usize           consumed;
    RB_REQUIRE(rb_deflate_decompress(in, sizeof(in), out, sizeof(out), &written, &consumed));
    RB_REQUIRE_EQ_UINT(written, 4u);
    RB_EXPECT(memcmp(out, "xyza", 4) == 0);
    RB_EXPECT_EQ_UINT(consumed, sizeof(in) - 1); /* the last byte is not the stream's */
}

/* Only one distance used: its code has one bit, and the other value of that bit means nothing. */
RB_TEST(inflate, a_single_distance_is_one_bit) {
    static const u8 in[] = {0x15, 0xe0, 0x01, 0x09, 0x00, 0x00, 0x00, 0x80,
                            0x20, 0x6c, 0xf5, 0xff, 0x89, 0x48, 0x5b};
    u8              out[16];
    usize           written;
    RB_REQUIRE(rb_deflate_decompress(in, sizeof(in), out, sizeof(out), &written, NULL));
    RB_REQUIRE_EQ_UINT(written, 9u);
    RB_EXPECT(memcmp(out, "aaaaaaaaa", 9) == 0);

    static const u8 other_bit[] = {0x15, 0xe0, 0x01, 0x09, 0x00, 0x00, 0x00, 0x80, 0x20,
                                   0x6c, 0xf5, 0xff, 0x89, 0x48, 0x0f, 0x00, 0x00};
    RB_EXPECT(refused(other_bit, sizeof(other_bit)));
}

RB_TEST(inflate, a_block_of_literals_has_no_distances) {
    static const u8 in[] = {0x15, 0xe0, 0x01, 0x09, 0x00, 0x00, 0x00, 0x80,
                            0x20, 0x6c, 0xf5, 0xff, 0x89, 0x08, 0x02};
    u8              out[16];
    usize           written;
    RB_REQUIRE(rb_deflate_decompress(in, sizeof(in), out, sizeof(out), &written, NULL));
    RB_REQUIRE_EQ_UINT(written, 2u);
    RB_EXPECT(memcmp(out, "aa", 2) == 0);
}

RB_TEST(inflate, every_cut_is_refused) {
    for (usize size = 0; size < sizeof(SQUARES); ++size) {
        RB_EXPECT(refused(SQUARES, size));
    }
}

/* Room for exactly the output, then for every size below it. */
RB_TEST(inflate, the_output_never_passes_its_capacity) {
    char  expected[1024];
    usize size = squares_text(expected, sizeof(expected));
    u8    out[1024];
    usize written;
    RB_EXPECT(rb_deflate_decompress(SQUARES, sizeof(SQUARES), out, size, &written, NULL));
    for (usize capacity = 0; capacity < size; ++capacity) {
        out[capacity] = 0xEE;
        RB_EXPECT(!rb_deflate_decompress(SQUARES, sizeof(SQUARES), out, capacity, &written, NULL));
        RB_EXPECT_EQ_UINT(out[capacity], 0xEEu);
    }
}

RB_TEST(inflate, impossible_streams_are_refused) {
    /* Three codes of one bit: there are two. */
    static const u8 too_many[] = {0x05, 0xe0, 0x01, 0x04, 0x00, 0x00, 0x00,
                                  0x40, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00};
    /* Two codes of two bits: half of what follows would mean nothing. */
    static const u8 too_few[] = {0x05, 0xe0, 0x01, 0x08, 0x00, 0x00, 0x00,
                                 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00};
    /* A run of lengths past the last symbol. */
    static const u8 long_run[] = {0x05, 0xe0, 0x01, 0x05, 0x00, 0x00, 0x00,
                                  0x00, 0x20, 0xfc, 0xff, 0x0f, 0x00, 0x00};
    /* "The length before", before the first. */
    static const u8 nothing_before[] = {0x05, 0xe0, 0x05, 0x04, 0x00, 0x00,
                                        0x00, 0x00, 0x20, 0x0c, 0x00, 0x00};
    /* No code for the end of the block. */
    static const u8 no_end[] = {0x05, 0xe0, 0x01, 0x05, 0x00, 0x00, 0x00, 0x00,
                                0x20, 0xd4, 0xff, 0xd5, 0x00, 0x00, 0x00};
    /* The kind of block that does not exist, 3. */
    static const u8 no_kind[] = {0x07, 0x00, 0x00};
    /* Stored, its count and the complement that do not agree. */
    static const u8 stored_count[] = {0x01, 0x03, 0x00, 0xFB, 0xFF, 'x', 'y', 'z'};
    /* Fixed codes, a match first: there is nothing yet to copy. */
    static const u8 nothing_to_copy[] = {0x03, 0x02, 0x00, 0x00};
    RB_EXPECT(refused(too_many, sizeof(too_many)));
    RB_EXPECT(refused(too_few, sizeof(too_few)));
    RB_EXPECT(refused(long_run, sizeof(long_run)));
    RB_EXPECT(refused(nothing_before, sizeof(nothing_before)));
    RB_EXPECT(refused(no_end, sizeof(no_end)));
    RB_EXPECT(refused(no_kind, sizeof(no_kind)));
    RB_EXPECT(refused(stored_count, sizeof(stored_count)));
    RB_EXPECT(refused(nothing_to_copy, sizeof(nothing_to_copy)));
}

/* Damage anywhere: any answer, as long as nothing is touched outside (the sanitizers' build). */
RB_TEST(inflate, damaged_streams_stay_inside_their_buffers) {
    rb_rng rng = rb_rng_make(11);
    for (u32 i = 0; i < 20000; ++i) {
        u8 in[sizeof(SQUARES)];
        memcpy(in, SQUARES, sizeof(in));
        for (u32 n = 0; n <= i % 4; ++n) {
            in[rb_rng_u32(&rng) % sizeof(in)] ^= (u8)(1u << (rb_rng_u32(&rng) % 8));
        }
        u8    out[600];
        usize written;
        rb_deflate_decompress(in, sizeof(in), out, sizeof(out), &written, NULL);
        RB_EXPECT(written <= sizeof(out));
    }
}
