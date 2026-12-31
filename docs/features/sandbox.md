# Sandbox

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.1.0 (2026-11-15) |
| **Code** | `sandbox/src/`, `sandbox/tests/replay/` |
| **ADRs** | [0014](../adr/0014-games-and-sandbox.md), [0034](../adr/0034-sandbox-gallery.md), [0035](../adr/0035-camera-motion.md), [0037](../adr/0037-input-latency.md), [0038](../adr/0038-hash-map-and-name-hashes.md), [0039](../adr/0039-vsync-at-run-time.md), [0040](../adr/0040-threads-readable-by-agents.md), [0042](../adr/0042-weighted-draw.md), [0043](../adr/0043-camera-shake.md), [0046](../adr/0046-saves-folder-and-durable-writes.md), [0047](../adr/0047-json.md), [0052](../adr/0052-user-interface.md), [0055](../adr/0055-replay-tests.md), [0062](../adr/0062-public-functions-read-again.md), [0063](../adr/0063-rounded-corners-and-borders.md) |

## Summary
The engine's showcase (ADR 0014, B1): the features worth seeing or hearing, each in a hall of a
gallery that a camera visits. Not a game: what it shows is the engine. What has nothing to show
(files, JSON, the hash map, threads) has tests, not a hall. The modules have theirs too.

## API
```sh
./build/debug/bin/sandbox --listen 7777
./build/debug/bin/reborn-cmd 7777 "sandbox.goto circles" "screen.capture circles.png"
```
Adding a hall: a file with its functions, its state in `sandbox.h`, a row in `gallery.c`, a visit in
the [replay session](replay-tests.md).
```c
/* hall_example.c */
static void example_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer_draw_quad(view->renderer, 16.0f, 48.0f, 64.0f, 64.0f, SANDBOX_YELLOW);
}

const sandbox_hall SANDBOX_HALL_EXAMPLE = {
    .name = RB_STRING("example"), .title = RB_STRING("EXAMPLE"), .keys = RB_STRING("X does it"),
    .draw = example_draw};

/* gallery.c */
static const sandbox_hall *const MATH_HALLS[] = {&SANDBOX_HALL_VECTORS, &SANDBOX_HALL_RANDOM,
                                                 &SANDBOX_HALL_EXAMPLE};
```

## Spec
**The halls,** in rows by area (`sandbox.goto` takes the names in code):

| Area | Hall | What to look at | Keys |
|---|---|---|---|
| 1 `graphics` | 1.1 `quads` | Colors, a texture in code and an image from a file, turning; a glow blending under the mouse | T: sharp or smooth textures |
| | 1.2 `circles` | Disc, ring, sector, arc: smooth edges at any zoom | |
| | 1.3 `corners` | Rounded corners and borders, translucent, on a texture, turned | |
| | 1.4 `camera` | A 16x9 field in a viewport that changes shape: it keeps its own, with bars | Click: a marker, in the field's units |
| | 1.5 `sprites` | A sheet and its cells, flips, a walk and its frames, sprites placed by corner and by center | |
| | 1.6 `tilemap` | Seedling's first garden: the whole map, and a camera that follows a farmer, with the cells it draws | F: camera on the farmer at once, B: past the edges, C: every cell drawn |
| | 1.7 `slices` | A painted frame on a panel that changes size, stretched whole and cut in nine | C: the cuts |
| 2 `text` | 2.1 `text` | The font's whole atlas, alignments, sharp and uneven sizes; Seedling's font, from an image, with accents | |
| | 2.2 `ui` | Widgets in a small window of its own, whose size sets the HUD's scale: every anchor, rows, columns, a grid | Mouse, or Enter and the arrows: LOOK draws them another way, SIZE changes the window |
| | 2.3 `sliders` | Sliders and check boxes, and what they change | Mouse, or Enter and the arrows |
| | 2.4 `wrap` | A paragraph in boxes that get narrower and wider | B: what becomes of a word too long |
| | 2.5 `scroll` | Panels that scroll, one way and both | Mouse, wheel, or Enter and the arrows; C: without the clip |
| | 2.6 `languages` | The same texts in English and Italian, with plurals and decimals; the system's languages | N: another number |
| 3 `math` | 3.1 `vectors` | A ball bouncing in a ring; a needle on the mouse, a bead running after it the shorter way | Move the mouse |
| | 3.2 `random` | Points, level and weighted draws, smooth noise, all from one seed | R: a new seed, B: the one before |
| 4 `sound` | 4.1 `sounds` | Sounds made in code, from WAV files and from a QOA one, with their memory; the 32 voices, each as high as its volume; what the mixer counts | Click a row: play; - =: master volume, [ ]: the hum's group, ; ': the others' |
| | 4.2 `audio` | The device, its buffer and underruns, a test tone | N: tone, M: pitch, U: stall |
| 5 `control` | 5.1 `frame` | Vsync and the input's age: bars that can tear, a square that trails the cursor; whether the window is fullscreen | Y: vsync, I: input early or late |
| | 5.2 `outside` | Steps, pause and injected input as the engine sees them; the last capture | P: capture |
| | 5.3 `assets` | Every file loaded, its memory, how many times it was asked for | R: ask again |

- **Moving:** 1–9 fly to an area's first hall, ← → along the row, ↑ ↓ to the row above or below
  (same column, or its last hall), 0 to the overview (the start), a left click on another hall
  flies there. WASD pans, the wheel zooms about the cursor (0.1 to 16), unless it is over a panel that
  scrolls. F11: fullscreen, in any hall. The overview shows the halls at work, small.
- **Widgets by keyboard:** in a hall that has them Enter gives them the arrows, Esc takes them back.
- **Keys of the halls:** the current hall's alone, the one with the yellow border; they work while
  paused, but P's picture waits for the next step (`screen.capture` does not). The overview has
  none. The hum and the test tone stop when their hall is left.
- **Overlay:** L turns it on and off (off at start), over any hall: the engine's numbers
  ([statistics.md](statistics.md)) above the graph of the last 120 frame times, with lines at 60 and
  30 fps.
  - Left: fps and steps per second; frame, work, update and render times and the input's age
    (average, 1% for frames, maximum); the shapes drawn and their draw calls; the GPU, the present mode
    and vsync, the swapchain's size and images; the memory of textures and buffers; validation errors
    (red from the first) and warnings.
  - Right: memory used and peak per tag, the two arenas with their committed pages (`comm`), the
    process's resident memory and its peak.
- **Clear color:** the wall between the halls turns around the hue wheel on the wall clock, so it
  moves while paused too: frames keep reaching the screen.
- **Log:** every event (at DEBUG, the mouse's moves at TRACE), to the console and to
  `logs/sandbox.log.jsonl` in the player's folder.
- **Commands:**
  - `sandbox.goto <hall|area|all>` (a hall's or an area's name, an area's number, `all` or `0`)
    jumps without a flight, so the next capture shows the hall; replies with the zoom and the
    hall's rectangle in window pixels.
  - `sandbox.state`: where the camera is (`dock`: `hall`, `all` or `free`; `flying`; the `hall`
    docked at or under the view's center and its `rect`; `camera`), whether the arrows are its
    widgets' (`in_widgets`), every hall's number (`halls`), how many rows clicks played in the sounds
    hall (`sound_plays`).
  - `sandbox.clear [<r> <g> <b>]` fixes the clear color; without arguments it turns again.
  - `sandbox.seed <n>` gives the random hall a seed.

## Design
```mermaid
flowchart LR
    M["main.c"] --> G["game.c<br/>callbacks, event log,<br/>clear color, capture booking"]
    G --> GA["gallery.c<br/>table of areas and halls,<br/>camera, flight, input, sandbox.goto"]
    G --> H["hud.c<br/>overlay (L)"]
    GA --> HALLS["hall_*.c<br/>init, shutdown, update,<br/>draw, key, click, release, leave"]
    HALLS --> C["common.c<br/>colors, clocks, styles, tables"]
    HALLS --> LK["look.c<br/>Reborn's own look<br/>for panels and widgets"]
    H --> C
```

- **A hall** is a `sandbox_hall` (`sandbox.h`): a name, a title, its keys, and optional functions.
  `init` runs in the table's order, `shutdown` in reverse; `update` every step, seen or not; `draw`
  in view only; `key`, `click`, `move`, `release`, `wheel` and `widgets_key` (the arrows after an Enter)
  on the current hall only, so two halls may use the same letter; `leave` when it stops being the
  current one.
- **Reborn's own look** (`look.c`, painted in `assets/images/look.png`): panels and widgets for the
  engine's tools, tried in the interface's halls. A game draws its own.
- **Size:** 640x360 world units, a unit a pixel at zoom 1: a hall fills a 1280x720 window at zoom 2
  and 1920x1080 at zoom 3, bitmap text sharp.
- **The gallery's camera** has the window's pixel size, so its zoom is screen pixels per world
  unit. Each hall draws through a copy shifted by its corner: its own coordinates start at (0, 0).
  A hall may set a camera of its own (the camera hall, with a viewport); the gallery sets the
  hall's back after it.
- **The camera's moves** are the engine's ([camera2d.md](camera2d.md)): a dock's target is
  `rb_camera2d_fit` (whole pixels for a hall, a margin for the overview), the flight, 0.4 s on the
  wall clock, `rb_camera2d_blend` toward the target recomputed each frame; the wheel
  `rb_camera2d_zoom_at`. Navigation runs in `on_event` and the camera in `render`, so both work
  while paused.
- **What moves in a hall** follows game time, so the replay's images are the same at each run.

## History
| Version | What it brought |
|---|---|
| v0.1.0 | A window, every event logged |
| v0.3.0 | A gallery of halls visited by a camera, with sound; `sandbox.goto`, `sandbox.state` |
| v0.3.1 | Draws by weight and the camera's shake |
| v0.3.2 | The halls of saves and JSON; icon and version |
| v0.3.3 | The hall of the user interface |
| v0.4.0 | From 20 halls to 12, corners and borders among them; `sandbox.seed`; keys for the current hall only |
| v0.5.0 | 20 halls: sheets, tile maps, images cut in nine, sliders, wrapped text, panels that scroll, languages, assets; widgets by keyboard; F11; the overview shows the halls at work |
