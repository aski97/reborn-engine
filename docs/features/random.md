# Random numbers

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.2.0 (2026-11-24) |
| **Updated** | v0.4.0 (2026-12-14) |
| **Code** | `engine/include/reborn/core/random.h`, `engine/src/core/math/random.c` |
| **ADRs** | [0019](../adr/0019-random-number-generator.md), [0042](../adr/0042-weighted-draw.md), [0043](../adr/0043-camera-shake.md) |

## Summary
Pseudo-random numbers from an explicit seed: the same seed gives the same sequence on every run,
platform and build, so a bug, a test or a replay can be reproduced from one logged number. Beside
them, smooth noise: random values read along a line, with no generator to step.

## Spec
- **Algorithm:** PCG32 (O'Neill's reference `pcg32_random_r`, default stream), 8 bytes of state.
  Any `u64` is a seed, 0 included; close seeds give unrelated sequences.
- **Integers:** `rb_rng_u32` (32 bits); `rb_rng_range_u32(rng, min, max)` in `[min, max)`,
  without modulo bias (biased draws are rejected and redrawn). `min >= max`: `RB_ASSERT`.
- **Floats:** `rb_rng_f32` in `[0, 1)`, exact multiples of 2^-24; `rb_rng_range_f32(rng, min,
  max)` in `[min, max]` (rounding can land on `max`). `min > max` or NaN: `RB_ASSERT`.
- **By weight** (ADR 0042): `rb_rng_pick_weighted(rng, weights, count)` returns an index, each
  with a chance of its `u32` weight over their sum (a raffle: index i holds `weights[i]`
  tickets). A weight of 0 is never drawn, so an option turned off keeps its place in the list. One
  `rb_rng_range_u32` per call whatever the weights. All weights 0, or a sum past 32 bits:
  `RB_ASSERT`. The order of the list leaves the chances as they are, but decides which index a
  given ticket lands on: reordering it changes what a seed draws, so a replay needs the same order.
- **Noise** (ADR 0043): `rb_noise_1d(seed, x)`, value noise in [-1, 1]: at each whole `x` a value
  hashed from the seed and the integer (murmur3's finalizer), between them a blend with
  smoothstep's curve. Continuous and stateless: read at a time, it wanders smoothly at any frame
  rate (the games' camera shakes read it). Another seed, another line.
- **Determinism:** integer operations and exact conversions only; the noise adds `floorf` and a
  few basic float operations, which IEEE 754 rounds the same on every platform we build (nothing
  fused). Changing the algorithm changes every sequence.
- **Threads:** a generator is plain state with no locking: one per thread.
- Not yet: other streams, other distributions (gaussian), weights with decimals, a shuffle bag,
  shuffling, a seed from OS entropy, noise in 2D or with octaves (Perlin, simplex).

## Design
- The state is a public struct, so a game keeps it by value in its state (an opaque type would
  need an allocation for 8 bytes); only the functions change it.
- No global generator: each purpose has its own (gameplay, cosmetic effects), so drawing for one
  never shifts the other's sequence and a replay holds.
- In a `.c` with `RB_API`, not header-only (ADR 0019, D2): the algorithm lives in one place and
  can grow (OS entropy needs platform code) without touching games.

## API
```c
#include <reborn/core/random.h>

/* Different every run, logged so the run can be repeated. */
u64 seed = rb_time_now();
RB_LOG_INFO("Seed: %llu", (unsigned long long)seed);
rb_rng gameplay = rb_rng_make(seed);

rb_vec2 spot = {rb_rng_range_f32(&gameplay, 1.0f, 15.0f), rb_rng_range_f32(&gameplay, 1.0f, 8.0f)};
u32 lane = rb_rng_range_u32(&gameplay, 0, 4); /* 0, 1, 2 or 3 */

u32 chances[] = {80, 9, 6, 3, 2};               /* nothing, gold, trap, bomb, heart */
u32 bonus = rb_rng_pick_weighted(&gameplay, chances, RB_ARRAY_COUNT(chances));

f32 wobble = rb_noise_1d(7, seconds * 15.0f);   /* in [-1, 1], about 15 turns a second */
```

## Sandbox
The random hall (3.2, [sandbox.md](sandbox.md)): the seed (R a new one, B the previous), 1024
points from it, 16384 integers in [0, 16) whose bars stand level, and 15000 draws by weights 1, 2,
4 and 8, each bar reaching the yellow line of the share it should get. The noise is plotted in the
camera hall (1.3), under the field it shakes.

## Decisions
- PCG32 (ADR 0019, A3), explicit state only (B1), the game picks and logs the seed (C1).
- `.c` + `RB_API` (D2); the engine-wide rule: header-only only for minimal, stateless functions
  used inside expressions in hot code.
- A draw by integer weights, the list walked at each draw (ADR 0042, 1).
- Value noise for the games' camera shakes, smooth at any frame rate (ADR 0043, B1).

## Future work
- Saving and restoring the state, with record and replay.
- A seed from the command line, once games can add their own options (a game's command can
  already restart with one: `blink.restart <seed>`).
- More distributions when a game needs them.
- A shuffle bag (draws without putting back) when a game suffers from unlucky streaks; Vose's alias
  table for long lists.

## History
| Version | Date | Change |
|---|---|---|
| v0.2.0 | 2026-11-24 | First version: PCG32, integers and floats in a range |
| v0.3.1 | 2026-12-06 | `rb_rng_pick_weighted`: a draw by integer weights (ADR 0042) |
| v0.3.1 | 2026-12-06 | `rb_noise_1d`: smooth value noise, for the camera's shake (ADR 0043) |
| v0.4.0 | 2026-12-14 | The shake itself is each game's; the noise stays (ADR 0062) |
| v0.4.0 | 2026-12-17 | Names by the rules (ADR 0057): `rb_rng_make` |
