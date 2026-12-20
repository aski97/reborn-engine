# 0042 — A draw by weight

- **Status:** Accepted
- **Date:** 2026-12-06

## Context
Blink's bonuses (ADR blink-0002) appear with different chances: gold often, a heart rarely and never
at five lives, nothing most of the time. The generator (ADR 0019) gives numbers in a range, all
equally likely; a choice among options with their own chances is a raffle: each option holds as
many tickets as its weight, one ticket is drawn. Every later game needs it (Orbit's power-ups,
Seedling's seeds), so it belongs to the engine.

Replays repeat a game from its seed: the draw must give the same option on every platform and
build, and take the same numbers from the generator.

## Options
1. Integer weights, `rb_rng_pick_weighted(rng, weights, count)` returns an index — one number
   drawn, an exact integer sum, the same everywhere; the list is walked at each draw (nothing
   for a handful of options).
2. `f32` weights — 0.5 can be written, but float sums round, and weights such as 0.1 never add
   up exactly.
3. Vose's alias method — a table built once, each draw O(1) for thousands of options; a struct
   and an allocation, for lists we do not have. It can sit on top of 1 later.
4. A shuffle bag (Tetris's 7-bag): tickets drawn without putting them back, the bag refilled when
   empty — no long streaks, but another meaning and a state to keep; a game with unlucky streaks
   will ask for it.

## Decision
**1.**
- `u32 rb_rng_pick_weighted(rb_rng *rng, const u32 *weights, u32 count)`: the index drawn, each
  with a chance of its weight over the sum. One `rb_rng_range_u32(0, sum)`, then the weights
  walked in order: the same numbers taken from the generator whatever the weights.
- A weight of 0 is never drawn: an option turned off by the game's state keeps its place in the
  list. At least one weight above 0, and a sum that fits 32 bits: `RB_ASSERT` (a bug in the
  calling code).
- The sandbox's random hall adds a histogram of weights 1, 2, 4 and 8, each bar beside the share
  it should get.

## Consequences
- Games describe chances as lists of integers; a list read from a file later stays the same shape.
- Weights with decimals, a precomputed table or a bag come as new functions when a game needs
  them.
