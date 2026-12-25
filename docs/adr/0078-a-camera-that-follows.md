# 0078 — A camera that follows: two functions, not a controller

- **Status:** Accepted
- **Date:** 2026-12-25

## Context
Seedling's garden is 768x512 units and a window shows 320x180 of them: the camera follows the farmer.
On the farmer at every frame, each start and stop is a jolt of the whole screen, and near the
garden's edge half of it shows nothing.

The jolt goes away when the camera covers, each time, a part of the way that is left. The usual
`lerp(a, b, 0.1)` depends on the frame rate: after a quarter of a second 21% of the way is left at 60
frames a second, 2% at 144.

[ADR 0035](0035-camera-motion.md) left the follow controller's shape to Seedling. Since then the
engine holds only what has one right way to work ([ADR 0061](0061-what-goes-into-the-engine.md)), and
the camera's shake went back to the games for it
([ADR 0062](0062-public-functions-read-again.md)).

## Options
**A. What goes into the engine**
1. A controller, `rb_camera2d_follow`: damping, dead zone, look-ahead, bounds, each off at zero — one
   call; the order and the way they combine are chosen for every game, and two of the four have no
   user.
2. The parts with one right answer: the damping, and the bounds. The game combines them, and adds a
   dead zone or a look-ahead in a few lines — two calls; how a camera follows stays each game's.
3. Nothing — every game writes the damping again, which is easy to get wrong.

**B. The damping's rate**
1. Per second, `1 - exp(-rate * dt)`: the exact solution, a number that also says how far behind the
   camera stays (at most speed / rate).
2. As a half-life, in seconds — easier to imagine; the same formula with one more constant, and the
   distance behind is no longer read from it.

**C. Bounds smaller than the area shown**
1. Centered, each axis on its own.
2. The top-left corner wins — a small room stuck in a corner of the window.

## Decision
**A2, B1, C1.**

- `rb_damp(a, b, rate, dt)` and `rb_vec2_damp` in `math.h`, beside `rb_lerp`: a camera is only one of
  the things that run after another.
- `rb_camera2d_keep_inside(camera, target, bounds)` in `camera2d.h`: a camera in, a camera out, as
  the other moves. No area in `bounds`: the camera as it is.
- At every step, the damping first and the bounds last, on the camera kept for the next step: it
  leaves the edge as soon as what it follows comes back.
- **Seedling** has damping and bounds, no dead zone and no look-ahead.

## Consequences
- The camera moves in the fixed steps and is drawn between the last two, so a replay shows it the
  same.
- Hollow, a platformer, can follow at a rate of its own on each axis, or only once the player lands,
  with the same two functions.
- A pixel-art game still rounds the camera to the window's pixels by itself.
