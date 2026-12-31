# Architecture Decision Records

An ADR records a choice that is hard to change later: a public interface, data in files, a dependency,
how subsystems are split. Others need none.

A game's own decisions are in its folder, `games/<name>/adr/`, numbered on their own with the game's
name in front: ADR blink-0002. The others are here, and this index lists them all. The numbers
missing here (0028, 0030...) were of games' ADRs, whose headers say so: they are not used again.

One decision per file (a topic, with all its sub-decisions). The status says whether it may still change:

| Status | Meaning | Editable |
|---|---|---|
| Proposed | Being designed or implemented; options and decision are refined as we learn. | Yes |
| Accepted | Implemented and verified. | No: a change needs a new ADR |
| Rejected | Considered and dropped; kept as a record of why. | No |
| Superseded by NNNN | Replaced as a whole by a later ADR. Only the status line changes. | No |

Editorial fixes that change no decision (wording, references) are allowed in any status.

An ADR may be committed while still *Proposed*. It becomes *Accepted* in the commit that completes
its implementation.

**When only a part changes**, the ADR stays *Accepted* and its header says what is different now:

```
- **Changed by:** [0062](0062-public-functions-read-again.md) (D1: a button acts when the mouse's
  button comes up over it)
```

`D1` is the choice that no longer holds. The line is added by the commit that makes the change; a
version in place of the ADR is a fix that needed none. The rest of the text stays as it was written,
names and paths included: how things are today is in the [feature pages](../features/README.md).

## Project

| # | Title | Status |
|---|---|---|
| 0003 | [Versioning and repository layout](0003-versioning-and-repo-layout.md) | Accepted |
| 0056 | [Comments: what they say, and in what form](0056-comments.md) | Accepted |
| 0057 | [Names: functions, types, constants, files](0057-names.md) | Accepted |
| 0058 | [Source layout: the same folder on every side, a core, modules and backends](0058-source-layout.md) | Accepted |
| 0061 | [What goes into the engine](0061-what-goes-into-the-engine.md) | Accepted |
| 0062 | [The public functions read again: the shake, the texture draws, a button's press](0062-public-functions-read-again.md) | Accepted |

## Build and packages

| # | Title | Status |
|---|---|---|
| 0001 | [Build system, compiler and C standard](0001-build-system-compiler-standard.md) | Accepted |
| 0002 | [Static engine library](0002-static-engine-library.md) | Accepted |
| 0005 | [Linux build container](0005-linux-build-container.md) | Accepted |
| 0050 | [A game to take home: packages for players](0050-game-packages.md) | Accepted |
| 0051 | [Setup scripts for who builds from source](0051-setup-scripts.md) | Accepted |
| 0060 | [A game declared once in CMake](0060-a-game-declared-once.md) | Accepted |
| 0066 | [The engine is static only: no option to build it as a DLL](0066-no-shared-engine-option.md) | Accepted |
| 0095 | [An API reference generated from the headers](0095-an-api-reference-generated.md) | Accepted |

## Tests and CI

| # | Title | Status |
|---|---|---|
| 0004 | [Unit testing](0004-unit-testing.md) | Accepted |
| 0054 | [Continuous integration](0054-continuous-integration.md) | Accepted |
| 0055 | [Replay tests: a recorded session of each game, compared with its reference](0055-replay-tests.md) | Accepted |

## Core

| # | Title | Status |
|---|---|---|
| 0007 | [Generational handles and index-only containers](0007-index-only-containers.md) | Accepted |
| 0008 | [Logging and asserts](0008-logging-and-asserts.md) | Accepted |
| 0009 | [Monotonic clock and sleep](0009-monotonic-clock-and-sleep.md) | Accepted |
| 0010 | [Memory allocation](0010-memory-allocation.md) | Accepted |
| 0012 | [Allocation tracking](0012-allocation-tracking.md) | Accepted |
| 0019 | [Random number generator](0019-random-number-generator.md) | Accepted |
| 0026 | [Vectors for angles and bounces](0026-vectors-for-angles-and-bounces.md) | Accepted |
| 0032 | [Files and the games' assets](0032-files-and-assets.md) | Accepted |
| 0033 | [Threads, atomics and logging from other threads](0033-threads-and-atomics.md) | Accepted |
| 0038 | [Hash map and name hashes](0038-hash-map-and-name-hashes.md) | Accepted |
| 0040 | [Threads readable by agents](0040-threads-readable-by-agents.md) | Accepted |
| 0042 | [A draw by weight](0042-weighted-draw.md) | Accepted |
| 0046 | [The saves folder and writes that survive a power cut](0046-saves-folder-and-durable-writes.md) | Accepted |
| 0047 | [JSON: one format for saves, read into a tree, written by one writer](0047-json.md) | Accepted |
| 0068 | [Strings: a view of a text, composed in an arena](0068-strings.md) | Accepted |
| 0076 | [The log, for who reads it afterwards: frame and step, earlier files kept](0076-the-log-read-afterwards.md) | Accepted |
| 0077 | [Files written in the background](0077-files-written-in-the-background.md) | Accepted |
| 0094 | [How a file's last write went, asked by its name](0094-the-outcome-of-a-files-last-write.md) | Accepted |
| 0085 | [The player's settings: a file of the game's, apart from the progress](0085-the-players-settings.md) | Accepted |

## Platform and application

| # | Title | Status |
|---|---|---|
| 0006 | [Platform layer](0006-platform-layer.md) | Accepted |
| 0011 | [Application layer and game loop](0011-application-layer-and-game-loop.md) | Accepted |
| 0020 | [Window icon](0020-window-icon.md) | Superseded by 0070 |
| 0025 | [Frame statistics and the stats overlay](0025-frame-statistics.md) | Accepted |
| 0037 | [Input latency: input read after the frame's waits](0037-input-latency.md) | Accepted |
| 0059 | [What the platform is: windows and input, over the system's services in `core`](0059-os-services-and-native-handles.md) | Accepted |
| 0070 | [A window has its program's icon](0070-the-programs-icon.md) | Accepted |
| 0086 | [Fullscreen: a window without borders, as large as its monitor](0086-fullscreen.md) | Accepted |
| 0096 | [The window's size, by command](0096-the-windows-size-by-command.md) | Accepted |

## Renderer and camera

| # | Title | Status |
|---|---|---|
| 0013 | [Vulkan renderer](0013-vulkan-renderer.md) | Accepted |
| 0015 | [Shaders and graphics pipeline](0015-shaders-and-graphics-pipeline.md) | Accepted |
| 0016 | [Math library and 2D camera](0016-math-and-2d-camera.md) | Accepted |
| 0017 | [GPU memory and textures](0017-gpu-memory-and-textures.md) | Accepted |
| 0027 | [Sprites and rotation](0027-sprites-and-rotation.md) | Accepted |
| 0029 | [Circles and arcs](0029-circles-and-arcs.md) | Accepted |
| 0035 | [Moving a 2D camera: fit, zoom at a point, blend](0035-camera-motion.md) | Accepted |
| 0039 | [Vsync at run time](0039-vsync-at-run-time.md) | Accepted |
| 0043 | [Camera shake: trauma and smooth noise](0043-camera-shake.md) | Accepted |
| 0063 | [Rounded corners and borders, and when a draw gets a struct of its own](0063-rounded-corners-and-borders.md) | Accepted |
| 0065 | [Renderer backends: a table of functions, and one that draws nothing](0065-renderer-backends.md) | Accepted |
| 0069 | [Images from PNG files, textures with premultiplied alpha](0069-images-from-png-files.md) | Accepted |
| 0071 | [Sprites from sheets: placed by the center, flipped, animated](0071-sprites-from-sheets.md) | Accepted |
| 0072 | [Batched 2D renderer: many shapes in one draw call](0072-batched-2d-renderer.md) | Accepted |
| 0073 | [The renderer's textures and buffers in its info](0073-gpu-memory-in-the-renderer-info.md) | Accepted |
| 0078 | [A camera that follows: two functions, not a controller](0078-a-camera-that-follows.md) | Accepted |
| 0084 | [An image cut in nine: painted frames of any size](0084-an-image-cut-in-nine.md) | Accepted |
| 0089 | [Draws cut to a rectangle: one clip, set and taken off](0089-draws-cut-to-a-rectangle.md) | Accepted |

## Text and user interface

| # | Title | Status |
|---|---|---|
| 0018 | [Bitmap font and glyph atlas](0018-bitmap-font-and-glyph-atlas.md) | Accepted |
| 0021 | [Text rendering](0021-text-rendering.md) | Accepted |
| 0031 | [The HUD scale and clamp in the engine](0031-hud-scale-and-clamp.md) | Accepted |
| 0052 | [User interface: the engine's behavior, each game's look](0052-user-interface.md) | Accepted |
| 0079 | [The interface's layout: nine anchors, and strips cut from a rectangle](0079-interface-layout.md) | Accepted |
| 0080 | [Sliders and check boxes: a value the game owns, a thumb the engine places](0080-sliders-and-check-boxes.md) | Accepted |
| 0081 | [A function for each kind of widget: what it cannot do without is a parameter](0081-a-function-for-each-widget.md) | Accepted |
| 0082 | [The keys on the widgets: one focus, of the mouse or of the keys](0082-the-keys-on-the-widgets.md) | Accepted |
| 0083 | [A screen that opens on a widget of the game's choice](0083-a-screen-that-opens-on-a-widget.md) | Accepted |
| 0087 | [A font from an image: a grid of cells, each glyph as wide as its pixels](0087-a-font-from-an-image.md) | Accepted |
| 0088 | [Text wrapped to a width: a copy with its lines, the text itself untouched](0088-text-wrapped-to-a-width.md) | Accepted |
| 0090 | [Panels that scroll: a widget that holds the others](0090-panels-that-scroll.md) | Accepted |
| 0091 | [Texts in several languages: a module, a JSON file for each](0091-texts-in-several-languages.md) | Accepted |
| 0092 | [The characters of a font from an image: listed in the order of their cells](0092-the-characters-of-a-font-from-an-image.md) | Accepted |
| 0093 | [The system's language: all those the user reads, one at a time](0093-the-systems-language.md) | Accepted |

## Audio

| # | Title | Status |
|---|---|---|
| 0036 | [Audio](0036-audio.md) | Accepted |
| 0067 | [PulseAudio through its asynchronous API](0067-pulseaudio-without-blocking.md) | Accepted |
| 0099 | [Groups of voices, and volumes that take a time](0099-groups-of-voices-and-fades.md) | Accepted |
| 0100 | [Music in QOA, decoded while it plays](0100-music-in-qoa.md) | Accepted |

## Assets

| # | Title | Status |
|---|---|---|
| 0074 | [Asset manager: a file is loaded once, and stays](0074-asset-manager.md) | Accepted |
| 0075 | [Tile maps: a module, read from Tiled, its interface whole from the start](0075-tile-maps.md) | Accepted |

## Commands and agents

| # | Title | Status |
|---|---|---|
| 0022 | [Command system](0022-command-system.md) | Accepted |
| 0023 | [Input injection](0023-input-injection.md) | Accepted |
| 0024 | [Screen capture and PNG writing](0024-screen-capture-and-png.md) | Accepted |
| 0064 | [A command's reply is written with the JSON writer, and its lists are arrays](0064-replies-written-in-json.md) | Accepted |
| 0097 | [Waiting from a connection: a game driven at its own pace](0097-waiting-from-a-connection.md) | Accepted |
| 0098 | [Captures written by a thread while the game goes on](0098-captures-written-by-a-thread.md) | Accepted |

## Games and sandbox, in common

| # | Title | Status |
|---|---|---|
| 0014 | [Games and sandbox](0014-games-and-sandbox.md) | Accepted |
| 0034 | [The sandbox as a gallery](0034-sandbox-gallery.md) | Accepted |

## Blink

| # | Title | Status |
|---|---|---|
| blink-0001 | [Blink: fair clicks and feedback](../../games/blink/adr/blink-0001-fair-clicks-and-feedback.md) | Accepted |
| blink-0002 | [Blink: a fair curve, targets of several kinds, combos](../../games/blink/adr/blink-0002-livelier.md) | Accepted |
| blink-0003 | [Blink: buttons on screen, title pages, a pause](../../games/blink/adr/blink-0003-buttons-and-pause.md) | Accepted |
| blink-0004 | [Blink: waves to click, a swarm that costs the combo, a bomb that only helps](../../games/blink/adr/blink-0004-waves-swarm-and-bomb.md) | Accepted |
| blink-0005 | [Blink: the best score saved, a save layer for the games](../../games/blink/adr/blink-0005-best-score-saved.md) | Accepted |
| blink-0006 | [Blink: coins and a shop, variety more than power](../../games/blink/adr/blink-0006-coins-and-shop.md) | Accepted |

## Orbit

| # | Title | Status |
|---|---|---|
| orbit-0001 | [Orbit: held controls, swept bounces, drawing between steps](../../games/orbit/adr/orbit-0001-held-controls-and-bounces.md) | Accepted |
| orbit-0002 | [Orbit: stars, combos, levels, power-ups](../../games/orbit/adr/orbit-0002-livelier.md) | Accepted |

## Seedling

| # | Title | Status |
|---|---|---|
| seedling-0001 | [Seedling: a garden that grows](../../games/seedling/adr/seedling-0001-a-garden-that-grows.md) | Proposed |

Template: [`template.md`](template.md).
