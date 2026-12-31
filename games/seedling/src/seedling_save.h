/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's save layer: the player's gardens, in the saves folder, each in a slot with files of
 * its own. A garden becomes a JSON document and back (seedling_save_write, seedling_save_read:
 * pure, tested without a disk); then the engine reads and writes the file.
 *
 *   seedling_saved found = seedling_save_load(slot, &tuning, &ground, start, seed, &state, &hints);
 *   seedling_save_store(slot, &state, &hints, &ground, false);   // true before leaving it
 *
 * The file has what the game made of the map, not the map: the lots bought, the cells worked
 * or cleared, by column and row. A plant is as far as it is, never in seconds, so other
 * numbers in tuning.json leave it there. With them, how often each hint was told: another garden
 * may be another player's. Not kept: the customers on the road, a job half way, the hint on screen.
 */
#ifndef SEEDLING_SAVE_H
#define SEEDLING_SAVE_H

#include <reborn/core/file.h>
#include <reborn/core/json.h>

#include "seedling_hints.h"
#include "seedling_rules.h"

/* What there was in a slot's files. */
typedef enum seedling_saved {
    SEEDLING_SAVED_NOTHING, /* no garden yet */
    SEEDLING_SAVED_GAME,
    SEEDLING_SAVED_COPY, /* the save cannot be read: the game is the one before it */
    SEEDLING_SAVED_LOST, /* nor can its copy */
} seedling_saved;

/* Whether there is a garden to go on with. */
bool seedling_saved_has_game(seedling_saved saved);

/* A slot is an index; for the player and in the files' names the first is 1. */
#define SEEDLING_SLOT_COUNT 3u

/* What is told of a slot's garden without opening it. */
typedef struct seedling_slot {
    seedling_saved saved;
    u32            money;
    u32            lots; /* the farmer's, the first one too */
} seedling_slot;

/* Of the garden in `state`, found or saved so; a slot with no garden has no money and no lots. */
seedling_slot seedling_slot_describe(seedling_saved saved, const seedling_state *state);

/*
 * The one to go on with, of the SEEDLING_SLOT_COUNT there are: `last`, or, when it has no garden,
 * the first that has one; `last` all the same when none has.
 */
u32 seedling_slot_choose(const seedling_slot *slots, u32 last);

/* "nothing", "game"... */
rb_string seedling_saved_name(seedling_saved saved);

/* Room for the text of the largest garden, all of it planted. */
#define SEEDLING_SAVE_MAX RB_MIB(1)

/*
 * The garden as an object, its version first, into a writer that has nothing yet and room for
 * SEEDLING_SAVE_MAX. `map` is the ground as the map made it.
 */
void seedling_save_write(const seedling_state *state, const seedling_hints *hints,
                         const seedling_ground *map, rb_json_writer *writer);

/*
 * The garden in a document's top value, into `out` and `hints`: what is not in it is as in a new
 * one of seedling_start, and so is what cannot be: a count over the most, a carrot in the wood.
 * Only the pieces gathered differ: in a save from before they were counted, customers ask for an
 * unlocked plant as much as they can.
 * False (logged), with a new garden in both, when it is not a save or is of a later version.
 */
bool seedling_save_read(const rb_json_value *root, const seedling_tuning *tuning,
                        const seedling_ground *map, rb_vec2 start, u64 seed, seedling_state *out,
                        seedling_hints *hints);

/*
 * The garden of the slot's file, save_1.json for slot 0, under the saves root, and at once a copy
 * of it in save_1.backup.json; of the copy when the first cannot be read. That one is then kept as
 * save_1.unread.json, as the next save takes its place: it may be good, of a later version of the
 * game. A new garden in `out` when there is neither (logged when one is there). A file that
 * cannot be opened is tried again for about a second.
 */
seedling_saved seedling_save_load(u32 slot, const seedling_tuning *tuning,
                                  const seedling_ground *map, rb_vec2 start, u64 seed,
                                  seedling_state *out, seedling_hints *hints);

/*
 * Writes the slot's file, pretty, for people to read. In the background, unless told to `wait` for
 * the disk: false (logged) is then the disk's answer too, for who is about to leave the garden. The
 * file there was stays when it fails.
 */
bool seedling_save_store(u32 slot, const seedling_state *state, const seedling_hints *hints,
                         const seedling_ground *map, bool wait);

/* How the slot's last one went. */
rb_file_write_state seedling_save_get_state(u32 slot);

/*
 * Whether it is time for another, `seconds` of play after the last: each minute, which is what a
 * power cut takes away at the most; sooner after one that `failed`, as the disk may have room.
 */
bool seedling_save_is_due(f64 seconds, bool failed);

#endif /* SEEDLING_SAVE_H */
