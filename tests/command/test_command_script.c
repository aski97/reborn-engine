/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Command scripts (ADR 0022): lines out of a text, loaded from a file. */
#include "rb_test.h"

#include <stdio.h>
#include <string.h>

#include "command/command_internal.h"

static char g_text[128];

static rb_command_script script_of(const char *content) {
    strcpy(g_text, content);
    rb_command_script script;
    rb_command_script_init(&script, g_text, strlen(g_text));
    return script;
}

RB_TEST(command_script, lines_with_unix_or_windows_endings) {
    rb_command_script script = script_of("pause\r\nstep 2\n\nquit");
    const char       *line = NULL;
    RB_REQUIRE(rb_command_script_next(&script, &line));
    RB_EXPECT_EQ_STR(line, "pause");
    RB_EXPECT_EQ_UINT(script.line_number, 1);
    RB_REQUIRE(rb_command_script_next(&script, &line));
    RB_EXPECT_EQ_STR(line, "step 2");
    RB_REQUIRE(rb_command_script_next(&script, &line));
    RB_EXPECT_EQ_STR(line, "");
    RB_REQUIRE(rb_command_script_next(&script, &line));
    RB_EXPECT_EQ_STR(line, "quit");
    RB_EXPECT_EQ_UINT(script.line_number, 4);
    RB_EXPECT(!rb_command_script_next(&script, &line));
}

RB_TEST(command_script, a_final_newline_adds_no_line) {
    rb_command_script script = script_of("a\n");
    const char       *line = NULL;
    RB_EXPECT(rb_command_script_next(&script, &line));
    RB_EXPECT(!rb_command_script_next(&script, &line));

    script = script_of("");
    RB_EXPECT(!rb_command_script_next(&script, &line));
}

#define TEST_SCRIPT_FILE "test_command_script.txt"

RB_TEST(command_script, loads_a_file_and_frees_it) {
    FILE *file = fopen(TEST_SCRIPT_FILE, "wb");
    RB_REQUIRE(file != NULL);
    fputs("status\r\nquit\r\n", file);
    fclose(file);

    rb_memory_stats   before = rb_memory_get_stats(RB_MEMORY_TAG_FILE);
    rb_command_script script;
    RB_EXPECT(rb_command_script_load(&script, rb_heap_allocator(), TEST_SCRIPT_FILE));
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_FILE).live_blocks, before.live_blocks + 1);
    const char *line = NULL;
    RB_EXPECT(rb_command_script_next(&script, &line) && strcmp(line, "status") == 0);
    RB_EXPECT(rb_command_script_next(&script, &line) && strcmp(line, "quit") == 0);
    RB_EXPECT(!rb_command_script_next(&script, &line));
    rb_command_script_unload(&script);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_FILE).live_blocks, before.live_blocks);
    RB_EXPECT(script.text == NULL && script.size == 0);
    remove(TEST_SCRIPT_FILE);
}

RB_TEST(command_script, a_missing_file_fails) {
    rb_command_script script;
    RB_EXPECT(!rb_command_script_load(&script, rb_heap_allocator(), "no/such/script.txt"));
}

RB_TEST(command_script, unloading_a_text_of_init_only_zeroes) {
    rb_command_script script = script_of("status");
    rb_command_script_unload(&script);
    RB_EXPECT(script.text == NULL && script.position == 0);
}
