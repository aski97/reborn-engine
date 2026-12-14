# 0062 — The public functions read again: the shake, the texture draws, a button's press

- **Status:** Accepted
- **Date:** 2026-12-14

## Context
The engine holds what has one right way to work, whatever the game
([ADR 0061](0061-what-goes-into-the-engine.md)). Read with that rule, the public functions, about
200, hold but for three points:

- **`rb_camera2d_shake`** decides how a game feels: how the strength of a blow becomes a motion.
  [ADR 0043](0043-camera-shake.md) lists several good ways for each part of it. Blink and Orbit use
  it with the same numbers, which is no reason to keep it.
- **`rb_renderer_draw_texture` and `rb_renderer_draw_texture_region`** are two more ways to say what
  `rb_renderer_draw_sprite` says. No game calls them.
- **A button acts when the mouse goes down.** Everywhere else it acts when the mouse comes up over
  it, and a press can be taken back by moving away. [ADR 0052](0052-user-interface.md) chose down
  because Blink did so.

## Options
**A. The shake**
1. Each game has its own, a few lines over `rb_noise_1d`, which stays: smooth, the same for a seed
   at any frame rate, it is the part that is easy to get wrong.
2. The engine moves the camera by a strength, the game squares its trauma — the curve is the game's,
   the noise and its two axes still the engine's choice.
3. As it is.

**B. The texture draws**
1. Removed: `rb_renderer_draw_sprite` for anything with a texture, `rb_renderer_draw_quad` for a
   plain rectangle, which the games draw everywhere.
2. Kept as shorthands — shorter calls; two more functions to learn, each new field of a sprite out
   of their reach.

**C. A button's press**
1. On release over the same button, as in every program; a button held down has a state of its own to
   draw.
2. On the way down, as it is — a step or two sooner; no way back from a wrong press.

**D. A release that is not the player's** (the window loses the focus while the button is held, and
the platform releases it)
1. The event says so (`canceled`), and the interface drops the press.
2. Nothing: Alt+Tab with the mouse held on a button would press it.

## Decision
**A1, B1, C1, D1.** A1 replaces the function of ADR 0043 (C1), its trauma and noise stay in the
games; B1 the shorthands kept by [ADR 0027](0027-sprites-and-rotation.md); C1 the press of ADR 0052
(D1).

- `rb_ui` remembers the widget held, by name, since the list is made again at every event.
  `rb_ui_event` takes both the press and its release; `pressed` comes with the release.
- `RB_UI_HELD`: the mouse is down on the widget and still over it. Moved away, the widget is idle,
  and so are the others until the release.
- `rb_mouse_button_event.canceled`: only on a release, when the window lost the focus or real input
  was turned off.
- A click on the field stays on the way down: there the moment is the game.

Looked at and kept: fitting, zooming and blending a camera (only the sandbox uses them today, one
right answer each); the audio's test tone and stall (diagnostics, not a game's).

## Consequences
- The games look and play as before, but for the buttons: they act at the release, and show when
  they are held.
- A recorded session that clicks buttons acts a step later: `input.click` releases in the step after
  the press.
- Seedling writes its own shake, or copies a game's: five lines.
