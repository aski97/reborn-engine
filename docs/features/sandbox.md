# Sandbox

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.1.0 (2026-11-15) |
| **Updated** | v0.4.0 (2026-12-15) |
| **Code** | `sandbox/src/`, `sandbox/tests/replay/` |
| **ADRs** | [0014](../adr/0014-games-and-sandbox.md), [0034](../adr/0034-sandbox-gallery.md), [0035](../adr/0035-camera-motion.md), [0037](../adr/0037-input-latency.md), [0038](../adr/0038-hash-map-and-name-hashes.md), [0039](../adr/0039-vsync-at-run-time.md), [0040](../adr/0040-threads-readable-by-agents.md), [0042](../adr/0042-weighted-draw.md), [0043](../adr/0043-camera-shake.md), [0046](../adr/0046-saves-folder-and-durable-writes.md), [0047](../adr/0047-json.md), [0052](../adr/0052-user-interface.md), [0055](../adr/0055-replay-tests.md), [0062](../adr/0062-public-functions-read-again.md), [0063](../adr/0063-rounded-corners-and-borders.md) |

## Summary
The engine's showcase (ADR 0014, B1): every engine feature worth seeing, each in a hall of a gallery
that a camera visits. Not a game: what it shows is the engine, and a feature a game brought gets
a hall too.

## Spec
- **Halls:** 640x360 world units, a world unit a pixel at zoom 1, so a 1280x720 window shows a
  hall at zoom 2 and 1920x1080 at zoom 3, bitmap text sharp. Each has its number and title, its
  own keys (top right) and the gallery's (bottom).
- **Areas:** halls in rows by area, the number of the row to the left:

  | Key | Area | Halls (`sandbox.goto` name) |
  |---|---|---|
  | 1 | Graphics | 1.1 Quads and sprites (`quads`) · 1.2 Circles (`circles`) · 1.3 Camera (`camera`) · 1.4 Corners and borders (`corners`) |
  | 2 | Text and interface | 2.1 Font and text (`text`) · 2.2 User interface (`ui`) |
  | 3 | Math | 3.1 Vectors and bounces (`vectors`) · 3.2 Random numbers (`random`) |
  | 4 | Driving from outside | 4.1 Commands and input (`commands`) · 4.2 Screen capture (`capture`) |
  | 5 | System | 5.1 Files (`files`) · 5.2 Threads (`threads`) · 5.3 Input latency (`latency`) · 5.4 Hash map (`hashmap`) · 5.5 Vsync (`vsync`) · 5.6 Saves (`saves`) · 5.7 JSON (`json`) |
  | 6 | Sound | 6.1 Audio (`audio`) · 6.2 Mixer (`mixer`) · 6.3 WAV files (`wav`) |

- **Moving:** 1–9 fly to an area's first hall, ← → along the row, ↑ ↓ to the row above or below
  (same column, or its last hall), 0 to the overview (the start), a left click on another hall
  flies there. A flight lasts 0.4 s on the wall clock and ends at the largest whole zoom the hall
  fits at (a fraction in a window smaller than the hall); docked, a resized window refits it.
  WASD pans at 900 window pixels a second, the wheel zooms about the cursor (0.1 to 16): both stop
  a flight and undock. Below zoom 0.5 each hall shows only its number and title.
- **Keys of the halls:** T (checkerboard filter), R and B (seed), P (capture), F (read the file
  again), Q (flood the ticker's log queue), C (the race again), I (the input read early or late),
  E O Z (the hash map: add, held ten a second, remove, start over), N M U (tone, pitch, stall),
  G H J K X (the mixer's sounds, the loop, 40 at once), - = (master volume), V (load the WAV files
  again); a click on the current hall goes to it (the camera hall drops a marker and shakes, the
  interface hall presses what is under it, its LOOK drawing the same widgets another way, the
  WAV hall plays the file under it, the saves hall saves one more, the JSON hall reads its files
  again). Global, in `update`: they wait while paused.
- **Overlay:** L on and off (off at start): the frame-time graph and the engine's numbers bottom
  left, the HUD scale top right ([statistics.md](statistics.md)), in window pixels.
- **The rest:** the clear color turns around the hue wheel on the wall clock, the wall between the
  halls; the window icon is drawn in code, the same picture as the executable's
  (`icon/sandbox.ico`, ADR 0050); every event is logged (TRACE to the console and to
  `logs/sandbox.log.jsonl`, beside the saves).
- **Commands:** `sandbox.goto <hall|area|all>` (a hall's name, an area's name or number, `all`
  or `0`) jumps without a flight, so the next capture shows the hall, and replies with the zoom
  and the hall's rectangle in window pixels; `sandbox.state` replies where the camera is (`dock`:
  `hall`, `all` or `free`; `flying`; the `hall` docked at or under the view's center and its
  `rect`; `camera` center and zoom), every hall's name with its number (`halls`) and how many files
  clicks played in the WAV hall (`wav_plays`);
  `sandbox.clear [<r> <g> <b>]` fixes the clear color; `sandbox.seed <n>` gives the random hall a
  seed (B goes back).
- **Test:** a scripted visit to every hall, played again and compared with its reference
  ([replay-tests.md](replay-tests.md)). A new hall goes in it.
- **Not yet:** the halls' contents at the overview's zoom (one draw call a glyph is too many until
  the batched renderer).

## Design
```mermaid
flowchart LR
    M["main.c"] --> G["game.c<br/>callbacks, event log,<br/>clear color, capture booking"]
    G --> GA["gallery.c<br/>table of areas and halls,<br/>camera, flight, input, sandbox.goto"]
    G --> H["hud.c<br/>overlay (L)"]
    GA --> HALLS["hall_*.c<br/>init, shutdown, update,<br/>draw, click"]
    HALLS --> C["common.c<br/>colors, clocks, styles, tables"]
    H --> C
```

- **A hall** is a `sandbox_hall` (`sandbox.h`): a name, a title, its keys, and optional `init`,
  `shutdown`, `update` (every step, seen or not), `draw` (in view only) and `click`. Its state is
  a struct in `sandbox_state`. `init` runs in the table's order, `shutdown` in reverse.
- **The gallery's camera** has the window's pixel size, so its zoom is screen pixels per world
  unit. Each hall draws through a copy shifted by its corner: its own coordinates start at (0, 0).
  A hall may set a camera of its own (the camera hall, with a viewport); the gallery sets the
  hall's back after it.
- **The camera's moves** are the engine's (ADR 0035, [camera2d.md](camera2d.md)): a dock's
  target is `rb_camera2d_fit` (whole pixels for a hall, a margin for the overview), the flight
  `rb_camera2d_blend` with `rb_smoothstep`, toward the target recomputed each frame; the wheel
  `rb_camera2d_zoom_at`. Navigation runs in `on_event` and the camera in `render`, so both work
  while paused.

## API
Adding a hall: a file with its functions, a struct in `sandbox.h`, a row in `gallery.c`.
```c
/* hall_example.c */
static void example_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer_draw_quad(view->renderer, 16.0f, 48.0f, 64.0f, 64.0f, SANDBOX_YELLOW);
}

const sandbox_hall SANDBOX_HALL_EXAMPLE = {
    .name = "example", .title = "EXAMPLE", .keys = "X does it", .draw = example_draw};

/* gallery.c */
static const sandbox_hall *const MATH_HALLS[] = {&SANDBOX_HALL_VECTORS, &SANDBOX_HALL_RANDOM,
                                                 &SANDBOX_HALL_EXAMPLE};
```
```sh
./build/debug/bin/sandbox --listen 7777
./build/debug/bin/reborn-cmd 7777 "sandbox.goto circles" "screen.capture circles.png"
```

## Decisions
- A gallery of halls in a world, not panels in window pixels (ADR 0034).
- World units are pixels at zoom 1; halls 640x360; rows by area, 1–9 per area (ADR 0034, A1, B2).
- A camera in part of the window in the engine, for the camera hall (ADR 0034, C1).
- A flight of fixed length, eased, zoom in logarithms; `sandbox.goto` without one (D1).
- A file per hall, a table in `gallery.c` (F1).

## Future work
- The halls' contents in the overview, with the batched renderer.

## History
| Version | Date | Change |
|---|---|---|
| v0.1.0 | 2026-11-15 | First version: a window, every event logged |
| v0.3.0 | 2026-11-29 | A gallery of halls visited by a camera, a file per hall; `sandbox.goto` (ADR 0034) |
| v0.3.0 | 2026-11-29 | The gallery moves its camera with the engine's fit, zoom at a point and blend (ADR 0035) |
| v0.3.0 | 2026-11-29 | A sound area with the audio hall (ADR 0036) |
| v0.3.0 | 2026-12-05 | The mixer hall: sounds made in code, the voices, the master volume (ADR 0036) |
| v0.3.0 | 2026-12-05 | The WAV hall: files in several formats, their load times, the resampler's kernel (ADR 0036) |
| v0.3.0 | 2026-12-06 | The input latency hall: a square on the mouse next to the system cursor, the input's age, I early or late (ADR 0037) |
| v0.3.0 | 2026-12-06 | The hash map hall: a live map's slots colored by distance from home, keys added and removed by hand (ADR 0038) |
| v0.3.0 | 2026-12-06 | The vsync hall: Y switches vsync, the present mode obtained, the frame rate, bars that tear (ADR 0039) |
| v0.3.0 | 2026-12-06 | `sandbox.state`; the threads hall reads the engine's numbers and lists every thread alive (ADR 0040) |
| v0.3.1 | 2026-12-06 | The random hall adds draws by weight (ADR 0042) |
| v0.3.1 | 2026-12-06 | The camera hall shakes: each click a blow, the trauma's bar, the noise it reads (ADR 0043) |
| v0.3.2 | 2026-12-07 | The saves hall: the saves folder, a count kept there across runs, a click saves one more, the last and slowest write's time (ADR 0046) |
| v0.3.2 | 2026-12-07 | The JSON hall: a level walked value by value, a broken document with its error marked; the saves hall keeps its count in JSON and shows the file (ADR 0047) |
| v0.3.2 | 2026-12-12 | Icon and version in `sandbox.exe` (ADR 0050) |
| v0.3.2 | 2026-12-12 | The log beside the saves, shown in the saves hall (ADR 0050) |
| v0.3.3 | 2026-12-13 | The user interface hall: a small window with widgets in it, drawn in two looks (ADR 0052) |
| v0.4.0 | 2026-12-13 | `sandbox.seed`; a replay test visits every hall (ADR 0055) |
| v0.4.0 | 2026-12-14 | The interface hall's widgets and the WAV hall's files act at the release; a held widget shows (ADR 0062) |
| v0.4.0 | 2026-12-15 | The corners and borders hall: radii, translucent borders, a texture cut and turned (ADR 0063) |
