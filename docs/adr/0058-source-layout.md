# 0058 — Source layout: the same folder on every side, a core, modules and backends

- **Status:** Proposed
- **Date:** 2026-12-14

## Context
Where is a file? The engine answers in three ways: `engine/src/` has a folder per subsystem,
`tests/` the same ones, `engine/include/reborn/` none, with its 25 headers side by side. The 15
folders of `engine/src/` are equals: nothing tells what the others rest on, though a few do all the
carrying (log, memory, math).

The engine will grow: 3D, collisions, physics, animation. Some of it only certain games want, and
some may one day be done by an external library behind our own functions. The layout has to have a
place for both, without moving what games include.

Godot, O3DE, Doom 3 and bgfx keep math, memory, containers and files together in one base (`core/`,
`AzCore/`, `idlib/`, `bx`) on which the rest is built. Godot (`modules/`) and O3DE (`Gems/`) keep
what is optional apart, each piece complete: physics 2D, physics 3D, navigation.

## Options
**A. Public headers**
1. One folder, as today: `<reborn/camera2d.h>` — short; the path says nothing, the list grows.
2. The first folder of `src/`: `<reborn/renderer/camera2d.h>`, `<reborn/core/random.h>` for
   `src/core/math/random.c` — the subsystem shows, the code inside it can be rearranged freely; one
   folder to search, at times, instead of an exact path.
3. Every folder of `src/`: `<reborn/core/math/random.h>` — an exact path; each rearrangement inside
   the engine changes the games.
4. A front door per subsystem, the rest in folders: `<reborn/audio.h>`,
   `<reborn/renderer/camera2d.h>` — no repeated words; two places to look in.

**B. What `core` is**
1. A drawer for what has no home (log, asserts, hashes), math and memory beside it, as today.
2. A layer: all that the rest is written with — the direction of the dependencies is one sentence;
   without a criterion it attracts everything.

**C. One header for everything, `<reborn/reborn.h>`**
1. No — the top of a file tells what it depends on, and touching `audio.h` does not rebuild the
   rules of a game; it can be added at any time.
2. Yes — one line in the games.

**D. Where a backend lives**
1. With the operating system it is for: `platform/win32/wasapi_audio.c` — all of Windows in one
   folder; `platform` depends on the audio, which is above it.
2. With the subsystem it implements: `audio/wasapi/`, as `renderer/vulkan/` does already.

## Decision
**A2, B2, C1, D2.**

```
engine/include/reborn/                        engine/src/
  core/      defines assert log thread hash     core/        log, thread, hash, utf8...
             color version clock math             math/  memory/  containers/
             random memory hash_map               file/  json/  compression/
             file json                            os/
  platform/  platform input                     platform/    win32/  linux/
  renderer/  renderer camera2d                  renderer/    vulkan/
  text/      text font                          text/
  audio/     audio                              audio/       wasapi/  pulse/
  image/  command/  ui/  app/                   image/  command/  ui/  app/
```

- **One rule:** the first folder is the same in `include/`, `src/` and `tests/`. Subfolders exist
  only where the code is; `tests/` follows `src/` all the way, as it tests the internals too.
- **`core`** holds what serves to write code (numbers, memory, files, formats), not what a game
  shows or plays: images stay out. Everyone may use it; it uses no one.
- **Layers**, each using only those below: `app`; `ui`; `text`, `command`; `renderer`, `audio`;
  `platform`; `image` (a window's icon is one); `core`.
- **Module:** *is it there?* A library of its own, which a game asks for in CMake, in
  `modules/<name>/` with its `include/reborn/<name>/`, `src/` and `tests/`. A feature is a module
  when an ordinary game can do without it and no part of the engine needs it. Physics is one
  (2D and 3D apart); whether two shapes touch is geometry any game uses, and belongs to the engine.
  Modules use the engine, never the reverse: the compiler refuses it.
- **Backend:** *who does the work?* One of several implementations behind the same public functions,
  in `<subsystem>/<backend>/`. No public header shows a type of a backend's library.
- **Plugin** is kept for code loaded while the program runs, which we do not have.
- **Header guards** follow the path: `RB_RENDERER_CAMERA2D_H`.
- **The top-level folders** stay: each has one job and a name a newcomer knows.

`modules/` is created with its first module. Includes have the same form on both sides, so what
moves between engine and modules changes a game's CMake, not its sources.

The moves come in the refactoring's pass over the layout; until then new files sit beside the
existing ones.

## Consequences
- About 275 files change their `#include` lines, by a script. Each commit moves files and changes
  the includes that name them, nothing else: it builds, and git still follows each file's history.
- `platform` no longer depends on `audio`. System calls are then found in `platform/<os>/` and in
  the backends.
- Until the moves, `core` asks the system for files, memory and threads through `platform`, which
  uses `core`: [ADR 0059](0059-os-services-and-native-handles.md) gives those services their place.
- How a backend is picked is each subsystem's choice: when building for the platform
  ([ADR 0059](0059-os-services-and-native-handles.md)), at startup for audio and the renderer
  ([ADR 0065](0065-renderer-backends.md)).
- A shared API does not mean shared behavior: a game moved to another physics library is tuned
  again. The table of functions between an API and its backends is written when the second one
  arrives: with one, it would copy its shape.
