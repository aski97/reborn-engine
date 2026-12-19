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
    char                    line[128];
    char                   *words[8];
    u32                     count;
    rb_command_split_result result;
} split_case;

static void split(split_case *c, const char *line) {
    strcpy(c->line, line);
    c->result = rb_command_split(c->line, c->words, RB_ARRAY_COUNT(c->words), &c->count);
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
    u32         calls;
    void       *state;
    rb_app     *app;
    u32         arg_count;
    const char *first_arg;
} seen;

static void cmd_record(void *state, rb_app *app, const rb_command_args *args,
                       rb_command_reply *reply) {
    (void)reply;
    ++seen.calls;
    seen.state = state;
    seen.app = app;
    seen.arg_count = args->count;
    seen.first_arg = args->count > 0 ? args->values[0] : NULL;
}

static void cmd_fields(void *state, rb_app *app, const rb_command_args *args,
                       rb_command_reply *reply) {
    (void)state;
    (void)app;
    (void)args;
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_bool(json, "yes", true);
    rb_json_write_i64(json, "neg", -5);
    rb_json_write_u64(json, "big", UINT64_MAX);
    rb_json_write_f32(json, "tenth", 0.1f);
    rb_json_write_f64(json, "half", 0.5);
    rb_json_write_f64(json, "nan", (f64)NAN);
    rb_json_write_string(json, "quote", "a\"b\\c\n");
    rb_json_write_object_begin(json, "inner");
    rb_json_write_u64(json, "x", 1);
    rb_json_write_object_begin(json, "deeper");
    rb_json_write_object_end(json);
    rb_json_write_object_end(json);
    rb_json_write_u64(json, "after", 2);
}

static void cmd_fail_after_fields(void *state, rb_app *app, const rb_command_args *args,
                                  rb_command_reply *reply) {
    (void)state;
    (void)app;
    (void)args;
    rb_json_write_u64(rb_command_reply_get_json(reply), "dropped", 1);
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
    rb_json_write_u64(json, "a", a);
    rb_json_write_u64(json, "b", b);
    rb_json_write_f32(json, "c", c);
}

static void cmd_pick(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    (void)app;
    static const char *const SIZES[] = {"small", "medium", "large"};
    u32                      size;
    if (!rb_command_arg_choice(args, 0, SIZES, RB_ARRAY_COUNT(SIZES), &size, reply)) {
        return;
    }
    rb_json_write_u64(rb_command_reply_get_json(reply), "size", size);
}

static void cmd_huge(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)state;
    (void)app;
    (void)args;
    static char text[1024];
    memset(text, 'x', sizeof(text) - 1);
    for (u32 i = 0; i < 20; ++i) {
        rb_json_write_string(rb_command_reply_get_json(reply), "x", text);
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
    rb_json_write_array_begin(json, "things");
    for (u32 i = 0; i < RB_ARRAY_COUNT(ids); ++i) {
        rb_json_write_object_begin(json, NULL);
        rb_json_write_u64(json, "id", ids[i]);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
    rb_json_write_array_begin(json, "none");
    rb_json_write_array_end(json);
}

/* An error found halfway through a list, after more fields than a reply holds. */
static void cmd_fail_inside(void *state, rb_app *app, const rb_command_args *args,
                            rb_command_reply *reply) {
    cmd_huge(state, app, args, reply);
    rb_json_write_array_begin(rb_command_reply_get_json(reply), "things");
    rb_command_reply_error(reply, "halfway");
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
    RB_EXPECT(rb_commands_add(
        &g_commands,
        &(rb_command_desc){.name = "record", .usage = "[a] [b]", .max_args = 2, .fn = cmd_record},
        false));
    RB_EXPECT(rb_commands_add(&g_commands, &(rb_command_desc){.name = "fields", .fn = cmd_fields},
                              false));
    RB_EXPECT(rb_commands_add(
        &g_commands, &(rb_command_desc){.name = "fail", .fn = cmd_fail_after_fields}, false));
    RB_EXPECT(rb_commands_add(&g_commands,
                              &(rb_command_desc){.name = "numbers",
                                                 .usage = "<a> <b> <c>",
                                                 .min_args = 3,
                                                 .max_args = 3,
                                                 .fn = cmd_numbers},
                              false));
    RB_EXPECT(
        rb_commands_add(&g_commands, &(rb_command_desc){.name = "huge", .fn = cmd_huge}, false));
    RB_EXPECT(
        rb_commands_add(&g_commands, &(rb_command_desc){.name = "list", .fn = cmd_list}, false));
    RB_EXPECT(rb_commands_add(
        &g_commands, &(rb_command_desc){.name = "fail_inside", .fn = cmd_fail_inside}, false));
    RB_EXPECT(rb_commands_add(
        &g_commands,
        &(rb_command_desc){
            .name = "pick", .usage = "<size>", .min_args = 1, .max_args = 1, .fn = cmd_pick},
        false));
}

static const char *run(const char *line) {
    return rb_commands_run(&g_commands, line, "test", NULL, NULL);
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
        desc.name = bad[i];
        RB_EXPECT(!rb_commands_add(&g_commands, &desc, false));
    }
    desc.name = "record";
    RB_EXPECT(!rb_commands_add(&g_commands, &desc, false)); /* taken */
    desc.name = "noprefix";
    RB_EXPECT(!rb_commands_add(&g_commands, &desc, true));
    desc.name = "game.cmd_2";
    RB_EXPECT(rb_commands_add(&g_commands, &desc, true));
    RB_EXPECT(rb_commands_find(&g_commands, "game.cmd_2") != NULL);
    RB_EXPECT(rb_commands_find(&g_commands, "game") == NULL);
}

RB_TEST(command_registry, a_table_is_added_whole) {
    setup();
    const rb_command_desc table[] = {{.name = "t.one", .fn = cmd_record},
                                     {.name = "t.two", .fn = cmd_record}};
    RB_EXPECT(rb_commands_add_all(&g_commands, table, RB_ARRAY_COUNT(table), true));
    RB_EXPECT(rb_commands_find(&g_commands, "t.one") != NULL);
    RB_EXPECT(rb_commands_find(&g_commands, "t.two") != NULL);
    RB_EXPECT(rb_commands_add_all(&g_commands, NULL, 0, true));
}

RB_TEST(command_registry, a_table_with_a_bad_entry_adds_nothing) {
    setup();
    u32                   before = g_commands.count;
    const rb_command_desc table[] = {{.name = "t.one", .fn = cmd_record},
                                     {.name = "Bad", .fn = cmd_record},
                                     {.name = "t.three", .fn = cmd_record}};
    RB_EXPECT(!rb_commands_add_all(&g_commands, table, RB_ARRAY_COUNT(table), true));
    RB_EXPECT_EQ_UINT(g_commands.count, before);
    RB_EXPECT(rb_commands_find(&g_commands, "t.one") == NULL);
    /* Taking its names out of the map lost none of the others. */
    const char *kept[] = {"record", "fields", "fail", "numbers", "huge"};
    for (u32 i = 0; i < RB_ARRAY_COUNT(kept); ++i) {
        RB_EXPECT(rb_commands_find(&g_commands, kept[i]) == &g_commands.table[i]);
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
        &(rb_command_desc){.name = "a", .min_args = 2, .max_args = 1, .fn = cmd_record}, false));
    RB_EXPECT(!rb_commands_add(
        &g_commands,
        &(rb_command_desc){.name = "b", .max_args = RB_COMMAND_MAX_WORDS, .fn = cmd_record},
        false));
}

RB_TEST(command_registry, the_table_fills_up) {
    registry_reset();
    char names[RB_COMMAND_MAX_COMMANDS + 1][8];
    for (u32 i = 0; i <= RB_COMMAND_MAX_COMMANDS; ++i) {
        snprintf(names[i], sizeof(names[i]), "c%u", i);
        bool added = rb_commands_add(&g_commands,
                                     &(rb_command_desc){.name = names[i], .fn = cmd_record}, false);
        RB_EXPECT(added == (i < RB_COMMAND_MAX_COMMANDS));
    }
    /* Every one found through the map, which never had to grow. */
    for (u32 i = 0; i < RB_COMMAND_MAX_COMMANDS; ++i) {
        RB_EXPECT(rb_commands_find(&g_commands, names[i]) == &g_commands.table[i]);
    }
}

/* ============================================================================
 * Running lines
 * ========================================================================== */

RB_TEST(command_run, calls_the_handler_with_state_app_and_arguments) {
    setup();
    int         state = 0;
    rb_app     *app = (rb_app *)&state; /* never dereferenced: only passed through */
    const char *reply = rb_commands_run(&g_commands, "record \"two words\"", "socket", &state, app);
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
    RB_EXPECT(run("") == NULL);
    RB_EXPECT(run("   # nothing") == NULL);
    RB_EXPECT(strncmp(run("record"), "{\"id\":1,", 8) == 0);
    RB_EXPECT(strncmp(run("nope"), "{\"id\":2,", 8) == 0);
    RB_EXPECT(strncmp(run("record"), "{\"id\":3,", 8) == 0);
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
    RB_EXPECT(
        strstr(run("list"),
               "\"result\":{\"things\":[{\"id\":2},{\"id\":10},{\"id\":1}],\"none\":[]}}\n") !=
        NULL);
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
    RB_EXPECT(strstr(run("stepp 1"), "\"error\":\"unknown command \\\"stepp\\\" (help lists "
                                     "them)\"") != NULL);
    RB_EXPECT(strstr(run("record 1 2 3"),
                     "\"error\":\"record takes 0 to 2 arguments: record [a] [b]\"") != NULL);
    RB_EXPECT(strstr(run("numbers 1"),
                     "\"error\":\"numbers takes 3 arguments: numbers <a> <b> <c>\"") != NULL);
    RB_EXPECT(strstr(run("record \"open"), "\"error\":\"a quote is not closed\"") != NULL);
    RB_EXPECT_EQ_UINT(seen.calls, 0);
}

RB_TEST(command_run, number_arguments) {
    setup();
    RB_EXPECT(strstr(run("numbers 4294967295 18446744073709551615 -2.5"),
                     "{\"a\":4294967295,\"b\":18446744073709551615,\"c\":-2.5}") != NULL);
    RB_EXPECT(strstr(run("numbers 4294967296 0 0"),
                     "argument 1 of numbers: \\\"4294967296\\\" is not a whole number from 0 to "
                     "4294967295\"") != NULL);
    RB_EXPECT(strstr(run("numbers -1 0 0"), "argument 1 of numbers") != NULL);
    RB_EXPECT(strstr(run("numbers 1 0x10 0"), "argument 2 of numbers") != NULL);
    RB_EXPECT(strstr(run("numbers 1 18446744073709551616 0"), "argument 2 of numbers") != NULL);
    RB_EXPECT(strstr(run("numbers 1 2 nan"), "argument 3 of numbers: \\\"nan\\\" is not a finite "
                                             "number") != NULL);
    RB_EXPECT(strstr(run("numbers 1 2 1e99"), "argument 3 of numbers") != NULL);
    RB_EXPECT(strstr(run("numbers 1 2 3x"), "argument 3 of numbers") != NULL);
    RB_EXPECT(strstr(run("numbers 1 2 -1e99"), "argument 3 of numbers") != NULL);
    /* Too small for an f32: the nearest one is 0, as 0.1 is the nearest to a tenth. */
    RB_EXPECT(strstr(run("numbers 1 2 1e-50"), "\"c\":0}") != NULL);
}

/* The index of the word; spelled exactly, or an error that lists the words. */
RB_TEST(command_run, choice_arguments) {
    setup();
    RB_EXPECT(strstr(run("pick small"), "{\"size\":0}") != NULL);
    RB_EXPECT(strstr(run("pick large"), "{\"size\":2}") != NULL);
    RB_EXPECT(strstr(run("pick Large"), "argument 1 of pick: \\\"Large\\\" is not one of small, "
                                        "medium, large") != NULL);
    RB_EXPECT(strstr(run("pick sma"), "\"ok\":false") != NULL);
}

RB_TEST(command_run, a_reply_too_long_becomes_an_error) {
    setup();
    RB_EXPECT(strstr(run("huge"), "\"ok\":false") != NULL);
    RB_EXPECT(strstr(run("huge"), "\"error\":\"reply longer than 16384 bytes\"") != NULL);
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
        const char *error = strstr(run(line), "\"error\":");
        RB_REQUIRE(error != NULL);
        RB_EXPECT(strstr(error, "...\"}") != NULL);
        while (*error != '\0') {
            RB_EXPECT(rb_utf8_next(&error) != RB_UTF8_REPLACEMENT);
        }
    }
}

RB_TEST(command_run, a_line_too_long_is_not_run) {
    setup();
    static char line[RB_COMMAND_LINE_MAX + 2];
    memset(line, 'a', sizeof(line) - 1);
    memcpy(line, "record ", 7);
    const char *reply = run(line);
    RB_EXPECT_EQ_UINT(seen.calls, 0);
    RB_EXPECT_EQ_STR(reply, "{\"id\":1,\"ok\":false,\"from\":\"test\",\"line\":\"(line too long)\","
                            "\"error\":\"line longer than 1023 bytes\"}\n");
    /* Exactly the limit is fine. */
    line[RB_COMMAND_LINE_MAX] = '\0';
    RB_EXPECT(strstr(run(line), "\"ok\":true") != NULL);
}
