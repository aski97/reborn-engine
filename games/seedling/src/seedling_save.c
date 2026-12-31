/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The garden to a JSON document and back, the file and its copy. */
#include "seedling_save.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/core/clock.h>
#include <reborn/core/log.h>

#include "seedling_names.h"

/* A slot's files, under the saves root: <user data>/reborn/seedling/, or --save-dir. */
static const struct {
    rb_string save;
    rb_string copy;
    rb_string unread; /* a save that could not be read, kept from the next one */
} SAVE_FILES[SEEDLING_SLOT_COUNT] = {
    {RB_STRING("save_1.json"), RB_STRING("save_1.backup.json"), RB_STRING("save_1.unread.json")},
    {RB_STRING("save_2.json"), RB_STRING("save_2.backup.json"), RB_STRING("save_2.unread.json")},
    {RB_STRING("save_3.json"), RB_STRING("save_3.backup.json"), RB_STRING("save_3.unread.json")},
};

#define SAVE_SECONDS       60.0
#define SAVE_RETRY_SECONDS 10.0

/*
 * Written first in the file. It changes only when a key changes meaning: a
 * key added reads as its default from older files.
 */
#define SAVE_VERSION 1u

/* ============================================================================
 * Names
 * ========================================================================== */

/* By name in the file, not by number: more plants or tools may come between these. */
typedef rb_string (*save_name)(u32 value);

static rb_string save_plant(u32 value) {
    return seedling_plant_name((seedling_plant)value);
}

static rb_string save_tool(u32 value) {
    return seedling_tool_name((seedling_tool)value);
}

static rb_string save_building(u32 value) {
    return seedling_building_name((seedling_building)value);
}

static rb_string save_hint(u32 value) {
    return seedling_hint_name((seedling_hint)value);
}

static rb_string save_condition(u32 value) {
    return seedling_condition_name((seedling_condition)value);
}

static rb_string save_facing(u32 value) {
    return seedling_facing_name((seedling_facing)value);
}

/* The value from `first` to before `count` whose name is in `json`; `other` when none is. */
static u32 save_find_name(const rb_json_value *json, save_name name, u32 first, u32 count,
                          u32 other) {
    rb_string text = rb_json_get_string(json, RB_STRING(""));
    for (u32 i = first; i < count; ++i) {
        if (rb_string_equals(text, name(i))) {
            return i;
        }
    }
    return other;
}

/* ============================================================================
 * Writing
 * ========================================================================== */

/* An object with a count for each name; the first value, "none", has none. */
static void save_write_counts(rb_json_writer *writer, rb_string key, save_name name, u32 count,
                              const u32 *counts) {
    rb_json_write_object_begin(writer, key);
    for (u32 i = 1; i < count; ++i) {
        rb_json_write_u64(writer, name(i), counts[i]);
    }
    rb_json_write_object_end(writer);
}

static void save_write_spot(rb_json_writer *writer, seedling_spot spot) {
    rb_json_write_i64(writer, RB_STRING("x"), spot.x);
    rb_json_write_i64(writer, RB_STRING("y"), spot.y);
}

/* The lots whose fence is gone. */
static void save_write_lots(rb_json_writer *writer, const seedling_ground *ground,
                            const seedling_ground *map) {
    const seedling_land *land = &map->land;
    rb_json_write_array_begin(writer, RB_STRING("lots"));
    for (u32 i = 0; i < map->width * map->height; ++i) {
        if (!map->cells[i].closed || ground->cells[i].closed) {
            continue;
        }
        seedling_spot spot = {(i32)(i % map->width), (i32)(i / map->width)};
        seedling_spot lot = seedling_lot_at(map, spot);
        /* Once each: at its first cell. */
        if (spot.x == land->first.x + lot.x * land->width &&
            spot.y == land->first.y + lot.y * land->height) {
            rb_json_write_object_begin(writer, RB_STRING_NONE);
            save_write_spot(writer, lot);
            rb_json_write_object_end(writer);
        }
    }
    rb_json_write_array_end(writer);
}

/*
 * Four decimals of what goes from 0 to 1: hundredths of a second of a plant's life. More would be
 * noise to read, and time in the step that saves. Never up: a plant about to ripen is not ripe.
 */
static f32 save_part(f32 part) {
    return floorf(part * 10000.0f) / 10000.0f;
}

static void save_write_plant(rb_json_writer *writer, const seedling_tuning *tuning,
                             const seedling_cell *cell) {
    seedling_condition condition = seedling_get_condition(tuning, cell);
    rb_json_write_string(writer, RB_STRING("plant"), seedling_plant_name(cell->plant));
    rb_json_write_f32(writer, RB_STRING("grown"), save_part(cell->grown));
    rb_json_write_string(writer, RB_STRING("condition"), seedling_condition_name(condition));
    if (condition != SEEDLING_CONDITION_DEAD && condition != SEEDLING_CONDITION_RIPE) {
        rb_json_write_f32(writer, RB_STRING("part"),
                          save_part(seedling_get_condition_part(tuning, cell)));
    }
}

/* What the game made of the map's cells, those it left alone apart. */
static void save_write_cells(rb_json_writer *writer, const seedling_state *state,
                             const seedling_ground *map) {
    rb_json_write_array_begin(writer, RB_STRING("cells"));
    for (u32 i = 0; i < map->width * map->height; ++i) {
        const seedling_cell *cell = &state->ground.cells[i];
        bool                 cleared = map->cells[i].obstacle != SEEDLING_OBSTACLE_NONE &&
                                       cell->obstacle == SEEDLING_OBSTACLE_NONE;
        if (!cleared && !cell->hoed && !cell->wild) {
            continue;
        }
        rb_json_write_object_begin(writer, RB_STRING_NONE);
        save_write_spot(writer, (seedling_spot){(i32)(i % map->width), (i32)(i / map->width)});
        if (cleared) {
            rb_json_write_bool(writer, RB_STRING("cleared"), true);
        }
        if (cell->hoed) {
            rb_json_write_bool(writer, RB_STRING("hoed"), true);
        }
        if (cell->wild) {
            rb_json_write_bool(writer, RB_STRING("wild_seeds"), true);
        }
        if (cell->building != SEEDLING_BUILDING_NONE) {
            rb_json_write_string(writer, RB_STRING("building"),
                                 seedling_building_name(cell->building));
        }
        if (cell->plant != SEEDLING_PLANT_NONE) {
            save_write_plant(writer, &state->tuning, cell);
        }
        rb_json_write_object_end(writer);
    }
    rb_json_write_array_end(writer);
}

void seedling_save_write(const seedling_state *state, const seedling_hints *hints,
                         const seedling_ground *map, rb_json_writer *writer) {
    RB_ASSERT(state != NULL && hints != NULL && map != NULL && writer != NULL);
    RB_ASSERT(state->ground.width == map->width && state->ground.height == map->height);
    rb_json_write_object_begin(writer, RB_STRING_NONE);
    rb_json_write_u64(writer, RB_STRING("version"), SAVE_VERSION);
    rb_json_write_u64(writer, RB_STRING("money"), state->money);

    rb_json_write_object_begin(writer, RB_STRING("farmer"));
    rb_json_write_f32(writer, RB_STRING("x"), state->farmer.position.x);
    rb_json_write_f32(writer, RB_STRING("y"), state->farmer.position.y);
    rb_json_write_string(writer, RB_STRING("facing"), seedling_facing_name(state->farmer.facing));
    rb_json_write_object_end(writer);

    rb_json_write_u64(writer, RB_STRING("water"), state->water);
    save_write_counts(writer, RB_STRING("tools"), save_tool, SEEDLING_TOOL_COUNT, state->tools);
    save_write_counts(writer, RB_STRING("seeds"), save_plant, SEEDLING_PLANT_COUNT, state->seeds);
    save_write_counts(writer, RB_STRING("harvest"), save_plant, SEEDLING_PLANT_COUNT,
                      state->harvest);
    save_write_counts(writer, RB_STRING("gathered"), save_plant, SEEDLING_PLANT_COUNT,
                      state->gathered);
    save_write_counts(writer, RB_STRING("buildings"), save_building, SEEDLING_BUILDING_COUNT,
                      state->buildings);

    rb_json_write_object_begin(writer, RB_STRING("unlocked"));
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        rb_json_write_bool(writer, save_plant(plant), state->unlocked[plant]);
    }
    rb_json_write_object_end(writer);

    rb_json_write_object_begin(writer, RB_STRING("stall"));
    rb_json_write_u64(writer, RB_STRING("level"), state->stall_level + 1u);
    rb_json_write_bool(writer, RB_STRING("open"), state->stall_open);
    save_write_counts(writer, RB_STRING("shelves"), save_plant, SEEDLING_PLANT_COUNT,
                      state->shelves);
    rb_json_write_object_end(writer);

    save_write_counts(writer, RB_STRING("hints"), save_hint, SEEDLING_HINT_COUNT, hints->told);
    save_write_lots(writer, &state->ground, map);
    save_write_cells(writer, state, map);
    rb_json_write_object_end(writer);
}

/* ============================================================================
 * Reading
 * ========================================================================== */

static u32 save_read_count(const rb_json_value *object, rb_string key, u32 other, u32 most) {
    u32 count = rb_json_get_u32(rb_json_find(object, key), other);
    return count < most ? count : most;
}

static void save_read_counts(const rb_json_value *object, save_name name, u32 count, u32 *out) {
    for (u32 i = 1; i < count; ++i) {
        out[i] = save_read_count(object, name(i), out[i], SEEDLING_MOST);
    }
}

static void save_read_farmer(const rb_json_value *json, seedling_state *out) {
    const seedling_ground *ground = &out->ground;
    seedling_farmer       *farmer = &out->farmer;
    rb_vec2                at = {rb_json_get_f32(rb_json_find(json, RB_STRING("x")), -1.0f),
                                 rb_json_get_f32(rb_json_find(json, RB_STRING("y")), -1.0f)};
    /* Outside the garden, or where the map has now a wall, it would be stuck: back to the start. */
    bool inside = at.x >= 0.0f && at.x < (f32)ground->width * SEEDLING_CELL && at.y >= 0.0f &&
                  at.y < (f32)ground->height * SEEDLING_CELL;
    if (inside && !seedling_is_solid(ground, (seedling_spot){(i32)(at.x / SEEDLING_CELL),
                                                             (i32)(at.y / SEEDLING_CELL)})) {
        farmer->position = at;
    }
    farmer->facing = (seedling_facing)save_find_name(rb_json_find(json, RB_STRING("facing")),
                                                     save_facing, SEEDLING_FACING_DOWN,
                                                     SEEDLING_FACING_RIGHT + 1u, farmer->facing);
}

static void save_read_goods(const rb_json_value *root, seedling_state *out) {
    out->money = save_read_count(root, RB_STRING("money"), out->money, SEEDLING_MOST);
    const rb_json_value *tools = rb_json_find(root, RB_STRING("tools"));
    for (u32 tool = SEEDLING_TOOL_HANDS + 1; tool < SEEDLING_TOOL_COUNT; ++tool) {
        out->tools[tool] = save_read_count(tools, save_tool(tool), out->tools[tool],
                                           seedling_tool_top_level((seedling_tool)tool));
    }
    if (out->tools[SEEDLING_TOOL_CAN] == 0) {
        out->tools[SEEDLING_TOOL_CAN] = 1; /* never without one */
    }
    out->water = save_read_count(root, RB_STRING("water"), out->water, seedling_can_room(out));
    save_read_counts(rb_json_find(root, RB_STRING("seeds")), save_plant, SEEDLING_PLANT_COUNT,
                     out->seeds);
    save_read_counts(rb_json_find(root, RB_STRING("harvest")), save_plant, SEEDLING_PLANT_COUNT,
                     out->harvest);
    save_read_counts(rb_json_find(root, RB_STRING("buildings")), save_building,
                     SEEDLING_BUILDING_COUNT, out->buildings);
    const rb_json_value *unlocked = rb_json_find(root, RB_STRING("unlocked"));
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        out->unlocked[plant] = out->unlocked[plant] ||
                               rb_json_get_bool(rb_json_find(unlocked, save_plant(plant)), false);
    }
    const rb_json_value *gathered = rb_json_find(root, RB_STRING("gathered"));
    save_read_counts(gathered, save_plant, SEEDLING_PLANT_COUNT, out->gathered);
    if (gathered == NULL) {
        /* Of when customers asked for all that was unlocked: they go on. */
        for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
            out->gathered[plant] =
                out->unlocked[plant] ? out->tuning.plants[plant].wanted_full_after : 0;
        }
    }

    const rb_json_value *stall = rb_json_find(root, RB_STRING("stall"));
    u32 level = save_read_count(stall, RB_STRING("level"), 1, SEEDLING_STALL_LEVELS);
    out->stall_level = level > 0 ? level - 1 : 0;
    save_read_counts(rb_json_find(stall, RB_STRING("shelves")), save_plant, SEEDLING_PLANT_COUNT,
                     out->shelves);
    out->stall_open = seedling_count_shelved(out) > 0 &&
                      rb_json_get_bool(rb_json_find(stall, RB_STRING("open")), false);
}

/* False when it has no place there: outside the garden, or on what is not to be worked. */
static bool save_read_cell(const rb_json_value *json, const seedling_ground *map,
                           seedling_state *out) {
    seedling_ground *ground = &out->ground;
    i64              x = rb_json_get_i64(rb_json_find(json, RB_STRING("x")), -1);
    i64              y = rb_json_get_i64(rb_json_find(json, RB_STRING("y")), -1);
    if (x < 0 || y < 0 || x >= (i64)ground->width || y >= (i64)ground->height) {
        return false;
    }
    seedling_cell *cell = &ground->cells[(u32)y * ground->width + (u32)x];
    if (cell->solid || cell->closed) {
        return false;
    }
    /* From the map's again: of a cell that comes twice, the two would mix. */
    *cell = map->cells[(u32)y * ground->width + (u32)x];
    cell->closed = false;
    if (cell->place == SEEDLING_PLACE_MEADOW) {
        cell->wild = rb_json_get_bool(rb_json_find(json, RB_STRING("wild_seeds")), false);
        return true;
    }
    if (cell->place != SEEDLING_PLACE_LAND) {
        return false;
    }
    cell->hoed = rb_json_get_bool(rb_json_find(json, RB_STRING("hoed")), false);
    if (cell->hoed || rb_json_get_bool(rb_json_find(json, RB_STRING("cleared")), false)) {
        cell->obstacle = SEEDLING_OBSTACLE_NONE;
    }
    if (!cell->hoed) {
        return true;
    }
    cell->building = (seedling_building)save_find_name(
        rb_json_find(json, RB_STRING("building")), save_building, SEEDLING_BUILDING_NONE + 1u,
        SEEDLING_BUILDING_COUNT, SEEDLING_BUILDING_NONE);
    u32 plant = save_find_name(rb_json_find(json, RB_STRING("plant")), save_plant,
                               SEEDLING_PLANT_NONE + 1u, SEEDLING_PLANT_COUNT, SEEDLING_PLANT_NONE);
    if (plant == SEEDLING_PLANT_NONE || cell->building != SEEDLING_BUILDING_NONE) {
        return true;
    }
    cell->plant = (seedling_plant)plant;
    cell->grown =
        rb_clamp(rb_json_get_f32(rb_json_find(json, RB_STRING("grown")), 0.0f), 0.0f, 1.0f);
    /* Without a condition it is thirsty, as one just planted. */
    seedling_set_condition(&out->tuning, cell,
                           (seedling_condition)save_find_name(
                               rb_json_find(json, RB_STRING("condition")), save_condition,
                               SEEDLING_CONDITION_GROWING, SEEDLING_CONDITION_RIPE + 1u,
                               SEEDLING_CONDITION_THIRSTY),
                           rb_json_get_f32(rb_json_find(json, RB_STRING("part")), 0.0f));
    return true;
}

bool seedling_save_read(const rb_json_value *root, const seedling_tuning *tuning,
                        const seedling_ground *map, rb_vec2 start, u64 seed, seedling_state *out,
                        seedling_hints *hints) {
    RB_ASSERT(hints != NULL);
    seedling_start(out, tuning, map, start, seed);
    *hints = (seedling_hints){0};
    u32 version = rb_json_get_u32(rb_json_find(root, RB_STRING("version")), 0);
    if (version == 0 || version > SAVE_VERSION) {
        RB_LOG_ERROR("Save: %s", version == 0 ? "it has no version: it is not one of the game's"
                                              : "it is of a later version of the game");
        return false;
    }
    save_read_goods(root, out);
    save_read_counts(rb_json_find(root, RB_STRING("hints")), save_hint, SEEDLING_HINT_COUNT,
                     hints->told);
    /* The lots before their cells, and those before the farmer, who may stand on one. */
    u32 lots_lost = 0;
    for (const rb_json_value *lot = rb_json_first(rb_json_find(root, RB_STRING("lots")));
         lot != NULL; lot = rb_json_next(lot)) {
        i64 x = rb_json_get_i64(rb_json_find(lot, RB_STRING("x")), 0);
        i64 y = rb_json_get_i64(rb_json_find(lot, RB_STRING("y")), 0);
        if (x < -(i64)map->width || x > (i64)map->width || y < -(i64)map->height ||
            y > (i64)map->height || !seedling_open_lot(out, (seedling_spot){(i32)x, (i32)y})) {
            ++lots_lost;
        }
        if (lots_lost > map->width * map->height) {
            break; /* more than there can be: each takes a look at the whole garden */
        }
    }
    if (lots_lost > 0) {
        RB_LOG_WARN("Save: %u lots are not there to buy, left out", lots_lost);
    }
    u32 lost = 0;
    for (const rb_json_value *cell = rb_json_first(rb_json_find(root, RB_STRING("cells")));
         cell != NULL; cell = rb_json_next(cell)) {
        lost += save_read_cell(cell, map, out) ? 0u : 1u;
    }
    if (lost > 0) {
        RB_LOG_WARN("Save: %u cells are not where the map has soil, left out", lost);
    }
    save_read_farmer(rb_json_find(root, RB_STRING("farmer")), out);
    return true;
}

/* ============================================================================
 * Files
 * ========================================================================== */

bool seedling_saved_has_game(seedling_saved saved) {
    return saved == SEEDLING_SAVED_GAME || saved == SEEDLING_SAVED_COPY;
}

rb_string seedling_saved_name(seedling_saved saved) {
    switch (saved) {
    case SEEDLING_SAVED_NOTHING:
        return RB_STRING("nothing");
    case SEEDLING_SAVED_GAME:
        return RB_STRING("game");
    case SEEDLING_SAVED_COPY:
        return RB_STRING("copy");
    case SEEDLING_SAVED_LOST:
        return RB_STRING("lost");
    }
    return RB_STRING("unknown");
}

seedling_slot seedling_slot_describe(seedling_saved saved, const seedling_state *state) {
    RB_ASSERT(state != NULL);
    if (!seedling_saved_has_game(saved)) {
        return (seedling_slot){.saved = saved};
    }
    return (seedling_slot){.saved = saved, .money = state->money, .lots = state->lots_bought + 1};
}

u32 seedling_slot_choose(const seedling_slot *slots, u32 last) {
    RB_ASSERT(slots != NULL && last < SEEDLING_SLOT_COUNT);
    if (seedling_saved_has_game(slots[last].saved)) {
        return last;
    }
    for (u32 slot = 0; slot < SEEDLING_SLOT_COUNT; ++slot) {
        if (seedling_saved_has_game(slots[slot].saved)) {
            return slot;
        }
    }
    return last;
}

/* How a file was found. */
typedef enum save_found {
    SAVE_FOUND_NONE,
    SAVE_FOUND_GOOD,
    SAVE_FOUND_BAD, /* logged */
} save_found;

/* Another program may have it open for a moment: an antivirus, a copy to the cloud. */
#define SAVE_OPEN_TRIES 5u
#define SAVE_OPEN_PAUSE (200 * RB_NS_PER_MS)

static bool save_open_file(rb_string path, rb_file_data *bytes) {
    rb_file_read_desc file = {
        .root = RB_FILE_ROOT_SAVES, .max_size = SEEDLING_SAVE_MAX, .optional = true};
    for (u32 i = 1; !rb_file_read(path, &file, bytes); ++i) {
        if (i == SAVE_OPEN_TRIES) {
            return false;
        }
        rb_time_sleep(SAVE_OPEN_PAUSE);
    }
    return true;
}

/* `bytes`, to be freed, are there whenever the file could be opened, good or not. */
static save_found save_read_file(rb_string path, const seedling_tuning *tuning,
                                 const seedling_ground *map, rb_vec2 start, u64 seed,
                                 seedling_state *out, seedling_hints *hints, rb_file_data *bytes) {
    if (!save_open_file(path, bytes)) {
        return SAVE_FOUND_BAD;
    }
    if (bytes->bytes == NULL) {
        return SAVE_FOUND_NONE;
    }
    rb_json_doc *doc =
        rb_json_parse(rb_file_data_get_text(bytes), &(rb_json_parse_desc){.name = path});
    bool good = doc != NULL &&
                seedling_save_read(rb_json_get_root(doc), tuning, map, start, seed, out, hints);
    rb_json_free(doc);
    if (!good) {
        return SAVE_FOUND_BAD;
    }
    RB_LOG_INFO("Save: money %u, %u lots, from \"" RB_STRING_FMT "\"", out->money, out->lots_bought,
                RB_STRING_ARG(path));
    return SAVE_FOUND_GOOD;
}

seedling_saved seedling_save_load(u32 slot, const seedling_tuning *tuning,
                                  const seedling_ground *map, rb_vec2 start, u64 seed,
                                  seedling_state *out, seedling_hints *hints) {
    RB_ASSERT(slot < SEEDLING_SLOT_COUNT && tuning != NULL && map != NULL);
    RB_ASSERT(out != NULL && hints != NULL);
    const rb_string file = SAVE_FILES[slot].save;
    rb_file_data    bytes;
    save_found      save = save_read_file(file, tuning, map, start, seed, out, hints, &bytes);
    if (bytes.bytes != NULL) {
        /* One that was not read must not take the good copy's place. */
        rb_file_write(save == SAVE_FOUND_GOOD ? SAVE_FILES[slot].copy : SAVE_FILES[slot].unread,
                      bytes.bytes, bytes.size,
                      &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES, .background = true});
        rb_file_data_free(&bytes);
    }
    if (save == SAVE_FOUND_GOOD) {
        return SEEDLING_SAVED_GAME;
    }
    save_found copy =
        save_read_file(SAVE_FILES[slot].copy, tuning, map, start, seed, out, hints, &bytes);
    rb_file_data_free(&bytes);
    if (copy == SAVE_FOUND_GOOD) {
        RB_LOG_WARN("Save: \"" RB_STRING_FMT "\" %s, its copy is used", RB_STRING_ARG(file),
                    save == SAVE_FOUND_NONE ? "is not there" : "cannot be read");
        return SEEDLING_SAVED_COPY;
    }
    seedling_start(out, tuning, map, start, seed);
    *hints = (seedling_hints){0};
    if (save == SAVE_FOUND_NONE && copy == SAVE_FOUND_NONE) {
        RB_LOG_INFO("Save: no \"" RB_STRING_FMT "\" yet", RB_STRING_ARG(file));
        return SEEDLING_SAVED_NOTHING;
    }
    return SEEDLING_SAVED_LOST;
}

bool seedling_save_store(u32 slot, const seedling_state *state, const seedling_hints *hints,
                         const seedling_ground *map, bool wait) {
    RB_ASSERT(slot < SEEDLING_SLOT_COUNT);
    const rb_string file = SAVE_FILES[slot].save;
    rb_json_writer *writer = rb_json_writer_create(
        &(rb_json_writer_desc){.capacity = SEEDLING_SAVE_MAX, .pretty = true});
    if (writer == NULL) {
        RB_LOG_ERROR("Save: no memory to write \"" RB_STRING_FMT "\"", RB_STRING_ARG(file));
        return false;
    }
    seedling_save_write(state, hints, map, writer);
    /* In the background the farmer walks on while the disk takes its time. */
    bool ok = rb_json_write_file(
        writer, file, &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES, .background = !wait});
    rb_json_writer_destroy(writer);
    if (ok) {
        RB_LOG_INFO("Save: money %u, %u lots, to \"" RB_STRING_FMT "\"", state->money,
                    state->lots_bought, RB_STRING_ARG(file));
    }
    return ok;
}

rb_file_write_state seedling_save_get_state(u32 slot) {
    RB_ASSERT(slot < SEEDLING_SLOT_COUNT);
    return rb_file_get_write_state(SAVE_FILES[slot].save, RB_FILE_ROOT_SAVES);
}

bool seedling_save_is_due(f64 seconds, bool failed) {
    return seconds >= (failed ? SAVE_RETRY_SECONDS : SAVE_SECONDS);
}
