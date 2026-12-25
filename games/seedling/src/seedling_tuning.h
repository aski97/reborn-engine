/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The game's numbers, read from assets/tuning.json: changed without compiling.
 * The game reads the copy beside the executable, which a build brings up to
 * date. The file is the only place that has them, so it must be whole: a number
 * missing, unknown, written twice or out of its range is an error, never a value
 * chosen in silence.
 */
#ifndef SEEDLING_TUNING_H
#define SEEDLING_TUNING_H

#include <reborn/core/json.h>

#include "seedling_rules.h"

/*
 * The numbers in a document. False (logged) when something is wrong, not always
 * with every mistake at once; `out` is then not to be used.
 */
bool seedling_tuning_read(const rb_json_value *root, seedling_tuning *out);

/* The same from the game's file; false (logged) also when it cannot be read. */
bool seedling_tuning_load(seedling_tuning *out);

#endif /* SEEDLING_TUNING_H */
