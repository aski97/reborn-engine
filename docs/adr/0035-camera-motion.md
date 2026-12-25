# 0035 — Moving a 2D camera: fit, zoom at a point, blend

- **Status:** Accepted
- **Date:** 2026-11-29
- **Changed by:** [0078](0078-a-camera-that-follows.md) (A1: no follow controller; two functions,
  the damping and the world's bounds, combined by the game)

## Context
The sandbox's gallery (ADR 0034) moves its camera in three ways, written in `gallery.c`: it fits a
hall at the largest whole zoom (and the overview with a margin), it zooms about the cursor, and it
flies between two cameras (smoothstep, the zoom in logarithms). Nothing there is the sandbox's:
an editor zooms at the cursor, a strategy map flies to a unit, every pixel-art game fits its field
at a whole scale. In the sandbox they have no tests (it has no test executable).

Games also *follow* a target: damping, a dead zone, look-ahead, world bounds, shake. Each of those
is a choice about how the game feels, and no game follows anything yet (Seedling's gardener will).

## Options
**A. What goes into the engine now**
1. Pure functions that take a camera and return one, the three the gallery uses, plus smoothstep
   in `math.h`; a follow controller with Seedling — the game keeps the state, the clock (steps or
   wall clock, paused or not) and the curve; the primitives have a user and get tests.
2. The primitives and a follow controller (`rb_camera2d_follow`: target, dead zone, look-ahead,
   bounds, damping, shake) — ready for Seedling; its behaviors designed without a game asking.
3. Nothing until Seedling — no work; the gallery's math stays untested.

**B. Fitting a rectangle**
1. `rb_camera2d_fit(camera, target, &(rb_camera2d_fit_desc){rect, margin, whole_pixels})`: the
   same camera, its center on the rectangle and its zoom the largest that shows it whole inside
   the field, minus `margin` window pixels on each side; `whole_pixels` rounds the pixels a world
   unit covers down to a whole number (at least 1). Works for any size and viewport — fields
   added later default to zero.
2. A `bool whole` parameter — shorter; the next option (a margin, an anchor) changes every call.

**C. Blending two cameras**
1. Center, size and viewport linear; the zoom geometric (`exp(lerp(log a, log b, t))`): from 0.5 to
   2 it passes 1 halfway, a steady rate to the eye. `t` not clamped, as `rb_lerp`.
2. Everything linear — the zoom rushes at the start of a zoom-in and drags at the end.

**D. Easing**
1. `rb_smoothstep(edge0, edge1, x)`, GLSL's: 0 below `edge0`, 1 above `edge1`, `3t² − 2t³` between
   — names follow GLSL (ADR 0026); clamped, so a flight past its end stays at 1.
2. `rb_smoothstep(t)` on [0, 1] only — shorter; a second name for GLSL's function.

## Decision
- **A1.** `rb_camera2d_fit`, `rb_camera2d_zoom_at`, `rb_camera2d_blend` in `reborn/camera2d.h`,
  `rb_smoothstep` in `reborn/math.h`. The gallery migrates to them and behaves as before. A follow
  controller, and the frame-rate independent damping it needs (`1 - exp(-k dt)`), wait for
  Seedling in the backlog.
- **B1**, **C1**, **D1**.
- `rb_camera2d_zoom_at(camera, target, point, zoom)`: the world point under `point` (window
  pixels) stays there; viewport included. The caller clamps the zoom.

## Consequences
- A game animates its camera with its own clock: a flight is a blend of two cameras with an eased
  `t`; the engine keeps no camera state.
- Fitting at a whole scale is per camera; `rb_text_pixel_scale` (ADR 0031) stays the HUD's own,
  whole steps of a design height.
- The follow controller's shape is decided when Seedling needs it.
