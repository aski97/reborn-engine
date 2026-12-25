/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* How the farmer walks: the direction held, what is solid, one axis at a time. */
#include "seedling_rules.h"

#include <math.h>

#include <reborn/core/assert.h>

const seedling_tuning SEEDLING_DEFAULT_TUNING = {
    .walk_speed = 72.0f, /* four cells and a half */
    .feet = {10.0f, 6.0f},
};

void seedling_start(seedling_state *state, const seedling_tuning *tuning,
                    const seedling_ground *ground, rb_vec2 start) {
    RB_ASSERT(state != NULL && tuning != NULL && ground != NULL);
    RB_ASSERT(ground->width * ground->height <= SEEDLING_MAX_CELLS);
    *state = (seedling_state){
        .tuning = *tuning,
        .ground = *ground,
        .farmer = {.position = start, .facing = SEEDLING_FACING_DOWN},
    };
}

bool seedling_is_solid(const seedling_ground *ground, i32 x, i32 y) {
    RB_ASSERT(ground != NULL);
    if (x < 0 || y < 0 || (u32)x >= ground->width || (u32)y >= ground->height) {
        return true;
    }
    return ground->solid[(u32)y * ground->width + (u32)x];
}

rb_string seedling_facing_name(seedling_facing facing) {
    switch (facing) {
    case SEEDLING_FACING_DOWN:
        return RB_STRING("down");
    case SEEDLING_FACING_UP:
        return RB_STRING("up");
    case SEEDLING_FACING_LEFT:
        return RB_STRING("left");
    case SEEDLING_FACING_RIGHT:
        return RB_STRING("right");
    }
    return RB_STRING("unknown");
}

/* ============================================================================
 * Walking
 * ========================================================================== */

/* The feet's box along one axis: its middle and half its size. */
typedef struct walk_span {
    f32 center;
    f32 half;
} walk_span;

/* Whether something is solid in line `line` where the feet are on the other axis. */
static bool walk_is_blocked(const seedling_ground *ground, bool horizontal, i32 line,
                            walk_span across) {
    i32 first = (i32)floorf((across.center - across.half) / SEEDLING_CELL);
    i32 last = (i32)ceilf((across.center + across.half) / SEEDLING_CELL) - 1;
    for (i32 other = first; other <= last; ++other) {
        if (horizontal ? seedling_is_solid(ground, line, other)
                       : seedling_is_solid(ground, other, line)) {
            return true;
        }
    }
    return false;
}

/*
 * Where the middle of `along` gets with a step of `distance`: up to the edge of
 * the first solid cell. Only the lines of cells the feet enter are looked at,
 * each of them: a long step does not jump over a fence, and who stands inside
 * something solid can leave it.
 */
static f32 walk_axis(const seedling_ground *ground, bool horizontal, walk_span along,
                     walk_span across, f32 distance) {
    if (distance > 0.0f) {
        f32 edge = along.center + along.half;
        for (i32 line = (i32)ceilf(edge / SEEDLING_CELL);
             (f32)line * SEEDLING_CELL < edge + distance; ++line) {
            if (walk_is_blocked(ground, horizontal, line, across)) {
                return (f32)line * SEEDLING_CELL - along.half;
            }
        }
    } else if (distance < 0.0f) {
        f32 edge = along.center - along.half;
        for (i32 line = (i32)floorf(edge / SEEDLING_CELL) - 1;
             (f32)(line + 1) * SEEDLING_CELL > edge + distance; --line) {
            if (walk_is_blocked(ground, horizontal, line, across)) {
                return (f32)(line + 1) * SEEDLING_CELL + along.half;
            }
        }
    }
    return along.center + distance;
}

/*
 * Turning to a diagonal keeps the way the farmer already faces, when it is one
 * of the two: walking right, adding up does not turn it.
 */
static seedling_facing walk_facing(seedling_facing facing, rb_vec2 walk) {
    bool kept = (facing == SEEDLING_FACING_RIGHT && walk.x > 0.0f) ||
                (facing == SEEDLING_FACING_LEFT && walk.x < 0.0f) ||
                (facing == SEEDLING_FACING_DOWN && walk.y > 0.0f) ||
                (facing == SEEDLING_FACING_UP && walk.y < 0.0f);
    if (kept) {
        return facing;
    }
    if (walk.x != 0.0f) {
        return walk.x > 0.0f ? SEEDLING_FACING_RIGHT : SEEDLING_FACING_LEFT;
    }
    if (walk.y != 0.0f) {
        return walk.y > 0.0f ? SEEDLING_FACING_DOWN : SEEDLING_FACING_UP;
    }
    return facing;
}

void seedling_step(seedling_state *state, const seedling_controls *controls, f32 dt) {
    RB_ASSERT(state != NULL && controls != NULL);
    const seedling_tuning *tuning = &state->tuning;
    seedling_farmer       *farmer = &state->farmer;
    rb_vec2                walk = controls->walk;
    if (rb_vec2_length(walk) > 1.0f) {
        walk = rb_vec2_normalize(walk);
    }
    farmer->facing = walk_facing(farmer->facing, walk);

    /* An axis at a time: what stops one leaves the other, and the farmer slides along a wall. */
    rb_vec2 way = rb_vec2_scale(walk, tuning->walk_speed * dt);
    rb_vec2 before = farmer->position;
    rb_vec2 half = rb_vec2_scale(tuning->feet, 0.5f);
    farmer->position.x = walk_axis(&state->ground, true, (walk_span){before.x, half.x},
                                   (walk_span){before.y, half.y}, way.x);
    farmer->position.y = walk_axis(&state->ground, false, (walk_span){before.y, half.y},
                                   (walk_span){farmer->position.x, half.x}, way.y);
    bool moved = farmer->position.x != before.x || farmer->position.y != before.y;
    farmer->walk_time = moved ? farmer->walk_time + dt : 0.0f;
}
