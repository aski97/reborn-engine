/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Random number generator (ADR 0019): PCG32, seeded explicitly.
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

/*
 * Public so a game can keep it by value in its state; change it only through
 * these functions. One fixed PCG stream, so the state is all there is.
 */
typedef struct rb_rng {
    u64 state;
} rb_rng;

/* A generator for `seed`: any value, 0 included. */
RB_API rb_rng rb_rng_make(u64 seed);

/* 32 random bits, every value equally likely. */
RB_API u32 rb_rng_u32(rb_rng *rng);

/* In [min, max), every value equally likely; min < max. */
RB_API u32 rb_rng_range_u32(rb_rng *rng, u32 min, u32 max);

/* In [0, 1), multiples of 2^-24 equally likely. */
RB_API f32 rb_rng_f32(rb_rng *rng);

/* In [min, max]: rounding can reach max. min <= max; equal returns min. */
RB_API f32 rb_rng_range_f32(rb_rng *rng, f32 min, f32 max);

/*
 * An index below `count`, each with a chance of its weight over their sum
 * (ADR 0042): a raffle where index i holds weights[i] tickets. A weight of 0
 * is never drawn. At least one weight above 0, their sum within 32 bits.
 * Takes one rb_rng_range_u32 from the generator, whatever the weights. The
 * order leaves the chances alone but decides what a seed draws: keep it fixed.
 *
 *   u32 chances[] = {80, 9, 6, 3, 2};   // nothing, gold, trap, bomb, heart
 *   u32 bonus = rb_rng_pick_weighted(&rng, chances, RB_ARRAY_COUNT(chances));
 */
RB_API u32 rb_rng_pick_weighted(rb_rng *rng, const u32 *weights, u32 count);

/* ============================================================================
 * Noise (ADR 0043)
 * ========================================================================== */

/*
 * Smooth noise along a line (value noise): a value in [-1, 1] at each whole
 * `x`, hashed from `seed` and that integer, blended between neighbours with
 * rb_smoothstep's curve. Continuous, with no state and no generator: read it
 * at a time to wander smoothly, the same at any frame rate. The same seed and
 * `x` give the same value on every platform; another seed, another line.
 *
 *   f32 wobble = rb_noise_1d(seed, seconds * 15.0f);   // about 15 turns a second
 */
RB_API f32 rb_noise_1d(u32 seed, f32 x);

#endif /* RB_CORE_RANDOM_H */
