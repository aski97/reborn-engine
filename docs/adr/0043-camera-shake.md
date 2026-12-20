# 0043 — Camera shake: trauma and smooth noise

- **Status:** Accepted
- **Changed by:** [0062](0062-public-functions-read-again.md) (C1: the shake is each game's, the
  engine keeps the noise)
- **Date:** 2026-12-06

## Context
A blow should be felt, not only seen: an explosion that jolts the whole screen for a moment reads
as an impact wherever the eye was. Blink asks for it (ADR blink-0002: a bomb, a clear, a life lost);
Seedling's camera will want it too, so it belongs to the engine.

The plain way, a random offset every frame for a fixed time, has three faults: it depends on the
frame rate (it buzzes at 144 Hz and jumps at 30), two blows close together do not add up, and it
stops dead. A replay must also show the same shake as the game it repeats.

## Options
**A. What drives it**
1. Trauma (Eiserloh, GDC 2016, "Juicing Your Cameras With Math"): a stock from 0 to 1; events
   add to it, it drains at a steady rate, the shake is trauma squared — blows add up, small ones
   barely move, it fades out smoothly.
2. An amplitude and a duration per event — simplest; two blows do not add up, it stops dead.
3. A damped spring kicked in a direction — physical, directional (recoil, knockback), less
   chaotic; it can sit beside 1 when a game needs a direction.

**B. Where the offset comes from over time**
1. Smooth noise read at a time: random values at regular ticks from a seed, blended smoothly
   (value noise) — the same motion at any frame rate, the same for a seed; a small new function.
2. A new random offset every frame — no new code; frame-rate dependent.
3. A sum of sines at odd frequencies — smooth and cheap, but a repeating pattern can show.

**C. The API**
1. A pure function, like the camera moves of ADR 0035: a camera in, a shaken copy out; the game
   keeps the trauma and the clock.
2. A stateful shaker (add trauma, update, apply) — handier, but it holds state and a clock,
   unlike every other camera function.

**D. Clicks while the screen shakes**
1. Turned into world points through the camera as last drawn, shaken — a click hits what the
   player saw; the rules still receive world points, so replays stay the same.
2. Through the steady camera — a click centered on a shaken target can miss it by the shake.

## Decision
**A1, B1, C1, D1.**
- `f32 rb_noise_1d(u32 seed, f32 x)` in `reborn/random.h`: values in [-1, 1] at whole `x`, hashed
  from the seed and the integer, blended by smoothstep between them; continuous, stateless, the
  same on every platform.
- `rb_camera2d rb_camera2d_shake(const rb_camera2d *camera, const rb_camera2d_shake_desc *desc)`:
  the same camera, its center moved by up to `max_offset` world units times trauma squared, on
  each axis by its own noise read at `time × frequency`. The desc: `trauma` (clamped to 0..1),
  `time` (seconds on the game's clock), `max_offset`, `frequency`, `seed`; fields added later
  default to zero. Translation only: the camera has no rotation yet.
- The game keeps the trauma: it adds to it on events (capped at 1) and drains it at its own rate
  each step. The HUD, drawn in window pixels, does not shake.
- Blink: a bomb adds 0.35, a life lost 0.6, a clear 0.8; it drains 1.2 a second; 0.25 world units
  at most (25 pixels at 1600 wide), 15 ticks a second. The view keeps it, timed by the steps,
  and gives the shaken camera to the drawing, to the clicks and to `blink.state`'s pixels.
- The sandbox's camera hall: a click in its field is a blow besides the marker (every letter key
  is taken), a bar shows the trauma draining, a strip plots the shake's motion over time.

## Consequences
- Any game shakes its camera with a float and one call; the shake is the same in a replay and at
  any frame rate.
- A game that turns clicks into world points uses the camera it drew; with a steady one, a click
  can miss what the player saw.
- Rotation, a direction (a spring) and a player's setting to turn shaking down come when a game or
  the settings ask for them.
