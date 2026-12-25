/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The game's numbers, read from assets/tuning.json: changed without compiling.
 * The game reads the copy beside the executable, which a build brings up to
 * date. The file is the only place that has them, so it must be whole: a number
 * missing, unknown, written twice or out of its limits is an error, never a
 * value chosen in silence.
 *
 * One table describes every number: a new one is a line there, one in the file,
 * one in the replay's own (tests/replay/assets/) and one in
 * assets/tuning.schema.json, which a text editor reads to suggest the keys and
 * mark the mistakes. The tests fail when one is left out.
 */
#ifndef SEEDLING_TUNING_H
#define SEEDLING_TUNING_H

#include <reborn/core/json.h>

#include "seedling_rules.h"

/* A number of the file: where it is there, where it goes, what it can be. */
typedef struct seedling_tuning_number {
    rb_string path;   /* the keys from the file's top, "farmer.walk_speed" */
    usize     offset; /* in seedling_tuning */
    bool      whole;  /* a u32; otherwise an f32 */
    f32       least;  /* the limits, allowed themselves; whole ones for a u32 */
    f32       most;
} seedling_tuning_number;

/* Every number, those of the same object together; `*count` receives how many. */
const seedling_tuning_number *seedling_tuning_numbers(u32 *count);

/*
 * The numbers in a document. False (logged) when something is wrong, not always
 * with every mistake at once; `out` is then not to be used.
 */
bool seedling_tuning_read(const rb_json_value *root, seedling_tuning *out);

/* The same from the game's file; false (logged) also when it cannot be read. */
bool seedling_tuning_load(seedling_tuning *out);

#endif /* SEEDLING_TUNING_H */
