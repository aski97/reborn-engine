/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's numbers from a document, and the game's own file. */
#include "rb_test.h"

#include <stdio.h>

#include <reborn/core/log.h>

#include "seedling_tuning.h"

/* The last error, all that a player who starts the game without a console is shown. */
static void last_error_sink(const rb_log_record *record, void *user) {
    snprintf(user, RB_LOG_MESSAGE_MAX, RB_STRING_FMT, RB_STRING_ARG(record->message));
}

static bool read_text(rb_string text, seedling_tuning *out) {
    rb_json_doc *doc = rb_json_parse(text, NULL);
    bool         ok = seedling_tuning_read(rb_json_get_root(doc), out);
    rb_json_free(doc);
    return ok;
}

RB_TEST(seedling_tuning, the_numbers_are_read) {
    seedling_tuning tuning;
    RB_REQUIRE(read_text(RB_STRING("{\"farmer\": {\"walk_speed\": 80.5}}"), &tuning));
    RB_EXPECT_NEAR(tuning.walk_speed, 80.5f, 0.0f);
}

/* No value is chosen in silence: whoever changes a number sees it change, or reads why not. */
RB_TEST(seedling_tuning, a_file_that_is_not_whole_is_refused) {
    static const struct {
        rb_string   text;
        const char *error;
    } CASES[] = {
        {RB_STRING("[]"), "tuning.json: the file is not an object"},
        {RB_STRING("{}"), "tuning.json: the file has no \"farmer\""},
        {RB_STRING("{\"farmer\": 72}"), "tuning.json: farmer is not an object"},
        {RB_STRING("{\"farmer\": {}}"), "tuning.json: farmer has no \"walk_speed\""},
        {RB_STRING("{\"farmer\": {\"walk_sped\": 72}}"),
         "tuning.json: farmer has an unknown \"walk_sped\""},
        {RB_STRING("{\"farmer\": {\"walk_speed\": 72, \"run_speed\": 90}}"),
         "tuning.json: farmer has an unknown \"run_speed\""},
        {RB_STRING("{\"farmer\": {\"walk_speed\": 72, \"walk_speed\": 90}}"),
         "tuning.json: farmer has \"walk_speed\" twice"},
        {RB_STRING("{\"farmer\": {\"walk_speed\": 72}, \"plants\": {}}"),
         "tuning.json: the file has an unknown \"plants\""},
        {RB_STRING("{\"farmer\": {\"walk_speed\": -72}}"),
         "tuning.json: \"walk_speed\" of farmer is not a number above 0"},
    };
    char            error[RB_LOG_MESSAGE_MAX] = "";
    seedling_tuning tuning;
    RB_REQUIRE(rb_log_add_sink(last_error_sink, error, RB_LOG_LEVEL_ERROR));
    for (u32 i = 0; i < RB_ARRAY_COUNT(CASES); ++i) {
        RB_EXPECT(!read_text(CASES[i].text, &tuning));
        RB_EXPECT_EQ_STR(error, CASES[i].error);
    }
    rb_log_remove_sink(last_error_sink, error);
    RB_EXPECT(!seedling_tuning_read(NULL, &tuning));
}

RB_TEST(seedling_tuning, a_speed_is_a_number_above_zero) {
    static const rb_string TEXTS[] = {
        RB_STRING("{\"farmer\": {\"walk_speed\": \"72\"}}"),
        RB_STRING("{\"farmer\": {\"walk_speed\": null}}"),
        RB_STRING("{\"farmer\": {\"walk_speed\": 0}}"),
        RB_STRING("{\"farmer\": {\"walk_speed\": -72}}"),
        RB_STRING("{\"farmer\": {\"walk_speed\": 1e300}}"),
    };
    seedling_tuning tuning;
    for (u32 i = 0; i < RB_ARRAY_COUNT(TEXTS); ++i) {
        RB_EXPECT(!read_text(TEXTS[i], &tuning));
    }
}

/* Not its values, which change with every tuning: that the game starts with it. */
RB_TEST(seedling_tuning, the_games_file_is_whole) {
    seedling_tuning tuning;
    RB_EXPECT(seedling_tuning_load(&tuning));
}
