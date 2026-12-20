/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The JSON reader: values, defaults, strictness and where an error is. */
#include "rb_test.h"

#include <reborn/core/json.h>

#include <stdint.h>
#include <string.h>

#include "failing_allocator.h"

/* A literal is followed by its '\0', as rb_json_parse asks. */
static rb_json_doc *test_parse(const char *text) {
    return rb_json_parse(rb_string_from_cstr(text), NULL);
}

/* ============================================================================
 * Values
 * ========================================================================== */

RB_TEST(json_read, a_save_reads_with_defaults_for_what_is_missing) {
    rb_json_doc *doc =
        test_parse("{\"version\": 1, \"best\": 87, \"name\": \"Ada\", \"sound\": false}");
    RB_REQUIRE(doc != NULL);
    const rb_json_value *root = rb_json_get_root(doc);
    RB_EXPECT_EQ_INT(rb_json_get_type(root), RB_JSON_OBJECT);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(root, RB_STRING("version")), 0), 1);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(root, RB_STRING("best")), 0), 87);
    RB_EXPECT_EQ_STR(rb_json_get_string(rb_json_find(root, RB_STRING("name")), RB_STRING("")),
                     "Ada");
    RB_EXPECT(!rb_json_get_bool(rb_json_find(root, RB_STRING("sound")), true));
    /* A key from a later version: its default. A value of another type: the default too. */
    RB_EXPECT(rb_json_find(root, RB_STRING("coins")) == NULL);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(root, RB_STRING("coins")), 5), 5);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(root, RB_STRING("name")), 5), 5);
    RB_EXPECT_EQ_STR(rb_json_get_string(rb_json_find(root, RB_STRING("best")), RB_STRING("none")),
                     "none");
    rb_json_free(doc);
    /* A NULL document reads as nothing: the caller's defaults. */
    RB_EXPECT(rb_json_get_root(NULL) == NULL);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(rb_json_get_root(NULL), RB_STRING("best")), 9),
                      9);
}

RB_TEST(json_read, containers_are_walked_in_order) {
    rb_json_doc *doc = test_parse("{\"a\": [1, \"two\", null, true, {}, []], \"b\": {\"c\": 3}}");
    RB_REQUIRE(doc != NULL);
    const rb_json_value *root = rb_json_get_root(doc);
    RB_EXPECT_EQ_UINT(rb_json_get_count(root), 2);
    const rb_json_value *a = rb_json_first(root);
    RB_EXPECT_EQ_STR(rb_json_get_key(a), "a");
    RB_EXPECT_EQ_UINT(rb_json_get_count(a), 6);
    const rb_json_type expected[] = {RB_JSON_NUMBER, RB_JSON_STRING, RB_JSON_NULL,
                                     RB_JSON_BOOL,   RB_JSON_OBJECT, RB_JSON_ARRAY};
    u32                index = 0;
    for (const rb_json_value *item = rb_json_first(a); item != NULL; item = rb_json_next(item)) {
        RB_REQUIRE(index < RB_ARRAY_COUNT(expected));
        RB_EXPECT_EQ_INT(rb_json_get_type(item), expected[index]);
        RB_EXPECT(rb_json_get_key(item).data == NULL);
        ++index;
    }
    RB_EXPECT_EQ_UINT(index, 6);
    const rb_json_value *b = rb_json_next(a);
    RB_EXPECT_EQ_STR(rb_json_get_key(b), "b");
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(b, RB_STRING("c")), 0), 3);
    RB_EXPECT(rb_json_next(b) == NULL);
    /* Not containers: nothing inside. */
    RB_EXPECT(rb_json_first(rb_json_first(a)) == NULL);
    RB_EXPECT(rb_json_find(a, RB_STRING("c")) == NULL);
    rb_json_free(doc);
}

RB_TEST(json_read, a_repeated_key_gives_its_first_value) {
    rb_json_doc *doc = test_parse("{\"k\": 1, \"k\": 2}");
    RB_REQUIRE(doc != NULL);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(rb_json_get_root(doc), RB_STRING("k")), 0), 1);
    rb_json_free(doc);
}

RB_TEST(json_read, any_value_may_be_the_top_one) {
    rb_json_doc *doc = test_parse("  \"alone\"\n");
    RB_REQUIRE(doc != NULL);
    RB_EXPECT_EQ_STR(rb_json_get_string(rb_json_get_root(doc), RB_STRING_NONE), "alone");
    rb_json_free(doc);
}

/* ============================================================================
 * Numbers
 * ========================================================================== */

RB_TEST(json_read, whole_numbers_are_exact_to_64_bits) {
    rb_json_doc *doc = test_parse(
        "[18446744073709551615, -9223372036854775808, 9007199254740993, -0, 4294967296]");
    RB_REQUIRE(doc != NULL);
    const rb_json_value *max = rb_json_first(rb_json_get_root(doc));
    const rb_json_value *min = rb_json_next(max);
    /* 2^53 + 1: a double would round it to 2^53. */
    const rb_json_value *odd = rb_json_next(min);
    const rb_json_value *zero = rb_json_next(odd);
    const rb_json_value *big = rb_json_next(zero);
    RB_EXPECT_EQ_UINT(rb_json_get_u64(max, 0), UINT64_MAX);
    RB_EXPECT_EQ_INT(rb_json_get_i64(max, 7), 7);
    RB_EXPECT_EQ_INT(rb_json_get_i64(min, 0), INT64_MIN);
    RB_EXPECT_EQ_UINT(rb_json_get_u64(min, 7), 7);
    RB_EXPECT_EQ_UINT(rb_json_get_u64(odd, 0), 9007199254740993ull);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(zero, 7), 0);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(big, 7), 7);
    RB_EXPECT_EQ_UINT(rb_json_get_u64(big, 0), 4294967296ull);
    rb_json_free(doc);
}

RB_TEST(json_read, a_fraction_or_an_exponent_is_not_a_whole_number) {
    rb_json_doc *doc = test_parse("[3.0, 3e0, -2.5E-1, 1e400, 18446744073709551616]");
    RB_REQUIRE(doc != NULL);
    const rb_json_value *fraction = rb_json_first(rb_json_get_root(doc));
    const rb_json_value *exponent = rb_json_next(fraction);
    const rb_json_value *small = rb_json_next(exponent);
    const rb_json_value *huge = rb_json_next(small);
    const rb_json_value *past = rb_json_next(huge);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(fraction, 9), 9);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(exponent, 9), 9);
    RB_EXPECT_NEAR(rb_json_get_f64(fraction, 0.0), 3.0, 0.0);
    RB_EXPECT_NEAR(rb_json_get_f64(small, 0.0), -0.25, 0.0);
    RB_EXPECT_NEAR(rb_json_get_f32(small, 0.0f), -0.25, 0.0);
    /* Past what a double holds: no finite value, the default. */
    RB_EXPECT_NEAR(rb_json_get_f64(huge, 1.0), 1.0, 0.0);
    RB_EXPECT_NEAR(rb_json_get_f32(huge, 1.0f), 1.0, 0.0);
    /* Past 64 bits: still a number, no longer a whole one. */
    RB_EXPECT_EQ_UINT(rb_json_get_u64(past, 9), 9);
    RB_EXPECT(rb_json_get_f64(past, 0.0) > 1.8e19);
    rb_json_free(doc);
}

/* ============================================================================
 * Strings
 * ========================================================================== */

RB_TEST(json_read, escapes_and_utf8_become_the_bytes_they_mean) {
    rb_json_doc *doc = test_parse("[\"a\\\"b\\\\c\\/d\\n\\t\", \"citt\\u00e0\", \"città\", "
                                  "\"\\ud83d\\ude00\", \"\xEF\xBF\xBD\"]");
    RB_REQUIRE(doc != NULL);
    const rb_json_value *escapes = rb_json_first(rb_json_get_root(doc));
    const rb_json_value *escaped = rb_json_next(escapes);
    const rb_json_value *raw = rb_json_next(escaped);
    const rb_json_value *pair = rb_json_next(raw);
    const rb_json_value *replacement = rb_json_next(pair);
    RB_EXPECT_EQ_STR(rb_json_get_string(escapes, RB_STRING_NONE), "a\"b\\c/d\n\t");
    RB_EXPECT_EQ_STR(rb_json_get_string(escaped, RB_STRING_NONE), "citt\xC3\xA0");
    RB_EXPECT_EQ_STR(rb_json_get_string(raw, RB_STRING_NONE), "citt\xC3\xA0");
    RB_EXPECT_EQ_UINT(rb_json_get_count(raw), 6);
    /* U+1F600, written in UTF-16 as two halves, becomes its four UTF-8 bytes. */
    RB_EXPECT_EQ_STR(rb_json_get_string(pair, RB_STRING_NONE), "\xF0\x9F\x98\x80");
    /* U+FFFD written as such is a character, not a decoding error. */
    RB_EXPECT_EQ_STR(rb_json_get_string(replacement, RB_STRING_NONE), "\xEF\xBF\xBD");
    rb_json_free(doc);
}

RB_TEST(json_read, a_byte_order_mark_is_skipped) {
    rb_json_doc *doc = test_parse("\xEF\xBB\xBF{\"a\": 1}");
    RB_REQUIRE(doc != NULL);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(rb_json_get_root(doc), RB_STRING("a")), 0), 1);
    rb_json_free(doc);
}

/* ============================================================================
 * Errors
 * ========================================================================== */

typedef struct test_bad_json {
    const char *text;
    u32         line;
    u32         column;
    const char *message; /* a part of it */
} test_bad_json;

/* Each mistake a person writing JSON by hand makes, and where the reader points. */
RB_TEST(json_read, errors_say_where_and_what_was_expected) {
    static const test_bad_json bad[] = {
        {"", 1, 1, "expected a value"},
        {"{\"a\": 1,}", 1, 9, "expected a key"},
        {"[1, 2,]", 1, 7, "expected a value"},
        {"{\"a\" 1}", 1, 6, "expected ':'"},
        {"{\"a\": 1 \"b\": 2}", 1, 9, "expected ',' or '}'"},
        {"[1 2]", 1, 4, "expected ',' or ']'"},
        {"// a comment\n{}", 1, 1, "expected a value"},
        {"{'a': 1}", 1, 2, "expected a key"},
        {"01", 1, 2, "only whitespace"},
        {"1.", 1, 3, "decimal point"},
        {"1e", 1, 3, "exponent"},
        {"-", 1, 2, "a digit"},
        {"tru", 1, 1, "expected a value"},
        {"{} x", 1, 4, "only whitespace"},
        {"\"open", 1, 6, "not closed"},
        {"\"a\nb\"", 1, 3, "control character"},
        {"\"\\x\"", 1, 3, "unknown escape"},
        {"\"\\u12g4\"", 1, 6, "four hex digits"},
        {"\"\\ude00\"", 1, 8, "second half"},
        {"\"\\ud83d x\"", 1, 8, "needs its second half"},
        {"\"\xC3\x28\"", 1, 2, "UTF-8"},
        {"\"\xED\xA0\x80\"", 1, 2, "UTF-8"},
        /* Columns count characters: "è" is one, though two bytes. */
        {"[\"\xC3\xA8\", x]", 1, 7, "expected a value"},
        /* A byte order mark takes no column. */
        {"\xEF\xBB\xBF[1,]", 1, 4, "expected a value"},
        {"{\n  \"a\": 1,\n  \"b\" 2\n}", 3, 7, "expected ':'"},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(bad); ++i) {
        rb_json_error      error;
        rb_json_parse_desc desc = {.error = &error};
        rb_json_doc       *doc = rb_json_parse(rb_string_from_cstr(bad[i].text), &desc);
        if (!rb_test_check(doc == NULL, bad[i].text, __FILE__, __LINE__)) {
            rb_json_free(doc);
            continue;
        }
        RB_EXPECT_EQ_UINT(error.line, bad[i].line);
        RB_EXPECT_EQ_UINT(error.column, bad[i].column);
        rb_test_check(strstr(error.message, bad[i].message) != NULL, error.message, __FILE__,
                      __LINE__);
    }
}

/* Cut out of a longer text: what follows its length, digits above all, is not part of it. */
/* 0x7F (DEL) is the last of ASCII, and no control character for JSON. */
RB_TEST(json_read, every_ascii_byte_allowed_as_it_is_is_kept) {
    char  text[128] = "\"";
    usize length = 1;
    for (char c = 0x20; length < sizeof(text) - 1; ++c) {
        if (c != '"' && c != '\\') {
            text[length++] = c;
        }
        if (c == 0x7F) {
            break;
        }
    }
    text[length++] = '"';
    rb_json_doc *doc = rb_json_parse((rb_string){text, length}, NULL);
    RB_REQUIRE(doc != NULL);
    RB_EXPECT_EQ_STR(rb_json_get_string(rb_json_get_root(doc), RB_STRING_NONE),
                     ((rb_string){text + 1, length - 2}));
    rb_json_free(doc);
}

/* A byte like the others in a text that knows its length, in a key too. */
RB_TEST(json_read, an_escaped_zero_is_part_of_the_string) {
    rb_json_doc *doc = rb_json_parse(RB_STRING("{\"k\\u0000\": \"a\\u0000b\"}"), NULL);
    RB_REQUIRE(doc != NULL);
    const rb_json_value *value = rb_json_find(rb_json_get_root(doc), RB_STRING("k\0"));
    RB_EXPECT_EQ_STR(rb_json_get_string(value, RB_STRING_NONE), RB_STRING("a\0b"));
    rb_json_free(doc);
}

RB_TEST(json_read, a_text_needs_no_zero_at_its_end) {
    static const struct {
        const char *text;
        usize       length;
        f64         value;
    } cut[] = {
        {"1234", 2, 12.0}, {"-1.50", 4, -1.5}, {"2e10", 3, 2e1}, {"0.1250", 3, 0.1}, {"75", 1, 7.0},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cut); ++i) {
        rb_json_doc *doc = rb_json_parse((rb_string){cut[i].text, cut[i].length}, NULL);
        RB_REQUIRE(doc != NULL);
        RB_EXPECT_NEAR(rb_json_get_f64(rb_json_get_root(doc), 0.0), cut[i].value, 0.0);
        rb_json_free(doc);
    }
    RB_EXPECT(rb_json_parse(rb_string_slice(RB_STRING("[1]"), 0, 2), NULL) == NULL);
    RB_EXPECT(rb_json_parse(rb_string_slice(RB_STRING("1e5"), 0, 2), NULL) == NULL);
    RB_EXPECT(rb_json_parse(rb_string_slice(RB_STRING("true"), 0, 3), NULL) == NULL);
    RB_EXPECT(rb_json_parse(RB_STRING(""), NULL) == NULL);
}

/* As many digits as one likes is valid JSON: the number is the nearest one. */
RB_TEST(json_read, a_number_of_any_length_ends_the_text) {
    char text[2000];
    memset(text, '3', sizeof(text));
    memcpy(text, "0.", 2);
    rb_json_doc *doc = rb_json_parse((rb_string){text, sizeof(text)}, NULL);
    RB_REQUIRE(doc != NULL);
    RB_EXPECT_NEAR(rb_json_get_f64(rb_json_get_root(doc), 0.0), 1.0 / 3.0, 0.0);
    rb_json_free(doc);
}

RB_TEST(json_read, nesting_stops_at_the_limit) {
    char text[2 * (RB_JSON_DEPTH_MAX + 1)];
    for (u32 deep = RB_JSON_DEPTH_MAX; deep <= RB_JSON_DEPTH_MAX + 1; ++deep) {
        memset(text, '[', deep);
        memset(text + deep, ']', deep);
        rb_json_doc *doc = rb_json_parse((rb_string){text, 2 * deep}, NULL);
        RB_EXPECT((doc != NULL) == (deep == RB_JSON_DEPTH_MAX));
        rb_json_free(doc);
    }
}

/* ============================================================================
 * Memory
 * ========================================================================== */

RB_TEST(json_read, a_document_is_one_block_under_its_tag) {
    rb_memory_stats before = rb_memory_get_stats(RB_MEMORY_TAG_JSON);
    rb_json_doc    *doc = test_parse("{\"a\": [1, 2, 3], \"b\": \"text\"}");
    RB_REQUIRE(doc != NULL);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_JSON).live_blocks, before.live_blocks + 1);
    rb_json_free(doc);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_JSON).live_bytes, before.live_bytes);
}

RB_TEST(json_read, out_of_memory_fails_and_leaks_nothing) {
    rb_failing_allocator failing;
    rb_failing_allocator_init(&failing, rb_heap_allocator(), 1);
    rb_json_error      error;
    rb_json_parse_desc desc = {.allocator = rb_failing_allocator_get(&failing), .error = &error};
    RB_EXPECT(rb_json_parse(RB_STRING("[1]"), &desc) == NULL);
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
    /* The text was fine: no place to point at. */
    RB_EXPECT_EQ_UINT(error.line, 0);
}
