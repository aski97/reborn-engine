# 0031 — The HUD scale and clamp in the engine

- **Status:** Accepted
- **Date:** 2026-11-28

## Context
Orbit, the second game, copied two things from Blink:
- **The HUD's scale** (ADR 0021, G1): how many window pixels one pixel of the builtin font covers,
  `max(1, floor(height / 180))`, so bitmap text stays sharp. ADR 0021 left the helper in Blink
  until a second game computed it; Blink's and Orbit's functions and tests are now identical.
- **Clamping** a number into a range: Orbit's rules (`clamp_f32`: the arc's turn per step, where
  the ball hit the arc), the sandbox (the zoom, the needle's turn) and the rounded tile of both
  games' icons each write it with a chained ternary. C has `fminf` and `fmaxf` but no clamp; GLSL
  and Java (21) have one. The mixer will clamp volumes and mixed samples next.

The copies already disagree on one case: `color.c` turns a NaN alpha into 0 on purpose (`!(a >
0.0f)`), Orbit's form lets NaN through.

## Options
**A. Where the HUD scale goes, and its shape**
1. `rb_text_pixel_scale(pixel_height, design_height)` in `reborn/text.h` — beside the rule it
   serves (a bitmap font is sharp at whole multiples of its height); the design height stays the
   game's choice (ADR 0021: G is a game's choice). One more parameter per call.
2. The same with 180 fixed in the engine — one parameter less; a game that wants larger text (a
   step per 120 pixels) cannot have it.
3. A general whole-number fit in `math.h` ("how many times `design` fits in `size`, at least
   1"), which pixel-art enlargement could reuse per axis — the most general; only text uses it
   today, and the name says less about where it is needed.

**B. What moves**
1. Only the scale — the one part both games share exactly; their HUD structs have the same fields
   but the functions using them differ (Blink anchors text to the edges, Orbit centers lines).
2. A HUD context too (`rb_hud`: renderer, font, scale, size, center, draw helpers) — the start of
   a UI layer, before a game needs more than a few text calls (Hollow's menus are the trigger in
   the backlog).

**C. `rb_clamp` and NaN**
1. NaN passes (`x < lo ? lo : x > hi ? hi : x`) — as C++'s `std::clamp` and Java's `Math.clamp`;
   a bug that makes a NaN still shows downstream (a log, a state command). Code that must never
   pass one on (a color for the GPU, a sample for the audio device) checks for it itself.
2. NaN becomes `lo`, as `color.c` does — safe at those boundaries; elsewhere it hides the bug (a
   NaN speed silently becomes the minimum).
3. An assert on NaN in debug builds — stops the bug where it starts; it would fire where a NaN is
   tolerated on purpose today (a NaN alpha given to `rb_color_srgb`).

## Decision
**A1, B1, C1.**
- **`rb_text_pixel_scale(f32 pixel_height, f32 design_height)`** in `reborn/text.h`:
  `floor(pixel_height / design_height)`, at least 1. `floorf` instead of a cast to an integer: a
  float too large for the integer, or NaN, makes that conversion undefined behavior. A height of
  0 or less, or NaN, gives 1. `design_height` must be above 0 (`RB_ASSERT`).
- **`rb_clamp(f32 value, f32 lo, f32 hi)`** in `reborn/math.h`, `static inline`, GLSL's name:
  `lo` below the range, `hi` above it, NaN passes. `lo > hi` (or a NaN bound) is a bug in the
  caller: `RB_ASSERT`. `f32` only: the swapchain's `u32` clamp stays until a second integer user.
- **Migrated:** Blink's and Orbit's HUD scale (their tests move to `tests/text/`); Orbit's
  `clamp_f32`, the sandbox's zoom and needle, both games' `in_rounded_square`.
- **Not migrated:** `color.c` keeps its NaN-to-0 form (C1: it is a boundary toward the GPU, and
  says why); Orbit's `min_f32` (one use; the C library has `fminf`).
- **Sandbox:** a panel at the top, right of the capture panel: "HUD x5" in the builtin font at the
  scale of the window's height, and the division it comes from ("1079 / 180 = 5.99").

## Consequences
- A new game gets a sharp HUD with one call, and picks its own design height.
- Clamping reads the same everywhere; the mixer starts with it. Where a NaN must not leave, the
  guard stays explicit.
- The games keep their own HUD structs and text helpers until a game needs a UI layer.
