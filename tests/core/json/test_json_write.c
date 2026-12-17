/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The JSON writer (ADR 0047): compact and pretty text, numbers that read back, whole documents. */
#include "rb_test.h"

#include <reborn/core/json.h>

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "core/json/json_internal.h"

/* A document with every kind of value, written into `writer`. */
static void test_write_sample(rb_json_writer *writer) {
    rb_json_write_object_begin(writer, NULL);
    rb_json_write_u64(writer, "version", 1);
    rb_json_write_string(writer, "name", "Ada \"A\"\n");
    rb_json_write_array_begin(writer, "list");
    rb_json_write_i64(writer, NULL, -3);
    rb_json_write_bool(writer, NULL, true);
    rb_json_write_null(writer, NULL);
    rb_json_write_object_begin(writer, NULL);
    rb_json_write_object_end(writer);
    rb_json_write_array_end(writer);
    rb_json_write_object_begin(writer, "nested");
    rb_json_write_f32(writer, "x", 0.1f);
    rb_json_write_object_end(writer);
    rb_json_write_object_end(writer);
}

RB_TEST(json_write, compact_has_no_spaces) {
    rb_json_writer *writer = rb_json_writer_create(NULL);
    RB_REQUIRE(writer != NULL);
    test_write_sample(writer);
    usize       length = 0;
    const char *text = rb_json_writer_get_text(writer, &length);
    RB_REQUIRE(text != NULL);
    RB_EXPECT_EQ_STR(text,
                     "{\"version\":1,\"name\":\"Ada \\\"A\\\"\\n\",\"list\":[-3,true,null,{}],"
                     "\"nested\":{\"x\":0.1}}");
    RB_EXPECT_EQ_UINT(length, strlen(text));
    rb_json_writer_destroy(writer);
}

RB_TEST(json_write, pretty_puts_one_value_per_line) {
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    RB_REQUIRE(writer != NULL);
    test_write_sample(writer);
    const char *text = rb_json_writer_get_text(writer, NULL);
    RB_REQUIRE(text != NULL);
    RB_EXPECT_EQ_STR(text, "{\n"
                           "  \"version\": 1,\n"
                           "  \"name\": \"Ada \\\"A\\\"\\n\",\n"
                           "  \"list\": [\n"
                           "    -3,\n"
                           "    true,\n"
                           "    null,\n"
                           "    {}\n"
                           "  ],\n"
                           "  \"nested\": {\n"
                           "    \"x\": 0.1\n"
                           "  }\n"
                           "}\n");
    rb_json_writer_destroy(writer);
}

/* What one writes, the other reads: the extremes of every number, and text with escapes. */
RB_TEST(json_write, what_is_written_reads_back_the_same) {
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    RB_REQUIRE(writer != NULL);
    rb_json_write_object_begin(writer, NULL);
    rb_json_write_u64(writer, "u64", UINT64_MAX);
    rb_json_write_i64(writer, "i64", INT64_MIN);
    rb_json_write_f64(writer, "f64", 0.1);
    rb_json_write_f32(writer, "f32", 1.0f / 3.0f);
    rb_json_write_f64(writer, "nan", (f64)NAN);
    rb_json_write_string(writer, "text", "città \\ \t \x01");
    rb_json_write_object_end(writer);
    usize       length = 0;
    const char *text = rb_json_writer_get_text(writer, &length);
    RB_REQUIRE(text != NULL);
    rb_json_doc *doc = rb_json_parse(text, length, NULL);
    RB_REQUIRE(doc != NULL);
    const rb_json_value *root = rb_json_get_root(doc);
    RB_EXPECT_EQ_UINT(rb_json_get_u64(rb_json_find(root, "u64"), 0), UINT64_MAX);
    RB_EXPECT_EQ_INT(rb_json_get_i64(rb_json_find(root, "i64"), 0), INT64_MIN);
    /* Exact, not near: the fewest digits that read back as the same number. */
    RB_EXPECT_NEAR(rb_json_get_f64(rb_json_find(root, "f64"), 0.0), 0.1, 0.0);
    RB_EXPECT_NEAR(rb_json_get_f32(rb_json_find(root, "f32"), 0.0f), 1.0f / 3.0f, 0.0);
    /* JSON has no NaN: null. */
    RB_EXPECT_EQ_INT(rb_json_get_type(rb_json_find(root, "nan")), RB_JSON_NULL);
    RB_EXPECT_EQ_STR(rb_json_get_string(rb_json_find(root, "text"), NULL), "città \\ \t \x01");
    rb_json_free(doc);
    rb_json_writer_destroy(writer);
}

/* %g alone would write 160 as "1.6e+02": a whole number is written whole while it is exact. */
RB_TEST(json_write, whole_floats_have_no_exponent) {
    rb_json_writer *writer = rb_json_writer_create(NULL);
    RB_REQUIRE(writer != NULL);
    rb_json_write_array_begin(writer, NULL);
    rb_json_write_f32(writer, NULL, 160.0f);
    rb_json_write_f64(writer, NULL, -1280.0);
    rb_json_write_f64(writer, NULL, 1e6);
    rb_json_write_f64(writer, NULL, 0.0);
    rb_json_write_f64(writer, NULL, 150.25);
    /* 2^53 and past: no longer every whole number is exact, the shortest form again. */
    rb_json_write_f64(writer, NULL, 1e20);
    rb_json_write_array_end(writer);
    RB_EXPECT_EQ_STR(rb_json_writer_get_text(writer, NULL), "[160,-1280,1000000,0,150.25,1e+20]");
    rb_json_writer_destroy(writer);
}

RB_TEST(json_write, a_document_not_whole_is_refused) {
    rb_json_writer *writer = rb_json_writer_create(NULL);
    RB_REQUIRE(writer != NULL);
    RB_EXPECT(rb_json_writer_get_text(writer, NULL) == NULL);
    rb_json_write_array_begin(writer, NULL);
    usize length = 7;
    RB_EXPECT(rb_json_writer_get_text(writer, &length) == NULL);
    RB_EXPECT_EQ_UINT(length, 0);
    rb_json_write_array_end(writer);
    RB_EXPECT_EQ_STR(rb_json_writer_get_text(writer, NULL), "[]");
    rb_json_writer_destroy(writer);
}

RB_TEST(json_write, text_past_the_capacity_is_refused) {
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.capacity = 8});
    RB_REQUIRE(writer != NULL);
    rb_json_write_string(writer, NULL, "eight b"); /* 9 bytes with its quotes */
    RB_EXPECT(rb_json_writer_get_text(writer, NULL) == NULL);
    rb_json_writer_destroy(writer);

    writer = rb_json_writer_create(&(rb_json_writer_desc){.capacity = 8});
    RB_REQUIRE(writer != NULL);
    rb_json_write_string(writer, NULL, "seven ");
    RB_EXPECT_EQ_STR(rb_json_writer_get_text(writer, NULL), "\"seven \"");
    rb_json_writer_destroy(writer);
}

RB_TEST(json_write, an_embedded_writer_uses_the_callers_buffer) {
    char           buffer[16];
    rb_json_writer writer;
    rb_json_writer_init(&writer, buffer, sizeof(buffer), false);
    rb_json_write_u64(&writer, NULL, 42);
    RB_EXPECT(rb_json_writer_get_text(&writer, NULL) == buffer);
    RB_EXPECT_EQ_STR(buffer, "42");
}

RB_TEST(json_write, a_writer_is_one_block_under_its_tag) {
    rb_memory_stats before = rb_memory_get_stats(RB_MEMORY_TAG_JSON);
    rb_json_writer *writer = rb_json_writer_create(NULL);
    RB_REQUIRE(writer != NULL);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_JSON).live_blocks, before.live_blocks + 1);
    rb_json_writer_destroy(writer);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_JSON).live_bytes, before.live_bytes);
}
