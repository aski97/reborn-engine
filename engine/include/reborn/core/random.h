/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Random number generator: PCG32, seeded explicitly.
 *
 *   rb_rng rng = rb_rng_make(seed);
 *   f32 x = rb_rng_range_f32(&rng, 0.0f, 16.0f);
 *
 * The same seed gives the same numbers on every run, platform and build: log
 * the seed and a run can be repeated. Keep one generator per purpose (gameplay,
 * cosmetic effects), so drawing numbers for one never shifts the other.
 * A generator is not thread-safe: one per thread.
 */
#ifndef RB_CORE_RANDOM_H
#define RB_CORE_RANDOM_H

#include <reborn/core/defines.h>

/**
 * A generator. Public so a game can keep it by value in its state; change it
 * only through these functions. One fixed PCG stream, so the state is all there
 * is.
 */
typedef struct rb_rng {
    u64 state;
} rb_rng;

/** A generator for `seed`: any value, 0 included. */
RB_API rb_rng rb_rng_make(u64 seed);

/** 32 random bits, every value equally likely. */
RB_API u32 rb_rng_u32(rb_rng *rng);

/** A number in [min, max), every value equally likely. `min` must be below `max`. */
RB_API u32 rb_rng_range_u32(rb_rng *rng, u32 min, u32 max);

/** A number in [0, 1), the multiples of 2^-24 equally likely. */
RB_API f32 rb_rng_f32(rb_rng *rng);

/** A number in [min, max]: rounding can reach `max`. `min` must not be above `max`. */
RB_API f32 rb_rng_range_f32(rb_rng *rng, f32 min, f32 max);

/**
 * An index below `count`, each with a chance of its weight over their sum: a
 * raffle where index i holds weights[i] tickets.
 *
 *   u32 chances[] = {80, 9, 6, 3, 2};   // nothing, gold, trap, bomb, heart
 *   u32 bonus = rb_rng_pick_weighted(&rng, chances, RB_ARRAY_COUNT(chances));
 *
 * Takes one rb_rng_range_u32 from the generator, whatever the weights. The
 * order leaves the chances alone but decides what a seed draws: keep it fixed.
 *
 * @param weights a 0 is never drawn; at least one above 0, their sum within 32
 *     bits
 */
RB_API u32 rb_rng_pick_weighted(rb_rng *rng, const u32 *weights, u32 count);

/* ============================================================================
 * Noise
 * ========================================================================== */

/**
 * Smooth noise along a line (value noise): a value in [-1, 1] at each whole
 * `x`, hashed from `seed` and that integer, blended between neighbours with
 * rb_smoothstep's curve.
 *
 *   f32 wobble = rb_noise_1d(seed, seconds * 15.0f);   // about 15 turns a second
 *
 * Continuous, with no state and no generator: read it at a time to wander
 * smoothly, the same at any frame rate. The same seed and `x` give the same
 * value on every platform; another seed, another line.
 *
 * @param x within the range of an i32; past 2^23 an f32 has no fractions left
 *     to blend
 */
RB_API f32 rb_noise_1d(u32 seed, f32 x);

#endif /* RB_CORE_RANDOM_H */
