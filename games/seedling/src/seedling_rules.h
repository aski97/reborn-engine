/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's rules: the garden, what grows in it and the farmer who works it. No
 * window, no GPU, no clock: actions and the controls come in, the state and the
 * step's events come out, so the rules run the same in the game, in tests and in
 * a replay.
 *
 *   seedling_start(&state, &tuning, &ground, start, seed);
 *   seedling_events events;
 *   seedling_step(&state, actions, count, &controls, dt, &events);   // once per fixed step
 *
 * The world's units are the pixels of the art, y down; a cell of the garden is
 * SEEDLING_CELL of them wide and high.
 */
#ifndef SEEDLING_RULES_H
#define SEEDLING_RULES_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/core/random.h>
#include <reborn/core/string.h>

#define SEEDLING_CELL 16.0f

/* Room for a garden of 64x48, as large as the map in assets/. */
#define SEEDLING_MAX_CELLS 3072u

/* Actions in one step: far more than a player can press in 1/60 s. */
#define SEEDLING_MAX_ACTIONS 16u

/* One a job done, one a cell (a plant ripens or dies), one for wild seeds: always enough. */
#define SEEDLING_MAX_EVENTS (SEEDLING_MAX_ACTIONS + SEEDLING_MAX_CELLS + 1u)

/*
 * The box that meets what is solid: the feet, not the whole figure, so the head
 * passes in front of a fence and a gap of one cell is easy to enter. Even whole
 * numbers: half of them is exact, and where the feet stop against a cell they
 * are exactly at its edge, not a rounding inside it.
 */
extern const rb_vec2 SEEDLING_FEET;

/* ============================================================================
 * Data
 * ========================================================================== */

typedef enum seedling_plant {
    SEEDLING_PLANT_NONE,
    SEEDLING_PLANT_CARROT,
    SEEDLING_PLANT_TULIP,
    SEEDLING_PLANT_PUMPKIN,
    SEEDLING_PLANT_COUNT,
} seedling_plant;

/* What the map makes of a cell. */
typedef enum seedling_place {
    SEEDLING_PLACE_NONE,
    SEEDLING_PLACE_LAND,   /* the player's, or in a lot for sale: it can be hoed */
    SEEDLING_PLACE_MEADOW, /* wild seeds appear in it */
    SEEDLING_PLACE_WELL,   /* the can is filled at it: the well, a pond */
} seedling_place;

/* A cell of the garden: what the map says of it, then what the game made of it. */
typedef struct seedling_cell {
    seedling_place place;
    bool           solid;  /* stops the farmer */
    bool           closed; /* in a lot not bought yet: it stops the farmer, nothing is done in it */
    bool           hoed;
    bool           wild; /* wild seeds to gather */
    bool           dead; /* kept, not worked out from `dry`: new numbers revive no plant */
    seedling_plant plant;
    /*
     * How far the plant is, from 0 to 1, ripe: a part and not seconds, so that new
     * numbers change how fast it goes on, never how far it already is.
     */
    f32 grown;
    /*
     * Seconds since it was watered, until it is ripe or dead. A seed just planted
     * begins where a watering ends: thirsty at once.
     */
    f32 dry;
} seedling_cell;

/*
 * The garden, cell by cell: made from the map at the start, then the game's own.
 * Read through seedling_get_cell: how the cells are kept is not for the others
 * to know, since the garden will grow by pieces, on any side.
 */
typedef struct seedling_ground {
    u32           width; /* in cells */
    u32           height;
    seedling_cell cells[SEEDLING_MAX_CELLS]; /* row by row, `width` a row */
} seedling_ground;

/* A cell's column and row, from the map's top left; what is outside has one too. */
typedef struct seedling_spot {
    i32 x;
    i32 y;
} seedling_spot;

/* How a plant is, worked out from its cell and the numbers. */
typedef enum seedling_condition {
    SEEDLING_CONDITION_NONE,    /* no plant */
    SEEDLING_CONDITION_GROWING, /* watered: the only one in which it grows */
    SEEDLING_CONDITION_THIRSTY, /* it stands still, and so when dying */
    SEEDLING_CONDITION_DYING,
    SEEDLING_CONDITION_DEAD, /* the seed is lost, the cell taken until it is cleared */
    SEEDLING_CONDITION_RIPE, /* it needs nothing more and waits */
} seedling_condition;

typedef enum seedling_facing {
    SEEDLING_FACING_DOWN,
    SEEDLING_FACING_UP,
    SEEDLING_FACING_LEFT,
    SEEDLING_FACING_RIGHT,
} seedling_facing;

typedef enum seedling_action_type {
    SEEDLING_ACTION_HOE,
    SEEDLING_ACTION_WATER,
    SEEDLING_ACTION_FILL,   /* the can, at the well */
    SEEDLING_ACTION_GATHER, /* what is ripe, what is dead, wild seeds */
    SEEDLING_ACTION_PLANT,  /* the last: where all are listed, it is one for each plant */
} seedling_action_type;

#define SEEDLING_ACTION_COUNT (SEEDLING_ACTION_PLANT + 1u)

/* Something done to the cell in front of the farmer. */
typedef struct seedling_action {
    seedling_action_type type;
    seedling_plant       plant; /* PLANT */
} seedling_action;

/* Balance numbers, kept out of the logic: the game's from its file, the tests' their own. */
typedef struct seedling_plant_tuning {
    f32 grow_seconds; /* watered all the time */
    u32 start_seeds;  /* what a new garden's farmer carries */
} seedling_plant_tuning;

typedef struct seedling_tuning {
    f32 walk_speed; /* world units per second, the same in every direction */
    f32 job_seconds[SEEDLING_ACTION_COUNT]; /* how long each action takes; 0: done at once */
    u32 can_doses;                          /* what the watering can holds: a dose waters a plant */
    /* How long each condition of a plant lasts, one after the other from a watering. */
    f32 watered_seconds;
    f32 thirsty_seconds;
    f32 dying_seconds;
    /* Wild carrot seeds: one appears this often, unless there are already `wild_most`. */
    f32                   wild_seconds;
    u32                   wild_most;
    seedling_plant_tuning plants[SEEDLING_PLANT_COUNT]; /* NONE's is not read */
} seedling_tuning;

typedef struct seedling_farmer {
    rb_vec2         position; /* the middle of the feet */
    seedling_facing facing;
    f32             walk_time; /* seconds since the walk began; 0: not moving, or held by a wall */
} seedling_farmer;

/*
 * An action under way, or the last one: the farmer stands still, and its effect
 * comes at the end. Left before, it did nothing and took nothing.
 */
typedef struct seedling_job {
    bool            active;
    bool            done; /* it had its effect; false when it was left */
    seedling_action action;
    f32             time; /* seconds since it began */
} seedling_job;

typedef struct seedling_state {
    seedling_tuning tuning;
    seedling_ground ground;
    seedling_farmer farmer;
    seedling_job    job;
    u32             water;                         /* doses in the can */
    u32             seeds[SEEDLING_PLANT_COUNT];   /* carried, by plant */
    u32             harvest[SEEDLING_PLANT_COUNT]; /* carried, by plant */
    rb_rng          rng;                           /* where wild seeds appear */
    f32             wild_time;                     /* seconds since the last did, or could have */
} seedling_state;

/* What is held during a step. */
typedef struct seedling_controls {
    rb_vec2 walk;    /* the direction; longer than 1 it counts as 1, so diagonals are no faster */
    bool    pressed; /* a direction was pressed since the last step: it interrupts a job */
} seedling_controls;

/* What happened in a step: the view logs it, sounds will follow it. */
typedef enum seedling_event_type {
    SEEDLING_EVENT_HOED,
    SEEDLING_EVENT_PLANTED,
    SEEDLING_EVENT_WATERED,
    SEEDLING_EVENT_FILLED,    /* the can, at the well */
    SEEDLING_EVENT_HARVESTED, /* a ripe plant */
    SEEDLING_EVENT_CLEARED,   /* a dead one */
    SEEDLING_EVENT_FOUND,     /* wild seeds gathered */
    SEEDLING_EVENT_RIPENED,
    SEEDLING_EVENT_DIED,
    SEEDLING_EVENT_APPEARED, /* wild seeds, in the meadow */
} seedling_event_type;

typedef struct seedling_event {
    seedling_event_type type;
    seedling_spot       spot;
    seedling_plant      plant; /* NONE for HOED and FILLED */
} seedling_event;

/* A step's events in the order they happened: the jobs first, then the time. */
typedef struct seedling_events {
    seedling_event items[SEEDLING_MAX_EVENTS];
    u32            count;
} seedling_events;

/* ============================================================================
 * Rules
 * ========================================================================== */

/*
 * A new garden, the farmer standing with the feet at `start`, facing down, the
 * can full. The same `seed` and the same input play the same game.
 */
void seedling_start(seedling_state *state, const seedling_tuning *tuning,
                    const seedling_ground *ground, rb_vec2 start, u64 seed);

/*
 * One step of `dt` seconds: the actions in order (at most SEEDLING_MAX_ACTIONS),
 * where the last step left the farmer. Each begins a job; one that cannot be done,
 * or comes during another's, does nothing. The job goes on: it ends with its
 * effect, or without when a direction is pressed after the step it began in, or
 * when it can no longer be done. Then the plants grow and thirst, wild seeds may appear, and the
 * farmer, with no job, walks as far as what is solid allows, sliding along it.
 * Standing inside a solid cell, it can walk out.
 */
void seedling_step(seedling_state *state, const seedling_action *actions, u32 count,
                   const seedling_controls *controls, f32 dt, seedling_events *events);

/*
 * Other numbers from now on, the garden left as it is: a plant is as far as it
 * was, and one that needed water still does. One that would have died by the new
 * numbers dies at the next step; a can that became smaller loses what it does not
 * hold.
 */
void seedling_retune(seedling_state *state, const seedling_tuning *tuning);

/*
 * Whether the cell in front of the farmer is one for the action, even if what it
 * takes is missing: the seeds, the water, room in the can.
 */
bool seedling_is_place_for(const seedling_state *state, seedling_action action);

/*
 * Whether the action would do something: the cell is one for it and nothing is
 * missing. A job under way is not looked at.
 */
bool seedling_can_act(const seedling_state *state, seedling_action action);

/* How much of the job is done, from 0 to 1; 0 without one. */
f32 seedling_job_progress(const seedling_state *state);

/* The cell the farmer works: the next one, the way it faces, from the one its feet are in. */
seedling_spot seedling_front_spot(const seedling_farmer *farmer);

/* The cell there; NULL outside the garden. */
const seedling_cell *seedling_get_cell(const seedling_ground *ground, seedling_spot spot);

/* Whether the cell stops the farmer: all do outside the garden. */
bool seedling_is_solid(const seedling_ground *ground, seedling_spot spot);

/* How the cell's plant is, by the numbers of `tuning`. */
seedling_condition seedling_get_condition(const seedling_tuning *tuning, const seedling_cell *cell);

/* Names for the commands and the log: "left", "carrot", "thirsty", "hoe"... */
rb_string seedling_facing_name(seedling_facing facing);
rb_string seedling_plant_name(seedling_plant plant);
rb_string seedling_condition_name(seedling_condition condition);
rb_string seedling_action_name(seedling_action_type type);

#endif /* SEEDLING_RULES_H */
