/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* PNG writing: the decoder reads back the same pixels; failures leave nothing behind. */
#include "rb_test.h"

#include <stdio.h>
#include <string.h>

#include <reborn/core/memory.h>
#include <reborn/core/random.h>
#include <reborn/image/image.h>

#include "failing_allocator.h"
#include "image/png_read.h"
#include "image/png_write.h"

/* Encodes, decodes, compares. Returns the encoded size (0 on failure, already reported). */
static usize round_trip(const rb_image *image, u32 expected_color_type) {
    rb_png_data data;
    if (!rb_png_encode(image, rb_heap_allocator(), &data)) {
        RB_EXPECT(!"rb_png_encode failed");
        return 0;
    }
    /* The color type is in the header, the first chunk. */
    rb_image_data d;
    bool ok = rb_png_decode(data.bytes, data.size, RB_STRING("test"), rb_heap_allocator(),
                            rb_heap_allocator(), &d) &&
              d.image.width == image->width && d.image.height == image->height &&
              data.bytes[25] == expected_color_type &&
              memcmp(d.image.pixels, image->pixels, (usize)image->width * image->height * 4) == 0;
    RB_EXPECT(ok);
    usize size = data.size;
    rb_image_data_free(&d);
    rb_png_data_free(&data, rb_heap_allocator());
    return ok ? size : 0;
}

/* ============================================================================
 * Tests
 * ========================================================================== */

RB_TEST(png_write, one_opaque_pixel_is_rgb) {
    u8       pixels[4] = {10, 200, 30, 255};
    rb_image image = {.width = 1, .height = 1, .pixels = pixels};
    RB_EXPECT(round_trip(&image, 2) > 0);
}

RB_TEST(png_write, any_transparency_keeps_alpha) {
    u8       pixels[2 * 2 * 4] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 9, 9, 9, 128};
    rb_image image = {.width = 2, .height = 2, .pixels = pixels};
    RB_EXPECT(round_trip(&image, 6) > 0);
}

/* A frame like Blink's: flat background, a square. Filtered rows are zeros: a tiny file. */
RB_TEST(png_write, flat_frame_is_small) {
    enum { W = 640, H = 360 };
    static u8 pixels[W * H * 4];
    for (u32 y = 0; y < H; ++y) {
        for (u32 x = 0; x < W; ++x) {
            u8  *p = pixels + (y * W + x) * 4;
            bool square = x >= 300 && x < 340 && y >= 160 && y < 200;
            p[0] = square ? 230 : 26;
            p[1] = square ? 80 : 26;
            p[2] = square ? 60 : 26;
            p[3] = 255;
        }
    }
    rb_image image = {.width = W, .height = H, .pixels = pixels};
    usize    size = round_trip(&image, 2);
    RB_EXPECT(size > 0);
    /* 691 200 bytes of RGB: a few KB at most. */
    RB_EXPECT(size < 8000);
}

/* Smooth gradients pick Average and Paeth; noise picks None: every filter gets undone. */
RB_TEST(png_write, gradients_and_noise_round_trip) {
    enum { W = 97, H = 61 };
    static u8 pixels[W * H * 4];
    rb_rng    rng = rb_rng_make(7);
    for (u32 y = 0; y < H; ++y) {
        for (u32 x = 0; x < W; ++x) {
            u8  *p = pixels + (y * W + x) * 4;
            bool noisy = y % 3 == 0;
            p[0] = noisy ? (u8)rb_rng_u32(&rng) : (u8)(x * 2 + y);
            p[1] = noisy ? (u8)rb_rng_u32(&rng) : (u8)(y * 3);
            p[2] = (u8)(x * y);
            p[3] = (u8)(255 - x);
        }
    }
    rb_image image = {.width = W, .height = H, .pixels = pixels};
    RB_EXPECT(round_trip(&image, 6) > 0);
}

RB_TEST(png_write, file_matches_the_encoding) {
    u8          pixels[3 * 2 * 4] = {1,  2,  3,  255, 4,  5,  6,  255, 7,  8,  9,  255,
                                     10, 11, 12, 255, 13, 14, 15, 255, 16, 17, 18, 255};
    rb_image    image = {.width = 3, .height = 2, .pixels = pixels};
    const char *path = "test_png_write.png";
    usize       bytes = 0;
    RB_REQUIRE(rb_image_write_png(&image, rb_string_from_cstr(path), rb_heap_allocator(), &bytes));

    rb_png_data data;
    RB_REQUIRE(rb_png_encode(&image, rb_heap_allocator(), &data));
    u8    file_bytes[512];
    FILE *file = fopen(path, "rb");
    RB_REQUIRE(file != NULL);
    usize read = fread(file_bytes, 1, sizeof(file_bytes), file);
    fclose(file);
    remove(path);
    RB_EXPECT_EQ_UINT(bytes, data.size);
    RB_EXPECT_EQ_UINT(read, data.size);
    RB_EXPECT(read == data.size && memcmp(file_bytes, data.bytes, read) == 0);
    rb_png_data_free(&data, rb_heap_allocator());
}

RB_TEST(png_write, unwritable_path_fails) {
    u8       pixels[4] = {0, 0, 0, 255};
    rb_image image = {.width = 1, .height = 1, .pixels = pixels};
    usize    bytes = 99;
    RB_EXPECT(!rb_image_write_png(&image, RB_STRING("no_such_dir/x/shot.png"), rb_heap_allocator(),
                                  &bytes));
    RB_EXPECT_EQ_UINT(bytes, 0u);
}

RB_TEST(png_write, empty_image_fails) {
    rb_image image = {0};
    RB_EXPECT(!rb_image_write_png(&image, RB_STRING("never.png"), rb_heap_allocator(), NULL));
}

/* Each allocation in turn fails: nothing leaks, *out stays zeroed. */
RB_TEST(png_write, every_allocation_failure_is_clean) {
    u8       pixels[4 * 4 * 4] = {0};
    rb_image image = {.width = 4, .height = 4, .pixels = pixels};
    for (u32 n = 1;; ++n) {
        rb_failing_allocator failing;
        rb_failing_allocator_init(&failing, rb_heap_allocator(), n);
        rb_allocator allocator = rb_failing_allocator_get(&failing);
        rb_png_data  data;
        bool         ok = rb_png_encode(&image, allocator, &data);
        if (!ok) {
            RB_EXPECT(data.bytes == NULL);
            RB_EXPECT_EQ_UINT(failing.live_bytes, 0u);
            continue;
        }
        rb_png_data_free(&data, allocator);
        RB_EXPECT_EQ_UINT(failing.live_bytes, 0u);
        RB_EXPECT(n > 1);
        break;
    }
}
