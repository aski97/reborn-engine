/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The comparison behind the replay tests: that it sees what changed, and says it. */
#include "rb_test.h"

#include <stdio.h>

#include <reborn/core/file.h>
#include <reborn/image/image.h>

#include "replay_compare.h"

/* ============================================================================
 * Replies and saves
 * ========================================================================== */

static rb_replay_report compare_replies(const char *expected, const char *actual) {
    rb_replay_report report = {0};
    rb_replay_compare_replies("replies", rb_string_from_cstr(expected), rb_string_from_cstr(actual),
                              &report);
    return report;
}

RB_TEST(replay_compare, the_same_replies_have_no_difference) {
    rb_replay_report report = compare_replies("{\"a\":1}\n{\"a\":2}\n", "{\"a\":1}\r\n{\"a\":2}");
    RB_EXPECT_EQ_UINT(report.differences, 0);
    RB_EXPECT_EQ_STR(report.text, "");
}

RB_TEST(replay_compare, a_changed_field_is_named_with_its_line_and_command) {
    rb_replay_report report = compare_replies("{\"line\":\"step\"}\n{\"line\":\"g.state\","
                                              "\"result\":{\"ball\":{\"x\":1.5},\"on\":true}}\n",
                                              "{\"line\":\"step\"}\n{\"line\":\"g.state\","
                                              "\"result\":{\"ball\":{\"x\":1.25},\"on\":true}}\n");
    RB_EXPECT_EQ_UINT(report.differences, 1);
    RB_EXPECT_EQ_STR(report.text, "replies:2 \"g.state\": result.ball.x: expected 1.5, got 1.25\n");
}

/* The last bit of an f32 is enough: a replay gives the same numbers, not near ones. */
RB_TEST(replay_compare, numbers_are_exact) {
    RB_EXPECT_EQ_UINT(compare_replies("{\"x\":0.1}", "{\"x\":0.100000009}").differences, 1);
    /* Seeds are 64 bits: an f64 rounds these two to the same number. */
    RB_EXPECT_EQ_STR(
        compare_replies("{\"seed\":18446744073709551615}", "{\"seed\":18446744073709551614}").text,
        "replies:1 \"?\": seed: expected 18446744073709551615, got 18446744073709551614\n");
    RB_EXPECT_EQ_UINT(
        compare_replies("{\"n\":-9007199254740993}", "{\"n\":-9007199254740992}").differences, 1);
}

/* A message whose two numbers read the same would not help. */
RB_TEST(replay_compare, a_tiny_difference_shows_in_the_message) {
    RB_EXPECT_EQ_STR(compare_replies("{\"x\":0.5}", "{\"x\":0.50000000000000011}").text,
                     "replies:1 \"?\": x: expected 0.5, got 0.50000000000000011\n");
}

RB_TEST(replay_compare, missing_and_new_fields_and_other_types_differ) {
    RB_EXPECT_EQ_STR(compare_replies("{\"a\":1}", "{\"b\":1}").text,
                     "replies:1 \"?\": a: expected 1, got nothing\n"
                     "replies:1 \"?\": b: expected nothing, got 1\n");
    RB_EXPECT_EQ_STR(compare_replies("{\"a\":null}", "{\"a\":\"1\"}").text,
                     "replies:1 \"?\": a: expected null, got \"1\"\n");
    RB_EXPECT_EQ_UINT(compare_replies("{\"a\":null}", "{}").differences, 1);
    RB_EXPECT_EQ_UINT(compare_replies("{\"a\":false}", "{\"a\":true}").differences, 1);
}

RB_TEST(replay_compare, array_items_are_compared_in_order) {
    RB_EXPECT_EQ_STR(compare_replies("{\"a\":[1,2]}", "{\"a\":[1,3,4]}").text,
                     "replies:1 \"?\": a[1]: expected 2, got 3\n"
                     "replies:1 \"?\": a[2]: expected nothing, got 4\n");
}

RB_TEST(replay_compare, another_number_of_replies_differs) {
    RB_EXPECT_EQ_STR(compare_replies("{\"a\":1}\n{\"a\":2}\n", "{\"a\":1}\n").text,
                     "replies: expected 2 replies, got 1\n");
    RB_EXPECT_EQ_STR(compare_replies("{\"a\":1}\n", "{\"a\":1}\n{\"a\":2}\n").text,
                     "replies: expected 1 replies, got 2\n");
}

RB_TEST(replay_compare, only_the_size_of_a_captured_image_is_not_compared) {
    RB_EXPECT_EQ_UINT(
        compare_replies("{\"line\":\"screen.capture a.png\",\"result\":{\"bytes\":10}}",
                        "{\"line\":\"screen.capture a.png\",\"result\":{\"bytes\":11}}")
            .differences,
        0);
    RB_EXPECT_EQ_UINT(
        compare_replies("{\"line\":\"audio.capture a.wav\",\"result\":{\"bytes\":10}}",
                        "{\"line\":\"audio.capture a.wav\",\"result\":{\"bytes\":11}}")
            .differences,
        1);
}

RB_TEST(replay_compare, what_is_not_json_differs) {
    RB_EXPECT_EQ_STR(compare_replies("{\"line\":\"step\"}", "oops").text,
                     "replies:1 \"step\": the result is not JSON\n");
}

RB_TEST(replay_compare, a_save_is_one_document) {
    rb_replay_report report = {0};
    rb_replay_compare_json("save.json", RB_STRING("{\n  \"best\": 3\n}\n"),
                           RB_STRING("{\n  \"best\": 3\n}\n"), &report);
    RB_EXPECT_EQ_UINT(report.differences, 0);
    rb_replay_compare_json("save.json", RB_STRING("{\n  \"best\": 3\n}\n"),
                           RB_STRING("{\n  \"best\": 4\n}\n"), &report);
    RB_EXPECT_EQ_STR(report.text, "save.json: best: expected 3, got 4\n");
}

/* Everything after an early change differs: the first lines are what helps. */
RB_TEST(replay_compare, a_flood_of_differences_is_counted_not_written) {
    rb_replay_report report = {0};
    for (u32 i = 0; i < 1000; ++i) {
        rb_replay_compare_json("save.json", RB_STRING("{\"a\":1}"), RB_STRING("{\"a\":2}"),
                               &report);
    }
    RB_EXPECT_EQ_UINT(report.differences, 1000);
    u32 lines = 0;
    for (const char *c = report.text; *c != '\0'; ++c) {
        lines += *c == '\n' ? 1u : 0u;
    }
    RB_EXPECT_EQ_UINT(lines, RB_REPLAY_REPORTED_MAX);
}

/* ============================================================================
 * Images
 * ========================================================================== */

#define GRAY 100

/* An image 4 pixels high, its pixels `first` to `last` of another gray, as a PNG file's bytes. */
static rb_file_data gray_png(const char *path, u32 width, u32 first, u32 last, u8 gray) {
    u8 pixels[8 * 4 * 4];
    for (u32 i = 0; i < 8 * 4; ++i) {
        u8 value = i >= first && i <= last ? gray : GRAY;
        pixels[i * 4] = pixels[i * 4 + 1] = pixels[i * 4 + 2] = value;
        pixels[i * 4 + 3] = 255;
    }
    rb_image     image = {.width = width, .height = 4, .pixels = pixels};
    rb_file_data file = {0};
    if (rb_image_write_png(&image, rb_string_from_cstr(path), rb_heap_allocator(), NULL)) {
        rb_file_read(rb_string_from_cstr(path), NULL, &file);
    }
    remove(path);
    return file;
}

/* Each test writes its own file: they run in parallel from the same folder. */
static rb_replay_report compare_images(const char *path, u32 width, u8 gray) {
    rb_file_data     expected = gray_png(path, 8, 0, 0, GRAY);
    rb_file_data     actual = gray_png(path, width, 13, 18, gray);
    rb_replay_report report = {0};
    rb_replay_compare_images("shot.png", expected.bytes, expected.size, actual.bytes, actual.size,
                             &report);
    rb_file_data_free(&expected);
    rb_file_data_free(&actual);
    return report;
}

RB_TEST(replay_compare, an_invisible_change_of_color_is_accepted) {
    RB_EXPECT_EQ_UINT(
        compare_images("test_replay_near.png", 8, GRAY + RB_REPLAY_COLOR_TOLERANCE).differences, 0);
    RB_EXPECT_EQ_UINT(
        compare_images("test_replay_near.png", 8, GRAY - RB_REPLAY_COLOR_TOLERANCE).differences, 0);
}

/* Pixels 13 to 18 of 8 a row: from (5, 1) to the row's end, then up to (2, 2). */
RB_TEST(replay_compare, pixels_of_another_color_are_counted_and_boxed) {
    rb_replay_report report =
        compare_images("test_replay_far.png", 8, GRAY + RB_REPLAY_COLOR_TOLERANCE + 1);
    RB_EXPECT_EQ_STR(report.text, "shot.png: 6 pixels differ, from (0, 1) to (7, 2); the first: "
                                  "expected #646464, got #676767\n");
}

RB_TEST(replay_compare, another_size_differs) {
    RB_EXPECT_EQ_STR(compare_images("test_replay_size.png", 4, GRAY).text,
                     "shot.png: expected 8x4 pixels, got 4x4\n");
}

RB_TEST(replay_compare, what_is_not_a_png_differs) {
    rb_file_data     expected = gray_png("test_replay_png.png", 8, 0, 0, GRAY);
    rb_replay_report report = {0};
    rb_replay_compare_images("shot.png", expected.bytes, expected.size, (const u8 *)"oops", 4,
                             &report);
    rb_file_data_free(&expected);
    RB_EXPECT_EQ_STR(report.text, "shot.png: the result is not a PNG we read\n");
}
