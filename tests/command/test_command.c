/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Commands: line splitting, the registry, running lines into replies. */
#include "rb_test.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "command/command_internal.h"
#include "core/utf8.h"

/* ============================================================================
 * Line splitting
 * ========================================================================== */

typedef struct split_case {
    char                    buffer[128];
    rb_string               words[8];
    u32                     count;
    rb_command_split_result result;
} split_case;

static void split(split_case *c, const char *line) {
    c->result = rb_command_split(rb_string_from_cstr(line), c->buffer, c->words,
                                 RB_ARRAY_COUNT(c->words), &c->count);
}

RB_TEST(command_split, words_are_separated_by_spaces_and_tabs) {
    split_case c;
    split(&c, "  step\t 10   ");
    RB_REQUIRE_EQ_INT(c.result, RB_COMMAND_SPLIT_OK);
    RB_REQUIRE_EQ_UINT(c.count, 2);
    RB_EXPECT_EQ_STR(c.words[0], "step");
    RB_EXPECT_EQ_STR(c.words[1], "10");
}

RB_TEST(command_split, quotes_group_words_and_are_removed) {
    split_case c;
    split(&c, "say \"hello world\" a\"b c\"d \"\"");
    RB_REQUIRE_EQ_INT(c.result, RB_COMMAND_SPLIT_OK);
    RB_REQUIRE_EQ_UINT(c.count, 4);
    RB_EXPECT_EQ_STR(c.words[1], "hello world");
    RB_EXPECT_EQ_STR(c.words[2], "ab cd");
    RB_EXPECT_EQ_STR(c.words[3], "");
}

/* Only \" and \\ are escapes, and only inside quotes: Windows paths survive. */
RB_TEST(command_split, backslashes_escape_only_quotes_and_backslashes) {
    split_case c;
    split(&c, "\"a \\\"b\\\" \\\\c\" \"C:\\dir\" C:\\x\\\"");
    RB_REQUIRE_EQ_INT(c.result, RB_COMMAND_SPLIT_UNTERMINATED_QUOTE);

    split(&c, "\"a \\\"b\\\" \\\\c\" \"C:\\dir\" C:\\x");
    RB_REQUIRE_EQ_INT(c.result, RB_COMMAND_SPLIT_OK);
    RB_REQUIRE_EQ_UINT(c.count, 3);
    RB_EXPECT_EQ_STR(c.words[0], "a \"b\" \\c");
    RB_EXPECT_EQ_STR(c.words[1], "C:\\dir");
    RB_EXPECT_EQ_STR(c.words[2], "C:\\x");
}

RB_TEST(command_split, a_hash_at_the_start_of_a_word_ends_the_line) {
    split_case c;
    split(&c, "step 2 # two more  \"unclosed");
    RB_REQUIRE_EQ_INT(c.result, RB_COMMAND_SPLIT_OK);
    RB_EXPECT_EQ_UINT(c.count, 2);

    split(&c, "say a#b \"#c\"");
    RB_REQUIRE_EQ_UINT(c.count, 3);
    RB_EXPECT_EQ_STR(c.words[1], "a#b");
    RB_EXPECT_EQ_STR(c.words[2], "#c");
}

RB_TEST(command_split, blank_lines_and_comments_are_empty) {
    split_case c;
    split(&c, "");
    RB_EXPECT_EQ_INT(c.result, RB_COMMAND_SPLIT_EMPTY);
    split(&c, " \t ");
    RB_EXPECT_EQ_INT(c.result, RB_COMMAND_SPLIT_EMPTY);
    split(&c, "  # a comment");
    RB_EXPECT_EQ_INT(c.result, RB_COMMAND_SPLIT_EMPTY);
}

/* A line cut out of a longer text: nothing after its length is read. */
RB_TEST(command_split, a_line_needs_no_zero_at_its_end) {
    char      buffer[32];
    rb_string words[4];
    u32       count = 0;
    rb_string text = RB_STRING("step 10\nquit");
    RB_REQUIRE_EQ_INT(rb_command_split(rb_string_slice(text, 0, 6), buffer, words, 4, &count),
                      RB_COMMAND_SPLIT_OK);
    RB_REQUIRE_EQ_UINT(count, 2);
    RB_EXPECT_EQ_STR(words[0], "step");
    RB_EXPECT_EQ_STR(words[1], "1");
}

RB_TEST(command_split, errors) {
    split_case c;
    split(&c, "say \"open");
    RB_EXPECT_EQ_INT(c.result, RB_COMMAND_SPLIT_UNTERMINATED_QUOTE);
    split(&c, "1 2 3 4 5 6 7 8");
    RB_EXPECT_EQ_INT(c.result, RB_COMMAND_SPLIT_OK);
    split(&c, "1 2 3 4 5 6 7 8 9");
    RB_EXPECT_EQ_INT(c.result, RB_COMMAND_SPLIT_TOO_MANY_WORDS);
}

/* ============================================================================
 * Handlers used below
 * ========================================================================== */

/* What the last handler call saw. */
static struct {
    u32       calls;
    void     *state;
    rb_app   *app;
    u32       arg_count;
    rb_string first_arg;
} seen;

static void cmd_record(void *state, rb_app *app, const rb_command_args *args,
                       rb_command_reply *reply) {
    (void)reply;
    ++seen.calls;
    seen.state = state;
    seen.app = app;
    seen.arg_count = args->count;
    seen.first_arg = args->count > 0 ? args->values[0] : RB_STRING_NONE;
}

static void cmd_fields(void *state, rb_app *app, const rb_command_args *args,
                       rb_command_reply *reply) {
    (void)state;
    (void)app;
    (void)args;
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_bool(json, RB_STRING("yes"), true);
    rb_json_write_i64(json, RB_STRING("neg"), -5);
    rb_json_write_u64(json, RB_STRING("big"), UINT64_MAX);
    rb_json_write_f32(json, RB_STRING("tenth"), 0.1f);
    rb_json_write_f64(json, RB_STRING("half"), 0.5);
    rb_json_write_f64(json, RB_STRING("nan"), (f64)NAN);
    rb_json_write_string(json, RB_STRING("quote"), RB_STRING("a\"b\\c\n"));
    rb_json_write_object_begin(json, RB_STRING("inner"));
    rb_json_write_u64(json, RB_STRING("x"), 1);
    rb_json_write_object_begin(json, RB_STRING("deeper"));
    rb_json_write_object_end(json);
    rb_json_write_object_end(json);
    rb_json_write_u64(json, RB_STRING("after"), 2);
}

static void cmd_fail_after_fields(void *state, rb_app *app, const rb_command_args *args,
                                  rb_command_reply *reply) {
    (void)state;
    (void)app;
    (void)args;
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("dropped"), 1);
    rb_command_reply_error(reply, "first %d", 1);
    rb_command_reply_error(reply, "second");
}

static void cmd_numbers(void *state, rb_app *app, const rb_command_args *args,
                        rb_command_reply *reply) {
    (void)state;
    (void)app;
    u32 a;
    u64 b;
    f32 c;
    if (!rb_command_arg_u32(args, 0, &a, reply) || !rb_command_arg_u64(args, 1, &b, reply) ||
        !rb_command_arg_f32(args, 2, &c, reply)) {
        return;
    }
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, RB_STRING("a"), a);
    rb_json_write_u64(json, RB_STRING("b"), b);
    rb_json_write_f32(json, RB_STRING("c"), c);
}

static void cmd_pick(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    (void)app;
    static const rb_string SIZES[] = {RB_STRING("small"), RB_STRING("medium"), RB_STRING("large")};
    u32                    size;
    if (!rb_command_arg_choice(args, 0, SIZES, RB_ARRAY_COUNT(SIZES), &size, reply)) {
        return;
    }
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("size"), size);
}

static void cmd_huge(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    (void)app;
    (void)args;
    static char text[1024];
    memset(text, 'x', sizeof(text) - 1);
    for (u32 i = 0; i < 20; ++i) {
        rb_json_write_string(rb_command_reply_get_json(reply), RB_STRING("x"),
                             rb_string_from_cstr(text));
    }
}

/* Three things in a row, in an order that is neither the numbers' nor the text's. */
static void cmd_list(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    (void)app;
    (void)args;
    const u32       ids[] = {2, 10, 1};
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_array_begin(json, RB_STRING("things"));
    for (u32 i = 0; i < RB_ARRAY_COUNT(ids); ++i) {
        rb_json_write_object_begin(json, RB_STRING_NONE);
        rb_json_write_u64(json, RB_STRING("id"), ids[i]);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
    rb_json_write_array_begin(json, RB_STRING("none"));
    rb_json_write_array_end(json);
}

/* An error found halfway through a list, after more fields than a reply holds. */
static void cmd_fail_inside(void *state, rb_app *app, const rb_command_args *args,
                            rb_command_reply *reply) {
    cmd_huge(state, app, args, reply);
    rb_json_write_array_begin(rb_command_reply_get_json(reply), RB_STRING("things"));
    rb_command_reply_error(reply, "halfway");
}

/* Answers later, unless it has "fail" for an argument: it then fails at once. */
static void cmd_later(void *state, rb_app *app, const rb_command_args *args,
                      rb_command_reply *reply) {
    (void)state;
    (void)app;
    rb_command_reply_defer(reply);
    if (args->count == 1) {
        rb_command_reply_error(reply, "at once");
    }
}

/* Large: static, like the arena the app takes it from. */
static rb_commands g_commands;

/* The map of names from a static buffer, as the app's from its arena: nothing to free per test. */
static u8       g_registry_memory[4096];
static rb_arena g_registry_arena;

static void registry_reset(void) {
    rb_arena_init_from_buffer(&g_registry_arena, g_registry_memory, sizeof(g_registry_memory));
    RB_EXPECT(rb_commands_init(&g_commands, rb_arena_allocator(&g_registry_arena)));
}

static void setup(void) {
    registry_reset();
    seen.calls = 0;
    RB_EXPECT(rb_commands_add(&g_commands,
                              &(rb_command_desc){.name = RB_STRING("record"),
                                                 .usage = RB_STRING("[a] [b]"),
                                                 .max_args = 2,
                                                 .fn = cmd_record},
                              false));
    RB_EXPECT(rb_commands_add(
        &g_commands, &(rb_command_desc){.name = RB_STRING("fields"), .fn = cmd_fields}, false));
    RB_EXPECT(rb_commands_add(
        &g_commands, &(rb_command_desc){.name = RB_STRING("fail"), .fn = cmd_fail_after_fields},
        false));
    RB_EXPECT(rb_commands_add(&g_commands,
                              &(rb_command_desc){.name = RB_STRING("numbers"),
                                                 .usage = RB_STRING("<a> <b> <c>"),
                                                 .min_args = 3,
                                                 .max_args = 3,
                                                 .fn = cmd_numbers},
                              false));
    RB_EXPECT(rb_commands_add(
        &g_commands, &(rb_command_desc){.name = RB_STRING("huge"), .fn = cmd_huge}, false));
    RB_EXPECT(rb_commands_add(
        &g_commands, &(rb_command_desc){.name = RB_STRING("list"), .fn = cmd_list}, false));
    RB_EXPECT(rb_commands_add(
        &g_commands, &(rb_command_desc){.name = RB_STRING("fail_inside"), .fn = cmd_fail_inside},
        false));
    RB_EXPECT(rb_commands_add(&g_commands,
                              &(rb_command_desc){.name = RB_STRING("pick"),
                                                 .usage = RB_STRING("<size>"),
                                                 .min_args = 1,
                                                 .max_args = 1,
                                                 .fn = cmd_pick},
                              false));
    RB_EXPECT(rb_commands_add(&g_commands,
                              &(rb_command_desc){.name = RB_STRING("later"),
                                                 .usage = RB_STRING("[fail]"),
                                                 .max_args = 1,
                                                 .fn = cmd_later},
                              false));
}

static rb_string run(const char *line) {
    return rb_commands_run(&g_commands, rb_string_from_cstr(line), RB_STRING("test"), NULL, NULL);
}

/* ============================================================================
 * Registry
 * ========================================================================== */

RB_TEST(command_registry, names_are_checked) {
    setup();
    rb_command_desc desc = {.fn = cmd_record};
    const char     *bad[] = {"",
                             "Step",
                             "step-two",
                             "with space",
                             ".lead",
                             "trail.",
                             "a_name_much_longer_than_thirty_one"};
    for (u32 i = 0; i < RB_ARRAY_COUNT(bad); ++i) {
        desc.name = rb_string_from_cstr(bad[i]);
        RB_EXPECT(!rb_commands_add(&g_commands, &desc, false));
    }
    desc.name = RB_STRING("record");
    RB_EXPECT(!rb_commands_add(&g_commands, &desc, false)); /* taken */
    desc.name = RB_STRING("noprefix");
    RB_EXPECT(!rb_commands_add(&g_commands, &desc, true));
    desc.name = RB_STRING("game.cmd_2");
    RB_EXPECT(rb_commands_add(&g_commands, &desc, true));
    RB_EXPECT(rb_commands_find(&g_commands, RB_STRING("game.cmd_2")) != NULL);
    RB_EXPECT(rb_commands_find(&g_commands, RB_STRING("game")) == NULL);
}

RB_TEST(command_registry, a_table_is_added_whole) {
    setup();
    const rb_command_desc table[] = {{.name = RB_STRING("t.one"), .fn = cmd_record},
                                     {.name = RB_STRING("t.two"), .fn = cmd_record}};
    RB_EXPECT(rb_commands_add_all(&g_commands, table, RB_ARRAY_COUNT(table), true));
    RB_EXPECT(rb_commands_find(&g_commands, RB_STRING("t.one")) != NULL);
    RB_EXPECT(rb_commands_find(&g_commands, RB_STRING("t.two")) != NULL);
    RB_EXPECT(rb_commands_add_all(&g_commands, NULL, 0, true));
}

RB_TEST(command_registry, a_table_with_a_bad_entry_adds_nothing) {
    setup();
    u32                   before = g_commands.count;
    const rb_command_desc table[] = {{.name = RB_STRING("t.one"), .fn = cmd_record},
                                     {.name = RB_STRING("Bad"), .fn = cmd_record},
                                     {.name = RB_STRING("t.three"), .fn = cmd_record}};
    RB_EXPECT(!rb_commands_add_all(&g_commands, table, RB_ARRAY_COUNT(table), true));
    RB_EXPECT_EQ_UINT(g_commands.count, before);
    RB_EXPECT(rb_commands_find(&g_commands, RB_STRING("t.one")) == NULL);
    /* Taking its names out of the map lost none of the others. */
    const char *kept[] = {"record", "fields", "fail", "numbers", "huge"};
    for (u32 i = 0; i < RB_ARRAY_COUNT(kept); ++i) {
        RB_EXPECT(rb_commands_find(&g_commands, rb_string_from_cstr(kept[i])) ==
                  &g_commands.table[i]);
    }
    /* The names it held are free again. */
    RB_EXPECT(rb_commands_add_all(&g_commands, table, 1, true));
}

RB_TEST(command_registry, init_fails_without_memory) {
    u8       tiny[64];
    rb_arena arena;
    rb_arena_init_from_buffer(&arena, tiny, sizeof(tiny));
    RB_EXPECT(!rb_commands_init(&g_commands, rb_arena_allocator(&arena)));
    rb_commands_deinit(&g_commands); /* a failed init leaves nothing to free */
}

RB_TEST(command_registry, argument_bounds_are_checked) {
    setup();
    RB_EXPECT(!rb_commands_add(
        &g_commands,
        &(rb_command_desc){.name = RB_STRING("a"), .min_args = 2, .max_args = 1, .fn = cmd_record},
        false));
    RB_EXPECT(!rb_commands_add(&g_commands,
                               &(rb_command_desc){.name = RB_STRING("b"),
                                                  .max_args = RB_COMMAND_MAX_WORDS,
                                                  .fn = cmd_record},
                               false));
}

RB_TEST(command_registry, the_table_fills_up) {
    registry_reset();
    char names[RB_COMMAND_MAX_COMMANDS + 1][8];
    for (u32 i = 0; i <= RB_COMMAND_MAX_COMMANDS; ++i) {
        snprintf(names[i], sizeof(names[i]), "c%u", i);
        bool added = rb_commands_add(
            &g_commands,
            &(rb_command_desc){.name = rb_string_from_cstr(names[i]), .fn = cmd_record}, false);
        RB_EXPECT(added == (i < RB_COMMAND_MAX_COMMANDS));
    }
    /* Every one found through the map, which never had to grow. */
    for (u32 i = 0; i < RB_COMMAND_MAX_COMMANDS; ++i) {
        RB_EXPECT(rb_commands_find(&g_commands, rb_string_from_cstr(names[i])) ==
                  &g_commands.table[i]);
    }
}

/* ============================================================================
 * Running lines
 * ========================================================================== */

RB_TEST(command_run, calls_the_handler_with_state_app_and_arguments) {
    setup();
    int       state = 0;
    rb_app   *app = (rb_app *)&state; /* never dereferenced: only passed through */
    rb_string reply = rb_commands_run(&g_commands, RB_STRING("record \"two words\""),
                                      RB_STRING("socket"), &state, app);
    RB_EXPECT_EQ_UINT(seen.calls, 1);
    RB_EXPECT(seen.state == &state);
    RB_EXPECT(seen.app == app);
    RB_EXPECT_EQ_UINT(seen.arg_count, 1);
    RB_EXPECT_EQ_STR(seen.first_arg, "two words");
    RB_EXPECT_EQ_STR(
        reply, "{\"id\":1,\"ok\":true,\"from\":\"socket\",\"line\":\"record \\\"two words\\\"\","
               "\"result\":{}}\n");
}

RB_TEST(command_run, ids_count_commands_but_not_blank_lines) {
    setup();
    RB_EXPECT(run("").data == NULL);
    RB_EXPECT(run("   # nothing").data == NULL);
    RB_EXPECT(rb_test_starts_with(run("record"), "{\"id\":1,"));
    RB_EXPECT(rb_test_starts_with(run("nope"), "{\"id\":2,"));
    RB_EXPECT(rb_test_starts_with(run("record"), "{\"id\":3,"));
}

RB_TEST(command_run, writes_every_kind_of_field) {
    setup();
    RB_EXPECT_EQ_STR(run("fields"),
                     "{\"id\":1,\"ok\":true,\"from\":\"test\",\"line\":\"fields\",\"result\":{"
                     "\"yes\":true,\"neg\":-5,\"big\":18446744073709551615,\"tenth\":0.1,"
                     "\"half\":0.5,\"nan\":null,\"quote\":\"a\\\"b\\\\c\\n\","
                     "\"inner\":{\"x\":1,\"deeper\":{}},\"after\":2}}\n");
}

RB_TEST(command_run, a_list_keeps_its_order) {
    setup();
    RB_EXPECT(rb_test_contains(
        run("list"), "\"result\":{\"things\":[{\"id\":2},{\"id\":10},{\"id\":1}],\"none\":[]}}\n"));
}

RB_TEST(command_run, an_error_drops_whatever_was_written) {
    setup();
    RB_EXPECT_EQ_STR(run("fail_inside"), "{\"id\":1,\"ok\":false,\"from\":\"test\","
                                         "\"line\":\"fail_inside\",\"error\":\"halfway\"}\n");
}

RB_TEST(command_run, an_error_drops_the_fields_and_the_first_one_wins) {
    setup();
    RB_EXPECT_EQ_STR(run("fail"), "{\"id\":1,\"ok\":false,\"from\":\"test\",\"line\":\"fail\","
                                  "\"error\":\"first 1\"}\n");
}

RB_TEST(command_run, unknown_commands_and_wrong_counts_fail_without_a_call) {
    setup();
    RB_EXPECT(rb_test_contains(run("stepp 1"),
                               "\"error\":\"unknown command \\\"stepp\\\" (help lists "
                               "them)\""));
    RB_EXPECT(rb_test_contains(run("record 1 2 3"),
                               "\"error\":\"record takes 0 to 2 arguments: record [a] [b]\""));
    RB_EXPECT(rb_test_contains(run("numbers 1"),
                               "\"error\":\"numbers takes 3 arguments: numbers <a> <b> <c>\""));
    RB_EXPECT(rb_test_contains(run("record \"open"), "\"error\":\"a quote is not closed\""));
    RB_EXPECT_EQ_UINT(seen.calls, 0);
}

RB_TEST(command_run, number_arguments) {
    setup();
    RB_EXPECT(rb_test_contains(run("numbers 4294967295 18446744073709551615 -2.5"),
                               "{\"a\":4294967295,\"b\":18446744073709551615,\"c\":-2.5}"));
    RB_EXPECT(rb_test_contains(
        run("numbers 4294967296 0 0"),
        "argument 1 of numbers: \\\"4294967296\\\" is not a whole number from 0 to "
        "4294967295\""));
    RB_EXPECT(rb_test_contains(run("numbers -1 0 0"), "argument 1 of numbers"));
    RB_EXPECT(rb_test_contains(run("numbers 1 0x10 0"), "argument 2 of numbers"));
    RB_EXPECT(rb_test_contains(run("numbers 1 18446744073709551616 0"), "argument 2 of numbers"));
    RB_EXPECT(rb_test_contains(run("numbers 1 2 nan"),
                               "argument 3 of numbers: \\\"nan\\\" is not a finite "
                               "number"));
    RB_EXPECT(rb_test_contains(run("numbers 1 2 1e99"), "argument 3 of numbers"));
    RB_EXPECT(rb_test_contains(run("numbers 1 2 3x"), "argument 3 of numbers"));
    RB_EXPECT(rb_test_contains(run("numbers 1 2 -1e99"), "argument 3 of numbers"));
    /* Too small for an f32: the nearest one is 0, as 0.1 is the nearest to a tenth. */
    RB_EXPECT(rb_test_contains(run("numbers 1 2 1e-50"), "\"c\":0}"));
}

/* An argument cut out of a longer text: the digits after it are not its own. */
RB_TEST(command_run, a_number_ends_where_its_argument_does) {
    setup();
    rb_string line = RB_STRING("numbers 1 2 3456");
    rb_string reply = rb_commands_run(&g_commands, rb_string_slice(line, 0, line.length - 3),
                                      RB_STRING("test"), NULL, NULL);
    RB_EXPECT(rb_test_contains(reply, "{\"a\":1,\"b\":2,\"c\":3}"));
}

/* The index of the word; spelled exactly, or an error that lists the words. */
RB_TEST(command_run, choice_arguments) {
    setup();
    RB_EXPECT(rb_test_contains(run("pick small"), "{\"size\":0}"));
    RB_EXPECT(rb_test_contains(run("pick large"), "{\"size\":2}"));
    RB_EXPECT(rb_test_contains(run("pick Large"),
                               "argument 1 of pick: \\\"Large\\\" is not one of small, "
                               "medium, large"));
    RB_EXPECT(rb_test_contains(run("pick sma"), "\"ok\":false"));
}

RB_TEST(command_run, a_reply_too_long_becomes_an_error) {
    setup();
    RB_EXPECT(rb_test_contains(run("huge"), "\"ok\":false"));
    RB_EXPECT(rb_test_contains(run("huge"), "\"error\":\"reply longer than 16384 bytes\""));
}

/* The error quotes the word: cut in the middle of a character, the reply would not be JSON. */
RB_TEST(command_run, a_long_error_is_cut_at_a_character) {
    /* Two lines, a byte apart: the cut falls inside a two-byte character in one of them. */
    for (usize shift = 0; shift < 2; ++shift) {
        char line[RB_COMMAND_LINE_MAX + 1];
        memset(line, 'y', shift);
        for (usize i = 0; i < 400; ++i) {
            memcpy(line + shift + i * 2, "\xC3\xA0", 2);
        }
        line[shift + 800] = '\0';
        rb_string reply = run(line);
        RB_EXPECT(rb_test_contains(reply, "\"error\":"));
        RB_EXPECT(rb_test_contains(reply, "...\"}"));
        const char *cursor = reply.data;
        while (cursor < reply.data + reply.length) {
            RB_EXPECT(rb_utf8_next(&cursor, reply.data + reply.length) != RB_UTF8_REPLACEMENT);
        }
    }
}

RB_TEST(command_run, a_line_too_long_is_not_run) {
    setup();
    static char line[RB_COMMAND_LINE_MAX + 2];
    memset(line, 'a', sizeof(line) - 1);
    memcpy(line, "record ", 7);
    rb_string reply = run(line);
    RB_EXPECT_EQ_UINT(seen.calls, 0);
    RB_EXPECT_EQ_STR(reply, "{\"id\":1,\"ok\":false,\"from\":\"test\",\"line\":\"(line too long)\","
                            "\"error\":\"line longer than 1023 bytes\"}\n");
    /* Exactly the limit is fine. */
    line[RB_COMMAND_LINE_MAX] = '\0';
    RB_EXPECT(rb_test_contains(run(line), "\"ok\":true"));
}

/* ============================================================================
 * Replies that come later
 * ========================================================================== */

/* The answer has the id and the line it is for, whatever ran in the meantime. */
RB_TEST(command_deferred, the_answer_is_to_its_own_line) {
    setup();
    g_commands.last_id = 0;
    RB_EXPECT(run("later # and why").data == NULL);
    RB_EXPECT(rb_test_contains(run("record a b"), "{\"id\":2,\"ok\":true"));

    rb_command_reply *reply = rb_commands_deferred_begin(&g_commands);
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("n"), 7);
    RB_EXPECT_EQ_STR(rb_commands_deferred_end(&g_commands),
                     "{\"id\":1,\"ok\":true,\"from\":\"test\",\"line\":\"later # and why\","
                     "\"result\":{\"n\":7}}\n");

    /* Answered: another can wait, and may fail. */
    RB_EXPECT(run("later").data == NULL);
    rb_command_reply_error(rb_commands_deferred_begin(&g_commands), "too late");
    RB_EXPECT(rb_test_contains(rb_commands_deferred_end(&g_commands),
                               "{\"id\":3,\"ok\":false,\"from\":\"test\",\"line\":\"later\","
                               "\"error\":\"too late\"}"));
}

RB_TEST(command_deferred, an_error_at_once_is_the_answer) {
    setup();
    RB_EXPECT(rb_test_contains(run("later fail"), "\"error\":\"at once\""));
    RB_EXPECT(!g_commands.deferred.waiting);
}

RB_TEST(command_deferred, one_dropped_leaves_room_for_another) {
    setup();
    RB_EXPECT(run("later").data == NULL);
    rb_commands_deferred_drop(&g_commands);
    RB_EXPECT(run("later").data == NULL);
    rb_commands_deferred_drop(&g_commands);
}
