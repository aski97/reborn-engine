# 0039 — Vsync at run time

- **Status:** Accepted
- **Changed by:** v0.4.0 (C2: the sandbox shows it in one hall with the input's latency, 5.1)
- **Date:** 2026-12-06

## Context
Vsync is chosen once, in `rb_renderer_config.vsync` (ADR 0013, O2: a `bool`; on is FIFO, off tries
MAILBOX, then IMMEDIATE, then FIFO), and never changes while the game runs. With vsync on, every
frame lasts a refresh period, so the frame statistics (ADR 0025) cannot show what the engine costs;
measuring means restarting with another config. Later, a game's settings menu (Hollow) and the
console variables will switch it while the game runs.

The present mode is part of the swapchain: changing it means building the swapchain again, which
the renderer already does when the window changes size.

Constraints:
- Vulkan's names stay out of game code (ADR 0013, O3).
- The switch must not touch the swapchain while a frame uses its images.
- The present mode obtained may differ from the one asked for: a surface may offer FIFO only.

## Options
**A. The setting's shape** (public: the config, a setter, later a menu and console variables)
1. `bool vsync` in the config and `rb_renderer_set_vsync(renderer, bool)` — as today; "off" hides
   two behaviors (MAILBOX without tearing, IMMEDIATE with it), and adaptive vsync (FIFO_RELAXED:
   wait when on time, tear instead of waiting when late), what games' menus offer, cannot be added
   without changing every call.
2. An enum of intents, `rb_vsync`: `RB_VSYNC_ON` (0) and `RB_VSYNC_OFF` now, more values with
   their first user — one type for the config and the setter; a zeroed config gets vsync on.
3. Vulkan's present modes — rejected by ADR 0013 (O3).

**B. When a change takes effect**
1. At the next frame's begin, through the path a resize takes: the setter records the request and
   marks the swapchain stale — one path, already in use; a frame later.
2. In the setter — between begin and end the swapchain's images are in use: checks and a second
   path.

**C. The sandbox's demonstration** (V is taken by the WAV hall)
1. A global key and the overlay, which shows the present mode and the frame-time graph.
2. A hall of its own: the vsync asked for and the present mode obtained, frame rate and interval,
   bars sweeping across that tear where the present mode lets them.

## Decision
**A2, B1, C2.** This replaces ADR 0013's O2 (its fallback order stays).

- **API** (`reborn/renderer.h`): `rb_vsync` with `RB_VSYNC_ON` = 0 and `RB_VSYNC_OFF`;
  `rb_renderer_config.vsync` takes it, so a zeroed config has vsync on. `rb_vsync_name` gives
  `"on"` or `"off"`. `rb_renderer_set_vsync(renderer, vsync)`: the same value does nothing;
  otherwise the request is logged and the swapchain is rebuilt at the next `begin_frame` (B1),
  logged with the present mode obtained. `rb_renderer_info.vsync` is the request, `present_mode`
  what the surface gave.
- **Present modes:** on is FIFO; off is MAILBOX, then IMMEDIATE, then FIFO, as in ADR 0013. The
  Vulkan layer receives `rb_vsync`, so a later value changes only the choice there.
- **Command:** `renderer.vsync [on|off]`, in the engine: with an argument it asks for that vsync;
  the reply gives the request and the present mode in use (the new one shows after the next frame).
  The `renderer.*` commands move to their own file, `app/app_renderer.c`: neither is a statistic.
- **Sandbox:** a vsync hall (5.5). Y switches vsync; the hall shows the request, the present mode,
  frames per second and the interval between frames, and vertical bars sweeping fast across, the
  usual test for tearing (visible where nothing composes the window: fullscreen, some Linux
  desktops).

## Consequences
- The frame statistics can show what a frame costs, without a restart: switch vsync off, read
  `stats`, switch it on again.
- A setting in a menu or a console variable is one call.
- Adding adaptive vsync is a value of the enum and a line in the present-mode choice; no caller
  changes.
- With vsync off the loop runs as fast as it can (`max_fps` uncapped by default, ADR 0013, X2): a
  CPU core and the GPU at full load while it lasts.
- On Linux under Xvfb, lavapipe does not wait for a refresh: the switch is checked there, the pace
  only on a real display.
