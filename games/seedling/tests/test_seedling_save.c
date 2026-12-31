/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's save layer: the garden to a JSON document and back, what a file from
 * elsewhere may hold, the save's file and its copy.
 */
#include <math.h>
#include <stdio.h>

#include "rb_test.h"

#include "core/file/file_internal.h"
#include "core/os/os_file.h"
#include "folders.h"
#include "seedling_save.h"

static const seedling_tuning TUNING = {
    .walk_speed = 64.0f,
    .can_doses = {8, 24, 60},
    .watered_seconds = 30.0f,
    .thirsty_seconds = 60.0f,
    .dying_seconds = 30.0f,
    .wild_seconds = 20.0f,
    .wild_most = 5,
    .sprinkler_seconds = 6.0f,
    .sprinkler_reach = 2,
    .stall = {{.shelf_room = 20}, {.shelf_room = 40}, {.shelf_room = 60}},
    .lot_price = 100,
    .lot_times = 1.5f,
    .plants = {[SEEDLING_PLANT_CARROT] = {.grow_seconds = 60.0f, .start_seeds = 5},
               [SEEDLING_PLANT_TULIP] = {.grow_seconds = 90.0f,
                                         .unlock_price = 50,
                                         .wanted_full_after = 100},
               [SEEDLING_PLANT_PUMPKIN] = {
                   .grow_seconds = 120.0f, .unlock_price = 90, .wanted_full_after = 100}}};

static const rb_vec2 START = {72.0f, 72.0f};

/* Saved with every garden, and as the last one read had them. */
static seedling_hints g_hints;
static seedling_hints g_hints_read;

/* 12x8 cells: land at 4, 4, a lot at its left with a tree at 1, 5, a meadow along the top. */
static seedling_ground the_map(void) {
    static seedling_ground map;
    map = (seedling_ground){.width = 12, .height = 8, .land = {{4, 4}, 4, 4}};
    for (u32 y = 4; y < 8; ++y) {
        for (u32 x = 0; x < 8; ++x) {
            map.cells[y * 12 + x].place = SEEDLING_PLACE_LAND;
            map.cells[y * 12 + x].closed = x < 4;
        }
    }
    for (u32 x = 0; x < 12; ++x) {
        map.cells[x].place = SEEDLING_PLACE_MEADOW;
    }
    map.cells[5 * 12 + 1].obstacle = SEEDLING_OBSTACLE_TREE;
    map.cells[7 * 12 + 7].obstacle = SEEDLING_OBSTACLE_WEEDS;
    map.cells[3 * 12 + 3].solid = true;
    return map;
}

static seedling_cell *cell_at(seedling_state *state, u32 x, u32 y) {
    return &state->ground.cells[y * state->ground.width + x];
}

/* A garden a while on: something in every key of the file. */
static void played(seedling_state *state, const seedling_ground *map) {
    seedling_start(state, &TUNING, map, START, 1);
    state->money = 321;
    state->farmer.position = (rb_vec2){20.5f, 90.0f};
    state->farmer.facing = SEEDLING_FACING_LEFT;
    state->tools[SEEDLING_TOOL_CAN] = 2;
    state->tools[SEEDLING_TOOL_AXE] = 1;
    state->water = 17;
    state->seeds[SEEDLING_PLANT_TULIP] = 3;
    state->harvest[SEEDLING_PLANT_CARROT] = 7;
    state->gathered[SEEDLING_PLANT_CARROT] = 40;
    state->buildings[SEEDLING_BUILDING_SPRINKLER] = 2;
    state->unlocked[SEEDLING_PLANT_TULIP] = true;
    state->stall_level = 1;
    state->shelves[SEEDLING_PLANT_CARROT] = 4;
    state->stall_open = true;
    RB_EXPECT(seedling_open_lot(state, (seedling_spot){-1, 0}));
    cell_at(state, 1, 5)->obstacle = SEEDLING_OBSTACLE_NONE;
    cell_at(state, 9, 0)->wild = true;

    seedling_cell *thirsty = cell_at(state, 2, 5);
    *thirsty = (seedling_cell){
        .place = SEEDLING_PLACE_LAND, .hoed = true, .plant = SEEDLING_PLANT_TULIP, .grown = 0.25f};
    seedling_set_condition(&TUNING, thirsty, SEEDLING_CONDITION_THIRSTY, 0.5f);
    seedling_cell *dead = cell_at(state, 5, 5);
    dead->hoed = true;
    dead->plant = SEEDLING_PLANT_CARROT;
    dead->dead = true;
    seedling_cell *nearly = cell_at(state, 4, 5);
    nearly->hoed = true;
    nearly->plant = SEEDLING_PLANT_CARROT;
    nearly->grown = 0.99996f;
    cell_at(state, 6, 5)->hoed = true;
    cell_at(state, 6, 5)->building = SEEDLING_BUILDING_WELL;
}

/* The text of the garden, as in the file. */
static rb_json_writer *text_of(const seedling_state *state, const seedling_ground *map) {
    rb_json_writer *writer = rb_json_writer_create(
        &(rb_json_writer_desc){.capacity = SEEDLING_SAVE_MAX, .pretty = true});
    seedling_save_write(state, &g_hints, map, writer);
    return writer;
}

static bool read_with(rb_string text, const seedling_tuning *tuning, seedling_state *out) {
    seedling_ground map = the_map();
    rb_json_doc    *doc = rb_json_parse(text, NULL);
    bool            read =
        seedling_save_read(rb_json_get_root(doc), tuning, &map, START, 2, out, &g_hints_read);
    rb_json_free(doc);
    return read;
}

/* ============================================================================
 * The document
 * ========================================================================== */

RB_TEST(seedling_save, a_garden_comes_back_as_it_was) {
    static seedling_state state;
    static seedling_state read;
    seedling_ground       map = the_map();
    played(&state, &map);
    rb_json_writer *writer = text_of(&state, &map);
    RB_EXPECT(read_with(rb_json_writer_get_text(writer), &TUNING, &read));
    rb_json_writer_destroy(writer);

    RB_EXPECT_EQ_UINT(read.money, 321);
    RB_EXPECT_VEC2_NEAR(read.farmer.position, 20.5f, 90.0f, 0.0f);
    RB_EXPECT(read.farmer.facing == SEEDLING_FACING_LEFT);
    RB_EXPECT_EQ_UINT(read.water, 17);
    RB_EXPECT_EQ_UINT(read.stall_level, 1);
    RB_EXPECT(read.stall_open);
    RB_EXPECT_EQ_UINT(read.lots_bought, 1);
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        RB_EXPECT_EQ_UINT(read.seeds[plant], state.seeds[plant]);
        RB_EXPECT_EQ_UINT(read.harvest[plant], state.harvest[plant]);
        RB_EXPECT_EQ_UINT(read.gathered[plant], state.gathered[plant]);
        RB_EXPECT_EQ_UINT(read.shelves[plant], state.shelves[plant]);
        RB_EXPECT(read.unlocked[plant] == state.unlocked[plant]);
    }
    for (u32 tool = SEEDLING_TOOL_HANDS + 1; tool < SEEDLING_TOOL_COUNT; ++tool) {
        RB_EXPECT_EQ_UINT(read.tools[tool], state.tools[tool]);
    }
    RB_EXPECT_EQ_UINT(read.buildings[SEEDLING_BUILDING_SPRINKLER], 2);
    for (u32 i = 0; i < map.width * map.height; ++i) {
        const seedling_cell *was = &state.ground.cells[i];
        const seedling_cell *is = &read.ground.cells[i];
        RB_EXPECT(is->place == was->place && is->closed == was->closed && is->hoed == was->hoed);
        RB_EXPECT(is->wild == was->wild && is->obstacle == was->obstacle);
        RB_EXPECT(is->building == was->building && is->plant == was->plant);
        RB_EXPECT(is->dead == was->dead);
        RB_EXPECT_NEAR(is->grown, was->grown, 1e-4f);
        RB_EXPECT(was->dead || was->plant == SEEDLING_PLANT_NONE ||
                  fabsf(is->dry - was->dry) < 1e-2f);
    }
    /* About to ripen is not ripe. */
    RB_EXPECT(seedling_get_condition(&TUNING, cell_at(&read, 4, 5)) != SEEDLING_CONDITION_RIPE);
}

/* What was told is not told again; the one on screen, not told in full yet, is. */
RB_TEST(seedling_save, the_hints_told_are_kept_with_the_garden) {
    static seedling_state state;
    static seedling_state read;
    seedling_ground       map = the_map();
    played(&state, &map);
    for (u32 i = SEEDLING_HINT_NONE + 1; i < SEEDLING_HINT_COUNT; ++i) {
        g_hints.told[i] = i % 3;
    }
    g_hints.shown = SEEDLING_HINT_WATER;
    rb_json_writer *writer = text_of(&state, &map);
    RB_EXPECT(read_with(rb_json_writer_get_text(writer), &TUNING, &read));
    rb_json_writer_destroy(writer);
    for (u32 i = SEEDLING_HINT_NONE + 1; i < SEEDLING_HINT_COUNT; ++i) {
        RB_EXPECT_EQ_UINT(g_hints_read.told[i], i % 3);
    }
    RB_EXPECT(g_hints_read.shown == SEEDLING_HINT_NONE);
    /* A garden with none of them has nothing of the one read before it. */
    RB_EXPECT(read_with(RB_STRING("{\"version\": 1}"), &TUNING, &read));
    RB_EXPECT_EQ_UINT(g_hints_read.told[SEEDLING_HINT_KEYS], 0);
}

/* The map's own cells are not in it: a new garden is a few lines. */
RB_TEST(seedling_save, a_new_garden_has_no_cells) {
    static seedling_state state;
    seedling_ground       map = the_map();
    seedling_start(&state, &TUNING, &map, START, 1);
    rb_json_writer      *writer = text_of(&state, &map);
    rb_json_doc         *doc = rb_json_parse(rb_json_writer_get_text(writer), NULL);
    const rb_json_value *root = rb_json_get_root(doc);
    RB_EXPECT(rb_string_equals(rb_json_get_key(rb_json_first(root)), RB_STRING("version")));
    RB_EXPECT_EQ_UINT(rb_json_get_count(rb_json_find(root, RB_STRING("cells"))), 0);
    RB_EXPECT_EQ_UINT(rb_json_get_count(rb_json_find(root, RB_STRING("lots"))), 0);
    rb_json_free(doc);
    rb_json_writer_destroy(writer);
}

/* A plant half way through its thirst is there still when thirst lasts longer, or less. */
RB_TEST(seedling_save, other_numbers_leave_a_plant_as_far_as_it_was) {
    static seedling_state state;
    static seedling_state read;
    seedling_ground       map = the_map();
    played(&state, &map);
    rb_json_writer *writer = text_of(&state, &map);
    seedling_tuning other = TUNING;
    other.watered_seconds = 300.0f;
    other.thirsty_seconds = 10.0f;
    RB_EXPECT(read_with(rb_json_writer_get_text(writer), &other, &read));
    rb_json_writer_destroy(writer);
    const seedling_cell *cell = cell_at(&read, 2, 5);
    RB_EXPECT(seedling_get_condition(&other, cell) == SEEDLING_CONDITION_THIRSTY);
    RB_EXPECT_NEAR(cell->dry, 305.0f, 1e-2f);
    RB_EXPECT_NEAR(cell->grown, 0.25f, 0.0f);
}

/* ============================================================================
 * What may be in a file
 * ========================================================================== */

RB_TEST(seedling_save, what_is_not_there_is_as_in_a_new_garden) {
    static seedling_state read;
    RB_EXPECT(read_with(RB_STRING("{\"version\": 1}"), &TUNING, &read));
    RB_EXPECT_EQ_UINT(read.money, 0);
    RB_EXPECT_EQ_UINT(read.seeds[SEEDLING_PLANT_CARROT], 5);
    RB_EXPECT_EQ_UINT(read.water, 8);
    RB_EXPECT_EQ_UINT(read.tools[SEEDLING_TOOL_CAN], 1);
    RB_EXPECT(read.unlocked[SEEDLING_PLANT_CARROT] && !read.unlocked[SEEDLING_PLANT_TULIP]);
    RB_EXPECT_VEC2_NEAR(read.farmer.position, START.x, START.y, 0.0f);
}

/* Of a garden saved before they were counted: its customers go on asking for what they did. */
RB_TEST(seedling_save, without_what_was_gathered_the_unlocked_plants_are_asked_for) {
    static seedling_state read;
    RB_EXPECT(
        read_with(RB_STRING("{\"version\": 1, \"unlocked\": {\"tulip\": true}}"), &TUNING, &read));
    RB_EXPECT_EQ_UINT(read.gathered[SEEDLING_PLANT_TULIP], 100);
    RB_EXPECT_EQ_UINT(read.gathered[SEEDLING_PLANT_PUMPKIN], 0);
    RB_EXPECT(read_with(RB_STRING("{\"version\": 1, \"unlocked\": {\"tulip\": true},"
                                  " \"gathered\": {\"carrot\": 9}}"),
                        &TUNING, &read));
    RB_EXPECT_EQ_UINT(read.gathered[SEEDLING_PLANT_CARROT], 9);
    RB_EXPECT_EQ_UINT(read.gathered[SEEDLING_PLANT_TULIP], 0);
}

RB_TEST(seedling_save, what_is_no_save_of_this_game_is_refused) {
    static seedling_state read;
    RB_EXPECT(!read_with(RB_STRING("{\"money\": 40}"), &TUNING, &read));
    RB_EXPECT_EQ_UINT(read.money, 0);
    RB_EXPECT(!read_with(RB_STRING("{\"version\": 2, \"money\": 40}"), &TUNING, &read));
    RB_EXPECT(!read_with(RB_STRING("[1]"), &TUNING, &read));
    RB_EXPECT(!read_with(RB_STRING("{\"version\": 1, "), &TUNING, &read));
}

RB_TEST(seedling_save, what_cannot_be_is_brought_back_within_the_rules) {
    static seedling_state read;
    RB_EXPECT(read_with(
        RB_STRING("{\"version\": 1, \"money\": 5000000, \"water\": 60,"
                  " \"tools\": {\"can\": 0, \"axe\": 9},"
                  " \"stall\": {\"level\": 0, \"open\": true},"
                  " \"unlocked\": {\"carrot\": false},"
                  " \"farmer\": {\"x\": 56, \"y\": 56, \"facing\": \"north\"},"
                  " \"lots\": [{\"x\": 0, \"y\": 0}, {\"x\": 2000000000, \"y\": 1}],"
                  " \"cells\": [{\"x\": -1, \"y\": 5, \"hoed\": true},"
                  "  {\"x\": 1, \"y\": 5, \"hoed\": true},"
                  "  {\"x\": 3, \"y\": 0, \"hoed\": true, \"plant\": \"carrot\"},"
                  "  {\"x\": 4, \"y\": 4, \"hoed\": true, \"plant\": \"rose\"},"
                  "  {\"x\": 5, \"y\": 4, \"plant\": \"carrot\"},"
                  "  {\"x\": 6, \"y\": 4, \"hoed\": true, \"plant\": \"carrot\", \"grown\": 7,"
                  "   \"condition\": \"growing\"},"
                  "  {\"x\": 7, \"y\": 4, \"hoed\": true, \"plant\": \"carrot\","
                  "   \"building\": \"well\"},"
                  "  {\"x\": 4, \"y\": 5, \"hoed\": true, \"plant\": \"carrot\"}]}"),
        &TUNING, &read));
    RB_EXPECT_EQ_UINT(read.money, SEEDLING_MOST);
    RB_EXPECT_EQ_UINT(read.tools[SEEDLING_TOOL_CAN], 1);
    RB_EXPECT_EQ_UINT(read.tools[SEEDLING_TOOL_AXE], seedling_tool_top_level(SEEDLING_TOOL_AXE));
    RB_EXPECT_EQ_UINT(read.water, 8);
    RB_EXPECT_EQ_UINT(read.stall_level, 0);
    RB_EXPECT(!read.stall_open); /* nothing on its shelves */
    RB_EXPECT(read.unlocked[SEEDLING_PLANT_CARROT]);
    RB_EXPECT_VEC2_NEAR(read.farmer.position, START.x, START.y, 0.0f); /* that cell is solid */
    RB_EXPECT(read.farmer.facing == SEEDLING_FACING_DOWN);
    RB_EXPECT_EQ_UINT(read.lots_bought, 0);
    RB_EXPECT(!cell_at(&read, 1, 5)->hoed); /* in a lot not bought */
    RB_EXPECT(!cell_at(&read, 3, 0)->hoed && cell_at(&read, 3, 0)->plant == SEEDLING_PLANT_NONE);
    RB_EXPECT(cell_at(&read, 4, 4)->hoed && cell_at(&read, 4, 4)->plant == SEEDLING_PLANT_NONE);
    RB_EXPECT(cell_at(&read, 5, 4)->plant == SEEDLING_PLANT_NONE);
    RB_EXPECT(seedling_get_condition(&TUNING, cell_at(&read, 6, 4)) == SEEDLING_CONDITION_RIPE);
    RB_EXPECT(cell_at(&read, 7, 4)->building == SEEDLING_BUILDING_WELL);
    RB_EXPECT(cell_at(&read, 7, 4)->plant == SEEDLING_PLANT_NONE);
    RB_EXPECT(seedling_get_condition(&TUNING, cell_at(&read, 4, 5)) == SEEDLING_CONDITION_THIRSTY);
}

/* The last one counts, whole: a plant in soil not hoed, or with a well on it, cannot be. */
RB_TEST(seedling_save, a_cell_that_comes_twice_is_not_a_mix) {
    static seedling_state read;
    RB_EXPECT(read_with(RB_STRING("{\"version\": 1, \"cells\": ["
                                  "{\"x\": 4, \"y\": 4, \"hoed\": true, \"plant\": \"carrot\"},"
                                  "{\"x\": 4, \"y\": 4},"
                                  "{\"x\": 5, \"y\": 4, \"hoed\": true, \"plant\": \"carrot\"},"
                                  "{\"x\": 5, \"y\": 4, \"hoed\": true, \"building\": \"well\"}]}"),
                        &TUNING, &read));
    RB_EXPECT(!cell_at(&read, 4, 4)->hoed && cell_at(&read, 4, 4)->plant == SEEDLING_PLANT_NONE);
    RB_EXPECT(cell_at(&read, 5, 4)->building == SEEDLING_BUILDING_WELL);
    RB_EXPECT(cell_at(&read, 5, 4)->plant == SEEDLING_PLANT_NONE);
}

RB_TEST(seedling_save, a_minute_between_two_or_less_after_a_failure) {
    RB_EXPECT(!seedling_save_is_due(59.9, false) && seedling_save_is_due(60.0, false));
    RB_EXPECT(!seedling_save_is_due(9.9, true) && seedling_save_is_due(10.0, true));
}

/* ============================================================================
 * The file and its copy
 * ========================================================================== */

/* Under the current directory, never the player's saves; each test has a folder of its own. */
#define SAVES "test_seedling_saves"

/* What an earlier run left there is removed. */
static void saves_begin(rb_string folder) {
    static const char *const FILES[] = {"save_1.json", "save_1.backup.json", "save_1.unread.json",
                                        "save_2.json", "save_2.backup.json", "save_2.unread.json"};
    RB_EXPECT(rb_file_set_saves_dir(folder));
    for (u32 i = 0; i < RB_ARRAY_COUNT(FILES); ++i) {
        char path[128];
        snprintf(path, sizeof(path), RB_STRING_FMT "/%s", RB_STRING_ARG(folder), FILES[i]);
        rb_os_file_remove(path);
    }
}

static void put_file(rb_string path, rb_string text) {
    RB_EXPECT(rb_file_write(path, text.data, text.length,
                            &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES}));
}

static seedling_saved load(seedling_state *out) {
    seedling_ground map = the_map();
    return seedling_save_load(0, &TUNING, &map, START, 2, out, &g_hints_read);
}

RB_TEST(seedling_save, a_first_run_finds_nothing) {
    static seedling_state read;
    saves_begin(RB_STRING(SAVES "_none"));
    RB_EXPECT(load(&read) == SEEDLING_SAVED_NOTHING);
    RB_EXPECT_EQ_UINT(read.seeds[SEEDLING_PLANT_CARROT], 5);
}

RB_TEST(seedling_save, a_damaged_save_leaves_the_one_before_it) {
    static seedling_state state;
    static seedling_state read;
    saves_begin(RB_STRING(SAVES "_damaged"));
    seedling_ground map = the_map();
    played(&state, &map);
    RB_EXPECT(seedling_save_store(0, &state, &g_hints, &map, false));
    RB_EXPECT(load(&read) == SEEDLING_SAVED_GAME); /* and its copy is made */
    RB_EXPECT_EQ_UINT(read.money, 321);

    /* Twice: finding it damaged does not put it in the copy's place. */
    put_file(RB_STRING("save_1.json"), RB_STRING("{\"version\": 1, \"mon"));
    for (u32 i = 0; i < 2; ++i) {
        RB_EXPECT(load(&read) == SEEDLING_SAVED_COPY);
        RB_EXPECT_EQ_UINT(read.money, 321);
    }
    put_file(RB_STRING("save_1.backup.json"), RB_STRING("not a save"));
    RB_EXPECT(load(&read) == SEEDLING_SAVED_LOST);
    RB_EXPECT_EQ_UINT(read.money, 0);
}

/* It may be a good one, of a later version: the next save must not be the end of it. */
RB_TEST(seedling_save, a_save_not_read_is_kept_aside) {
    static seedling_state state;
    static seedling_state read;
    saves_begin(RB_STRING(SAVES "_unread"));
    seedling_ground map = the_map();
    played(&state, &map);
    const rb_string later = RB_STRING("{\"version\": 2, \"money\": 700}");
    put_file(RB_STRING("save_1.json"), later);
    RB_EXPECT(load(&read) == SEEDLING_SAVED_LOST);
    RB_EXPECT(seedling_save_store(0, &state, &g_hints, &map, true));
    RB_EXPECT(load(&read) == SEEDLING_SAVED_GAME);
    rb_file_data kept;
    RB_REQUIRE(rb_file_read(RB_STRING("save_1.unread.json"),
                            &(rb_file_read_desc){.root = RB_FILE_ROOT_SAVES}, &kept));
    RB_EXPECT(rb_string_equals(rb_file_data_get_text(&kept), later));
    rb_file_data_free(&kept);
}

/* Each its own: another garden, begun or damaged, takes nothing from the first. */
RB_TEST(seedling_save, a_slot_leaves_the_others_as_they_are) {
    static seedling_state state;
    static seedling_state read;
    saves_begin(RB_STRING(SAVES "_slots"));
    seedling_ground map = the_map();
    played(&state, &map);
    RB_EXPECT(seedling_save_store(0, &state, &g_hints, &map, true));
    RB_EXPECT(seedling_save_load(1, &TUNING, &map, START, 2, &read, &g_hints_read) ==
              SEEDLING_SAVED_NOTHING);
    state.money = 7;
    RB_EXPECT(seedling_save_store(1, &state, &g_hints, &map, true));
    RB_EXPECT(load(&read) == SEEDLING_SAVED_GAME);
    RB_EXPECT_EQ_UINT(read.money, 321);
    RB_EXPECT(seedling_save_load(1, &TUNING, &map, START, 2, &read, &g_hints_read) ==
              SEEDLING_SAVED_GAME);
    RB_EXPECT_EQ_UINT(read.money, 7);
    put_file(RB_STRING("save_2.json"), RB_STRING("not a save"));
    RB_EXPECT(seedling_save_load(1, &TUNING, &map, START, 2, &read, &g_hints_read) ==
              SEEDLING_SAVED_COPY);
    RB_EXPECT(load(&read) == SEEDLING_SAVED_GAME);
}

RB_TEST(seedling_save, a_slot_tells_of_a_garden_only_when_it_has_one) {
    static seedling_state state;
    state = (seedling_state){.money = 40, .lots_bought = 2};
    seedling_slot slot = seedling_slot_describe(SEEDLING_SAVED_COPY, &state);
    RB_EXPECT(slot.saved == SEEDLING_SAVED_COPY && slot.money == 40 && slot.lots == 3);
    slot = seedling_slot_describe(SEEDLING_SAVED_LOST, &state);
    RB_EXPECT(slot.saved == SEEDLING_SAVED_LOST && slot.money == 0 && slot.lots == 0);
}

/* As large as a garden can be: every cell planted, all of it in the file. */
RB_TEST(seedling_save, the_largest_garden_has_room) {
    static seedling_state  state;
    static seedling_state  read;
    static seedling_ground map;
    map = (seedling_ground){.width = 64, .height = 48, .land = {{0, 0}, 64, 48}};
    for (u32 i = 0; i < SEEDLING_MAX_CELLS; ++i) {
        map.cells[i].place = SEEDLING_PLACE_LAND;
        map.cells[i].obstacle = SEEDLING_OBSTACLE_STONE;
    }
    seedling_start(&state, &TUNING, &map, START, 1);
    for (u32 i = 0; i < SEEDLING_MAX_CELLS; ++i) {
        seedling_cell *cell = &state.ground.cells[i];
        cell->obstacle = SEEDLING_OBSTACLE_NONE;
        cell->hoed = true;
        cell->plant = SEEDLING_PLANT_PUMPKIN;
        cell->grown = 0.123456789f + (f32)i * 1e-7f;
        cell->dry = 1.23456789f + (f32)i * 1e-3f;
    }
    saves_begin(RB_STRING(SAVES "_largest"));
    RB_EXPECT(seedling_save_store(0, &state, &g_hints, &map, false));
    RB_EXPECT(seedling_save_load(0, &TUNING, &map, START, 2, &read, &g_hints_read) ==
              SEEDLING_SAVED_GAME);
    for (u32 i = 0; i < SEEDLING_MAX_CELLS; ++i) {
        RB_EXPECT(read.ground.cells[i].plant == SEEDLING_PLANT_PUMPKIN);
    }
}

/* A folder where the file goes first stands for a disk that refuses it. */
RB_TEST(seedling_save, a_save_refused_is_known_and_the_one_before_it_stays) {
    static seedling_state state;
    static seedling_state read;
    const char           *in_the_way = SAVES "_refused/save_1.json.tmp";
    rb_test_remove_folders(in_the_way);
    saves_begin(RB_STRING(SAVES "_refused"));
    seedling_ground map = the_map();
    played(&state, &map);
    RB_EXPECT(seedling_save_store(0, &state, &g_hints, &map, true));
    RB_EXPECT(seedling_save_get_state(0) == RB_FILE_WRITE_DONE);

    rb_os_dir_create(in_the_way);
    state.money = 999;
    RB_EXPECT(!seedling_save_store(0, &state, &g_hints, &map, true));
    RB_EXPECT(seedling_save_get_state(0) == RB_FILE_WRITE_FAILED);
    RB_EXPECT(seedling_save_store(0, &state, &g_hints, &map,
                                  false)); /* accepted; then the disk is asked */
    RB_EXPECT(load(&read) == SEEDLING_SAVED_GAME);
    RB_EXPECT_EQ_UINT(read.money, 321);
    RB_EXPECT(
        seedling_save_store(1, &state, &g_hints, &map, true)); /* another slot's file is well */
    RB_EXPECT(seedling_save_get_state(1) == RB_FILE_WRITE_DONE);
    RB_EXPECT(seedling_save_get_state(0) == RB_FILE_WRITE_FAILED);

    rb_test_remove_folders(in_the_way);
    RB_EXPECT(seedling_save_store(0, &state, &g_hints, &map, true));
    RB_EXPECT(seedling_save_get_state(0) == RB_FILE_WRITE_DONE);
}

/* The garden played last; without one there, the first there is. */
RB_TEST(seedling_save, the_slot_to_go_on_with_has_a_garden) {
    seedling_slot slots[SEEDLING_SLOT_COUNT] = {0};
    RB_EXPECT_EQ_UINT(seedling_slot_choose(slots, 2), 2);
    slots[1].saved = SEEDLING_SAVED_COPY;
    slots[2].saved = SEEDLING_SAVED_LOST;
    RB_EXPECT_EQ_UINT(seedling_slot_choose(slots, 0), 1);
    RB_EXPECT_EQ_UINT(seedling_slot_choose(slots, 2), 1);
    slots[0].saved = SEEDLING_SAVED_GAME;
    RB_EXPECT_EQ_UINT(seedling_slot_choose(slots, 1), 1);
    RB_EXPECT_EQ_UINT(seedling_slot_choose(slots, 2), 0);
}
