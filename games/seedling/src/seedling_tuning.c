/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The tuning file read: every object checked key by key against one table of its numbers. */
#include "seedling_tuning.h"

#include <stddef.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

/* Every message names the file: a start that fails shows the player the last one alone. */
#define TUNING_FILE "tuning.json"

/* Tells a text editor which schema describes the file; nothing to the game. */
#define TUNING_SCHEMA_KEY RB_STRING("$schema")

#define TUNING_AT(field) offsetof(seedling_tuning, field)

static const seedling_tuning_number TUNING_NUMBERS[] = {
    {RB_STRING("farmer.walk_speed"), TUNING_AT(walk_speed), false, 1.0f, 1000.0f},
    {RB_STRING("farmer.turn_seconds"), TUNING_AT(turn_seconds), false, 0.0f, 1.0f},
    {RB_STRING("jobs.hoe_seconds"), TUNING_AT(job_seconds[SEEDLING_ACTION_HOE]), false, 0.0f,
     60.0f},
    {RB_STRING("jobs.plant_seconds"), TUNING_AT(job_seconds[SEEDLING_ACTION_PLANT]), false, 0.0f,
     60.0f},
    {RB_STRING("jobs.water_seconds"), TUNING_AT(job_seconds[SEEDLING_ACTION_WATER]), false, 0.0f,
     60.0f},
    {RB_STRING("jobs.gather_seconds"), TUNING_AT(job_seconds[SEEDLING_ACTION_GATHER]), false, 0.0f,
     60.0f},
    {RB_STRING("jobs.fill_seconds"), TUNING_AT(job_seconds[SEEDLING_ACTION_FILL]), false, 0.0f,
     60.0f},
    {RB_STRING("jobs.build_seconds"), TUNING_AT(job_seconds[SEEDLING_ACTION_BUILD]), false, 0.0f,
     60.0f},
    {RB_STRING("jobs.take_seconds"), TUNING_AT(job_seconds[SEEDLING_ACTION_TAKE]), false, 0.0f,
     60.0f},
    {RB_STRING("clearing.weeds_seconds"), TUNING_AT(clear_seconds[SEEDLING_OBSTACLE_WEEDS]), false,
     0.0f, 60.0f},
    {RB_STRING("clearing.tree_seconds"), TUNING_AT(clear_seconds[SEEDLING_OBSTACLE_TREE]), false,
     0.0f, 60.0f},
    {RB_STRING("clearing.stone_seconds"), TUNING_AT(clear_seconds[SEEDLING_OBSTACLE_STONE]), false,
     0.0f, 60.0f},
    {RB_STRING("clearing.trunk_seconds"), TUNING_AT(clear_seconds[SEEDLING_OBSTACLE_TRUNK]), false,
     0.0f, 60.0f},
    {RB_STRING("clearing.boulder_seconds"), TUNING_AT(clear_seconds[SEEDLING_OBSTACLE_BOULDER]),
     false, 0.0f, 60.0f},
    {RB_STRING("clearing.brambles_seconds"), TUNING_AT(clear_seconds[SEEDLING_OBSTACLE_BRAMBLES]),
     false, 0.0f, 60.0f},
    {RB_STRING("clearing.better_tool_times"), TUNING_AT(better_tool_times), false, 0.0f, 1.0f},
    {RB_STRING("can.doses"), TUNING_AT(can_doses[0]), true, 1.0f, 1000.0f},
    {RB_STRING("can.better_doses"), TUNING_AT(can_doses[1]), true, 1.0f, 1000.0f},
    {RB_STRING("can.best_doses"), TUNING_AT(can_doses[2]), true, 1.0f, 1000.0f},
    {RB_STRING("water.watered_seconds"), TUNING_AT(watered_seconds), false, 1.0f, 3600.0f},
    {RB_STRING("water.thirsty_seconds"), TUNING_AT(thirsty_seconds), false, 1.0f, 3600.0f},
    {RB_STRING("water.dying_seconds"), TUNING_AT(dying_seconds), false, 1.0f, 3600.0f},
    {RB_STRING("sprinklers.every_seconds"), TUNING_AT(sprinkler_seconds), false, 1.0f, 3600.0f},
    {RB_STRING("sprinklers.water_reach"), TUNING_AT(sprinkler_reach), true, 1.0f, 64.0f},
    {RB_STRING("wild_seeds.every_seconds"), TUNING_AT(wild_seconds), false, 1.0f, 3600.0f},
    {RB_STRING("wild_seeds.most"), TUNING_AT(wild_most), true, 1.0f, 100.0f},
    {RB_STRING("stall.small.shelf_room"), TUNING_AT(stall[0].shelf_room), true, 1.0f, 1000.0f},
    {RB_STRING("stall.small.customers_every_seconds"), TUNING_AT(stall[0].customer_seconds), false,
     1.0f, 3600.0f},
    {RB_STRING("stall.small.most_pieces"), TUNING_AT(stall[0].customer_most), true, 1.0f, 100.0f},
    {RB_STRING("stall.medium.shelf_room"), TUNING_AT(stall[1].shelf_room), true, 1.0f, 1000.0f},
    {RB_STRING("stall.medium.customers_every_seconds"), TUNING_AT(stall[1].customer_seconds), false,
     1.0f, 3600.0f},
    {RB_STRING("stall.medium.most_pieces"), TUNING_AT(stall[1].customer_most), true, 1.0f, 100.0f},
    {RB_STRING("stall.medium.price"), TUNING_AT(stall[1].price), true, 1.0f, 100000.0f},
    {RB_STRING("stall.large.shelf_room"), TUNING_AT(stall[2].shelf_room), true, 1.0f, 1000.0f},
    {RB_STRING("stall.large.customers_every_seconds"), TUNING_AT(stall[2].customer_seconds), false,
     1.0f, 3600.0f},
    {RB_STRING("stall.large.most_pieces"), TUNING_AT(stall[2].customer_most), true, 1.0f, 100.0f},
    {RB_STRING("stall.large.price"), TUNING_AT(stall[2].price), true, 1.0f, 100000.0f},
    {RB_STRING("customers.closed_every_seconds"), TUNING_AT(customer_closed_seconds), false, 1.0f,
     3600.0f},
    {RB_STRING("customers.walk_speed"), TUNING_AT(customer_speed), false, 1.0f, 1000.0f},
    {RB_STRING("customers.look_seconds"), TUNING_AT(customer_look_seconds), false, 0.0f, 60.0f},
    {RB_STRING("prices.better_can"), TUNING_AT(tool_price[SEEDLING_TOOL_CAN][1]), true, 1.0f,
     100000.0f},
    {RB_STRING("prices.best_can"), TUNING_AT(tool_price[SEEDLING_TOOL_CAN][2]), true, 1.0f,
     100000.0f},
    {RB_STRING("prices.axe"), TUNING_AT(tool_price[SEEDLING_TOOL_AXE][0]), true, 1.0f, 100000.0f},
    {RB_STRING("prices.better_axe"), TUNING_AT(tool_price[SEEDLING_TOOL_AXE][1]), true, 1.0f,
     100000.0f},
    {RB_STRING("prices.pickaxe"), TUNING_AT(tool_price[SEEDLING_TOOL_PICKAXE][0]), true, 1.0f,
     100000.0f},
    {RB_STRING("prices.better_pickaxe"), TUNING_AT(tool_price[SEEDLING_TOOL_PICKAXE][1]), true,
     1.0f, 100000.0f},
    {RB_STRING("prices.scythe"), TUNING_AT(tool_price[SEEDLING_TOOL_SCYTHE][0]), true, 1.0f,
     100000.0f},
    {RB_STRING("prices.sprinkler"), TUNING_AT(building_price[SEEDLING_BUILDING_SPRINKLER]), true,
     1.0f, 100000.0f},
    {RB_STRING("prices.well"), TUNING_AT(building_price[SEEDLING_BUILDING_WELL]), true, 1.0f,
     100000.0f},
    {RB_STRING("prices.lot"), TUNING_AT(lot_price), true, 1.0f, 100000.0f},
    {RB_STRING("prices.lot_times"), TUNING_AT(lot_times), false, 1.0f, 10.0f},
    {RB_STRING("plants.carrot.grow_seconds"), TUNING_AT(plants[SEEDLING_PLANT_CARROT].grow_seconds),
     false, 1.0f, 3600.0f},
    {RB_STRING("plants.carrot.yield"), TUNING_AT(plants[SEEDLING_PLANT_CARROT].yield), true, 1.0f,
     100.0f},
    {RB_STRING("plants.carrot.start_seeds"), TUNING_AT(plants[SEEDLING_PLANT_CARROT].start_seeds),
     true, 0.0f, 1000.0f},
    {RB_STRING("plants.carrot.unlock_price"), TUNING_AT(plants[SEEDLING_PLANT_CARROT].unlock_price),
     true, 0.0f, 100000.0f},
    {RB_STRING("plants.carrot.seed_price"), TUNING_AT(plants[SEEDLING_PLANT_CARROT].seed_price),
     true, 1.0f, 100000.0f},
    {RB_STRING("plants.carrot.price"), TUNING_AT(plants[SEEDLING_PLANT_CARROT].price), true, 1.0f,
     100000.0f},
    {RB_STRING("plants.carrot.wanted"), TUNING_AT(plants[SEEDLING_PLANT_CARROT].wanted), true, 0.0f,
     1000.0f},
    {RB_STRING("plants.carrot.wanted_first"), TUNING_AT(plants[SEEDLING_PLANT_CARROT].wanted_first),
     true, 0.0f, 1000.0f},
    {RB_STRING("plants.carrot.wanted_full_after"),
     TUNING_AT(plants[SEEDLING_PLANT_CARROT].wanted_full_after), true, 0.0f, 100000.0f},
    {RB_STRING("plants.tulip.grow_seconds"), TUNING_AT(plants[SEEDLING_PLANT_TULIP].grow_seconds),
     false, 1.0f, 3600.0f},
    {RB_STRING("plants.tulip.yield"), TUNING_AT(plants[SEEDLING_PLANT_TULIP].yield), true, 1.0f,
     100.0f},
    {RB_STRING("plants.tulip.start_seeds"), TUNING_AT(plants[SEEDLING_PLANT_TULIP].start_seeds),
     true, 0.0f, 1000.0f},
    {RB_STRING("plants.tulip.unlock_price"), TUNING_AT(plants[SEEDLING_PLANT_TULIP].unlock_price),
     true, 0.0f, 100000.0f},
    {RB_STRING("plants.tulip.seed_price"), TUNING_AT(plants[SEEDLING_PLANT_TULIP].seed_price), true,
     1.0f, 100000.0f},
    {RB_STRING("plants.tulip.price"), TUNING_AT(plants[SEEDLING_PLANT_TULIP].price), true, 1.0f,
     100000.0f},
    {RB_STRING("plants.tulip.wanted"), TUNING_AT(plants[SEEDLING_PLANT_TULIP].wanted), true, 0.0f,
     1000.0f},
    {RB_STRING("plants.tulip.wanted_first"), TUNING_AT(plants[SEEDLING_PLANT_TULIP].wanted_first),
     true, 0.0f, 1000.0f},
    {RB_STRING("plants.tulip.wanted_full_after"),
     TUNING_AT(plants[SEEDLING_PLANT_TULIP].wanted_full_after), true, 0.0f, 100000.0f},
    {RB_STRING("plants.pumpkin.grow_seconds"),
     TUNING_AT(plants[SEEDLING_PLANT_PUMPKIN].grow_seconds), false, 1.0f, 3600.0f},
    {RB_STRING("plants.pumpkin.yield"), TUNING_AT(plants[SEEDLING_PLANT_PUMPKIN].yield), true, 1.0f,
     100.0f},
    {RB_STRING("plants.pumpkin.start_seeds"), TUNING_AT(plants[SEEDLING_PLANT_PUMPKIN].start_seeds),
     true, 0.0f, 1000.0f},
    {RB_STRING("plants.pumpkin.unlock_price"),
     TUNING_AT(plants[SEEDLING_PLANT_PUMPKIN].unlock_price), true, 0.0f, 100000.0f},
    {RB_STRING("plants.pumpkin.seed_price"), TUNING_AT(plants[SEEDLING_PLANT_PUMPKIN].seed_price),
     true, 1.0f, 100000.0f},
    {RB_STRING("plants.pumpkin.price"), TUNING_AT(plants[SEEDLING_PLANT_PUMPKIN].price), true, 1.0f,
     100000.0f},
    {RB_STRING("plants.pumpkin.wanted"), TUNING_AT(plants[SEEDLING_PLANT_PUMPKIN].wanted), true,
     0.0f, 1000.0f},
    {RB_STRING("plants.pumpkin.wanted_first"),
     TUNING_AT(plants[SEEDLING_PLANT_PUMPKIN].wanted_first), true, 0.0f, 1000.0f},
    {RB_STRING("plants.pumpkin.wanted_full_after"),
     TUNING_AT(plants[SEEDLING_PLANT_PUMPKIN].wanted_full_after), true, 0.0f, 100000.0f},
};

const seedling_tuning_number *seedling_tuning_numbers(u32 *count) {
    RB_ASSERT(count != NULL);
    *count = RB_ARRAY_COUNT(TUNING_NUMBERS);
    return TUNING_NUMBERS;
}

/* ============================================================================
 * Paths
 *
 * An object is known by its path too, a number's cut short: "plants" and
 * "plants.carrot" of "plants.carrot.grow_seconds"; the file itself is the empty
 * one.
 * ========================================================================== */

/* The path of what holds `path`'s number just inside `object`; none when it is not in there. */
static rb_string path_child(rb_string object, rb_string path) {
    usize start = 0;
    if (object.length > 0) {
        if (path.length <= object.length || path.data[object.length] != '.' ||
            !rb_string_equals(rb_string_slice(path, 0, object.length), object)) {
            return RB_STRING_NONE;
        }
        start = object.length + 1;
    }
    usize end = start;
    while (end < path.length && path.data[end] != '.') {
        ++end;
    }
    return rb_string_slice(path, 0, end);
}

/* The last key of a path. */
static rb_string path_key(rb_string path) {
    usize start = path.length;
    while (start > 0 && path.data[start - 1] != '.') {
        --start;
    }
    return rb_string_slice(path, start, path.length - start);
}

/*
 * The next child of `object` in the table from `*index` on, which moves past it;
 * `*number` is the child's own when it is a number, NULL when it is an object.
 * None at the end.
 */
static rb_string path_next_child(rb_string object, u32 *index,
                                 const seedling_tuning_number **number) {
    rb_string child = RB_STRING_NONE;
    while (*index < RB_ARRAY_COUNT(TUNING_NUMBERS)) {
        rb_string path = TUNING_NUMBERS[*index].path;
        rb_string next = path_child(object, path);
        if (child.length > 0 && !rb_string_equals(next, child)) {
            break;
        }
        if (next.length > 0) {
            child = next;
            *number = next.length == path.length ? &TUNING_NUMBERS[*index] : NULL;
        }
        *index += 1;
    }
    return child;
}

/* ============================================================================
 * Reading
 * ========================================================================== */

static bool tuning_is_key(rb_string object, rb_string key) {
    if (object.length == 0 && rb_string_equals(key, TUNING_SCHEMA_KEY)) {
        return true;
    }
    const seedling_tuning_number *number;
    rb_string                     child;
    for (u32 i = 0; (child = path_next_child(object, &i, &number)).length > 0;) {
        if (rb_string_equals(path_key(child), key)) {
            return true;
        }
    }
    return false;
}

/*
 * Whether `value` is an object with exactly the keys of `object`. It goes on
 * after a mistake: a misspelled key is both missing and unknown. The unknown
 * ones come last, as the last message is the one to say what to correct.
 */
static bool tuning_check_object(const rb_json_value *value, rb_string object) {
    rb_string name = object.length > 0 ? object : RB_STRING("the file");
    if (rb_json_get_type(value) != RB_JSON_OBJECT) {
        RB_LOG_ERROR(TUNING_FILE ": " RB_STRING_FMT " is not an object", RB_STRING_ARG(name));
        return false;
    }
    bool                          ok = true;
    const seedling_tuning_number *number;
    rb_string                     child;
    for (u32 i = 0; (child = path_next_child(object, &i, &number)).length > 0;) {
        rb_string key = path_key(child);
        if (rb_json_find(value, key) == NULL) {
            RB_LOG_ERROR(TUNING_FILE ": " RB_STRING_FMT " has no \"" RB_STRING_FMT "\"",
                         RB_STRING_ARG(name), RB_STRING_ARG(key));
            ok = false;
        }
    }
    for (const rb_json_value *member = rb_json_first(value); member != NULL;
         member = rb_json_next(member)) {
        rb_string key = rb_json_get_key(member);
        if (!tuning_is_key(object, key)) {
            RB_LOG_ERROR(TUNING_FILE ": " RB_STRING_FMT " has an unknown \"" RB_STRING_FMT "\"",
                         RB_STRING_ARG(name), RB_STRING_ARG(key));
            ok = false;
        } else if (rb_json_find(value, key) != member) {
            /* Only the first would be read: a change to the other would do nothing. */
            RB_LOG_ERROR(TUNING_FILE ": " RB_STRING_FMT " has \"" RB_STRING_FMT "\" twice",
                         RB_STRING_ARG(name), RB_STRING_ARG(key));
            ok = false;
        }
    }
    return ok;
}

static bool tuning_read_number(const rb_json_value *value, const seedling_tuning_number *number,
                               seedling_tuning *out) {
    void *field = (u8 *)out + number->offset;
    /* What is no number, or is too large for one, reads as below the least: refused with it. */
    f32 below = number->least - 1.0f;
    f32 read = rb_json_get_f32(value, below);
    if (number->whole) {
        u32 whole = rb_json_get_u32(value, UINT32_MAX);
        read = whole == UINT32_MAX ? below : (f32)whole;
        *(u32 *)field = whole;
    } else {
        *(f32 *)field = read;
    }
    if (!(read >= number->least && read <= number->most)) {
        RB_LOG_ERROR(TUNING_FILE ": " RB_STRING_FMT " is not a %s from %g to %g",
                     RB_STRING_ARG(number->path), number->whole ? "whole number" : "number",
                     (double)number->least, (double)number->most);
        return false;
    }
    return true;
}

/* As deep as the paths of the table, whatever the document. */
static bool tuning_read_object(const rb_json_value *value, rb_string object, seedling_tuning *out) {
    if (!tuning_check_object(value, object)) {
        return false;
    }
    bool                          ok = true;
    const seedling_tuning_number *number;
    rb_string                     child;
    for (u32 i = 0; (child = path_next_child(object, &i, &number)).length > 0;) {
        const rb_json_value *member = rb_json_find(value, path_key(child));
        bool                 read = number != NULL ? tuning_read_number(member, number, out)
                                                   : tuning_read_object(member, child, out);
        ok = read && ok;
    }
    return ok;
}

bool seedling_tuning_read(const rb_json_value *root, seedling_tuning *out) {
    RB_ASSERT(out != NULL);
    *out = (seedling_tuning){0};
    return tuning_read_object(root, RB_STRING_NONE, out);
}

bool seedling_tuning_load(seedling_tuning *out) {
    rb_json_doc *doc;
    if (!rb_json_read_file(RB_STRING(TUNING_FILE),
                           &(rb_file_read_desc){.root = RB_FILE_ROOT_ASSETS}, NULL, &doc)) {
        return false;
    }
    bool ok = seedling_tuning_read(rb_json_get_root(doc), out);
    rb_json_free(doc);
    return ok;
}
