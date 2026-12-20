/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * PNG reading: every kind of pixel and filter, files written by zlib, and the
 * ones that are refused. What our writer writes is read back in
 * test_png_write.c.
 */
#include "rb_test.h"

#include <string.h>

#include <reborn/core/memory.h>
#include <reborn/image/image.h>

#include "failing_allocator.h"
#include "image/png_read.h"
#include "png_bytes.h"

static bool decode(const u8 *bytes, usize size, rb_image_data *out) {
    return rb_png_decode(bytes, size, RB_STRING("test.png"), rb_heap_allocator(),
                         rb_heap_allocator(), out);
}

/* Builds the file, decodes it, compares its pixels with `rgba`. */
static bool decodes_to(const rb_test_png_desc *desc, const u8 *rgba) {
    u8            bytes[1024];
    usize         size = rb_test_png_build(bytes, sizeof(bytes), desc);
    rb_image_data data = {0};
    bool          ok = size > 0 && decode(bytes, size, &data) && data.image.width == desc->width &&
                       data.image.height == desc->height &&
                       memcmp(data.image.pixels, rgba, (usize)desc->width * desc->height * 4) == 0;
    rb_image_data_free(&data);
    return ok;
}

/* Whether the file is refused, with nothing left to free. */
static bool refused(const rb_test_png_desc *desc) {
    u8            bytes[1024];
    usize         size = rb_test_png_build(bytes, sizeof(bytes), desc);
    rb_image_data data = {0};
    bool          decoded = size > 0 && decode(bytes, size, &data);
    bool          empty = data.image.pixels == NULL;
    rb_image_data_free(&data);
    return size > 0 && !decoded && empty;
}

/* ============================================================================
 * Kinds of pixels
 * ========================================================================== */

RB_TEST(png_read, gray_is_spread_from_black_to_white) {
    static const u8 rows8[] = {0, 0, 100, 255};
    static const u8 rgba8[] = {0, 0, 0, 255, 100, 100, 100, 255, 255, 255, 255, 255};
    RB_EXPECT(decodes_to(
        &(rb_test_png_desc){.width = 3, .height = 1, .depth = 8, .rows = rows8, .rows_size = 4},
        rgba8));
    /* Two bits: 0, 1, 2, 3 in one byte, the leftmost pixel highest. */
    static const u8 rows2[] = {0, 0x1B};
    static const u8 rgba2[] = {0,   0,   0,   255, 85,  85,  85,  255,
                               170, 170, 170, 255, 255, 255, 255, 255};
    RB_EXPECT(decodes_to(
        &(rb_test_png_desc){.width = 4, .height = 1, .depth = 2, .rows = rows2, .rows_size = 2},
        rgba2));
    /* One bit, three pixels a row: the rest of each byte is padding. */
    static const u8 rows1[] = {0, 0xBF, 0, 0x5F};
    static const u8 rgba1[] = {255, 255, 255, 255, 0,   0,   0,   255, 255, 255, 255, 255,
                               0,   0,   0,   255, 255, 255, 255, 255, 0,   0,   0,   255};
    RB_EXPECT(decodes_to(
        &(rb_test_png_desc){.width = 3, .height = 2, .depth = 1, .rows = rows1, .rows_size = 4},
        rgba1));
}

RB_TEST(png_read, a_gray_can_be_the_transparent_one) {
    static const u8 rows[] = {0, 0x1B};
    static const u8 clear[] = {0, 2};
    static const u8 rgba[] = {0, 0, 0, 255, 85, 85, 85, 255, 170, 170, 170, 0, 255, 255, 255, 255};
    RB_EXPECT(decodes_to(&(rb_test_png_desc){.width = 4,
                                             .height = 1,
                                             .depth = 2,
                                             .rows = rows,
                                             .rows_size = 2,
                                             .transparency = clear,
                                             .transparency_size = 2},
                         rgba));
}

RB_TEST(png_read, gray_with_alpha) {
    static const u8 rows[] = {0, 10, 20, 30, 40};
    static const u8 rgba[] = {10, 10, 10, 20, 30, 30, 30, 40};
    RB_EXPECT(decodes_to(
        &(rb_test_png_desc){
            .width = 2, .height = 1, .depth = 8, .color = 4, .rows = rows, .rows_size = 5},
        rgba));
}

RB_TEST(png_read, rgb_and_its_transparent_color) {
    static const u8  rows[] = {0, 1, 2, 3, 4, 5, 6};
    static const u8  opaque[] = {1, 2, 3, 255, 4, 5, 6, 255};
    static const u8  one_clear[] = {1, 2, 3, 255, 4, 5, 6, 0};
    static const u8  clear[] = {0, 4, 0, 5, 0, 6};
    rb_test_png_desc desc = {
        .width = 2, .height = 1, .depth = 8, .color = 2, .rows = rows, .rows_size = 7};
    RB_EXPECT(decodes_to(&desc, opaque));
    desc.transparency = clear;
    desc.transparency_size = 6;
    RB_EXPECT(decodes_to(&desc, one_clear));
}

/* The colors past the end of the transparencies are opaque. */
RB_TEST(png_read, palette) {
    static const u8  palette[] = {9, 9, 9, 10, 20, 30, 40, 50, 60};
    static const u8  alpha[] = {0, 128};
    static const u8  rgba[] = {40, 50, 60, 255, 9, 9, 9, 0, 10, 20, 30, 128};
    static const u8  rows8[] = {0, 2, 0, 1};
    static const u8  rows4[] = {0, 0x20, 0x10};
    static const u8  rows2[] = {0, 0x84};
    rb_test_png_desc desc = {.width = 3,
                             .height = 1,
                             .depth = 8,
                             .color = 3,
                             .rows = rows8,
                             .rows_size = 4,
                             .palette = palette,
                             .palette_size = 9,
                             .transparency = alpha,
                             .transparency_size = 2};
    RB_EXPECT(decodes_to(&desc, rgba));
    desc.depth = 4;
    desc.rows = rows4;
    desc.rows_size = 3;
    RB_EXPECT(decodes_to(&desc, rgba));
    desc.depth = 2;
    desc.rows = rows2;
    desc.rows_size = 2;
    RB_EXPECT(decodes_to(&desc, rgba));
}

/* ============================================================================
 * Files of another encoder
 *
 * Written by zlib: dynamic codes, every filter in turn, the stream cut into
 * several chunks, one of gamma to skip. The pictures are formulas.
 * ========================================================================== */

static bool load_asset(rb_string path, rb_image_data *out) {
    return rb_image_load(path, &(rb_image_load_desc){.root = RB_FILE_ROOT_ASSETS}, out);
}

RB_TEST(png_read, a_file_by_zlib_rgba) {
    rb_image_data data;
    RB_REQUIRE(load_asset(RB_STRING("images/rgba.png"), &data));
    RB_REQUIRE_EQ_UINT(data.image.width, 64);
    RB_REQUIRE_EQ_UINT(data.image.height, 48);
    u32 wrong = 0;
    for (u32 y = 0; y < 48; ++y) {
        for (u32 x = 0; x < 64; ++x) {
            const u8 *p = &data.image.pixels[(y * 64 + x) * 4];
            u8        alpha = (x + y) % 7 != 0 ? 255 : (u8)(x * 3);
            wrong +=
                p[0] != (u8)(x * 4) || p[1] != (u8)(y * 5) || p[2] != (u8)(x * y) || p[3] != alpha;
        }
    }
    RB_EXPECT_EQ_UINT(wrong, 0);
    rb_image_data_free(&data);
}

/* 4 bits a pixel, an odd number of them in a row. */
RB_TEST(png_read, a_file_by_zlib_palette) {
    rb_image_data data;
    RB_REQUIRE(load_asset(RB_STRING("images/palette4.png"), &data));
    RB_REQUIRE_EQ_UINT(data.image.width, 61);
    RB_REQUIRE_EQ_UINT(data.image.height, 48);
    u32 wrong = 0;
    for (u32 y = 0; y < 48; ++y) {
        for (u32 x = 0; x < 61; ++x) {
            const u8 *p = &data.image.pixels[(y * 61 + x) * 4];
            u32       color = (x / 3 + y / 2 * 5) % 13;
            u8        alpha = color == 0 ? 0 : color == 1 ? 128 : 255;
            wrong += p[0] != color * 19 || p[1] != 255 - color * 19 || p[2] != color * 7 ||
                     p[3] != alpha;
        }
    }
    RB_EXPECT_EQ_UINT(wrong, 0);
    rb_image_data_free(&data);
}

/* ============================================================================
 * Refused
 * ========================================================================== */

static const u8 GRAY_ROWS[] = {0, 1, 2, 0, 3, 4};

static rb_test_png_desc gray_desc(void) {
    return (rb_test_png_desc){
        .width = 2, .height = 2, .depth = 8, .rows = GRAY_ROWS, .rows_size = sizeof(GRAY_ROWS)};
}

RB_TEST(png_read, kinds_not_read_are_refused) {
    rb_test_png_desc desc = gray_desc();
    desc.interlaced = true;
    RB_EXPECT(refused(&desc));
    desc = gray_desc();
    desc.depth = 16;
    RB_EXPECT(refused(&desc));
    desc = gray_desc();
    desc.depth = 3;
    RB_EXPECT(refused(&desc));
    desc = gray_desc();
    desc.color = 5;
    RB_EXPECT(refused(&desc));
    desc = gray_desc();
    desc.color = 2;
    desc.depth = 4; /* only grays and palettes have less than a byte */
    RB_EXPECT(refused(&desc));
}

/* By the case of its first letter a chunk says whether the image can do without it. */
RB_TEST(png_read, unknown_chunks_are_skipped_unless_needed) {
    static const u8  rgba[] = {1, 1, 1, 255, 2, 2, 2, 255, 3, 3, 3, 255, 4, 4, 4, 255};
    rb_test_png_desc desc = gray_desc();
    desc.extra = "abCd";
    RB_EXPECT(decodes_to(&desc, rgba));
    desc.extra = "AbCd";
    RB_EXPECT(refused(&desc));
}

RB_TEST(png_read, sizes_that_cannot_be_are_refused) {
    rb_test_png_desc desc = gray_desc();
    desc.width = 0;
    RB_EXPECT(refused(&desc));
    desc = gray_desc();
    desc.height = 16385;
    RB_EXPECT(refused(&desc));
    /* A row less, and one more, than there are. */
    desc = gray_desc();
    desc.height = 3;
    RB_EXPECT(refused(&desc));
    desc.height = 1;
    RB_EXPECT(refused(&desc));
}

/* Sides within the limits, but a gigabyte of pixels from a few bytes. */
RB_TEST(png_read, no_memory_is_asked_for_pixels_that_cannot_be_there) {
    u8               bytes[256];
    rb_test_png_desc desc = gray_desc();
    desc.width = 16384;
    desc.height = 16384;
    usize size = rb_test_png_build(bytes, sizeof(bytes), &desc);
    RB_REQUIRE(size > 0);
    rb_failing_allocator counting;
    rb_failing_allocator_init(&counting, rb_heap_allocator(), 0);
    rb_allocator  allocator = rb_failing_allocator_get(&counting);
    rb_image_data data;
    RB_EXPECT(!rb_png_decode(bytes, size, RB_STRING("test.png"), allocator, allocator, &data));
    RB_EXPECT_EQ_UINT(counting.allocation_count, 0u);
}

RB_TEST(png_read, wrong_filters_are_refused) {
    static const u8  rows[] = {0, 1, 2, 5, 3, 4};
    rb_test_png_desc desc = gray_desc();
    desc.rows = rows;
    RB_EXPECT(refused(&desc));
}

RB_TEST(png_read, wrong_palettes_are_refused) {
    static const u8  palette[] = {1, 2, 3, 4, 5, 6};
    static const u8  alpha[] = {1, 2, 3};
    static const u8  rows[] = {0, 0, 1, 0, 1, 0};
    static const u8  rgba[] = {1, 2, 3, 255, 4, 5, 6, 255, 4, 5, 6, 255, 1, 2, 3, 255};
    rb_test_png_desc good = gray_desc();
    good.color = 3;
    good.rows = rows;
    good.palette = palette;
    good.palette_size = 6;
    RB_EXPECT(decodes_to(&good, rgba));

    rb_test_png_desc desc = good;
    desc.palette = NULL;
    RB_EXPECT(refused(&desc));
    desc = good;
    desc.palette_size = 5; /* a color and two thirds */
    RB_EXPECT(refused(&desc));
    desc = good;
    desc.palette_size = 3; /* the second color is used */
    RB_EXPECT(refused(&desc));
    desc = good;
    desc.transparency = alpha; /* three, for two colors */
    desc.transparency_size = 3;
    RB_EXPECT(refused(&desc));
}

/* Every cut, and every bit changed: the checksums see them all. */
RB_TEST(png_read, any_damage_is_refused) {
    u8               bytes[256];
    rb_test_png_desc desc = gray_desc();
    desc.split = 5;
    usize         size = rb_test_png_build(bytes, sizeof(bytes), &desc);
    rb_image_data data;
    RB_REQUIRE(size > 0);
    RB_REQUIRE(decode(bytes, size, &data));
    rb_image_data_free(&data);
    for (usize cut = 0; cut < size; ++cut) {
        RB_EXPECT(!decode(bytes, cut, &data));
    }
    for (usize bit = 0; bit < size * 8; ++bit) {
        bytes[bit / 8] ^= (u8)(1u << (bit % 8));
        RB_EXPECT(!decode(bytes, size, &data));
        bytes[bit / 8] ^= (u8)(1u << (bit % 8));
    }
}

/* Each allocation in turn fails: nothing leaks, *out stays zeroed. */
RB_TEST(png_read, every_allocation_failure_is_clean) {
    u8               bytes[256];
    rb_test_png_desc desc = gray_desc();
    desc.split = 5; /* several chunks: the buffer that joins them too */
    usize size = rb_test_png_build(bytes, sizeof(bytes), &desc);
    RB_REQUIRE(size > 0);
    for (u32 n = 1;; ++n) {
        rb_failing_allocator failing;
        rb_failing_allocator_init(&failing, rb_heap_allocator(), n);
        rb_allocator  allocator = rb_failing_allocator_get(&failing);
        rb_image_data data;
        if (!rb_png_decode(bytes, size, RB_STRING("test.png"), allocator, allocator, &data)) {
            RB_EXPECT(data.image.pixels == NULL);
            RB_EXPECT_EQ_UINT(failing.live_bytes, 0u);
            continue;
        }
        rb_image_data_free(&data);
        RB_EXPECT_EQ_UINT(failing.live_bytes, 0u);
        RB_EXPECT_EQ_UINT(n, 4u); /* the rows, the pixels, the joined chunks, then none */
        break;
    }
}
