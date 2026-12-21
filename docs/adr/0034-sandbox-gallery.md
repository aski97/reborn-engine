# 0034 — The sandbox as a gallery

- **Status:** Accepted
- **Changed by:** v0.4.0 (B2: other areas and halls, in `docs/features/sandbox.md`; F1: a hall's keys
  work in that hall only, the overlay has no HUD scale);
  [0072](0072-batched-2d-renderer.md) (a hall shows its contents at any zoom)
- **Date:** 2026-11-29

## Context
The sandbox shows every engine feature (ADR 0014, B1). Each feature added a panel in window pixels,
placed by hand where room was left in a 1600x900 window: by v0.3.0 they overlap (the threads panel
covers the world field, the files panel the text demo), a smaller window makes it worse, and the
next features (audio, vsync, sprite sheets) have nowhere to go. `sandbox/src/game.c` holds all of
it in 2144 lines.

The sandbox becomes a world of halls, one feature (or a few related ones) per hall, which a camera
visits. What stays on the screen is what belongs to it: the stats overlay and the HUD scale.

Two constraints come from the engine:
- **Bitmap text is sharp only at whole scales** (ADR 0021): a font pixel over 2.5 screen pixels
  covers 2 and 3 in turn. The camera must be able to stop where a world unit is a whole number of
  pixels.
- **The 2D camera always fills the window** (ADR 0016): its design area fits the window, bars
  around. The camera demo (a field of its own, bars when the aspect differs) cannot live inside a
  hall without a way to put a camera into part of the window.

## Options
**A. World units**
1. Design pixels: one unit is one screen pixel at zoom 1, the camera's size is the window's in
   pixels, so its zoom is exactly pixels per unit and a whole zoom keeps text sharp — today's
   panels move into the world as they are, at half their pixel sizes.
2. Abstract units, like the old field (16x9) — every hall redrawn in new units; sharpness computed
   hall by hall.

**B. How halls are laid out and reached**
1. Nine halls on a 3x3 grid, one per key 1–9 — tidy; the tenth feature has no key.
2. One row per area (graphics, text, math...), halls of equal size along it: 1–9 fly to an area's
   first hall, the arrows to the neighbor hall, 0 shows all, a click on a hall flies there — a new
   feature is a hall at the end of its row, a new area a new row.
3. One hall per feature, each its own size, placed by hand — the closest fit; keys run out and the
   overview is ragged.

**C. A camera in part of the window**
1. `rb_camera2d.viewport`, a rectangle in window pixels, zero by default (the whole window): the
   design area fits inside it, bars around; screen-to-world and back follow it. The renderer keeps
   its viewport on the whole image and folds the field into the projection, so a viewport larger
   than the device allows or partly off the window needs no special case; the scissor is the field
   clipped to the window — split screens and minimaps get the same field later.
2. No engine change: the old field's contents become a hall in gallery units — the sandbox stops
   showing the design area and its bars.

**D. Moving between halls**
1. A flight of fixed length (0.4 s), eased (smoothstep), the zoom interpolated in logarithms so it
   changes at a steady rate, on the wall clock — always arrives; WASD or the wheel stop it.
2. A jump — simplest; the viewer loses where they came from.
3. An exponential approach (a fraction of the distance left each frame) — the follow camera of a
   game (Seedling); no duration, never quite there.

**E. Free movement**
1. The wheel zooms about the cursor (the point under it stays there), WASD pans at a steady speed
   on screen, the same at every zoom.
2. The wheel zooms about the view's center — simpler math; the point of interest slides away.

**F. Code**
1. A file per hall (`hall_<name>.c`), each with its state and optional `init`, `shutdown`,
   `update`, `draw` and `click`, listed in one table in `gallery.c`; the camera, the flight and the
   overview in `gallery.c`; the HUD in `hud.c`; `game.c` only the engine's callbacks — adding a
   hall is a file and a table row.
2. `game.c` kept whole, the panels moved into the world — no structure to add; the file keeps
   growing.

## Decision
- **A1:** design pixels. A hall is 640x360 units: in the default 1280x720 window it fills the
  screen at zoom 2, in 1920x1080 at zoom 3. Text inside a hall is the font's own size (8) or a
  whole multiple; the text demo keeps a line at 1.25 times it, which no whole zoom up to 3 sharpens.
- **B2:** five areas, as rows, 64 units apart:

  | Key | Area | Halls |
  |---|---|---|
  | 1 | Graphics | Quads and sprites · Circles · Camera |
  | 2 | Text | Font and text |
  | 3 | Math | Vectors and bounces · Random numbers |
  | 4 | Driving from outside | Commands and input · Screen capture |
  | 5 | System | Files · Threads |

  1–9 fly to an area's first hall (to the hall seen last in it is a later choice if rows grow
  long), ← → along the row, ↑ ↓ to the row above or below (the same column, or its last hall), 0 to
  the overview, a left click on a hall other than the current one flies there; on the current hall
  the click goes to the hall (the camera hall drops its marker). The nearest whole zoom at which the
  hall fits; a window too small for zoom 1 fits it at a fraction. Each row's name is written left
  of it, for the overview, where the sandbox starts.
- **Below zoom 0.5 a hall shows only its number and title.** With every hall's contents the
  overview took 43 ms of rendering a frame in a debug build (one draw call a glyph), 3 ms without;
  the text is unreadable there anyway. The batched renderer is the remedy that lets them back.
- **C1:** `rb_camera2d.viewport` in the engine. The camera hall shows the old field (16x9 units,
  grid, marker, text in world units) through a camera of its own whose viewport is the hall's frame
  on screen, its width breathing on game time so bars come and go without resizing the window.
- **D1** for keys and clicks. `sandbox.goto <hall|area|all>` jumps without a flight: an agent's
  next capture shows the hall, not a frame of the way there.
- **E1.** Zoom 0.1 to 16; Z (the field's zoom reset) goes, 0 replaces it.
- **F1.** Navigation is in `on_event` and the flight and WASD in `render`, on the wall clock: the
  viewer is not the simulation, and the pause (ADR 0022) stops updates, not the visit. The halls'
  own keys (T, R, B, F, P, Q, C) stay global and in `update`, as before. L turns the overlay on
  and off, off at start: the stats, the frame-time graph and the HUD scale, which would otherwise
  cover the hall in a 1280x720 window. The threads, which the overlay also showed, have a hall of
  their own.

## Consequences
- A feature lands in a hall of its own without moving the others; a window of any size shows a
  hall whole and sharp.
- The camera's viewport is public API: a field may now sit anywhere in the window, partly off it
  or larger than it. Games keep zero (the whole window) and see no change.
- Halls only as large as the default window at zoom 2: a hall that outgrows 640x360 splits in two.
- Halls draw in their own coordinates through a camera shifted by their position, so moving a hall
  is one table change.
- The overlay still covers part of the hall it is over: L hides it.
- The cost of one draw call per quad shows: the more halls in view above zoom 0.5, the longer the
  frame in a debug build.
