/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The font drawn in an image: which cell is whose, how wide each glyph is, what
 * is refused. Images made here, cells of 5x4; the last tests on the null renderer.
 */
#include "rb_test.h"

#include <string.h>

#include <reborn/text/font.h>

#include "failing_allocator.h"
#include "text/font_image.h"
#include "window_fixture.h"

#define CELL_WIDTH  5u
#define CELL_HEIGHT 4u
#define WIDTH       (CELL_WIDTH * RB_FONT_IMAGE_COLUMNS)
#define HEIGHT      (CELL_HEIGHT * RB_FONT_IMAGE_ROWS)
#define MISSING     127u /* the cell after ~ */

static const rb_font_image_desc DESC = {
    .baseline = 3, .space_width = 2, .spacing = 1, .line_gap = 6};

/* An image of a font, and where its coverage goes. */
typedef struct sheet {
    u8       pixels[WIDTH * HEIGHT * 4];
    u8       coverage[WIDTH * HEIGHT];
    rb_image image;
} sheet;

/* In the cell of `character`, a pixel this opaque. Its color is not to be looked at. */
static void sheet_put(sheet *s, u32 character, u32 x, u32 y, u8 alpha) {
    u32 cell = character - ' ';
    u32 column = cell % RB_FONT_IMAGE_COLUMNS * CELL_WIDTH + x;
    u32 row = cell / RB_FONT_IMAGE_COLUMNS * CELL_HEIGHT + y;
    u8 *pixel = &s->pixels[(row * WIDTH + column) * 4];
    pixel[0] = 10;
    pixel[3] = alpha;
}

/* Every character but the space a pixel in its cell's top left. */
static void sheet_make(sheet *s) {
    memset(s, 0, sizeof(*s));
    s->image = (rb_image){WIDTH, HEIGHT, s->pixels};
    for (u32 character = '!'; character <= MISSING; ++character) {
        sheet_put(s, character, 0, 0, 255);
    }
}

/* ============================================================================
 * The source
 * ========================================================================== */

RB_TEST(font_image, a_glyph_is_as_wide_as_its_pixels) {
    static sheet   s;
    rb_font_source source;
    sheet_make(&s);
    /* An A from the second column to the fourth, away from the cell's side; the B stays 1 wide. */
    sheet_put(&s, 'A', 0, 0, 0);
    sheet_put(&s, 'A', 1, 2, 255);
    sheet_put(&s, 'A', 3, 1, 128);
    RB_REQUIRE(rb_font_image_source(&source, s.coverage, &s.image, &DESC) == NULL);

    const rb_glyph_image *a = &source.images[RB_FONT_GLYPH_INDEX('A')];
    RB_REQUIRE_EQ_UINT(a->width, 3);
    RB_REQUIRE_EQ_UINT(a->height, CELL_HEIGHT);
    const u8 expected[3 * CELL_HEIGHT] = {0, 0, 0, 0, 0, 128, 255, 0, 0, 0, 0, 0};
    RB_EXPECT(memcmp(a->coverage, expected, sizeof(expected)) == 0);
    rb_glyph glyph = source.glyphs[RB_FONT_GLYPH_INDEX('A')];
    RB_EXPECT_NEAR(glyph.advance, 4.0, 0.0);
    RB_EXPECT_NEAR(glyph.offset.x, 0.0, 0.0);
    RB_EXPECT_NEAR(glyph.offset.y, -3.0, 0.0);
    RB_EXPECT_EQ_UINT(source.images[RB_FONT_GLYPH_INDEX('B')].width, 1);
    RB_EXPECT_NEAR(source.glyphs[RB_FONT_GLYPH_INDEX('B')].advance, 2.0, 0.0);
}

/* The corners of the grid: the ends of its first row, the start of the second, the end. */
RB_TEST(font_image, the_cells_are_ascii_in_order_then_the_missing_glyph) {
    static sheet   s;
    rb_font_source source;
    const u32      characters[] = {'!', '/', '0', '~'};
    sheet_make(&s);
    for (u32 i = 0; i < RB_ARRAY_COUNT(characters); ++i) {
        sheet_put(&s, characters[i], i + 1, 0, 255); /* 2, 3, 4 and 5 wide */
    }
    sheet_put(&s, MISSING, 2, 0, 200);
    RB_REQUIRE(rb_font_image_source(&source, s.coverage, &s.image, &DESC) == NULL);
    for (u32 i = 0; i < RB_ARRAY_COUNT(characters); ++i) {
        RB_EXPECT_EQ_UINT(source.images[rb_font_glyph_index(characters[i])].width, i + 2);
    }
    const rb_glyph_image *missing = &source.images[RB_FONT_GLYPH_MISSING];
    RB_REQUIRE_EQ_UINT(missing->width, 3);
    RB_EXPECT_EQ_UINT(missing->coverage[2], 200);
}

RB_TEST(font_image, the_description_gives_the_space_and_the_metrics) {
    static sheet   s;
    rb_font_source source;
    sheet_make(&s);
    RB_REQUIRE(rb_font_image_source(&source, s.coverage, &s.image, &DESC) == NULL);
    RB_EXPECT_EQ_UINT(source.images[RB_FONT_GLYPH_INDEX(' ')].width, 0);
    RB_EXPECT_NEAR(source.glyphs[RB_FONT_GLYPH_INDEX(' ')].advance, 3.0, 0.0);
    RB_EXPECT_NEAR(source.metrics.ascent, 3.0, 0.0);
    RB_EXPECT_NEAR(source.metrics.descent, 1.0, 0.0);
    RB_EXPECT_NEAR(source.metrics.line_gap, 6.0, 0.0);
    RB_EXPECT(source.filter == RB_TEXTURE_FILTER_NEAREST);

    /* All zero: the letters touch and sit on the cell's bottom. */
    RB_REQUIRE(rb_font_image_source(&source, s.coverage, &s.image, &(rb_font_image_desc){0}) ==
               NULL);
    RB_EXPECT_NEAR(source.metrics.ascent, CELL_HEIGHT, 0.0);
    RB_EXPECT_NEAR(source.metrics.descent, 0.0, 0.0);
    RB_EXPECT_NEAR(source.glyphs[RB_FONT_GLYPH_INDEX('A')].advance, 1.0, 0.0);
    RB_EXPECT_NEAR(source.glyphs[RB_FONT_GLYPH_INDEX(' ')].advance, 0.0, 0.0);
}

RB_TEST(font_image, a_character_not_drawn_is_the_missing_one) {
    static sheet   s;
    rb_font_source source;
    sheet_make(&s);
    sheet_put(&s, '@', 0, 0, 0);
    sheet_put(&s, MISSING, 3, 3, 255);
    RB_REQUIRE(rb_font_image_source(&source, s.coverage, &s.image, &DESC) == NULL);
    RB_EXPECT_EQ_UINT(source.images[RB_FONT_GLYPH_INDEX('@')].width, 4);
    RB_EXPECT_NEAR(source.glyphs[RB_FONT_GLYPH_INDEX('@')].advance, 5.0, 0.0);
}

RB_TEST(font_image, what_is_not_a_font_is_refused) {
    static sheet   s;
    rb_font_source source;
    sheet_make(&s);
    rb_image narrow = {WIDTH - 1, HEIGHT, s.pixels};
    rb_image low = {WIDTH, HEIGHT - 1, s.pixels};
    RB_EXPECT(rb_font_image_source(&source, s.coverage, &narrow, &DESC) != NULL);
    RB_EXPECT(rb_font_image_source(&source, s.coverage, &low, &DESC) != NULL);
    RB_EXPECT(rb_font_image_source(&source, s.coverage, &s.image,
                                   &(rb_font_image_desc){.baseline = CELL_HEIGHT + 1}) != NULL);

    sheet_put(&s, MISSING, 0, 0, 0);
    RB_EXPECT(rb_font_image_source(&source, s.coverage, &s.image, &DESC) != NULL);

    /* A background that is not transparent: every cell would be a full block. */
    memset(s.pixels, 255, sizeof(s.pixels));
    RB_EXPECT(rb_font_image_source(&source, s.coverage, &s.image, &DESC) != NULL);
}

/* ============================================================================
 * The font
 * ========================================================================== */

RB_TEST(font_image, the_font_has_an_atlas_with_its_glyphs) {
    static sheet   s;
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "null");
    RB_REQUIRE(renderer != NULL);
    sheet_make(&s);
    sheet_put(&s, 'g', 4, 3, 255);
    rb_font *font = rb_font_create_from_image(rb_heap_allocator(), renderer, &s.image, &DESC,
                                              RB_STRING("test"));
    RB_REQUIRE(font != NULL);
    RB_EXPECT(rb_texture_is_valid(renderer, rb_font_get_atlas(font)));
    rb_glyph glyph = rb_font_get_glyph(font, 'g');
    RB_EXPECT_NEAR(glyph.source.width, 5.0, 0.0);
    RB_EXPECT_NEAR(glyph.source.height, 4.0, 0.0);
    RB_EXPECT_NEAR(rb_font_get_glyph(font, 0xE8).source.width, 1.0, 0.0); /* è: the missing one */
    rb_font_destroy(font);
    rb_test_window_close(&test);
}

/* The coverage, the font, the atlas's pixels: each refused in turn, then the image itself. */
RB_TEST(font_image, a_failure_leaves_nothing) {
    static sheet         s;
    rb_test_window       test;
    rb_failing_allocator failing;
    rb_renderer         *renderer = rb_test_window_open_renderer(&test, "null");
    RB_REQUIRE(renderer != NULL);
    sheet_make(&s);
    for (u32 n = 1; n <= 3; ++n) {
        rb_failing_allocator_init(&failing, rb_heap_allocator(), n);
        RB_EXPECT(rb_font_create_from_image(rb_failing_allocator_get(&failing), renderer, &s.image,
                                            &DESC, RB_STRING("test")) == NULL);
        RB_EXPECT_EQ_UINT(failing.failure_count, 1);
        RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
    }
    sheet_put(&s, ' ', 0, 0, 255);
    rb_failing_allocator_init(&failing, rb_heap_allocator(), 0);
    RB_EXPECT(rb_font_create_from_image(rb_failing_allocator_get(&failing), renderer, &s.image,
                                        &DESC, RB_STRING("test")) == NULL);
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
    RB_EXPECT_EQ_UINT(rb_renderer_get_info(renderer).texture_count, 0);
    rb_test_window_close(&test);
}
