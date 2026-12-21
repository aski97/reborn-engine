# 0065 — Renderer backends: a table of functions, and one that draws nothing

- **Status:** Accepted
- **Changed by:** [0072](0072-batched-2d-renderer.md) (a backend gets batches of shapes, no longer
  one at a time)
- **Date:** 2026-12-16

## Context
The Vulkan files implemented the renderer's public functions whole, and the application always
starts a renderer. So nothing that runs the app ran without Vulkan, even when no pixel mattered: of
the 80 tests left out of Windows' CI, whose machines have no driver
([ADR 0054](0054-continuous-integration.md)), 21 check the game loop, commands and injected input,
6 the fonts.

A *backend* is one of several implementations behind the same public functions
([ADR 0058](0058-source-layout.md)). Its table of functions waits for the second backend, since with
one it would copy its shape; how a backend is picked was still to decide. A renderer that draws
nothing is the second one. Audio has had both since [ADR 0036](0036-audio.md).

## Options
**A. How the backend is picked**
1. When building, as the platform's ([ADR 0059](0059-os-services-and-native-handles.md)) — direct
   calls; one per program, so the tests would need a second build of the engine.
2. At startup, by name, through a table of functions — both in every program; an indirect call a
   draw.
3. Plugins, a DLL each — backends added without rebuilding the engine; nobody needs that.

**B. Where the table cuts**
1. At the public functions — nothing between a game and its backend; each one writes again the
   checks, the camera, the textures' handles, the shapes' geometry.
2. Below the geometry — all of that written once, a backend gets shapes ready to draw.
3. At the GPU's own level (buffers, pipelines, command lists), as engines that run on several
   graphics APIs do — the most code, worth it with a second API.

**C. When the null backend runs**
1. Only when asked for by name; a missing Vulkan stays a failure with its reason.
2. Also when Vulkan is missing, as audio does — a game without sound can be played, one without a
   picture looks frozen.

**D. A null backend for the platform too**
1. Not now: windows open in both CIs, for real on Windows, under Xvfb on Linux.
2. Yes — no user today.

## Decision
**A2, B2, C1, D1.**
- `rb_renderer_config.backend`: NULL or `"vulkan"`, or `"null"`. A name that does not exist is
  refused with the rest of the config. `rb_renderer_info` and `renderer.info` say which one runs.
- `renderer/renderer.c` implements the public functions over the table in
  `renderer/renderer_backend.h`. It keeps the textures' handles and sizes, the current space, the
  frame's state; a backend knows textures by slot, and never sees a stale handle, a draw outside a
  frame, a minimized window. The white texture of plain quads is one more slot, made by
  `renderer.c`: backends have no special case for it.
- A backend gets the window's native handles and its size, not the platform.
- The null backend (`renderer/null/`) simulates a monitor on the clock: with vsync, a frame begins
  every 60th of a second, so the loop runs at a game's pace. Captures fail, logged.
- The platform keeps its backend chosen when building (ADR 0059, C1).

## Consequences
- The tests of the app and of the fonts run on machines without Vulkan; Windows' CI leaves out only
  the suites that test Vulkan itself. The whole app over Vulkan is checked by the replay tests.
- What `renderer.c` decides (clipping, regions, slots) is tested on a backend of the test's own,
  which writes down what it receives.
- The batched renderer will collect its quads in `renderer.c`; the table then carries batches.
- Measured on the text hall (a draw a glyph, release): the cost of the indirect calls is below the
  difference between one run and the next.
- A second graphics API would show whether the cut is at the right height: B3 stays possible below
  this table.
