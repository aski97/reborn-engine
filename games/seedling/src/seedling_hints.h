/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the farmer says to itself, at the top of the window: what to do, where the corner and the
 * bubble only say what is missing. Some hints come when something is new, once: the first plant to
 * water, the first harvest to sell. Others when an action is refused, the first two times for each
 * reason: they come before the first kind, which wait and are told as soon as there was time to
 * read them; not before a plant dying of thirst, which comes before all but the empty can. One
 * leaves when what it says is done, or what was missing is there, or after a while.
 *
 *   seedling_hints_update(&hints, &state, &events, dt);   // once per step, after seedling_step
 *
 * It reads the rules' state and events and never changes them: the rules know nothing of it, and
 * who needs no hint plays the same garden. How often each was told is saved with the garden.
 */
#ifndef SEEDLING_HINTS_H
#define SEEDLING_HINTS_H

#include <reborn/core/string.h>

#include "seedling_rules.h"
#include "seedling_texts.h"

typedef enum seedling_hint {
    SEEDLING_HINT_NONE,
    /* Something new, in the order they are told when there are several: */
    SEEDLING_HINT_KEYS, /* how to walk and work: there until a cell is hoed */
    SEEDLING_HINT_THIRSTY,
    SEEDLING_HINT_DYING,
    SEEDLING_HINT_HARVEST, /* carried, and none on the shelves */
    SEEDLING_HINT_STALL,   /* something on the shelves, and it is closed */
    SEEDLING_HINT_SALE,
    SEEDLING_HINT_CHOICE, /* seeds of two kinds or more: how to change the one planted */
    /* An action refused: */
    SEEDLING_HINT_TOOL,
    SEEDLING_HINT_WATER,
    SEEDLING_HINT_SEEDS,
    SEEDLING_HINT_MONEY,
    SEEDLING_HINT_FAR_FROM_WATER,
    SEEDLING_HINT_COUNT,
} seedling_hint;

/* Zeroed, those of a new garden: none told yet. */
typedef struct seedling_hints {
    u32           told[SEEDLING_HINT_COUNT]; /* how many times, NONE's is not read */
    seedling_hint shown;
    f32           time; /* seconds it has been there */
    u32           had;  /* of what is missing, when it came: with more, it is done */
} seedling_hints;

/*
 * One step of `dt` seconds, whose `events` are those of the rules. A hint counts as told when it
 * leaves by itself: one that gives its place before is told again later.
 */
void seedling_hints_update(seedling_hints *hints, const seedling_state *state,
                           const seedling_events *events, f32 dt);

/* "keys", "thirsty"...: in the save, in the commands, and the end of its text's key. */
rb_string seedling_hint_name(seedling_hint hint);

/* What the player reads; `hint` is not NONE. */
rb_string seedling_hint_words(seedling_hint hint, const seedling_texts *texts);

#endif /* SEEDLING_HINTS_H */
