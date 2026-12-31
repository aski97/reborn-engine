/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* When each hint is wanted, and when it leaves. */
#include "seedling_hints.h"

#include <reborn/core/assert.h>

/* Time to read the longest, of about 70 letters, while the garden goes on. */
#define HINT_SECONDS 8.0f
/* After this one of a refusal leaves its place to something new: the harvest to sell would wait for
   as long as there is something to ask for. */
#define HINT_REFUSED_SECONDS 4.0f

#define HINT_NEW_TIMES     1u
#define HINT_REFUSED_TIMES 2u

static bool hint_is_new_thing(seedling_hint hint) {
    return hint >= SEEDLING_HINT_KEYS && hint <= SEEDLING_HINT_CHOICE;
}

static bool hint_is_to_tell(const seedling_hints *hints, seedling_hint hint) {
    return hints->told[hint] < (hint_is_new_thing(hint) ? HINT_NEW_TIMES : HINT_REFUSED_TIMES);
}

static bool hint_any_hoed(const seedling_ground *ground) {
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        if (ground->cells[i].hoed) {
            return true;
        }
    }
    return false;
}

static bool hint_any_plant(const seedling_state *state, seedling_condition condition) {
    const seedling_ground *ground = &state->ground;
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        if (seedling_get_condition(&state->tuning, &ground->cells[i]) == condition) {
            return true;
        }
    }
    return false;
}

static bool hint_any_choice(const seedling_state *state) {
    u32 kinds = 0;
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        kinds += state->seeds[plant] > 0 ? 1u : 0u;
    }
    return kinds > 1;
}

static bool hint_any_harvest(const seedling_state *state) {
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        if (state->harvest[plant] > 0) {
            return true;
        }
    }
    return false;
}

/*
 * Whether the garden is as a hint about something new says. From the state and not from an event:
 * one that waited for its turn, or for the game to be opened again, is told only if it still holds.
 */
static bool hint_holds(seedling_hint hint, const seedling_state *state) {
    switch (hint) {
    case SEEDLING_HINT_KEYS:
        return !hint_any_hoed(&state->ground);
    case SEEDLING_HINT_THIRSTY:
        return hint_any_plant(state, SEEDLING_CONDITION_THIRSTY);
    case SEEDLING_HINT_DYING:
        return hint_any_plant(state, SEEDLING_CONDITION_DYING);
    case SEEDLING_HINT_HARVEST:
        return hint_any_harvest(state) && seedling_count_shelved(state) == 0;
    case SEEDLING_HINT_STALL:
        return !state->stall_open && seedling_count_shelved(state) > 0;
    case SEEDLING_HINT_SALE:
        return state->money > 0;
    case SEEDLING_HINT_CHOICE:
        return hint_any_choice(state);
    case SEEDLING_HINT_NONE:
    case SEEDLING_HINT_TOOL:
    case SEEDLING_HINT_WATER:
    case SEEDLING_HINT_SEEDS:
    case SEEDLING_HINT_MONEY:
    case SEEDLING_HINT_FAR_FROM_WATER:
    case SEEDLING_HINT_COUNT:
        break;
    }
    return false;
}

/* The hint for a reason; NONE for those that already say it all. */
static seedling_hint hint_of_refusal(seedling_refusal refusal) {
    switch (refusal) {
    case SEEDLING_REFUSAL_TOOL:
        return SEEDLING_HINT_TOOL;
    case SEEDLING_REFUSAL_WATER:
        return SEEDLING_HINT_WATER;
    case SEEDLING_REFUSAL_SEEDS:
        return SEEDLING_HINT_SEEDS;
    case SEEDLING_REFUSAL_MONEY:
        return SEEDLING_HINT_MONEY;
    case SEEDLING_REFUSAL_FAR_FROM_WATER:
        return SEEDLING_HINT_FAR_FROM_WATER;
    case SEEDLING_REFUSAL_NONE:
    case SEEDLING_REFUSAL_FULL_CAN:
    case SEEDLING_REFUSAL_WATERED:
    case SEEDLING_REFUSAL_LAND:
    case SEEDLING_REFUSAL_COUNT:
        break;
    }
    return SEEDLING_HINT_NONE;
}

/* Whether what happened is what the hint said to do. */
static bool hint_is_done_by(seedling_hint hint, seedling_event_type event) {
    switch (event) {
    case SEEDLING_EVENT_WATERED: /* one plant is enough, though others are thirsty */
        return hint == SEEDLING_HINT_THIRSTY || hint == SEEDLING_HINT_DYING;
    case SEEDLING_EVENT_FILLED:
        return hint == SEEDLING_HINT_WATER;
    case SEEDLING_EVENT_FOUND:
        return hint == SEEDLING_HINT_SEEDS;
    default:
        return false;
    }
}

static bool hint_is_over(const seedling_hints *hints, const seedling_state *state,
                         const seedling_events *events) {
    const seedling_hint hint = hints->shown;
    if (hint_is_new_thing(hint) && !hint_holds(hint, state)) {
        return true;
    }
    for (u32 i = 0; i < events->count; ++i) {
        if (hint_is_done_by(hint, events->items[i].type)) {
            return true;
        }
    }
    /* Without the keys there is no game: that one waits for who does not read it at once. */
    return hint != SEEDLING_HINT_KEYS && hints->time >= HINT_SECONDS;
}

/* The first of those about something new that is to be told; NONE when none is. */
static seedling_hint hint_find_new(const seedling_hints *hints, const seedling_state *state) {
    if (hint_is_to_tell(hints, SEEDLING_HINT_DYING) && hint_holds(SEEDLING_HINT_DYING, state)) {
        return SEEDLING_HINT_DYING; /* the only one that cannot wait */
    }
    for (u32 i = SEEDLING_HINT_KEYS; i <= SEEDLING_HINT_CHOICE; ++i) {
        const seedling_hint hint = (seedling_hint)i;
        if (hint_is_to_tell(hints, hint) && hint_holds(hint, state)) {
            return hint;
        }
    }
    return SEEDLING_HINT_NONE;
}

/* The one of what was refused in this step, if it is to be told; NONE otherwise. */
static seedling_hint hint_find_refused(const seedling_hints *hints, const seedling_events *events) {
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type != SEEDLING_EVENT_REFUSED) {
            continue;
        }
        const seedling_hint hint = hint_of_refusal(events->items[i].refusal);
        if (hint != SEEDLING_HINT_NONE && hint_is_to_tell(hints, hint)) {
            return hint;
        }
    }
    return SEEDLING_HINT_NONE;
}

static void hint_show(seedling_hints *hints, seedling_hint hint) {
    hints->shown = hint;
    hints->time = 0.0f;
}

void seedling_hints_update(seedling_hints *hints, const seedling_state *state,
                           const seedling_events *events, f32 dt) {
    RB_ASSERT(hints != NULL && state != NULL && events != NULL);
    const seedling_hint fresh = hint_find_new(hints, state);
    const seedling_hint refused = hint_find_refused(hints, events);
    /* Without water nothing can be done for a plant that dies: that comes first even then. */
    const bool urgent = fresh == SEEDLING_HINT_DYING && refused != SEEDLING_HINT_WATER &&
                        hints->shown != SEEDLING_HINT_WATER;
    if (urgent && hints->shown != SEEDLING_HINT_DYING) {
        hint_show(hints, fresh);
        return;
    }
    /* Asked for again while it is there, it goes on. */
    if (!urgent && refused != SEEDLING_HINT_NONE && refused != hints->shown) {
        hint_show(hints, refused);
        return;
    }
    if (hints->shown != SEEDLING_HINT_NONE) {
        hints->time += dt;
        const bool read = !hint_is_new_thing(hints->shown) && fresh != SEEDLING_HINT_NONE &&
                          hints->time >= HINT_REFUSED_SECONDS;
        if (!read && !hint_is_over(hints, state, events)) {
            return;
        }
        hints->told[hints->shown] += 1;
        hints->shown = SEEDLING_HINT_NONE;
    }
    hint_show(hints, hint_find_new(hints, state)); /* again: one may have been told just now */
}

rb_string seedling_hint_name(seedling_hint hint) {
    switch (hint) {
    case SEEDLING_HINT_NONE:
        return RB_STRING("none");
    case SEEDLING_HINT_KEYS:
        return RB_STRING("keys");
    case SEEDLING_HINT_THIRSTY:
        return RB_STRING("thirsty");
    case SEEDLING_HINT_DYING:
        return RB_STRING("dying");
    case SEEDLING_HINT_HARVEST:
        return RB_STRING("harvest");
    case SEEDLING_HINT_STALL:
        return RB_STRING("stall");
    case SEEDLING_HINT_SALE:
        return RB_STRING("sale");
    case SEEDLING_HINT_CHOICE:
        return RB_STRING("choice");
    case SEEDLING_HINT_TOOL:
        return RB_STRING("tool");
    case SEEDLING_HINT_WATER:
        return RB_STRING("water");
    case SEEDLING_HINT_SEEDS:
        return RB_STRING("seeds");
    case SEEDLING_HINT_MONEY:
        return RB_STRING("money");
    case SEEDLING_HINT_FAR_FROM_WATER:
        return RB_STRING("far_from_water");
    case SEEDLING_HINT_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

rb_string seedling_hint_words(seedling_hint hint, const seedling_texts *texts) {
    RB_ASSERT(hint != SEEDLING_HINT_NONE && texts != NULL);
    return seedling_text_in(texts, RB_STRING("hint"), seedling_hint_name(hint));
}
