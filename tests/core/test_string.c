/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */
#include "rb_test.h"

#include <reborn/core/memory.h>
#include <reborn/core/string.h>

#include <stdio.h>
#include <string.h>

/* ============================================================================
 * Views
 * ========================================================================== */

/* Static storage: the macro must be usable where C wants a constant. */
static const rb_string WORDS[] = {[1] = RB_STRING("one"), [2] = RB_STRING("")};

RB_TEST(string, a_literal_knows_its_length) {
    RB_EXPECT_EQ_UINT(RB_STRING("PLAY").length, 4);
    /* In bytes: an accented letter is two. */
    RB_EXPECT_EQ_UINT(RB_STRING("citt\xC3\xA0").length, 6);
    /* A zero inside is a byte like the others. */
    RB_EXPECT_EQ_UINT(RB_STRING("a\0b").length, 3);
    RB_EXPECT_EQ_UINT(WORDS[1].length, 3);
}

RB_TEST(string, none_and_empty_are_equal_but_tell_apart) {
    RB_EXPECT(RB_STRING_NONE.data == NULL);
    RB_EXPECT(WORDS[0].data == NULL);
    RB_EXPECT(WORDS[2].data != NULL);
    RB_EXPECT(rb_string_equals(RB_STRING_NONE, RB_STRING("")));
    RB_EXPECT(rb_string_equals(RB_STRING_NONE, RB_STRING_NONE));
    RB_EXPECT(rb_string_equals_ignore_case(RB_STRING_NONE, RB_STRING("")));
}

RB_TEST(string, from_a_c_string) {
    rb_string word = rb_string_from_cstr("word");
    RB_EXPECT_EQ_UINT(word.length, 4);
    RB_EXPECT(rb_string_equals(word, RB_STRING("word")));
    RB_EXPECT(rb_string_from_cstr("").data != NULL);
    RB_EXPECT(rb_string_from_cstr(NULL).data == NULL);
}

RB_TEST(string, a_slice_is_the_same_text) {
    rb_string path = RB_STRING("sounds/click.wav");
    rb_string name = rb_string_slice(path, 7, 5);
    RB_EXPECT(rb_string_equals(name, RB_STRING("click")));
    RB_EXPECT(name.data == path.data + 7);
    /* From the end there is nothing left, which is still a text. */
    RB_EXPECT_EQ_UINT(rb_string_slice(path, path.length, 0).length, 0);
    RB_EXPECT(rb_string_slice(path, path.length, 0).data != NULL);
    RB_EXPECT(rb_string_slice(RB_STRING_NONE, 0, 0).data == NULL);
}

/* ============================================================================
 * Comparing
 * ========================================================================== */

RB_TEST(string, equal_means_every_byte) {
    RB_EXPECT(rb_string_equals(RB_STRING("ab"), RB_STRING("ab")));
    RB_EXPECT(!rb_string_equals(RB_STRING("ab"), RB_STRING("aB")));
    RB_EXPECT(!rb_string_equals(RB_STRING("ab"), RB_STRING("abc")));
    RB_EXPECT(!rb_string_equals(RB_STRING("a\0b"), RB_STRING("a\0c")));
}

RB_TEST(string, ignoring_case_concerns_a_to_z_only) {
    RB_EXPECT(rb_string_equals_ignore_case(RB_STRING("Orbit.EXE"), RB_STRING("oRBIT.exe")));
    RB_EXPECT(!rb_string_equals_ignore_case(RB_STRING("ab"), RB_STRING("abc")));
    /* The neighbours of the two ranges, 32 apart as the letters are. */
    RB_EXPECT(!rb_string_equals_ignore_case(RB_STRING("@"), RB_STRING("`")));
    RB_EXPECT(!rb_string_equals_ignore_case(RB_STRING("["), RB_STRING("{")));
    /* U+00C0 and U+00E0: an accented letter keeps its case. */
    RB_EXPECT(!rb_string_equals_ignore_case(RB_STRING("\xC3\x80"), RB_STRING("\xC3\xA0")));
}

/* ============================================================================
 * Numbers
 * ========================================================================== */

RB_TEST(string, parses_whole_numbers) {
    u64 out = 0;
    RB_EXPECT(rb_string_parse_u64(RB_STRING("0"), UINT64_MAX, &out));
    RB_EXPECT_EQ_UINT(out, 0);
    RB_EXPECT(rb_string_parse_u64(RB_STRING("007"), UINT64_MAX, &out));
    RB_EXPECT_EQ_UINT(out, 7);
    RB_EXPECT(rb_string_parse_u64(RB_STRING("18446744073709551615"), UINT64_MAX, &out));
    RB_EXPECT_EQ_UINT(out, UINT64_MAX);
    /* The text ends where its length says, not at the next character that is no digit. */
    RB_EXPECT(rb_string_parse_u64(rb_string_slice(RB_STRING("12345"), 1, 2), UINT64_MAX, &out));
    RB_EXPECT_EQ_UINT(out, 23);
}

RB_TEST(string, parse_refuses_what_is_not_a_whole_number) {
    static const rb_string bad[] = {
        {0},
        RB_STRING(""),
        RB_STRING(" 1"),
        RB_STRING("1 "),
        RB_STRING("+1"),
        RB_STRING("-1"),
        RB_STRING("0x10"),
        RB_STRING("1.0"),
        RB_STRING("12a"),
        RB_STRING("1\0"),
        RB_STRING("18446744073709551616"),  /* 2^64 */
        RB_STRING("184467440737095516150"), /* 10 times the largest */
    };
    for (usize i = 0; i < RB_ARRAY_COUNT(bad); ++i) {
        u64 out = 42;
        RB_EXPECT(!rb_string_parse_u64(bad[i], UINT64_MAX, &out));
        RB_EXPECT_EQ_UINT(out, 42);
    }
}

RB_TEST(string, parse_stops_at_the_maximum) {
    u64 out = 0;
    RB_EXPECT(rb_string_parse_u64(RB_STRING("65535"), UINT16_MAX, &out));
    RB_EXPECT_EQ_UINT(out, 65535);
    RB_EXPECT(!rb_string_parse_u64(RB_STRING("65536"), UINT16_MAX, &out));
    /* A maximum below 9: a digit above it must not wrap the check. */
    RB_EXPECT(rb_string_parse_u64(RB_STRING("3"), 3, &out));
    RB_EXPECT(!rb_string_parse_u64(RB_STRING("4"), 3, &out));
    RB_EXPECT(!rb_string_parse_u64(RB_STRING("10"), 3, &out));
    RB_EXPECT(!rb_string_parse_u64(RB_STRING("1"), 0, &out));
}

/* ============================================================================
 * Composing
 * ========================================================================== */

RB_TEST(string, format_takes_the_bytes_it_needs) {
    static u8 memory[1024];
    rb_arena  arena;
    rb_arena_init_from_buffer(&arena, memory, sizeof(memory));
    rb_string score = rb_string_format(&arena, "SCORE %u", 120u);
    rb_string lives = rb_string_format(&arena, "%d lives", 3);
    RB_EXPECT_EQ_STR(score, "SCORE 120");
    RB_EXPECT_EQ_STR(lives, "3 lives");
    RB_EXPECT_EQ_UINT(score.length, 9);
    RB_EXPECT(rb_string_format(&arena, "%s", "").data != NULL);
    rb_arena_deinit(&arena);
}

/* Around the size of the local buffer, where the second formatting takes over. */
RB_TEST(string, format_has_no_longest_text) {
    static u8   memory[8192];
    static char source[1001];
    memset(source, 'x', sizeof(source) - 1);
    rb_arena arena;
    rb_arena_init_from_buffer(&arena, memory, sizeof(memory));
    static const int lengths[] = {255, 256, 257, 1000};
    for (usize i = 0; i < RB_ARRAY_COUNT(lengths); ++i) {
        rb_string text = rb_string_format(&arena, "%.*s", lengths[i], source);
        RB_EXPECT_EQ_UINT(text.length, (usize)lengths[i]);
        RB_EXPECT(rb_string_equals(text, (rb_string){source, (usize)lengths[i]}));
    }
    rb_arena_deinit(&arena);
}

RB_TEST(string, format_in_a_full_arena_is_empty) {
    static u8 memory[8];
    rb_arena  arena;
    rb_arena_init_from_buffer(&arena, memory, sizeof(memory));
    rb_string text = rb_string_format(&arena, "%s", "longer than eight bytes");
    RB_EXPECT_EQ_UINT(text.length, 0);
    RB_EXPECT(text.data != NULL);
    rb_arena_deinit(&arena);
}

/* A view prints its own bytes, with no zero after them. */
RB_TEST(string, prints_inside_a_format) {
    char      out[32];
    rb_string word = rb_string_slice(RB_STRING("one two three"), 4, 3);
    snprintf(out, sizeof(out), "<" RB_STRING_FMT ">", RB_STRING_ARG(word));
    RB_EXPECT_EQ_STR(out, "<two>");
    snprintf(out, sizeof(out), "<" RB_STRING_FMT ">", RB_STRING_ARG(RB_STRING_NONE));
    RB_EXPECT_EQ_STR(out, "<>");
}
