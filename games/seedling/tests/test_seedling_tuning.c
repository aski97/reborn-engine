/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Seedling's numbers from a document, and the game's own file. */
#include "rb_test.h"

#include <stdio.h>
#include <string.h>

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

/* A whole document, with one part of it put in place of another. */
static bool read_with(const char *part, const char *instead, seedling_tuning *out) {
    static const char WHOLE[] =
        "{\"farmer\": {\"walk_speed\": 80.5, \"turn_seconds\": 0.75},"
        " \"jobs\": {\"hoe_seconds\": 0.5, \"plant_seconds\": 1.5, \"water_seconds\": 2.5,"
        " \"gather_seconds\": 3.5, \"fill_seconds\": 0, \"build_seconds\": 4.5,"
        " \"take_seconds\": 5.5},"
        " \"clearing\": {\"weeds_seconds\": 51, \"tree_seconds\": 52, \"stone_seconds\": 53,"
        " \"trunk_seconds\": 54, \"boulder_seconds\": 55, \"brambles_seconds\": 56,"
        " \"better_tool_times\": 0.25},"
        " \"can\": {\"doses\": 7, \"better_doses\": 8, \"best_doses\": 9},"
        " \"water\": {\"watered_seconds\": 11, \"thirsty_seconds\": 12, \"dying_seconds\": 13},"
        " \"sprinklers\": {\"every_seconds\": 6, \"water_reach\": 5},"
        " \"wild_seeds\": {\"every_seconds\": 14, \"most\": 15},"
        " \"stall\": {\"small\": {\"shelf_room\": 16, \"customers_every_seconds\": 17,"
        " \"most_pieces\": 4},"
        " \"medium\": {\"shelf_room\": 26, \"customers_every_seconds\": 27,"
        " \"most_pieces\": 5, \"price\": 28},"
        " \"large\": {\"shelf_room\": 36, \"customers_every_seconds\": 37,"
        " \"most_pieces\": 6, \"price\": 38}},"
        " \"customers\": {\"walk_speed\": 18, \"look_seconds\": 19,"
        " \"closed_every_seconds\": 20},"
        " \"prices\": {\"better_can\": 61, \"best_can\": 62, \"axe\": 63, \"better_axe\": 64,"
        " \"pickaxe\": 65, \"better_pickaxe\": 66, \"scythe\": 67, \"lot\": 68,"
        " \"lot_times\": 1.5, \"sprinkler\": 69, \"well\": 70},"
        " \"plants\": {\"carrot\": {\"grow_seconds\": 21, \"yield\": 2, \"start_seeds\": 22,"
        " \"unlock_price\": 0, \"seed_price\": 25, \"price\": 23, \"wanted\": 24,"
        " \"wanted_first\": 73, \"wanted_full_after\": 74},"
        " \"tulip\": {\"grow_seconds\": 31, \"yield\": 3, \"start_seeds\": 32,"
        " \"unlock_price\": 71, \"seed_price\": 35, \"price\": 33, \"wanted\": 34,"
        " \"wanted_first\": 75, \"wanted_full_after\": 76},"
        " \"pumpkin\": {\"grow_seconds\": 41, \"yield\": 4, \"start_seeds\": 0,"
        " \"unlock_price\": 72, \"seed_price\": 45, \"price\": 43, \"wanted\": 0,"
        " \"wanted_first\": 77, \"wanted_full_after\": 78}}}";
    const char *at = strstr(WHOLE, part);
    char        text[4096];
    if (at == NULL) {
        return false;
    }
    snprintf(text, sizeof(text), "%.*s%s%s", (int)(at - WHOLE), WHOLE, instead, at + strlen(part));
    return read_text(rb_string_from_cstr(text), out);
}

RB_TEST(seedling_tuning, every_number_goes_to_its_place) {
    seedling_tuning tuning;
    RB_REQUIRE(read_with("", "", &tuning));
    RB_EXPECT_NEAR(tuning.walk_speed, 80.5f, 0.0f);
    RB_EXPECT_NEAR(tuning.turn_seconds, 0.75f, 0.0f);
    RB_EXPECT_NEAR(tuning.job_seconds[SEEDLING_ACTION_HOE], 0.5f, 0.0f);
    RB_EXPECT_NEAR(tuning.job_seconds[SEEDLING_ACTION_PLANT], 1.5f, 0.0f);
    RB_EXPECT_NEAR(tuning.job_seconds[SEEDLING_ACTION_WATER], 2.5f, 0.0f);
    RB_EXPECT_NEAR(tuning.job_seconds[SEEDLING_ACTION_GATHER], 3.5f, 0.0f);
    RB_EXPECT_NEAR(tuning.job_seconds[SEEDLING_ACTION_FILL], 0.0f, 0.0f);
    RB_EXPECT_NEAR(tuning.job_seconds[SEEDLING_ACTION_BUILD], 4.5f, 0.0f);
    RB_EXPECT_NEAR(tuning.job_seconds[SEEDLING_ACTION_TAKE], 5.5f, 0.0f);
    RB_EXPECT_NEAR(tuning.sprinkler_seconds, 6.0f, 0.0f);
    RB_EXPECT_EQ_UINT(tuning.sprinkler_reach, 5);
    for (u32 kind = SEEDLING_OBSTACLE_NONE + 1; kind < SEEDLING_OBSTACLE_COUNT; ++kind) {
        RB_EXPECT_NEAR(tuning.clear_seconds[kind], 50.0f + (f32)kind, 0.0f); /* in their order */
    }
    RB_EXPECT_NEAR(tuning.better_tool_times, 0.25f, 0.0f);
    for (u32 level = 0; level < SEEDLING_TOOL_LEVEL_MAX; ++level) {
        RB_EXPECT_EQ_UINT(tuning.can_doses[level], 7 + level);
    }
    RB_EXPECT_NEAR(tuning.watered_seconds, 11.0f, 0.0f);
    RB_EXPECT_NEAR(tuning.thirsty_seconds, 12.0f, 0.0f);
    RB_EXPECT_NEAR(tuning.dying_seconds, 13.0f, 0.0f);
    RB_EXPECT_NEAR(tuning.wild_seconds, 14.0f, 0.0f);
    RB_EXPECT_EQ_UINT(tuning.wild_most, 15);
    for (u32 level = 0; level < SEEDLING_STALL_LEVELS; ++level) {
        RB_EXPECT_EQ_UINT(tuning.stall[level].shelf_room, 16 + 10 * level);
        RB_EXPECT_NEAR(tuning.stall[level].customer_seconds, 17.0f + 10.0f * (f32)level, 0.0f);
        RB_EXPECT_EQ_UINT(tuning.stall[level].customer_most, 4 + level);
        RB_EXPECT_EQ_UINT(tuning.stall[level].price, level == 0 ? 0 : 18 + 10 * level);
    }
    RB_EXPECT_NEAR(tuning.customer_speed, 18.0f, 0.0f);
    RB_EXPECT_NEAR(tuning.customer_look_seconds, 19.0f, 0.0f);
    RB_EXPECT_NEAR(tuning.customer_closed_seconds, 20.0f, 0.0f);
    /* By the level one has: the first can is the farmer's already. */
    const struct {
        seedling_tool tool;
        u32           level;
        u32           price;
    } prices[] = {{SEEDLING_TOOL_CAN, 0, 0},      {SEEDLING_TOOL_CAN, 1, 61},
                  {SEEDLING_TOOL_CAN, 2, 62},     {SEEDLING_TOOL_AXE, 0, 63},
                  {SEEDLING_TOOL_AXE, 1, 64},     {SEEDLING_TOOL_PICKAXE, 0, 65},
                  {SEEDLING_TOOL_PICKAXE, 1, 66}, {SEEDLING_TOOL_SCYTHE, 0, 67}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(prices); ++i) {
        RB_EXPECT_EQ_UINT(tuning.tool_price[prices[i].tool][prices[i].level], prices[i].price);
    }
    RB_EXPECT_EQ_UINT(tuning.lot_price, 68);
    RB_EXPECT_NEAR(tuning.lot_times, 1.5f, 0.0f);
    RB_EXPECT_EQ_UINT(tuning.building_price[SEEDLING_BUILDING_SPRINKLER], 69);
    RB_EXPECT_EQ_UINT(tuning.building_price[SEEDLING_BUILDING_WELL], 70);
    const u32 unlock[] = {0, 71, 72};
    for (u32 i = 0; i < RB_ARRAY_COUNT(unlock); ++i) {
        const seedling_plant_tuning *plant = &tuning.plants[SEEDLING_PLANT_CARROT + i];
        RB_EXPECT_EQ_UINT(plant->yield, 2 + i);
        RB_EXPECT_EQ_UINT(plant->seed_price, 25 + 10 * i);
        RB_EXPECT_EQ_UINT(plant->unlock_price, unlock[i]);
    }
    RB_EXPECT_NEAR(tuning.plants[SEEDLING_PLANT_CARROT].grow_seconds, 21.0f, 0.0f);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_CARROT].start_seeds, 22);
    RB_EXPECT_NEAR(tuning.plants[SEEDLING_PLANT_TULIP].grow_seconds, 31.0f, 0.0f);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_TULIP].start_seeds, 32);
    RB_EXPECT_NEAR(tuning.plants[SEEDLING_PLANT_PUMPKIN].grow_seconds, 41.0f, 0.0f);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_PUMPKIN].start_seeds, 0);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_CARROT].price, 23);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_CARROT].wanted, 24);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_TULIP].price, 33);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_TULIP].wanted, 34);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_PUMPKIN].price, 43);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_PUMPKIN].wanted, 0);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_CARROT].wanted_first, 73);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_CARROT].wanted_full_after, 74);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_TULIP].wanted_first, 75);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_TULIP].wanted_full_after, 76);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_PUMPKIN].wanted_first, 77);
    RB_EXPECT_EQ_UINT(tuning.plants[SEEDLING_PLANT_PUMPKIN].wanted_full_after, 78);
}

/* No value is chosen in silence: whoever changes a number sees it change, or reads why not. */
RB_TEST(seedling_tuning, a_file_that_is_not_whole_is_refused) {
    static const struct {
        const char *part;
        const char *instead;
        const char *error;
    } CASES[] = {
        {"\"farmer\": {\"walk_speed\": 80.5, \"turn_seconds\": 0.75},", "",
         "tuning.json: the file has no \"farmer\""},
        {"{\"walk_speed\": 80.5, \"turn_seconds\": 0.75}", "72",
         "tuning.json: farmer is not an object"},
        {"\"walk_speed\": 80.5, ", "", "tuning.json: farmer has no \"walk_speed\""},
        {"walk_speed", "walk_sped", "tuning.json: farmer has an unknown \"walk_sped\""},
        {"80.5", "72, \"walk_speed\": 90", "tuning.json: farmer has \"walk_speed\" twice"},
        {"\"can\"", "\"shop\": {}, \"can\"", "tuning.json: the file has an unknown \"shop\""},
        {"\"tulip\"", "\"rose\"", "tuning.json: plants has an unknown \"rose\""},
        {", \"start_seeds\": 22", "", "tuning.json: plants.carrot has no \"start_seeds\""},
        /* A schema is named once, at the top. */
        {"\"doses\"", "\"$schema\": \"\", \"doses\"",
         "tuning.json: can has an unknown \"$schema\""},
    };
    char            error[RB_LOG_MESSAGE_MAX] = "";
    seedling_tuning tuning;
    RB_REQUIRE(rb_log_add_sink(last_error_sink, error, RB_LOG_LEVEL_ERROR));
    for (u32 i = 0; i < RB_ARRAY_COUNT(CASES); ++i) {
        RB_EXPECT(!read_with(CASES[i].part, CASES[i].instead, &tuning));
        RB_EXPECT_EQ_STR(error, CASES[i].error);
    }
    RB_EXPECT(!read_text(RB_STRING("[]"), &tuning));
    RB_EXPECT_EQ_STR(error, "tuning.json: the file is not an object");
    rb_log_remove_sink(last_error_sink, error);
    RB_EXPECT(!seedling_tuning_read(NULL, &tuning));
}

RB_TEST(seedling_tuning, a_number_keeps_to_its_limits) {
    static const struct {
        const char *instead; /* of the 80.5 of the speed, from 1 to 1000 */
        bool        ok;
    } SPEEDS[] = {{"1", true},       {"1000", true},  {"0.9", false}, {"1000.5", false},
                  {"\"72\"", false}, {"null", false}, {"-72", false}, {"1e300", false}};
    static const struct {
        const char *instead; /* of the 7 doses, a whole number */
        bool        ok;
    } DOSES[] = {{"1", true},    {"1000", true}, {"0", false},          {"1001", false},
                 {"7.5", false}, {"-1", false},  {"4294967295", false}, {"\"7\"", false}};
    char            error[RB_LOG_MESSAGE_MAX] = "";
    seedling_tuning tuning;
    RB_REQUIRE(rb_log_add_sink(last_error_sink, error, RB_LOG_LEVEL_ERROR));
    for (u32 i = 0; i < RB_ARRAY_COUNT(SPEEDS); ++i) {
        RB_EXPECT(read_with("80.5", SPEEDS[i].instead, &tuning) == SPEEDS[i].ok);
    }
    RB_EXPECT_EQ_STR(error, "tuning.json: farmer.walk_speed is not a number from 1 to 1000");
    for (u32 i = 0; i < RB_ARRAY_COUNT(DOSES); ++i) {
        char instead[32];
        snprintf(instead, sizeof(instead), "%s, \"better", DOSES[i].instead);
        RB_EXPECT(read_with("7, \"better", instead, &tuning) == DOSES[i].ok);
    }
    RB_EXPECT_EQ_STR(error, "tuning.json: can.doses is not a whole number from 1 to 1000");
    rb_log_remove_sink(last_error_sink, error);
}

/* Not its values, which change with every tuning: that the game starts with it. */
RB_TEST(seedling_tuning, the_games_file_is_whole) {
    seedling_tuning tuning;
    RB_EXPECT(seedling_tuning_load(&tuning));
}

/* ============================================================================
 * The schema
 * ========================================================================== */

/* How many numbers the schema's objects describe, each required and nothing else allowed. */
static u32 schema_count_numbers(const rb_json_value *object) {
    const rb_json_value *properties = rb_json_find(object, RB_STRING("properties"));
    const rb_json_value *required = rb_json_find(object, RB_STRING("required"));
    RB_EXPECT(!rb_json_get_bool(rb_json_find(object, RB_STRING("additionalProperties")), true));
    u32 numbers = 0;
    u32 keys = 0;
    for (const rb_json_value *member = rb_json_first(properties); member != NULL;
         member = rb_json_next(member)) {
        if (rb_string_equals(rb_json_get_key(member), RB_STRING("$schema"))) {
            continue;
        }
        bool found = false;
        for (const rb_json_value *key = rb_json_first(required); key != NULL;
             key = rb_json_next(key)) {
            found = found || rb_string_equals(rb_json_get_string(key, RB_STRING("")),
                                              rb_json_get_key(member));
        }
        RB_EXPECT(found);
        ++keys;
        bool is_object = rb_json_find(member, RB_STRING("properties")) != NULL;
        numbers += is_object ? schema_count_numbers(member) : 1u;
    }
    RB_EXPECT_EQ_UINT(rb_json_get_count(required), keys);
    return numbers;
}

/* The schema's object for a path of the table; NULL when it has none. */
static const rb_json_value *schema_find(const rb_json_value *object, rb_string path) {
    usize start = 0;
    for (usize i = 0; i <= path.length; ++i) {
        if (i == path.length || path.data[i] == '.') {
            object = rb_json_find(rb_json_find(object, RB_STRING("properties")),
                                  rb_string_slice(path, start, i - start));
            start = i + 1;
        }
    }
    return object;
}

/* What the editor accepts is what the game does: the same numbers with the same limits. */
RB_TEST(seedling_tuning, the_schema_says_what_the_game_reads) {
    rb_json_doc *doc = NULL;
    RB_REQUIRE(rb_json_read_file(RB_STRING("tuning.schema.json"),
                                 &(rb_file_read_desc){.root = RB_FILE_ROOT_ASSETS}, NULL, &doc));
    const rb_json_value          *root = rb_json_get_root(doc);
    u32                           count;
    const seedling_tuning_number *numbers = seedling_tuning_numbers(&count);
    RB_EXPECT_EQ_UINT(schema_count_numbers(root), count);
    for (u32 i = 0; i < count; ++i) {
        const rb_json_value *number = schema_find(root, numbers[i].path);
        rb_string            type =
            rb_json_get_string(rb_json_find(number, RB_STRING("type")), RB_STRING("none"));
        RB_EXPECT(
            rb_string_equals(type, numbers[i].whole ? RB_STRING("integer") : RB_STRING("number")));
        RB_EXPECT_NEAR(rb_json_get_f32(rb_json_find(number, RB_STRING("minimum")), -1.0f),
                       numbers[i].least, 0.0f);
        RB_EXPECT_NEAR(rb_json_get_f32(rb_json_find(number, RB_STRING("maximum")), -1.0f),
                       numbers[i].most, 0.0f);
    }
    rb_json_free(doc);
}
