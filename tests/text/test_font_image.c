/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The font drawn in an image: which cell is whose, how wide each glyph is, what
 * is refused. Images made here, cells of 5x4, of ASCII or of the characters listed;
 * the last tests on the null renderer.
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
#define HEIGHT      (CELL_HEIGHT * 6u) /* ASCII's rows */
#define MISSING     127u               /* the cell after ~ */
#define ASCII(c)    ((c) - ' ' + 1u)   /* its place in a source of ASCII */

static const rb_font_image_desc DESC = {
    .baseline = 3, .space_width = 2, .spacing = 1, .line_gap = 6};

/* An image of a font, with room for a row more than ASCII's, and where its coverage goes. */
typedef struct sheet {
    u8       pixels[WIDTH * (HEIGHT + CELL_HEIGHT) * 4];
    u8       coverage[WIDTH * (HEIGHT + CELL_HEIGHT)];
    rb_image image;
} sheet;

/* In a cell, counted from 0, a pixel this opaque. Its color is not to be looked at. */
static void sheet_put_cell(sheet *s, u32 cell, u32 x, u32 y, u8 alpha) {
    u32 column = cell % RB_FONT_IMAGE_COLUMNS * CELL_WIDTH + x;
    u32 row = cell / RB_FONT_IMAGE_COLUMNS * CELL_HEIGHT + y;
    u8 *pixel = &s->pixels[(row * WIDTH + column) * 4];
    pixel[0] = 10;
    pixel[3] = alpha;
}

/* In the cell a character of ASCII has when no character is listed. */
static void sheet_put(sheet *s, u32 character, u32 x, u32 y, u8 alpha) {
    sheet_put_cell(s, character - ' ', x, y, alpha);
}

/* Every character but the space a pixel in its cell's top left. */
static void sheet_make(sheet *s) {
    memset(s, 0, sizeof(*s));
    s->image = (rb_image){WIDTH, HEIGHT, s->pixels};
    for (u32 character = '!'; character <= MISSING; ++character) {
        sheet_put(s, character, 0, 0, 255);
    }
}

/* `rows` of cells, the first `count` with a pixel each, as many wide as its number in 1 to 5. */
static void sheet_make_cells(sheet *s, u32 rows, u32 count) {
    memset(s, 0, sizeof(*s));
    s->image = (rb_image){WIDTH, rows * CELL_HEIGHT, s->pixels};
    for (u32 cell = 0; cell < count; ++cell) {
        for (u32 x = 0; x <= cell % CELL_WIDTH; ++x) {
            sheet_put_cell(s, cell, x, 0, 255);
        }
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

    const rb_glyph_image *a = &source.images[ASCII('A')];
    RB_REQUIRE_EQ_UINT(a->width, 3);
    RB_REQUIRE_EQ_UINT(a->height, CELL_HEIGHT);
    const u8 expected[3 * CELL_HEIGHT] = {0, 0, 0, 0, 0, 128, 255, 0, 0, 0, 0, 0};
    RB_EXPECT(memcmp(a->coverage, expected, sizeof(expected)) == 0);
    rb_glyph glyph = source.glyphs[ASCII('A')];
    RB_EXPECT_NEAR(glyph.advance, 4.0, 0.0);
    RB_EXPECT_NEAR(glyph.offset.x, 0.0, 0.0);
    RB_EXPECT_NEAR(glyph.offset.y, -3.0, 0.0);
    RB_EXPECT_EQ_UINT(source.images[ASCII('B')].width, 1);
    RB_EXPECT_NEAR(source.glyphs[ASCII('B')].advance, 2.0, 0.0);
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
        RB_EXPECT_EQ_UINT(source.images[ASCII(characters[i])].width, i + 2);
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
    RB_EXPECT_EQ_UINT(source.images[ASCII(' ')].width, 0);
    RB_EXPECT_NEAR(source.glyphs[ASCII(' ')].advance, 3.0, 0.0);
    RB_EXPECT_NEAR(source.metrics.ascent, 3.0, 0.0);
    RB_EXPECT_NEAR(source.metrics.descent, 1.0, 0.0);
    RB_EXPECT_NEAR(source.metrics.line_gap, 6.0, 0.0);
    RB_EXPECT(source.filter == RB_TEXTURE_FILTER_NEAREST);

    /* All zero: the letters touch and sit on the cell's bottom. */
    RB_REQUIRE(rb_font_image_source(&source, s.coverage, &s.image, &(rb_font_image_desc){0}) ==
               NULL);
    RB_EXPECT_NEAR(source.metrics.ascent, CELL_HEIGHT, 0.0);
    RB_EXPECT_NEAR(source.metrics.descent, 0.0, 0.0);
    RB_EXPECT_NEAR(source.glyphs[ASCII('A')].advance, 1.0, 0.0);
    RB_EXPECT_NEAR(source.glyphs[ASCII(' ')].advance, 0.0, 0.0);
}

RB_TEST(font_image, a_character_not_drawn_is_the_missing_one) {
    static sheet   s;
    rb_font_source source;
    sheet_make(&s);
    sheet_put(&s, '@', 0, 0, 0);
    sheet_put(&s, MISSING, 3, 3, 255);
    RB_REQUIRE(rb_font_image_source(&source, s.coverage, &s.image, &DESC) == NULL);
    RB_EXPECT_EQ_UINT(source.images[ASCII('@')].width, 4);
    RB_EXPECT_NEAR(source.glyphs[ASCII('@')].advance, 5.0, 0.0);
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

/* A font may have no space, and no letters. */
RB_TEST(font_image, the_cells_are_the_characters_listed_then_the_missing_glyph) {
    static sheet             s;
    rb_font_source           source;
    const rb_font_image_desc digits = {.characters = RB_STRING("0123"), .spacing = 1};
    sheet_make_cells(&s, 1, 5);
    RB_REQUIRE(rb_font_image_source(&source, s.coverage, &s.image, &digits) == NULL);
    RB_REQUIRE_EQ_UINT(source.count, 5);
    for (u32 i = 0; i < 4; ++i) {
        RB_EXPECT_EQ_UINT(source.codepoints[i + 1], (u32)'0' + i);
        RB_EXPECT_EQ_UINT(source.images[i + 1].width, i + 1);
    }
    RB_EXPECT_EQ_UINT(source.images[RB_FONT_GLYPH_MISSING].width, 5);
}

RB_TEST(font_image, letters_with_accents_take_a_row_more) {
    static sheet             s;
    rb_font_source           source;
    const rb_font_image_desc accents = {.characters = RB_STRING(RB_FONT_ASCII "èà€")};
    sheet_make(&s);
    s.image.height += CELL_HEIGHT;
    sheet_put_cell(&s, 95, 1, 0, 255); /* è, where ASCII alone has the missing glyph: 2 wide */
    sheet_put_cell(&s, 96, 0, 0, 255);
    sheet_put_cell(&s, 97, 0, 0, 255);
    sheet_put_cell(&s, 98, 3, 0, 255);
    RB_REQUIRE(rb_font_image_source(&source, s.coverage, &s.image, &accents) == NULL);
    RB_REQUIRE_EQ_UINT(source.count, 99);
    RB_EXPECT_EQ_UINT(source.codepoints[96], 0xE8);
    RB_EXPECT_EQ_UINT(source.images[96].width, 2);
    RB_EXPECT_EQ_UINT(source.codepoints[97], 0xE0);
    RB_EXPECT_EQ_UINT(source.codepoints[98], 0x20AC);
    RB_EXPECT_EQ_UINT(source.images[RB_FONT_GLYPH_MISSING].width, 1);
}

/* A list and a drawing that do not agree: every character after the difference would be another. */
RB_TEST(font_image, a_list_that_is_not_the_drawings_is_refused) {
    static sheet   s;
    rb_font_source source;
    sheet_make_cells(&s, 1, 5);
    const rb_string refused[] = {
        RB_STRING("012"),              /* one drawn and not listed */
        RB_STRING("01234"),            /* one listed and not drawn */
        RB_STRING("0113"),             /* twice */
        RB_STRING("012\xC3"),          /* as many as are drawn, the last half a character */
        RB_STRING("0123456789abcdef"), /* the missing glyph would be in a second row */
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(refused); ++i) {
        RB_EXPECT(rb_font_image_source(&source, s.coverage, &s.image,
                                       &(rb_font_image_desc){.characters = refused[i]}) != NULL);
    }
}

/* From U+0100 on, two bytes each: 255 are a font, its 16 rows full, one more is not. */
RB_TEST(font_image, the_characters_are_at_most_255) {
    static u8      pixels[16 * 17 * 4];
    static u8      coverage[16 * 17];
    static char    text[(RB_FONT_MAX_CHARACTERS + 1) * 2];
    rb_font_source source;
    memset(pixels, 255, sizeof(pixels));
    for (u32 i = 0; i <= RB_FONT_MAX_CHARACTERS; ++i) {
        text[i * 2] = (char)(0xC4 + i / 64);
        text[i * 2 + 1] = (char)(0x80 + i % 64);
    }
    const rb_image     full = {16, 16, pixels};
    const rb_image     taller = {16, 17, pixels};
    rb_font_image_desc desc = {.characters = {text, sizeof(text) - 2}};
    RB_EXPECT(rb_font_image_source(&source, coverage, &full, &desc) == NULL);
    RB_EXPECT_EQ_UINT(source.count, RB_FONT_MAX_GLYPHS);
    desc.characters.length = sizeof(text);
    RB_EXPECT(rb_font_image_source(&source, coverage, &taller, &desc) != NULL);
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

/* Listed in no order, each is found: the ends, the middle, and what is between them is not. */
RB_TEST(font_image, a_character_is_found_wherever_it_is_listed) {
    static sheet             s;
    rb_test_window           test;
    rb_renderer             *renderer = rb_test_window_open_renderer(&test, "null");
    const rb_font_image_desc desc = {.characters = RB_STRING("è€Aà")};
    const u32                listed[] = {0xE8, 0x20AC, 'A', 0xE0};
    const u32                others[] = {0, ' ', 'B', 0xE1, 0xE9, 0x20AD, 0xFFFFFFFFu};
    RB_REQUIRE(renderer != NULL);
    sheet_make_cells(&s, 1, 5);
    rb_font *font = rb_font_create_from_image(rb_heap_allocator(), renderer, &s.image, &desc,
                                              RB_STRING("test"));
    RB_REQUIRE(font != NULL);
    for (u32 i = 0; i < RB_ARRAY_COUNT(listed); ++i) {
        RB_EXPECT_NEAR(rb_font_get_glyph(font, listed[i]).source.width, i + 1, 0.0);
    }
    for (u32 i = 0; i < RB_ARRAY_COUNT(others); ++i) {
        RB_EXPECT_NEAR(rb_font_get_glyph(font, others[i]).source.width, 5.0, 0.0);
    }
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
