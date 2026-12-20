# Roadmap

A ladder of small games of our own, simplest first (ADR 0014): engine tasks come from what the
current game needs, and wait in the backlog until one does. "Likely needs" are guesses, not tasks.
Details are in the [ADRs](docs/adr/README.md), the [feature pages](docs/features/README.md) and the
[changelog](CHANGELOG.md), which also has the versions released: their tasks leave this file.

## v0.4.0 (current)

**Continuous integration** (needed before the refactoring)
- [ ] GitHub Actions, tests on every push (ADR 0054)
  - [x] The window and renderer tests in the Linux container
  - [x] Linux jobs on the container, its image kept in GitHub's cache
  - [x] Windows jobs, without the tests that need Vulkan
  - [x] The games' packages on every push; a tag drafts a release with them (ADR 0050)
  - [ ] The first draft, with v0.4.0: read, published, linked from the README
- [x] A recorded session per game, and of the sandbox, its states, save and captures compared with a
      reference at each refactoring step: the same seed and input play the same game, so any difference is a
      regression (ADR 0055)

**Refactoring** (after Blink and Orbit, threading included)
In order: decisions first, then the large changes, the fine ones last, so no step undoes the one
before. Throughout: no new features; tests green after every commit, Linux checked; the games
behave as before, the sandbox too until its own step.
- [x] The rules, in ADRs and in `CLAUDE.md`, before any code changes: every later step applies one
  - [x] Comments and their format: the top of a file, public functions, inside the code (ADR 0056)
  - [x] Names: functions, types, constants, files (ADR 0057)
  - [x] Layout: where a file lives, public headers in folders, modules and backends (ADR 0058)
- [x] Defects found looking for duplicated code (four areas read in full, 2026-12-14). As for every
      candidate below, each is checked again when its turn comes: done, or dropped with the reason
  - [x] Windows: replacing a file failed at times with "Permission denied", another program holding
        it for a moment: a save could be lost
  - [x] Text cut in the middle of a UTF-8 character: a sound's name, a command's error, the error
        box's reason. The cut is one function, also where it was written by hand
  - [x] `reborn-cmd` on Windows sent accented letters in the system's encoding, not in UTF-8
  - [x] Captures: whether the window can be captured does not look at the format. Dropped: no GPU
        seen offers only formats the engine cannot read, and such a capture fails with its reason
  - [x] Tests that asked for vsync with `true`, which means off since it is an enum
  - [x] Orbit did not pause on the minimize event alone, Blink did
  - [x] Paused, Blink's effects went on, Orbit's held: now both hold
  - [x] CI: the key of the Windows tools' cache ignored the list of files kept in it
  - [x] The sandbox's replay took from 29 to 44 of its 50 seconds in `debug-asan`, and ran out of
        them once on a busy machine: the replays have a longer limit of their own
  - [x] Windows: a game's name with an accented letter stopped the build, the resource compiler did
        not read its file as UTF-8
- [x] Architecture: what to merge or split, and how, is chosen when we get there. Candidates so far
  - [x] What the Win32 and Xlib backends repeated (startup, shutdown, window slots) in common code
        (ADR 0059)
  - [x] The executable's name taken from its path in one place, for the files and the window's class
  - [x] A game declared once in CMake, its name written once (ADR 0060)
  - [x] What Blink's and Orbit's layers repeat, weighed one by one
    - [x] The window's size in pixels, from the app
    - [x] The HUD's text: Blink's over the UI's layout, as Orbit's. Its three small functions stay in
          each game on purpose
    - [x] The sounds (loading, playing, destroying a table of files): with the asset manager, below
    - [x] The icon's rasterizer: goes away with image decoding, below; before Seedling's icon
    - [x] The effects (a fixed number, aging and ending) and `save.json` around each one's document:
          to weigh again if Seedling has them, a third example shows the right shape
    - [x] Dropped: the trauma of the shake (two lines, the state is the game's by ADR 0043), the
          buttons with their actions, the glue, the look. Each game's own, free to differ
  - [x] One rule in two places, which must change together
    - [x] Written once: the swapchain's formats, the font table's size and index, the audio limits
          (stall, fade), a key's name in the commands, the error box's length, "a click may restart"
          and the legend's numbers in the games
    - [x] The versions of LLVM and of the Vulkan SDK, read by different programs: a test compares them
  - [x] Repeated in the engine, weighed one by one
    - [x] Written once: Vulkan's image barriers and views, adding a table of commands, the whole
          numbers among `command.c`'s arguments, the camera's corner, a rectangle's center
    - [x] The digits-only parser, with `reborn-cmd`'s: with the string library, below
    - [x] Dropped: "no allocator means the heap", a line with nothing to get wrong
  - [x] What goes into the engine: what is always true; a workaround in a game is the sign of a
        missing feature (ADR 0061)
  - [x] The public functions read again with that rule (ADR 0062)
    - [x] The camera's shake back to the games, one way of shaking among many: Blink's and Orbit's
    - [x] One way to draw a texture, `rb_renderer_draw_sprite`
    - [x] A button acts when the mouse comes up over it, as in every program
  - [x] The games and the sandbox read for workarounds, each noted below with the feature it asks
        for
  - [x] The features that remove the most of them at little cost, each with its choices first
    - [x] Rounded corners and a border, fields of a sprite (ADR 0063)
    - [x] Lists in a command's reply, written with the JSON writer itself (ADR 0064)
    - [x] Blending between two directions the shorter way, `rb_angle_lerp`. Turning toward one at a
          steady speed, which Orbit and the vectors hall both do, stays theirs: one way among many
  - [x] Repeated in the tests: opening a window with its renderer, the platform's fixtures,
        comparing floats; in the sandbox, the tables' styles. The platform's own tests still open
        their windows by hand: that is what they test
  - [x] Swappable backends: the renderer's behind a table of functions, as audio's, chosen at startup
        (ADR 0065). The platform's stays chosen when building (ADR 0059)
  - [x] A null backend for the renderer, as audio has. Not for the platform, which has no user for
        one yet: in the backlog, with rendering without a window
  - [x] The platform hands out native window handles, the Vulkan backend creates the surface
        (ADR 0059)
  - [x] Subsystem startup in the app: a flat sequence, one shutdown for every case
  - [x] With `REBORN_SHARED` `reborn-cmd` and the tests did not link. Dropped with the option, which
        nobody used: back, if chosen, with hot reload (ADR 0066)
  - [x] Where the stateless OS services go, apart from the window system: `core/os/` (ADR 0059);
        the move is with the layout, below
- [x] Layout, by its rules (ADR 0058): moves only, in commits of their own (`git mv` and the
      `#include` lines, so git follows each file's history)
  - [x] Math, memory, containers, files, JSON, compression and the UTF-8 decoder under `core/`
  - [x] The system's services, the clock included, under `core/os/` (ADR 0059), their header split
        as their sources are (console, memory, libraries, files)
  - [x] The audio backends under `audio/`
  - [x] Public headers into their subsystems' folders, their guards after the path
- [x] Names, by their rules (ADR 0057): a public rename reaches every caller, so one global pass
  - [x] The list of renames, old and new, reviewed before touching the code
  - [x] With it, a rule for `2d` and `3d` in a name: only where the same name would mean two
        things (`rb_camera2d`), not where the type tells (`rb_vec2`) or both share it
        (`rb_angle_lerp`)
  - [x] The renames: engine, games, sandbox and tests together
- [x] Comments, by their rules, last: they describe the final names and shapes
  - [x] The SPDX lines in every C file and shader, by a script, in a commit of their own
  - [x] Every public header and function documented (the contract first), no ADR cited
    - [x] `core`
    - [x] `image`, `platform`
    - [x] `renderer`, `audio`
    - [x] `text`, `command`, `ui`, `app`
  - [x] Inside the code (`.c`, games, sandbox, tests, CMake): comments that restate it dropped, the
        rest brought to the rules; no ADR cited, the reason in words
    - [x] `core`
    - [x] `image`, `platform`
    - [x] `renderer`, `audio`
    - [x] `text`, `command`, `ui`, `app`
    - [x] The games and the sandbox
    - [x] `tools/`, CMake, the scripts, the containers, the CI
    - [x] The tests, the recorded sessions too
  - [x] The two TODOs in the code, both written before threads: the CRC table is a constant, no
        longer built on the first call; `strerror` was safe already, a buffer per thread on both
        systems
  - [x] Comments found wrong: `clear_pause` and `blink_step` in `blink_rules.h`, a new effect's
        place in `blink_view.h`, the pause bars in `orbit_view.c`
  - [x] Code found wrong while documenting it, each fixed after the comments, with a test
    - [x] The null audio backend at the shortest latency (10 ms): its buffer is one block long, so
          every write counts as an underrun and logs a warning
    - [x] `rb_camera2d_fit` with `whole_pixels`: exact on one axis only, the design area's size
          already rounded (16x9 in 1366x768: 85 x 85.02 pixels a unit)
    - [x] A border half the shorter side wide leaves a middle line of `color` one pixel wide
    - [x] `rb_renderer_startup` is public, but only the application layer can begin a frame
    - [x] `rb_command_arg_f32` refuses a number too small for an f32 (1e-50) saying it "is not a
          finite number"
    - [x] Started with a double click on Windows, a game whose `configure` fails ends without a word:
          the error box covers only what fails once the logger has started
    - [x] A real press of a mouse button an agent holds down does not take it over, as a key's
          does and the input page says of both
    - [x] `render` can receive an alpha of 1 or more, promised below 1: paused from the first frame,
          and in the frame a quit leaves with steps still due
    - [x] The command server refuses a line of 1023 bytes, the most allowed, when it ends in `\r\n`
    - [x] PulseAudio: a server alive but no longer playing held the audio thread in its write,
          and the shutdown with it: a game never ended (ADR 0067)
    - [x] Xlib: a check for a window id that Xlib never returns
    - [x] Vulkan: a lost surface and the swapchain's other errors are logged as `VK_UNKNOWN_RESULT`
    - [x] Vulkan: when the wait for a capture or a texture's upload fails, what the GPU may still be
          using is destroyed
  - [x] `-Wdocumentation` among the warnings: tags that do not match the signature
  - [x] A check for what Clang does not see, a script run by CTest, each rule added when the code
        follows it
    - [x] A file with no SPDX lines, an `#include` of a layer above (ADR 0058)
    - [x] An `RB_API` declaration with no comment, with the public headers
    - [x] An ADR cited, a TODO, with the comments inside the code
    - [x] Dropped: a name against the rules (ADR 0057), which takes judgment, not a pattern
- [x] The ADRs reorganized: one changed in part says so in its header; the index by subject
  - [x] Dropped: merging them (their numbers are in the changelog and in the commits), shortening
        the long ones, today's names and paths in the old ones: *Accepted* stays immutable
- [x] The sandbox, changed on purpose: only what is worth seeing or hearing
  - [x] Five halls with only text to show removed, similar ones merged: from 20 to 12
  - [x] A hall's keys work in that hall only
  - [x] Less text in the halls; the HUD scale off the overlay
- [x] Documentation
  - [x] READMEs and `CLAUDE.md`: each with one reader; the conventions in a page of their own
  - [x] For agents: the rules of the C code loaded with the first C file, hooks for formatting and
        for the sources' rules
  - [x] Feature pages: one form, the example first, then what a user sees, then how it is made;
        the decisions left to the ADRs, the future to this file; the Vulkan backend on its own
- [ ] A draw outside `render` always stops on an assert: today one in `update` passes, as with input
      read late the frame has already begun
- [x] Strings (ADR 0068)
  - [x] First, how fast today's code is (comparing, reading numbers, composing): what to compare
        the new one with
  - [x] `rb_string`, a view of a text, with the functions that have a user today
  - [x] The engine's functions and structs take and return it, from `core` up, with their callers
  - [x] The whole numbers read from digits, written three times, and the executable's name on it
  - [x] Blink, Orbit and the sandbox compose the texts they draw in the frame arena
- [ ] The architecture in SVG diagrams, from the top down: the engine between game and system, its
      layers and what each is responsible for, a frame of the loop with who takes part and on which
      thread; from there to the feature pages. Once the code above is done
- [x] The repository's description and topics on GitHub

## v0.5.0

**Seedling** (2D, top-down): walk a character around a tiled garden, collect seeds, plant and water
them before they wither.
Likely needs: sprite sheets (PNG decoding, file system), batched renderer, sprite
animation, tile map loaded from a file, a camera following the player (a controller over
ADR 0035's moves: damping that does not depend on the frame rate, `1 - exp(-k dt)`; dead zone,
look-ahead, world bounds, each off at zero; the shake is the game's, ADR 0062), asset manager, AABB
collisions against tiles and pickups (in its rules: see Collision).
To weigh when it has them, as Blink and Orbit each write their own: the effects' slots, and reading
and writing `save.json` around the game's document.

- The maps are made with Tiled, an external editor, and read from its JSON.
- The art is drawn, not shapes in code: free images from the web (CC0), or generated. To choose when
  the game starts, pixel art or smooth with it: pixel art may want the low-resolution rendering (see
  Rendering).

**A guide for the agent that makes a game from nothing**, written while making this one: how a new
game is created, in what order it is built, how each step is tried. `games/README.md` says what a
game is made of, for who already works in this repository.

**Interface**, for screens more complex than a column of buttons:
- Anchors at every corner and side of the window, widgets placed in rows, columns and grids
- Panels and buttons from images: nine-slice
- Sliders and check boxes, with the first settings page (volume, the camera's shake)
- Moving among widgets with the keyboard
- Reborn's own look, from its sprite sheet for interfaces: first in the sandbox, then for the
  engine's tools, the editor among them

**From the backlog**, what goes with the above: a texture's size from the renderer; sprites flipped
and placed by their center; the area of the world a camera shows; premultiplied alpha, decided with
the PNG decoder; layers, with the batched renderer; the icons from image files.

## Next games

In order; each gets a version when it starts.

- **Hollow** (2D platformer): levels, simple enemies, menus, saves. Likely needs: AABB physics,
  raycasts, entity model, level files (serialization), streamed music, gamepads, input mapping,
  menu UI.
- **Swarm** (2D): thousands of creatures moving as a flock and avoiding the player. Likely needs:
  job system, profiler, spatial structure for neighbour queries, performance tests.
- **Gallery** (3D): walk in first person through a room with a few objects and a light. Likely
  needs: 3D math, depth buffer, meshes from files, first-person camera with a locked mouse, basic
  lighting, raycasts (what the player looks at).
- **Archipelago** (3D): a small island to explore, with terrain, shadows and objects to interact
  with. Likely needs: terrain, shadows, 3D physics, transform hierarchies, larger scenes.

## Backlog

### Core
- [ ] Engine-provided entry point (ADR 0011, H3): `reborn/entry.h`; the game only defines a
      function returning its callbacks. When a platform does not start programs from `main`: Windows
      without a console keeps it (ADR 0050, J1)
- [ ] Application (ADR 0011)
  - [ ] Veto on the main window's close ("save before quitting?")
  - [ ] A variable `update` next to the fixed one, if camera or UI need it (C4)
  - [ ] Window events between steps, if a low update rate makes them lag
  - [ ] Tighter frame pacing, if the profiler shows sleeps overshooting (ADR 0009, D4): spin for
        the last fraction of a frame; the Windows timer reused across sleeps
- [ ] Containers that own memory (allocator-aware, ADR 0010)
  - [x] Generational handle pool and index-only ring buffer (v0.1.0, ADR 0007: they own no memory)
  - [x] Hash map, `u64` to `u64` (v0.3.0, ADR 0038): the data in the user's array, the map holds
        its index. The dynamic array settles macros vs `void*` + size in its own ADR
  - [ ] Hash map: iteration, `clear` (keeping the slots), several values per key, each with its
        first user (Swarm may prefer a sorted grid)
  - [ ] Dynamic array: with the batched 2D renderer (sprites per frame) or the asset manager;
        lifts the command registry's 64-command limit when a game needs more
  - [ ] String IDs: a type for name hashes and a table back to the text, for logs and debugging,
        with console variables or the asset manager (ADR 0038)
  - [ ] Dense map (a sparse set): a packed array's indices and the hash map kept in step, on top of
        the map (ADR 0038): add, find, and remove that moves the last element into the hole and
        says which one moved, so its user moves only its typed data. When a third user repeats
        that glue, likely the asset manager (today: the command registry)
  - [ ] Strings beyond `rb_string`'s first functions (v0.4.0, ADR 0068), each with its first user:
        search, splitting and an `f32` read from a part of a text, with the first text parser; a
        string that grows, with text fields
- [ ] Threading beyond the audio thread's needs (threads, atomics and logging: v0.3.0, ADR 0033)
  - [ ] Mutexes and condition variables, when threads must wait for each other (e.g.
        asynchronous asset loading)
  - [ ] Job system (a pool of worker threads), when a game has parallel work (Swarm)
  - [ ] Thread priority and stack size in `rb_thread_desc`, when the audio thread needs them
  - [ ] Our own `printf` subset for log calls on other threads (no lock, no allocation, no
        locale), if `thread.stats` shows `vsnprintf` costing the audio thread (measured: about
        8 µs a cold call in release, 1.2 µs in a burst, under 1% of a 10 ms buffer); deferred
        formatting (the arguments copied, formatted by the main thread) on
        top of it if formatting itself costs too much
  - [ ] The same `printf` of ours in every text, if writing a string inside another
        (`RB_STRING_FMT`, `RB_STRING_ARG`) weighs on Seedling's: `{}` with the type taken from the
        argument (`_Generic`), without losing what the compiler checks in the formats today
- [ ] Thread safety, beyond confinement (ADR 0033: main thread only unless documented)
  - [ ] Decide which public functions must be callable from any thread (event queue,
        allocators...), when a thread needs one
  - [ ] State the guarantee in each function's doc comment
  - [ ] Protection per case (mutex, lock-free, per-thread data: to decide)
- [ ] Configuration separate from code: values hard-coded today (window size and title, log level
      and file, capacities...)
  - [x] A command-line parser for the engine's options (`--script`, `--listen`, `--help`,
        ADR 0022)
  - [ ] Command-line options of the game's own (e.g. `--seed`): an option the engine does not know
        fails the run today. When a game needs one
  - [ ] A config file, in JSON (ADR 0047)
- [ ] Logging (ADR 0008)
  - [ ] Categories with their own level
  - [ ] In-memory history, for the in-game console and the agents (see State inspection)
  - [ ] Writes batched, flushed only from WARN, if logging shows up in profiles (a crash may then
        lose the last lines)
- [ ] Log file size cap and rotation: today the file is overwritten at startup and grows without
      limit during a run (a long session at TRACE, or a message logged every frame, fills the disk)
  - [ ] A maximum size per file; past it the file is closed and the next one opened
        (`reborn.log.jsonl`, `reborn.log.1.jsonl`...)
  - [ ] At most N files kept, the oldest deleted
  - [ ] Each file starts with the clock anchor line, so it can be read alone
  - [ ] Earlier runs kept the same way instead of overwritten (to decide): a player who starts the
        game again after a crash loses the log of the crash; two copies at once share one file
  - [ ] A repeated message collapsed into one line ("repeated N times")
  - [ ] Sizes and count from the config
- [ ] Chained arena blocks (ADR 0010, B3), inside `rb_arena` without an API change. Only when one
      of these shows up: an arena whose size depends on content with no sensible upper bound
      (editor, mods, long sessions); reservations failing in a real environment (`ulimit -v`,
      Windows job objects); many small short-lived arenas (per asset, per entity), better carved
      from a parent allocator than each reserving address space; a target without virtual memory
      control (WebAssembly, some consoles)
- [ ] Memory follow-ups (`docs/features/memory.md`), each when a bug or a profile asks for it
  - [ ] The call site of each leaked block in the report: per-block records in debug builds
        (ADR 0012, B2), if a tag's name is not enough to find a leak
  - [ ] A failing allocator that fails every allocation from the N-th on, if error paths need a
        lasting out of memory
  - [ ] Decommit above a high-water mark, if an arena's peak holds memory too long
  - [ ] Guard pages, page protections (read-only, executable), large pages
  - [ ] An allocator of our own (free lists, TLSF), if profiling asks for it (ADR 0010)
- [ ] Random numbers beyond integers, floats in a range and integer weights (ADR 0019, 0042), when
      a game needs them: other distributions (gaussian), weights with decimals, a shuffle bag
      (no unlucky streaks), shuffling, several streams
- [ ] A seed from the system's own randomness: the games and the sandbox take the clock's reading,
      which works and means nothing by itself
- [ ] Error handling: public functions return `bool` and log today; decide whether callers need
      error codes to react (missing vs corrupt file, out of memory), and how they are named
- [ ] Fatal errors shown to the player beyond Windows' box at startup (ADR 0050, K1)
  - [ ] On Linux: X11 has no box; a window of ours needs the renderer, often what failed
  - [ ] While playing (the GPU lost): the game stops drawing and only the log knows
- [ ] Crash handling
  - [ ] Catch crashes: unhandled exceptions on Windows, signals on Linux
  - [ ] Write the stack trace to the log and flush it
  - [ ] Minidumps on Windows

### Profiling and performance
- [ ] Profiler: timed scopes per subsystem and per frame, to see where time goes and find
      bottlenecks (own implementation vs external tool: to decide)
- [ ] Resource usage
  - [x] Memory by tag: current, peak, allocation count per subsystem (ADR 0012, v0.1.0), logged at
        the end of the run
  - [x] Frame statistics: fps, frame time (average, 99th percentile, worst), work, update and
        render time (ADR 0025, v0.2.0)
  - [ ] Process CPU and memory from the OS
    - [x] Resident memory and its peak (ADR 0025, v0.2.0)
    - [ ] CPU time, if a game's performance work needs it
  - [ ] GPU, when a game loads real textures (Seedling's sprite sheets)
    - [ ] GPU memory: our device allocations (count, bytes) next to the tags
    - [ ] The heap's usage and budget (`VK_EXT_memory_budget`, where the driver has it)
    - [ ] GPU time per frame (timestamp queries)
- [ ] Viewer
  - [ ] In-game overlay any game can turn on: with the debug UI, or when a game asks; built on the
        engine's statistics (ADR 0025), drawn after the game's `render`
    - [ ] Per-frame times from the engine (the last frame, or a history of the last N): the
          sandbox's frame-time graph still times its own `render` calls
          (`hud_record_frame_time`), the same interval the loop already measures
  - [ ] Export: JSON lines for LLMs, trace format for external viewers
- [ ] Performance tests for data structures (handle pool, ring, future containers): `bench/`
      executable (ADR 0004), release build, timings not pass/fail (timer and approach to decide)
  - [ ] Our code against the C standard library it replaces (string library, sort), on both
        platforms (UCRT on Windows, glibc on Linux): median of many runs after a warm-up, results
        kept alive so the compiler cannot drop the work, JSON output to compare before and after

### Platform
- [ ] More platforms
- [ ] Wayland backend, selected at runtime next to Xlib (only if XWayland falls short, ADR 0006)
- [ ] Text input events (Unicode), separate from key events
- [ ] Relative mouse motion with a locked, hidden cursor (raw input / XInput2), for first-person
      cameras
- [ ] Key labels of the current layout, for prompts ("press Z" on AZERTY); key names exist for the
      US QWERTY positions (`rb_key_name`, `rb_key_from_name`)
- [ ] Mouse
  - [ ] Enter/leave events
  - [ ] Cursor shape
- [ ] Gamepads
- [ ] Input action mapping (bindings to actions)
- [ ] Window commands (ADR 0006, G3)
  - [ ] Set size
  - [ ] Minimize
  - [ ] Fullscreen
  - [ ] Maximized as a state
- [ ] Window icon beyond creation (ADR 0020). When a game needs it
  - [x] Icon at creation, at several sizes (v0.2.0)
  - [ ] Changing it after creation (`rb_window_set_icon`, the same code as at creation)
  - [ ] New sizes when a window moves to a monitor with another scale
- [ ] Window icons loaded from image files (needs image decoding). Blink, Orbit and the sandbox draw
      theirs in code (ADR 0020, D1), with the same 4x4 sampling copied, and have the same picture in
      `icon/` (ADR 0050): the files as the only copy, to propose then. Before Seedling's icon, or it
      would copy the sampling too
- [ ] Win32 modal loop: the game freezes while a window is dragged or resized (the loop clamps
      the frozen time, ADR 0011; running during the drag needs a timer or a window thread)
- [ ] Linux parity
  - [ ] Xlib error handlers (default ones exit the process): log X errors instead of exiting
  - [ ] Titles like on Windows: UTF-8 validation and length limit (Xlib passes bytes as-is)
  - [ ] HiDPI: read the desktop scale (`Xft.dpi`) if logical units must differ from pixels
- [ ] The other triggers of ADR 0006 (*When to revisit*), each when it shows up: XCB if Xlib's
      round-trips become measurable, `_NET_WM_STATE_HIDDEN` for a window manager without
      `WM_STATE`, XKB key names for an X server without evdev keycodes, a larger event ring or
      another overflow policy if events are lost, a larger window pool

### Rendering
- [ ] Rendering without a window (ADR 0013, K): for tools (asset baking, thumbnails), golden-image
      tests and CI machines without a display
  - [ ] `rb_renderer_startup` accepts a NULL platform: a device without surface or swapchain
  - [ ] A null platform (no windows, no display), next to the null renderer (ADR 0065): when a tool or
        a test must run where no window can open
  - [ ] Drawing to offscreen images
  - [ ] Captures read the offscreen image, which also covers GPUs whose window images cannot be
        copied (ADR 0024, B2)
- [ ] GPU override: choose the device by name or index (config or environment), e.g. to test the
      integrated GPU of a laptop or force lavapipe (ADR 0013, L3)
- [ ] Batched 2D renderer (sprites, textures): few draw calls instead of one per quad (ADR 0015:
      F2, a vertex buffer, instead of today's F1). Every draw keeps its signature; the batch
      collects the same corner and edges `rb_sprite_quad_make` computes today (ADR 0027). Also
      when a per-quad datum no longer fits the push constants (108 of 128 bytes used). Measured
      by the sandbox's overview (ADR 0034): every hall's contents, a glyph a draw call, took 43 ms
      of rendering a frame in a debug build; it shows the halls' names instead until then
  - [ ] The frame's quads collected into a vertex buffer
  - [ ] `quad.vert` reads vertices instead of push constants
  - [ ] `rb_renderer_draw_sprites(renderer, sprites, count)`: an array of `rb_sprite` in one
        call, when a game keeps its sprites in arrays
  - [ ] A texture change breaks a batch: atlases vs bindless textures (one array of every texture
        bound once per frame, its index per vertex; ADR 0017, D2), to decide
  - [ ] Circles in batches too (ADR 0029): a pipeline switch breaks a batch today; batches per
        kind of draw vs the shape's data per vertex, to decide
- [ ] Polygons and lines as triangles from the CPU (fans, strips) in a vertex buffer: any convex
      polygon, thick lines, polylines (ADR 0029, A3). With the batched renderer's vertex buffer.
      Their edges come out in steps until turned sprites get antialiasing (below). Who goes without:
      Blink's hourglass, its slopes a staircase of strips; Orbit's star, two squares that overlap,
      right only while opaque (not convex: its points as triangles); the sandbox's curves, rows
      of dots
- [ ] Antialiased edges for turned sprites and polygons: one sample per pixel turns every edge off
      the pixel grid into steps (ADR 0029). Multisampling (several samples per pixel, then a
      resolve) vs coverage computed at a quad's edges in its shader, as circles do and sprites with
      rounded corners or a border (ADR 0063), to decide; when a game shows turned quads large enough
      to see the steps
- [ ] Circle fields, when a game needs them (ADR 0029): round arc ends (its collisions then need
      them too), a texture, an outline
- [ ] An arc given by where it starts, which can be empty: a timer. Today an arc is given by its
      middle and no sweep is the whole circle, so Orbit's pickups stop just short of zero and the
      circles hall skips the draw. How to say it, zero being the whole circle: to decide
- [ ] A texture's size asked of the renderer: the text hall works out the font atlas's from the
      font's insides, the sandbox's capture keeps its own. With the first sprite sheets (Seedling)
- [ ] Draws cut to a rectangle (a clip): only a camera's viewport cuts today. With lists that
      scroll; the sandbox's frame hall cuts its bars by hand
- [ ] Several draws faded as one: each fades alone, so what overlaps shows through (Blink's targets
      as they go), and Orbit fades its ring by painting the background over it. Needs the offscreen
      images above; whether the flaw is worth their cost: to decide
- [ ] The camera's side of the same geometry
  - [ ] The area of the world a camera shows, to skip what is outside it: the gallery works it out,
        a tile map will need it (Seedling)
  - [ ] A rectangle from the world to window pixels: `blink.state` and the sandbox convert two
        corners
  - [ ] A camera as large as its viewport, its zoom in pixels a unit: Blink's icons in the title's
        pages and the gallery rebuild one from the window's size at each use
- [ ] GPU memory block allocator (ADR 0017, B2). Why it will be needed: today every texture and
      buffer has its own allocation; Vulkan guarantees only 4096 alive at once (many Windows
      drivers allow exactly that), each allocation is a slow call into the OS kernel (a stutter if
      done mid-game), and drivers may round each one up to a large granularity, wasting memory on
      small resources. Blink's handful of textures is far from that; hundreds of sprites, glyph
      pages, per-frame vertex buffers and later meshes are not. With the batched renderer or the
      asset manager (Seedling), or earlier if the live allocation count nears the cap
  - [ ] A few large `vkAllocateMemory` blocks (e.g. 64 MiB) per memory type
  - [ ] Carved into the resources' allocations by our own code: offsets, alignment,
        `bufferImageGranularity` between buffers and images sharing a block
  - [ ] Allocations returned to the block when freed
- [ ] Texture uploads without a stall (ADR 0017, C2): a persistent staging buffer, copies recorded
      into the frame instead of a submit and wait each. With asynchronous asset loading /
      streaming
- [ ] Deferred texture destruction (ADR 0017, G2): queued until the frames in flight that may use
      it are done, instead of waiting for the whole GPU. With streaming
- [ ] Premultiplied alpha for textures: with straight alpha, linear filtering blends the color of
      transparent pixels into a sprite's edge (dark fringes). Decide with image decoding (PNG)
- [ ] Mipmaps, when sprites are drawn much smaller than their pixels (ADR 0017: none today);
      decide with image decoding
- [ ] Texture formats other than RGBA8 sRGB (single-channel font atlases, linear data): when
      memory or a feature needs them (ADR 0017, F3)
- [ ] Layers: today the call order is the layer order. With the batched renderer, which collects
      the frame's quads anyway; likely Seedling (map, characters, interface)
  - [ ] Each draw tagged with a layer (background, world, HUD, menus)
  - [ ] Each layer with its camera
  - [ ] Drawn in layer order whatever the call order
  - [ ] Our own sort (e.g. radix on layer and depth keys) instead of `qsort`, which calls a
        function through a pointer on every comparison; benchmarked against it
- [ ] Low-resolution pixel-art rendering: every game pixel a perfect square (ADR 0021). When a
      game wants that look (perhaps Seedling)
  - [ ] The whole frame (world, HUD, text) drawn into an offscreen image (e.g. 320x180), shared
        with rendering without a window
  - [ ] Enlarged by a whole factor onto the window
  - [ ] The size drawn at, given to `render` by the engine: the sandbox and the games read the
        window's today (`rb_app_get_window_pixels`), which the offscreen image would make wrong
- [ ] Sprite fields, when a game needs them (ADR 0027): each a new field of `rb_sprite` whose zero
      keeps a sprite as it was; only `renderer/sprite.c` changes, not the shader
  - [ ] A pivot to turn about (a needle about its end, a door about its hinge), measured from the
        center so that zero is the center. The hands of Orbit's clock and the vectors hall's needle
        are placed by their middle, half their length away, worked out by hand
  - [ ] Placed by its center, as circles are: a sprite turns about its center but is placed by its
        corner, which Blink (bars, gold, hearts), Orbit (bars) and the sandbox's halls each work out
  - [ ] Flipping, horizontal and vertical (a character facing left); today a negative source
        size mirrors
  - [ ] Nine-slice: a painted frame cut in nine, its corners at their size, sides and middle
        stretched or repeated (ADR 0063). With Seedling's sprite sheets, for signs and panels
- [ ] Rotation beyond sprites (ADR 0027), when a game needs it (ADR 0016)
  - [ ] Matrix multiplication
  - [ ] Camera rotation
- [ ] A color of their own for the camera's bars, where the window's aspect differs from the
      design area (today the clear color shows there). When a game wants it
- [ ] The game's name in `VkApplicationInfo` (drivers use it for per-game profiles), from its
      config
- [ ] Vulkan host allocations through `rb_allocator` (`pAllocator`), if tracking needs them
      (ADR 0013)
- [ ] A shorter present queue (ADR 0037, A4): `max_queued_frames` in `rb_renderer_config`, by
      waiting for the previous frame to be on screen (`VK_KHR_present_wait`) where the driver has
      it, never by removing images; today's queue elsewhere. With a game where the feel of direct
      control matters (Hollow, the Gallery's mouse look), or when the input's age shows a queue
      that weighs. Then, perhaps, reading the input just before the vertical blank (A5)
- [ ] How late the picture on screen is, measured: Blink forgives a click 35 ms (`hit_grace`), a
      number set by hand for every monitor and vsync mode (ADR 0028). How much to forgive stays the
      game's; the number would enter the rules as data, so that replays hold. If it can be measured
      on every driver: to see
- [ ] Device lost: today the renderer logs it and stops drawing (ADR 0013); recreate the device
      and every GPU resource if a real driver reset shows up
- [ ] 3D

### Assets
Where a game's assets live, whole files, paths from the executable's folder and UTF-8 paths came
with Orbit (v0.3.0, ADR 0032).
- [ ] File system layer beyond that, each when its feature comes
  - [ ] Directory listing, when a game loads files it does not name in code (levels, mods)
  - [x] Creating a folder: under the saves root, by the write that needs it (v0.3.2, ADR 0046)
  - [x] Writes forced to the disk (`fsync`, `FlushFileBuffers`) (v0.3.2, ADR 0046)
  - [ ] Writes that skip the flush, when a tool writes many files: a descriptor field whose zero
        keeps the flush (ADR 0046)
  - [ ] Writes on another thread: a write may take over 100 ms (ADR 0046). Blink and Orbit save at
        game over, while the last effects still move, and Blink in the shop, whose icons do
  - [ ] Roots for saves and settings (`%APPDATA%`, `~/.local/share` and `~/.config`): the saves'
        done in v0.3.2 (ADR 0046), the settings' when a game has settings
  - [ ] Reads on the OS's own calls (`CreateFileW`/`ReadFile`, `open`/`read`) instead of stdio,
        for streamed music and asynchronous loading (below)
  - [ ] Assets deleted from `assets/` removed from `bin/` too (a clean build does it today), if a
        stale file ever misleads
- [ ] Asset manager
  - [ ] Assets referenced by handle (generational pool, ADR 0007)
  - [ ] Orbit's and Blink's lists of sounds move to it (each game loads its WAV files by hand)
  - [ ] Loaded once and shared
  - [ ] Unloaded when no longer used (reference counting vs explicit lifetimes: to decide)
- [ ] JSON beyond saves (ADR 0047), each when its feature comes
  - [ ] Comments and trailing commas (JSONC), with the first file written by hand (settings)
  - [ ] A writer that grows, when a document passes a fixed capacity (a level editor's)
  - [ ] Members found through a hash map, if objects with hundreds of keys appear
- [ ] Byte readers and writers shared by the file formats (little-endian for WAV, read and
      written in `audio/wav.c`; big-endian for PNG, written in `image/png_write.c`): with the PNG
      decoder, the second format that reads them
- [ ] Image decoding (PNG at least) for textures and the icon (ADR 0024)
  - [x] CRC-32 and Adler-32 (`core/checksum`), zlib framing (`compression/`), with the PNG writer
  - [x] An inflate for stored and fixed-Huffman blocks, in `tests/support/`
  - [ ] The inflate moves into the engine, with dynamic Huffman codes (what other encoders write)
  - [ ] PNG chunks read and the writer's filters run backwards
- [ ] Asynchronous loading on the job system (see Threading)
- [ ] Hot reload: watch asset files and reload them while the game runs
  - [ ] Shaders first: embedded in the engine today, they become `.spv` files next to the
        executable (ADR 0015, E2)
  - [ ] The other assets
- [ ] Asset baking
  - [ ] Source files converted into engine-ready formats at build time
  - [ ] Packed into one archive for release builds (format to decide)

### Audio
The device, the mixer, WAV files and sound effects come with Orbit (v0.3.0, ADR 0036).
- [ ] Follow the default device on Windows (WASAPI's device notifications): today a stream stays
      on the device it opened until that one is lost (headphones plugged in, or another output
      picked in Windows' volume menu, are not followed: the game stays silent until restarted).
      Met on a PC whose default output was the monitor's: when it gets in the way again,
      or with device selection
- [ ] Choosing the output device (a list, a name in the config), with a game's settings menu
- [ ] ALSA backend, for Linux systems without a sound server, if a user needs one
- [ ] PulseAudio: the name and the buffer of the device the sound was moved to (headphones plugged
      in): `audio.state` and the underruns keep those of the opening. A backend cannot tell of a
      change while it plays: with the default device followed on Windows, which needs the same
- [ ] A test of a sound server that stops while playing, by hand until then: a PulseAudio server of
      its own with a null sink, its process stopped (`SIGSTOP`) or its sink suspended, then resumed;
      when the build container has a sound server
- [ ] Volume per group (music, effects), with the first game that has music
- [ ] A playing voice's volume changed (fades, music lowered under speech), with music
- [ ] Pan: where a mono voice sits between the speakers, when a game places its sounds
- [ ] Pitch, resampling while playing: when a game varies a sound's pitch (the WAV step converts
      rates once, at load)
- [ ] A limiter instead of the hard clamp, if a game's mix is heard distorting (`clipped`)
- [ ] Voice priorities, and a short fade for a voice whose place is taken (today a cut, a click),
      when a game runs out of its 32 voices
- [ ] Music, streamed from disk (likely Hollow)
- [ ] Compressed formats, later
- [ ] A faster resampler, if loading shows up at a game's startup: four partial sums in the inner
      loop (each addition waits for the one before), or SIMD; about 5 ms a second of mono sound from
      44.1 kHz in release today
- [ ] A public WAV decoder (`rb_wav_decode`), for sounds from memory, when a game has one
- [ ] Sounds started at their step's time: `step N` runs N steps at once, so their sounds start in
      the same block and a capture does not sound like play. A play stamped with its step, delayed
      by the audio thread accordingly, when an agent's check of sound needs it
- [ ] The capture ring only when commands are on (`--listen`, `--script`): 3.8 MB and a copy a
      block in every game today, when a game's memory or a profile asks

### Text and UI
- [ ] Text layout beyond lines of glyphs (ADR 0021). When a game shows paragraphs (dialogue,
      menus' descriptions)
  - [x] `\n` lines, each aligned on its own; measuring (v0.2.0)
  - [ ] How much of a text fits a width, cut at a character: the sandbox cuts the names of the GPU
        and of the audio device and the last log line at 26 bytes, which can split an accented
        letter
  - [ ] Word wrapping to a width
  - [ ] Where a character of a drawn text is, with text fields (the cursor)
  - [ ] Colors per character
  - [ ] `rb_text_drawf`, if formatting numbers repeats everywhere
- [ ] Turned text: a rotation in `rb_text_style`, each glyph's center turned about the anchor and
      the glyph by the same angle (sprites, ADR 0027). When a game writes at an angle
- [ ] UI scaled from a reference resolution, with elements anchored to the window's edges and a
      continuous scale (ADR 0021): with smooth TrueType text, whose pixels stay even at any scale
      (likely Hollow's menus)
  - [ ] The unit from the window's width too: it comes from the height alone, so Blink counts its
        legend's letters to fit 4:3 and a narrower window cuts it. A game could rather rearrange
        what does not fit: to decide
- [ ] A HUD's context (renderer, font, scale, anchors) in one struct, when a game's menus need a
      layer of UI (ADR 0031, likely Hollow)
- [ ] TrueType fonts, own parser and rasterizer (ADR 0018): a new glyph source feeding the
      existing packer (`rb_font_create_ttf`, a size in pixels). With the first game showing text
      at several sizes or smooth text (menus: likely Hollow)
  - [x] The glyph source interface and the shelf packer (v0.2.0)
  - [ ] The `.ttf` file embedded at build time, or read through the file system layer
  - [ ] Tables `cmap`, `loca`, `glyf`, `hmtx`
  - [ ] Quadratic curves flattened to lines, coverage per pixel
  - [ ] The packer sorted by height, for TrueType's varied glyphs
  - [ ] Hinting and kerning, later
- [ ] Glyphs beyond ASCII
  - [x] Strings decoded as UTF-8, a missing or broken character shown as the missing glyph
        (ADR 0021)
  - [ ] A codepoint to glyph map behind `rb_font_get_glyph` (the hash map, ADR 0038, or a sorted table)
  - [ ] Glyphs beyond ASCII in the builtin font or from TrueType
  - [ ] Right-to-left scripts and shaping, much later
- [ ] Debug UI, immediate mode (rebuilt every frame): base for the in-game console and the
      profiler overlay
  - [ ] Panels
  - [x] Buttons: the behavior in the engine, the look in each game (v0.3.3, ADR 0052)
  - [ ] More widgets on that behavior, each with its first user: sliders, check boxes, text fields,
        lists that scroll
  - [ ] Keyboard and pad navigation, when a game is played without a mouse
  - [ ] A look of their own for the engine's tools (debug UI, console, editor), in a module above
        `reborn/ui/ui.h`
  - [ ] Value inspection
  - [ ] In-game console: a command line with the replies next to it (ADR 0022), its input and
        history shared with the editor's

### Collision
Detection: do two shapes touch, where, in which direction. What happens then (a bounce, a point, a
lost life) is the game's rule. Whether two shapes touch has one right answer, so the tests belong
here (ADR 0061); when each comes is said below.
- [ ] Shapes and the tests between them (one function per pair vs a shape type: to decide in its
      ADR)
  - [x] Point in rectangle: `rb_rect_contains` (v0.3.3)
  - [ ] Point in a turned rectangle (a click on a turned sprite, ADR 0027): the point turned back
        by the sprite's angle about its center, then point in rectangle. When a game clicks
        turned things
  - [ ] Circles and axis-aligned boxes (AABB), and the tests between them: Orbit's circle tests
        live in its rules (v0.3.0), a moving circle against a still one, from inside and outside;
        Blink's, a bomb's circle against the targets' boxes, in its own; Seedling's box tests
        (the player against tiles and pickups) in its own. With Seedling or with Hollow: to decide
        when Seedling needs its own
  - [ ] Contact data for the response: normal and penetration depth
- [ ] Raycasts: the first shape hit by a ray (origin, direction, maximum distance), with distance,
      point and normal. With Hollow (ground under the feet, enemies' line of sight) or Gallery
      (what the player looks at or clicks in 3D)
- [ ] Moving shapes without tunneling: a fast shape tested along its whole path in a step, not
      only where it ends (swept tests). When something passes through a thin obstacle (likely
      Hollow's platforms)
- [ ] Broad phase: a grid or a tree that skips pairs far apart, instead of testing every pair.
      With Swarm (the spatial structure for neighbour queries)
- [ ] AABB physics: velocity, gravity, boxes pushed out of what they enter. With Hollow
- [ ] 3D shapes and queries (spheres, boxes, capsules, rays), with Gallery or Archipelago

### Scene
- [ ] Game object model: ECS vs object hierarchy vs plain arrays per type (to decide in its ADR)
- [ ] Transforms with parent-child relations, if the model needs them
- [ ] Scenes saved and loaded from files (needs serialization)
- [ ] Serialization: one mechanism for scenes, save games and config (saves are JSON, ADR 0047;
      the scenes' format to decide): a struct's fields described once, instead of a getter and a
      write per field

### Editor
Needs the debug UI, the game object model and scene serialization; likely with Hollow, whose
levels are painful to write by hand.
- [ ] Editor mode and play mode
  - [ ] Built into the game's executable (debug builds only) vs a separate editor executable
        loading the game as a DLL (see game code hot-reload): to decide
  - [ ] The game starts in one or the other and switches at run time (e.g. a key)
  - [ ] Editor mode: the simulation paused (the commands' pause exists, ADR 0022), the world
        explored and changed
  - [ ] Play starts the game from the edited scene; going back restores the scene as it was
        before play (a snapshot through serialization)
- [ ] Free editor camera, independent of the game's
  - [ ] 2D: pan by dragging, zoom with the wheel
  - [ ] 3D: fly with the mouse (needs relative mouse motion)
- [ ] Selection and editing
  - [x] Screen-to-world and world-to-screen conversion (ADR 0016)
  - [ ] Pick objects with the mouse (a point query in 2D, a raycast in 3D; see Collision)
  - [ ] Move them with handles (gizmos)
  - [ ] Edit their fields in a panel (needs type information for the fields: reflection, to
        decide)
  - [ ] Undo/redo
- [ ] Scenes and objects from the editor
  - [ ] Scenes created, saved and loaded
  - [ ] Objects created, duplicated and deleted
- [ ] Commands from the editor (ADR 0022); shares the in-game console's input and history (debug
      UI)
  - [x] The registry lists every command, engine and game, with usage and summary (`help`)
  - [ ] A menu of the commands, run with a click
  - [ ] A field to type a command line, with the replies shown next to it

### LLM and automation tooling
Agents read the JSON lines log, `ctest`'s JUnit report and `compile_commands.json`; with the
commands they pause and step a running game, ask it for its state and play it with injected input.
With `screen.capture` they see what it draws. The command system, input injection and screen
capture are in v0.2.0 (driving Blink from an agent); these build on them.
- [ ] A page for agents listing commands, variables and output formats, linked from `CLAUDE.md`
  - [x] Commands and their replies: `docs/features/commands.md`, linked from `CLAUDE.md`
  - [ ] Console variables, when they exist
- [ ] Command server (ADR 0022)
  - [ ] Several clients at once, if agents need them (one at a time today)
  - [ ] Replies on stdout without the `\r` the Windows C runtime adds in text mode
  - [ ] Lists longer than a reply (16 KiB): `audio.sounds` fails from about 100 sounds loaded from
        files, of the 256 allowed, when a game has that many
- [ ] Console variables: named, typed values (speeds, toggles, log levels)
  - [ ] Read and set by command
  - [ ] Vsync among them, through `rb_renderer_set_vsync` (ADR 0039)
  - [ ] Listed with their current value
  - [ ] Loaded from the config file, later
- [ ] State inspection: engine and game state as JSON
  - [x] `status`: frame, step, pause, game time, window (ADR 0022)
  - [x] `input.state`: keys, buttons and mouse as the engine sees them (ADR 0023)
  - [x] A game's own state (`blink.state`)
  - [x] Frame timing: `stats` (ADR 0025)
  - [x] Memory per tag, the arenas, the process: `memory.stats` (ADR 0025)
  - [ ] Renderer resources: the GPU and the swapchain in `renderer.info` (ADR 0025); textures and
        buffers not yet
  - [ ] Recent log lines (needs the log's in-memory history)
  - [ ] Objects and their fields, later
- [ ] Unattended runs: a scenario run in CI or Docker
  - [x] A script ends the game with `quit`, replies on stdout (ADR 0022)
  - [ ] `--frames N`, without a script
  - [ ] An exit code that reflects warnings, errors and leaks
  - [ ] A summary (frames, warnings, errors, leaks) as the last JSON line
  - [ ] No display needed (needs rendering without a window, see Rendering)
- [ ] Record and replay: a run reproduced exactly, e.g. a bug
  - [x] A deterministic simulation: seeded random number generator (ADR 0019), fixed step
        (ADR 0011)
  - [x] The injection queue, which replays through with real input off (ADR 0023)
  - [x] A session's commands played back from a file (the replay tests, ADR 0055)
  - [ ] Each fixed step's input and the seed written to a file by the game while it is played
  - [ ] A generator's state saved and restored, if a replay starts mid-run
- [ ] Real input off from the first frame (`--no-real-input`), if the frames before an agent's
      first command ever matter (ADR 0023, F2: a command today)
- [ ] `help <group>` (`help input`): the commands of a group, when the list grows past a screen
      (ADR 0023, E2)
- [x] Golden-image tests: captures compared with reference images (the replay tests, ADR 0055)
  - [x] Captures (`screen.capture`, `rb_renderer_get_captured_image`, ADR 0024)
  - [x] Comparison with a tolerance, since drivers may round differently
  - [x] A session of the sandbox too, for the engine's parts no game uses (ADR 0055)
  - [ ] A longer time limit for the replay tests alone, when one fails in the CI for being slow: the
        sandbox's session takes 34 of its 50 seconds there in `debug-asan`
- [ ] Faster captures, if agents take many: the PNG filter choice and DEFLATE are about 0.1 s for a
      1600x900 frame in release, up to 1 s in debug, on the main thread (`screen-capture.md`)
  - [ ] Encoding on a thread
  - [ ] Dynamic Huffman codes, if file sizes matter
- [ ] Frame number on every log line, to match log lines with commands and screenshots (their
      replies already carry frame and step)

### Games
- [ ] A player's setting to turn the camera's shake down, with the first settings page: each game's
- [ ] Blink, ideas from playing it, for a version to choose
  - [ ] The clear from a higher level
  - [ ] More surprises, new kinds: the solid family's next members (ADR 0045), armored, moving, one
        that splits
  - [ ] Themes, each with its own targets, colors and sounds

### Testing
- [ ] Framework (ADR 0004)
  - [ ] `longjmp`-based `RB_REQUIRE` and an `RB_ASSERT` handler hook, to test that asserts fire
  - [ ] Automatic setup and teardown, when calling the fixtures of `tests/support/` by hand is not
        enough
  - [ ] ULP-based float comparison
  - [x] Float, vector and rectangle comparisons in the framework, no longer copied into the tests
- [ ] Integration tests for platform and renderer
  - [x] Tests that open a window, start the renderer and run the app (`tests/app/`, renderer
        tests)
  - [x] Captured pixels checked by GPU tests (ADR 0024)
  - [ ] Vulkan's synchronization validation on in the tests: a barrier that forgets an access passes
        them all today, and only that check sees it (on 2026-12-14 the engine has no warning from it)
  - [x] On Linux too, under Xvfb with lavapipe in the container (ADR 0054)
  - [ ] With Vulkan in Windows' CI (lavapipe from mesa-dist-win), when an error escapes that only
        Windows with Vulkan shows, or someone works without a Windows PC (ADR 0054, B1)
  - [ ] Offscreen render (see Rendering)
  - [x] Golden images (see LLM and automation tooling)
- [ ] Fuzzing with libFuzzer (`-fsanitize=fuzzer`) for parsers and containers
- [ ] Code coverage with Clang source-based coverage (`-fprofile-instr-generate`, `llvm-cov`)
- [ ] Tests that open a window show it on screen (`ShowWindow` is unconditional): a hidden-window
      option in the window config (alternatives and decision in an ADR; also lets a game show its
      window after the first frame), or render offscreen (see Rendering)
- [ ] CTest labels
  - [ ] `unit` / `window` on discovered tests (the runner reports them in `--list`):
        `ctest -LE window` is the quick loop
- [ ] Find why `vulkan_renderer.textures_fill_every_slot` is slow: 5 s on 2026-11-24 (each other
      Vulkan test ~1.2 s); on 2026-11-26, on Windows, 0.9 s serial but 7.4 s with `-j8`; on
      2026-11-27, 10 to 15 s in a full run, and once past the 60 s timeout in
      `ctest -R "app_run|renderer" --repeat until-fail:20`: under load its 257 uploads (a submit
      and a fence wait per texture) took up to 1.8 s each. On 2026-12-13, eight tests at a time:
      8 to 11 s on Windows, about 1.5 s on Linux (lavapipe), so the time is in the Windows driver
      or system, not in our code alone
- [ ] One Vulkan device per suite (one process per suite) if the window tests stay slow after the
      above: about 50 tests start instance, device and swapchain from scratch (21 s of the 32 s
      serial run on Windows, 2026-11-26); trades away per-test isolation
- [ ] Runner
  - [ ] Patterns for `--run` (`'arena.*'`), which takes one exact name today: a suite in one
        process, quickest to debug
  - [ ] Time per test in its output (`[ OK ] arena.x (12 ms)`)
  - [ ] The slowest tests at the end
  - [ ] `--shuffle <seed>` (PCG32) to expose tests that depend on global state left by others
        (e.g. the log); when tests share a process (suite-level device, filter)
- [ ] `RB_SKIP(reason)` mapped to CTest's `SKIP_RETURN_CODE`: a test without a GPU or display is
      reported skipped, not passed or failed. When a machine without them runs the tests often; the
      CI leaves the window tests out by name, as a skip would hide a broken driver (ADR 0054)
- [ ] Fail a test that leaks, through the tracking allocator (ADR 0012); when more tests start
      checking leaks by hand

### Build, CI and tooling
- [x] Run `scripts/linux-build.sh` end-to-end on a Linux host (the CI does)
- [ ] Setup scripts (ADR 0051)
  - [ ] `setup.ps1` run on a clean Windows: so far on a machine that has everything, and `-WhatIf`
  - [ ] Fedora and Arch in `setup.sh`, when someone needs them
  - [ ] A Vulkan SDK older than 1.3 refused with a clear message: neither the scripts nor CMake look
        at its version (`find_package(Vulkan 1.3 ...)`)
- [ ] Release packaging, beyond the portable packages (ADR 0050)
  - [ ] The Linux packages played by the CI before a release (the replay tests' sessions): they are
        another build than the tested one; by hand until then
  - [ ] Packed assets (one file instead of a folder), when a game's assets grow
  - [ ] Installers, later (an external tool, to approve)
- [ ] Game code hot-reload as a DLL, loaded by an executable that stays open. To decide together with
      the editor's (a separate executable would load the game the same way)
  - [ ] Where the one copy of the engine lives, shared by the executable and the game's code: the
        engine as a DLL (the option `REBORN_SHARED`, removed by ADR 0066, comes back) or inside the
        executable, which exports its functions

### Documentation
- [ ] Documentation website: feature pages, ADRs and an API reference generated from the doc
      comments (written in the refactoring, v0.4.0); generator and hosting, e.g. GitHub Pages
      published by CI: to decide
