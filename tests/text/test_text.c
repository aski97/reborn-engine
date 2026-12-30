/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Text layout and measuring, without a GPU: a builtin font built on the stack
 * (no atlas texture), its glyphs collected instead of drawn. Then the HUD's
 * pixel scale.
 *
 * The builtin font: 8x8 cells, advance 8, ascent 7, descent 1, line gap 2.
 * At size 16 everything doubles: glyphs 16x16, advance 16, lines 20 apart.
 */
#include "rb_test.h"

#include <string.h>

#include <reborn/text/text.h>

#include "text/font_atlas.h"
#include "text/font_builtin.h"
#include "text/text_internal.h"

#define EXPECT_F32_NEAR(a, b) RB_EXPECT_NEAR(a, b, 1e-4)

static rb_font *test_font(void) {
    static rb_font font;
    static bool    ready;
    if (!ready) {
        static u8      coverage[RB_FONT_BUILTIN_COUNT][RB_FONT_BUILTIN_CELL * RB_FONT_BUILTIN_CELL];
        rb_font_source source;
        rb_rect        rects[RB_FONT_BUILTIN_COUNT];
        u32            height;
        rb_font_builtin_source(&source, coverage);
        RB_EXPECT(rb_font_atlas_pack(source.images, RB_FONT_BUILTIN_COUNT, source.atlas_width, 1,
                                     rects, &height));
        rb_font_set_glyphs(&font, &source, rects);
        ready = true;
    }
    return &font;
}

static rb_text_style style16(rb_text_align_x align_x, rb_text_align_y align_y) {
    return (rb_text_style){.font = test_font(),
                           .size = 16.0f,
                           .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f),
                           .align_x = align_x,
                           .align_y = align_y};
}

/* What rb_text_layout emitted, in order. */
typedef struct collected {
    u32     count;
    rb_rect dest[16];
    rb_rect source[16];
} collected;

static void collect(void *context, rb_rect dest, rb_rect source) {
    collected *out = context;
    if (out->count < 16) {
        out->dest[out->count] = dest;
        out->source[out->count] = source;
    }
    ++out->count;
}

static collected layout(const rb_text_style *style, f32 x, f32 y, const char *text) {
    collected out = {0};
    rb_text_layout(style, x, y, rb_string_from_cstr(text), collect, &out);
    return out;
}

/* ============================================================================
 * Measuring
 * ========================================================================== */

RB_TEST(text, measure_one_line) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    rb_vec2       size = rb_text_measure(&style, RB_STRING("AB"));
    EXPECT_F32_NEAR(size.x, 32.0f);
    EXPECT_F32_NEAR(size.y, 16.0f);
}

/* Spaces have no image but take their advance, trailing ones too. */
RB_TEST(text, measure_counts_spaces) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    EXPECT_F32_NEAR(rb_text_measure(&style, RB_STRING("A B ")).x, 64.0f);
}

/* The widest line; two lines of 16 with a gap of 2x2 between them. */
RB_TEST(text, measure_several_lines) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    rb_vec2       size = rb_text_measure(&style, RB_STRING("A\nBCD"));
    EXPECT_F32_NEAR(size.x, 48.0f);
    EXPECT_F32_NEAR(size.y, 36.0f);
}

RB_TEST(text, empty_string_is_one_empty_line) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    rb_vec2       size = rb_text_measure(&style, RB_STRING(""));
    EXPECT_F32_NEAR(size.x, 0.0f);
    EXPECT_F32_NEAR(size.y, 16.0f);
    EXPECT_F32_NEAR(rb_text_measure(&style, RB_STRING("\n")).y, 36.0f);
    EXPECT_F32_NEAR(rb_text_measure(&style, RB_STRING_NONE).y, 16.0f);
}

/* è is two bytes but one character: one advance, one box. */
RB_TEST(text, measure_counts_characters_not_bytes) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    EXPECT_F32_NEAR(rb_text_measure(&style, RB_STRING("\xC3\xA8")).x, 16.0f);
}

RB_TEST(text, no_size_no_text) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    style.size = 0.0f;
    rb_vec2 size = rb_text_measure(&style, RB_STRING("AB"));
    EXPECT_F32_NEAR(size.x, 0.0f);
    EXPECT_F32_NEAR(size.y, 0.0f);
    RB_EXPECT_EQ_UINT(layout(&style, 0.0f, 0.0f, "AB").count, 0);
}

/* A glyph is 16 wide: at exactly its measure a text is whole, a hair under it loses one. */
RB_TEST(text, what_fits_a_width_is_cut_at_a_character) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    RB_EXPECT_EQ_STR(rb_text_fit(&style, RB_STRING("ABCD"), 1000.0f), "ABCD");
    RB_EXPECT_EQ_STR(rb_text_fit(&style, RB_STRING("ABCD"), 64.0f), "ABCD");
    RB_EXPECT_EQ_STR(rb_text_fit(&style, RB_STRING("ABCD"), 63.9f), "ABC");
    RB_EXPECT_EQ_STR(rb_text_fit(&style, RB_STRING("ABCD"), 15.0f), "");
    RB_EXPECT_EQ_STR(rb_text_fit(&style, RB_STRING("ABCD"), -1.0f), "");
}

/* e grave is two bytes: whole or left out, never its first half. */
RB_TEST(text, what_fits_never_ends_inside_a_character) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    rb_string     text = RB_STRING("A\xC3\xA8"
                                   "B");
    RB_EXPECT_EQ_STR(rb_text_fit(&style, text, 32.0f), "A\xC3\xA8");
    RB_EXPECT_EQ_STR(rb_text_fit(&style, text, 31.0f), "A");
}

/* Each line has the whole width; the first that is too long ends the text. */
RB_TEST(text, what_fits_is_measured_line_by_line) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    RB_EXPECT_EQ_STR(rb_text_fit(&style, RB_STRING("AB\nCD"), 32.0f), "AB\nCD");
    RB_EXPECT_EQ_STR(rb_text_fit(&style, RB_STRING("AB\nCDE"), 32.0f), "AB\nCD");
}

RB_TEST(text, what_draws_nothing_fits) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    RB_EXPECT(rb_text_fit(&style, RB_STRING_NONE, 10.0f).data == NULL);
    style.size = 0.0f;
    RB_EXPECT_EQ_STR(rb_text_fit(&style, RB_STRING("AB"), 0.0f), "AB");
}

/* ============================================================================
 * Wrapping
 * ========================================================================== */

/* Wrapped in so many characters, 16 wide each; good until the next one. */
static rb_string wrap(const char *text, f32 characters, rb_text_long_word long_word) {
    static u8     memory[256];
    rb_arena      arena;
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    rb_arena_init_from_buffer(&arena, memory, sizeof(memory));
    return rb_text_wrap(&arena, &style, rb_string_from_cstr(text), characters * 16.0f,
                        &(rb_text_wrap_desc){.long_word = long_word});
}

RB_TEST(text, wrapped_between_words) {
    const rb_text_long_word any = RB_TEXT_LONG_WORD_BREAK;
    RB_EXPECT_EQ_STR(wrap("AB CD EF", 8.0f, any), "AB CD EF");
    RB_EXPECT_EQ_STR(wrap("AB CD EF", 7.9f, any), "AB CD\nEF");
    RB_EXPECT_EQ_STR(wrap("AB CD EF", 5.0f, any), "AB CD\nEF");
    RB_EXPECT_EQ_STR(wrap("AB CD EF", 2.0f, any), "AB\nCD\nEF");
    RB_EXPECT_EQ_STR(wrap("AB-CD", 3.0f, any), "AB-\nCD"); /* one word, broken where it must */
}

RB_TEST(text, wrapping_drops_only_the_spaces_where_it_breaks) {
    const rb_text_long_word any = RB_TEXT_LONG_WORD_BREAK;
    RB_EXPECT_EQ_STR(wrap("AB   CD", 4.0f, any), "AB\nCD");
    RB_EXPECT_EQ_STR(wrap("AB   CD", 7.0f, any), "AB   CD");
    RB_EXPECT_EQ_STR(wrap("  AB CD", 4.0f, any), "  AB\nCD");
    /* An indent that leaves no room for the first word goes, before the word is broken. */
    RB_EXPECT_EQ_STR(wrap("  AB CD", 3.0f, any), "AB\nCD");
    RB_EXPECT_EQ_STR(wrap("  ABCD", 3.0f, any), "ABC\nD");
    RB_EXPECT_EQ_STR(wrap("  AB", 3.0f, RB_TEXT_LONG_WORD_OVERFLOW), "AB");
    RB_EXPECT_EQ_STR(wrap("  AB", 3.0f, RB_TEXT_LONG_WORD_TRUNCATE), "AB");
    /* At the end of a line they stay if they fit, and never make another. */
    RB_EXPECT_EQ_STR(wrap("AB ", 3.0f, any), "AB ");
    RB_EXPECT_EQ_STR(wrap("AB  ", 3.0f, any), "AB");
    RB_EXPECT_EQ_STR(wrap("AB  \nCD", 3.0f, any), "AB\nCD");
    RB_EXPECT_EQ_STR(wrap("    ", 3.0f, any), "");
}

RB_TEST(text, wrapping_keeps_the_lines_there_are) {
    const rb_text_long_word any = RB_TEXT_LONG_WORD_BREAK;
    RB_EXPECT_EQ_STR(wrap("AB\n\nCD EF", 2.0f, any), "AB\n\nCD\nEF");
    RB_EXPECT_EQ_STR(wrap("\nAB\n", 2.0f, any), "\nAB\n");
    RB_EXPECT_EQ_STR(wrap("AB\n  CD", 4.0f, any), "AB\n  CD");
    RB_EXPECT_EQ_STR(wrap("", 2.0f, any), "");
}

RB_TEST(text, a_long_word_is_broken) {
    const rb_text_long_word how = RB_TEXT_LONG_WORD_BREAK;
    RB_EXPECT_EQ_STR(wrap("A BCDEFG HI", 3.0f, how), "A\nBCD\nEFG\nHI");
    RB_EXPECT_EQ_STR(wrap("ABCDE F", 3.0f, how), "ABC\nDE\nF");
    RB_EXPECT_EQ_STR(wrap("ABCD EF", 3.0f, how), "ABC\nD\nEF"); /* "D EF" is 4 */
    /* e grave is two bytes, never parted; and a line has a character even without room. */
    RB_EXPECT_EQ_STR(wrap("A\xC3\xA8\xC3\xA8", 2.0f, how), "A\xC3\xA8\n\xC3\xA8");
    RB_EXPECT_EQ_STR(wrap("\xC3\xA8 AB", 0.0f, how), "\xC3\xA8\nA\nB");
    RB_EXPECT_EQ_STR(wrap("AB", -1.0f, how), "A\nB");
}

RB_TEST(text, a_long_word_overflows) {
    const rb_text_long_word how = RB_TEXT_LONG_WORD_OVERFLOW;
    RB_EXPECT_EQ_STR(wrap("A BCDEFG HI", 3.0f, how), "A\nBCDEFG\nHI");
    RB_EXPECT_EQ_STR(wrap("ABCDE  \nF", 3.0f, how), "ABCDE\nF");
    RB_EXPECT_EQ_STR(wrap("AB C", 0.0f, how), "AB\nC");
}

RB_TEST(text, a_long_word_is_truncated) {
    const rb_text_long_word how = RB_TEXT_LONG_WORD_TRUNCATE;
    RB_EXPECT_EQ_STR(wrap("A BCDEFGH IJ", 5.0f, how), "A\nBC...\nIJ");
    RB_EXPECT_EQ_STR(wrap("BCDEF", 5.0f, how), "BCDEF");
    RB_EXPECT_EQ_STR(wrap("BCDEF", 3.0f, how), "...");
    /* No room for the dots: the letters there is room for, if any. */
    RB_EXPECT_EQ_STR(wrap("BCDEF G", 2.0f, how), "BC\nG");
    RB_EXPECT_EQ_STR(wrap("BCDEF\nG", 0.5f, how), "\n");
}

static u32 count_of(rb_string text, char symbol) {
    u32 count = 0;
    for (usize i = 0; i < text.length; ++i) {
        count += text.data[i] == symbol;
    }
    return count;
}

static u32 longest_line(rb_string text) {
    u32 longest = 0;
    u32 line = 0;
    for (usize i = 0; i < text.length; ++i) {
        line = text.data[i] == '\n' ? 0 : line + 1;
        longest = line > longest ? line : longest;
    }
    return longest;
}

/* Every text of up to 7 letters, spaces and line ends: what must hold whatever the text. */
RB_TEST(text, wrapping_holds_for_every_short_text) {
    static const char symbols[] = {'A', ' ', '\n'};
    u32               texts = 1;
    u32               wrong = 0;
    for (u32 length = 0; length <= 7; ++length, texts *= 3) {
        for (u32 n = 0; n < texts; ++n) {
            char text[8] = {0};
            for (u32 i = 0, rest = n; i < length; ++i, rest /= 3) {
                text[i] = symbols[rest % 3];
            }
            rb_string whole = rb_string_from_cstr(text);
            for (u32 width = 1; width <= 4; ++width) {
                char      once[64] = {0};
                rb_string out = wrap(text, (f32)width, RB_TEXT_LONG_WORD_BREAK);
                RB_REQUIRE(out.length < sizeof(once));
                memcpy(once, out.data, out.length);
                wrong += longest_line(out) > width;
                wrong += count_of(out, 'A') != count_of(whole, 'A');
                wrong += count_of(out, '\n') < count_of(whole, '\n');
                /* Wrapped already: nothing more to do. */
                wrong += !rb_string_equals(wrap(once, (f32)width, RB_TEXT_LONG_WORD_BREAK),
                                           rb_string_from_cstr(once));
            }
        }
    }
    RB_EXPECT_EQ_UINT(wrong, 0);
}

RB_TEST(text, wrapping_without_a_size_a_text_or_room) {
    u8            memory[32]; /* room for the short text also beside a sanitizer's gaps */
    rb_arena      arena;
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    rb_arena_init_from_buffer(&arena, memory, sizeof(memory));
    RB_EXPECT_EQ_STR(rb_text_wrap(&arena, &style, RB_STRING_NONE, 32.0f, NULL), "");
    /* The arena is full: nothing, not a part. */
    RB_EXPECT_EQ_STR(
        rb_text_wrap(&arena, &style, RB_STRING("AB CD EF GH IJ KL MN OP QR ST UV WX"), 32.0f, NULL),
        "");
    /* What draws nothing is left as it is. */
    style.size = 0.0f;
    RB_EXPECT_EQ_STR(rb_text_wrap(&arena, &style, RB_STRING("A BC"), -1.0f, NULL), "A BC");
}

/* ============================================================================
 * Layout
 * ========================================================================== */

/* Top left at the anchor: the glyph's cell starts there, the baseline 14 below. */
RB_TEST(text, glyphs_follow_the_pen) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    collected     out = layout(&style, 10.0f, 20.0f, "AB");
    RB_REQUIRE_EQ_UINT(out.count, 2);
    EXPECT_F32_NEAR(out.dest[0].x, 10.0f);
    EXPECT_F32_NEAR(out.dest[0].y, 20.0f);
    EXPECT_F32_NEAR(out.dest[0].width, 16.0f);
    EXPECT_F32_NEAR(out.dest[0].height, 16.0f);
    EXPECT_F32_NEAR(out.dest[1].x, 26.0f);
    EXPECT_F32_NEAR(out.dest[1].y, 20.0f);
}

RB_TEST(text, sources_are_the_glyphs_atlas_rectangles) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    collected     out = layout(&style, 0.0f, 0.0f, "A\xC3\xA8");
    RB_REQUIRE_EQ_UINT(out.count, 2);
    rb_rect a = rb_font_get_glyph(test_font(), 'A').source;
    rb_rect missing = rb_font_get_glyph(test_font(), 0xE8).source;
    EXPECT_F32_NEAR(out.source[0].x, a.x);
    EXPECT_F32_NEAR(out.source[0].y, a.y);
    EXPECT_F32_NEAR(out.source[0].width, a.width);
    EXPECT_F32_NEAR(out.source[1].x, missing.x);
    EXPECT_F32_NEAR(out.source[1].y, missing.y);
}

RB_TEST(text, spaces_move_the_pen_without_a_glyph) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    collected     out = layout(&style, 0.0f, 0.0f, "A  B");
    RB_REQUIRE_EQ_UINT(out.count, 2);
    EXPECT_F32_NEAR(out.dest[1].x, 48.0f);
}

RB_TEST(text, horizontal_alignment) {
    rb_text_style center = style16(RB_TEXT_ALIGN_CENTER, RB_TEXT_ALIGN_TOP);
    rb_text_style right = style16(RB_TEXT_ALIGN_RIGHT, RB_TEXT_ALIGN_TOP);
    EXPECT_F32_NEAR(layout(&center, 100.0f, 0.0f, "AB").dest[0].x, 84.0f);
    EXPECT_F32_NEAR(layout(&right, 100.0f, 0.0f, "AB").dest[0].x, 68.0f);
}

/* Each line centered on its own width, the second one 20 below the first. */
RB_TEST(text, each_line_is_aligned_on_its_own) {
    rb_text_style style = style16(RB_TEXT_ALIGN_CENTER, RB_TEXT_ALIGN_TOP);
    collected     out = layout(&style, 100.0f, 0.0f, "AB\nC");
    RB_REQUIRE_EQ_UINT(out.count, 3);
    EXPECT_F32_NEAR(out.dest[0].x, 84.0f);
    EXPECT_F32_NEAR(out.dest[2].x, 92.0f);
    EXPECT_F32_NEAR(out.dest[2].y, 20.0f);
}

RB_TEST(text, vertical_alignment) {
    rb_text_style middle = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_MIDDLE);
    rb_text_style baseline = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_BASELINE);
    rb_text_style bottom = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_BOTTOM);
    EXPECT_F32_NEAR(layout(&middle, 0.0f, 100.0f, "A").dest[0].y, 92.0f);
    EXPECT_F32_NEAR(layout(&baseline, 0.0f, 100.0f, "A").dest[0].y, 86.0f);
    EXPECT_F32_NEAR(layout(&bottom, 0.0f, 100.0f, "A").dest[0].y, 84.0f);
}

/* Middle centers the whole block: 36 high, so it starts 18 above the anchor. */
RB_TEST(text, vertical_alignment_of_a_block) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_MIDDLE);
    collected     out = layout(&style, 0.0f, 100.0f, "A\nB");
    RB_REQUIRE_EQ_UINT(out.count, 2);
    EXPECT_F32_NEAR(out.dest[0].y, 82.0f);
    EXPECT_F32_NEAR(out.dest[1].y, 102.0f);
}

/* World units: a line half a unit high, glyphs scaled by 1/16. */
RB_TEST(text, any_space_any_size) {
    rb_text_style style = style16(RB_TEXT_ALIGN_LEFT, RB_TEXT_ALIGN_TOP);
    style.size = 0.5f;
    collected out = layout(&style, 1.0f, 2.0f, "AB");
    RB_REQUIRE_EQ_UINT(out.count, 2);
    EXPECT_F32_NEAR(out.dest[0].width, 0.5f);
    EXPECT_F32_NEAR(out.dest[1].x, 1.5f);
    EXPECT_F32_NEAR(rb_text_measure(&style, RB_STRING("AB")).x, 1.0f);
}

/* ============================================================================
 * HUD scale
 * ========================================================================== */

/* One step per 180 pixels of height: the common heights are multiples. */
RB_TEST(text, pixel_scale_is_one_per_design_height) {
    RB_EXPECT(rb_text_pixel_scale(720.0f, 180.0f) == 4.0f);
    RB_EXPECT(rb_text_pixel_scale(900.0f, 180.0f) == 5.0f);
    RB_EXPECT(rb_text_pixel_scale(1080.0f, 180.0f) == 6.0f);
    RB_EXPECT(rb_text_pixel_scale(1440.0f, 180.0f) == 8.0f);
    RB_EXPECT(rb_text_pixel_scale(2160.0f, 180.0f) == 12.0f);
    /* A game that wants larger text picks a smaller design height. */
    RB_EXPECT(rb_text_pixel_scale(1080.0f, 120.0f) == 9.0f);
}

/* In between, the step below: a font pixel never covers a fraction of a window pixel. */
RB_TEST(text, pixel_scale_is_whole) {
    RB_EXPECT(rb_text_pixel_scale(719.0f, 180.0f) == 3.0f);
    RB_EXPECT(rb_text_pixel_scale(562.0f, 180.0f) == 3.0f);
    RB_EXPECT(rb_text_pixel_scale(1079.9f, 180.0f) == 5.0f);
}

/* Small, minimized or nonsense heights still draw the font at its own size. */
RB_TEST(text, pixel_scale_is_at_least_one) {
    RB_EXPECT(rb_text_pixel_scale(359.0f, 180.0f) == 1.0f);
    RB_EXPECT(rb_text_pixel_scale(100.0f, 180.0f) == 1.0f);
    RB_EXPECT(rb_text_pixel_scale(0.0f, 180.0f) == 1.0f);
    RB_EXPECT(rb_text_pixel_scale(-720.0f, 180.0f) == 1.0f);
    RB_EXPECT(rb_text_pixel_scale(NAN, 180.0f) == 1.0f);
}
