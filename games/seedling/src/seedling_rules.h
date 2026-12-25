/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's rules: the garden and the farmer who walks in it. No window, no
 * GPU, no clock: the controls come in, the state comes out, so the rules run the
 * same in the game, in tests and in a replay.
 *
 *   seedling_start(&state, &SEEDLING_DEFAULT_TUNING, &ground, start);
 *   seedling_step(&state, &controls, dt);   // once per fixed step
 *
 * The world's units are the pixels of the art, y down; a cell of the garden is
 * SEEDLING_CELL of them wide and high.
 */
#ifndef SEEDLING_RULES_H
#define SEEDLING_RULES_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/core/string.h>

#define SEEDLING_CELL 16.0f

/* Room for a garden of 64x64: the map in assets/ is 48x32. */
#define SEEDLING_MAX_CELLS 4096u

/* ============================================================================
 * Data
 * ========================================================================== */

/*
 * What stops the farmer, cell by cell: copied from the map at the start, then
 * the game's own, since a fence goes away when its plot is bought.
 */
typedef struct seedling_ground {
    u32  width; /* in cells */
    u32  height;
    bool solid[SEEDLING_MAX_CELLS]; /* row by row, `width` a row */
} seedling_ground;

typedef enum seedling_facing {
    SEEDLING_FACING_DOWN,
    SEEDLING_FACING_UP,
    SEEDLING_FACING_LEFT,
    SEEDLING_FACING_RIGHT,
} seedling_facing;

/* Balance numbers, kept out of the logic. */
typedef struct seedling_tuning {
    f32 walk_speed; /* world units per second, the same in every direction */
    /*
     * The box that meets what is solid: the feet, not the whole figure, so the
     * head passes in front of a fence and a gap of one cell is easy to enter.
     * Even whole numbers: half of them is exact, and where the feet stop
     * against a cell they are exactly at its edge, not a rounding inside it.
     */
    rb_vec2 feet;
} seedling_tuning;

extern const seedling_tuning SEEDLING_DEFAULT_TUNING;

typedef struct seedling_farmer {
    rb_vec2         position; /* the middle of the feet */
    seedling_facing facing;
    f32             walk_time; /* seconds since the walk began; 0: not moving, or held by a wall */
} seedling_farmer;

typedef struct seedling_state {
    seedling_tuning tuning;
    seedling_ground ground;
    seedling_farmer farmer;
} seedling_state;

/* What is held during a step. */
typedef struct seedling_controls {
    rb_vec2 walk; /* the direction; longer than 1 it counts as 1, so diagonals are no faster */
} seedling_controls;

/* ============================================================================
 * Rules
 * ========================================================================== */

/* A new garden, the farmer standing with the feet at `start`, facing down. */
void seedling_start(seedling_state *state, const seedling_tuning *tuning,
                    const seedling_ground *ground, rb_vec2 start);

/*
 * One step of `dt` seconds. The farmer goes as far as what is solid allows and
 * slides along it. Standing inside a solid cell, it can walk out.
 */
void seedling_step(seedling_state *state, const seedling_controls *controls, f32 dt);

/* Whether the cell at column `x`, row `y` stops the farmer: all do outside the garden. */
bool seedling_is_solid(const seedling_ground *ground, i32 x, i32 y);

/* A facing's name, for the commands: "down", "left"... */
rb_string seedling_facing_name(seedling_facing facing);

#endif /* SEEDLING_RULES_H */
