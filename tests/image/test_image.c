/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Images from files: where they are looked for, whose memory they take, what is no image. */
#include "rb_test.h"

#include <stdio.h>
#include <string.h>

#include <reborn/core/memory.h>
#include <reborn/image/image.h>

#include "failing_allocator.h"

RB_TEST(image, what_is_written_is_loaded) {
    static const u8 pixels[] = {1, 2, 3, 255, 4, 5, 6, 0};
    const char     *path = "test_image.png";
    RB_REQUIRE(rb_image_write_png(&(rb_image){.width = 2, .height = 1, .pixels = pixels},
                                  rb_string_from_cstr(path), rb_heap_allocator(), NULL));
    rb_image_data data;
    bool          loaded = rb_image_load(rb_string_from_cstr(path), NULL, &data);
    remove(path);
    RB_REQUIRE(loaded);
    RB_EXPECT_EQ_UINT(data.image.width, 2);
    RB_EXPECT_EQ_UINT(data.image.height, 1);
    RB_EXPECT(memcmp(data.image.pixels, pixels, sizeof(pixels)) == 0);
    rb_image_data_free(&data);
    RB_EXPECT(data.image.pixels == NULL);
    rb_image_data_free(&data); /* zeroed: nothing to do */
}

RB_TEST(image, the_pixels_come_from_the_allocator_given) {
    rb_failing_allocator counting;
    rb_failing_allocator_init(&counting, rb_heap_allocator(), 0);
    rb_image_load_desc desc = {.root = RB_FILE_ROOT_ASSETS,
                               .allocator = rb_failing_allocator_get(&counting)};
    rb_image_data      data;
    RB_REQUIRE(rb_image_load(RB_STRING("images/rgba.png"), &desc, &data));
    RB_EXPECT_EQ_UINT(counting.live_bytes, 64 * 48 * 4);
    rb_image_data_free(&data);
    RB_EXPECT_EQ_UINT(counting.live_bytes, 0);
}

RB_TEST(image, what_is_no_image_is_refused) {
    const rb_image_load_desc desc = {.root = RB_FILE_ROOT_ASSETS};
    rb_image_data            data;
    RB_EXPECT(!rb_image_load(RB_STRING("images/missing.png"), &desc, &data));
    RB_EXPECT(data.image.pixels == NULL);
    RB_EXPECT(!rb_image_load(RB_STRING("città.txt"), &desc, &data));
    RB_EXPECT(data.image.pixels == NULL);
}
