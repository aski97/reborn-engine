/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * JSON files. Each test moves the saves root under the current
 * directory first, as --save-dir does: the user's own folder is never touched.
 */
#include "rb_test.h"

#include <reborn/core/json.h>

#include "core/file/file_internal.h"
#include "core/os/os_file.h"

static const rb_file_read_desc  TEST_OPTIONAL = {.root = RB_FILE_ROOT_SAVES, .optional = true};
static const rb_file_write_desc TEST_WRITE = {.root = RB_FILE_ROOT_SAVES};

RB_TEST(json_file, what_is_written_reads_back) {
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_json_file_round")));
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    RB_REQUIRE(writer != NULL);
    rb_json_write_object_begin(writer, RB_STRING_NONE);
    rb_json_write_u64(writer, RB_STRING("best"), 87);
    rb_json_write_object_end(writer);
    RB_EXPECT(rb_json_write_file(writer, RB_STRING("save.json"), &TEST_WRITE));
    rb_json_writer_destroy(writer);

    rb_json_doc *doc = NULL;
    RB_REQUIRE(rb_json_read_file(RB_STRING("save.json"), &TEST_OPTIONAL, NULL, &doc));
    RB_REQUIRE(doc != NULL);
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(rb_json_get_root(doc), RB_STRING("best")), 0),
                      87);
    rb_json_free(doc);
    rb_os_file_remove("test_json_file_round/save.json");
}

/* The first run of a game: no file, no error, the getters' defaults. */
RB_TEST(json_file, an_optional_file_not_there_yet_is_no_document) {
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_json_file_missing")));
    rb_json_doc *doc = (rb_json_doc *)&doc; /* not NULL: the call must clear it */
    RB_EXPECT(rb_json_read_file(RB_STRING("save.json"), &TEST_OPTIONAL, NULL, &doc));
    RB_EXPECT(doc == NULL);
    rb_file_read_desc required = {.root = RB_FILE_ROOT_SAVES};
    RB_EXPECT(!rb_json_read_file(RB_STRING("save.json"), &required, NULL, &doc));
    RB_EXPECT(doc == NULL);
}

RB_TEST(json_file, a_file_that_is_not_json_fails_and_says_where) {
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_json_file_broken")));
    RB_REQUIRE(rb_file_write(RB_STRING("save.json"), "{\"best\": 87,}", 13, &TEST_WRITE));
    rb_json_error      error;
    rb_json_parse_desc json = {.error = &error};
    rb_json_doc       *doc = NULL;
    RB_EXPECT(!rb_json_read_file(RB_STRING("save.json"), &TEST_OPTIONAL, &json, &doc));
    RB_EXPECT(doc == NULL);
    RB_EXPECT_EQ_UINT(error.line, 1);
    RB_EXPECT_EQ_UINT(error.column, 13);
    rb_os_file_remove("test_json_file_broken/save.json");
}

/* A document left open is not written: the old file, if any, stays whole. */
RB_TEST(json_file, a_document_not_whole_is_not_written) {
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_json_file_open")));
    rb_json_writer *writer = rb_json_writer_create(NULL);
    RB_REQUIRE(writer != NULL);
    rb_json_write_object_begin(writer, RB_STRING_NONE);
    RB_EXPECT(!rb_json_write_file(writer, RB_STRING("save.json"), &TEST_WRITE));
    rb_json_writer_destroy(writer);
    rb_json_doc *doc = NULL;
    RB_EXPECT(rb_json_read_file(RB_STRING("save.json"), &TEST_OPTIONAL, NULL, &doc));
    RB_EXPECT(doc == NULL);
}
