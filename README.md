# Reborn Engine

[![CI](https://github.com/aski97/reborn-engine/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/aski97/reborn-engine/actions/workflows/ci.yml)
[![Version](https://img.shields.io/github/v/tag/aski97/reborn-engine?label=version&sort=semver)](CHANGELOG.md)
[![Status: pre-alpha](https://img.shields.io/badge/status-pre--alpha-orange)](#what-it-does-today)

A game engine designed for AI agents: you describe the game, the agent builds it, with the engine as
its framework. Written in C17 with Vulkan, for Windows and Linux. 2D first, 3D later.

To build a game an agent needs more than functions to call:

- **To know how things are done.** What has one right way to work is in the engine, and every public
  function says what it promises. Each decision is in [`docs/`](docs/README.md) with its reasons.
- **To try what it wrote.** A running game takes [commands](#commands): pause it, advance it step by
  step, press its keys, read its state as JSON, save what it shows.
- **To know what it broke.** Recorded sessions of each game are played again, and their states and
  images compared with the reference.

It is at an early stage, and it grows step by step with its own games. It is also a learning
project: no external libraries, except where writing them makes no sense (e.g. the Vulkan loader).

| Blink | Orbit | Seedling |
|---|---|---|
| [![Blink: a square to click, a trap, a gold bonus](games/blink/tests/replay/bonuses.png)](games/blink/README.md) | [![Orbit: three balls inside the ring, the arc, a star](games/orbit/tests/replay/balls.png)](games/orbit/README.md) | [![Seedling: a customer carries away a tulip, just paid for at the stall](games/seedling/tests/replay/customer_pays.png)](games/seedling/README.md) |
| Click the square before it vanishes | Turn the arc to keep the ball in | Grow a garden, sell at the stall |

To play them, nothing to build: the archives for Windows and Linux are in the
[latest release](https://github.com/aski97/reborn-engine/releases/latest). Extract and run; the graphics
driver must support Vulkan 1.3.

## What it does today

It is enough for the small games in [`games/`](games/README.md), and grows with them: a feature is
added when one of them needs it. Public functions still change from one version to the next, so it is
too early to build a game of your own on it.

- **Graphics:** a Vulkan renderer for sprites and animations from PNG sheets, circles and arcs, rounded
  corners and borders, many shapes in one draw call; a 2D camera that zooms and follows; text in
  fonts drawn by the game.
- **Interface:** buttons, check boxes, sliders, panels that scroll, by mouse and keyboard; each game
  draws its own.
- **Sound:** effects and music (WAV, QOA) mixed on a thread of its own, with groups of volumes and
  fades (WASAPI, PulseAudio).
- **Base:** windows, fullscreen and input, a fixed-step loop, the game's files loaded once, memory
  counted by what uses it, saves that survive a power cut and do not stop the game, JSON, threads,
  logs.
- **Modules,** for the games that want them: maps made with [Tiled](https://www.mapeditor.org/), texts
  in several languages.
- **For agents and tests:** commands to a running game, injected input, screen captures, recorded
  sessions played again and compared.
- **For players:** one archive per game, to extract and run.

Each feature has [its page](docs/features/README.md), and a hall of the
[sandbox](docs/features/sandbox.md) shows most of them at work. Every public function is in the
[API reference](https://aski97.github.io/reborn-engine/), made from the headers. What comes next is in
the [roadmap](TODO.md), what changed in the [changelog](CHANGELOG.md).

## Requirements

| Tool       | Version | Notes |
|------------|---------|-------|
| Clang      | ≥ 17    | compiler, called `clang` by the presets |
| CMake      | ≥ 3.25  | build system |
| Ninja      | any     | build executor used by the presets |
| Vulkan     | ≥ 1.3   | headers, loader, validation layers, `glslc`, a GPU driver |
| Windows    | 10, 11  | the Windows SDK and C runtime, from Visual Studio or its Build Tools |
| Linux      |         | the headers of Xlib and PulseAudio |
| clang-format | the CI's | only to change the code, called `clang-format`: other versions than `LLVM_VERSION` in `.github/workflows/ci.yml` format some lines differently |

A script installs what is missing and leaves alone what is there. Only clang-format is left to you on
Linux; on Windows it comes with Clang.

### Windows

In PowerShell; `-WhatIf` at the end only says what it would do:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/setup.ps1
```

It uses winget and adds LLVM to your `PATH`: open a new terminal afterwards. No developer prompt is
needed.

### Linux

On Ubuntu (24.04 or later) and Debian (12 or later):

```sh
./scripts/setup.sh           # Debian 12, whose Clang is too old: ./scripts/setup.sh --llvm
```

`--llvm` takes Clang from [apt.llvm.org](https://apt.llvm.org/), which it adds to the system's package
sources. On other distributions the script names what to install. With an NVIDIA GPU, its
proprietary driver provides Vulkan.

## Build

The same commands in PowerShell on Windows and in a shell on Linux:

```sh
cmake --preset debug
cmake --build --preset debug
./build/debug/bin/sandbox             # the engine's features, hall by hall
./build/debug/bin/blink               # the games: see games/README.md
./build/debug/bin/orbit
./build/debug/bin/seedling
```

Presets: `debug`, `release`, `debug-asan`. Details in [docs/features/build-system.md](docs/features/build-system.md).

A game's package for players, one archive to extract and run anywhere
([docs/features/packaging.md](docs/features/packaging.md)):

```sh
cmake --preset release && cmake --build --preset release
cpack --preset release                # build/release/packages/blink-<version>-windows-x64.zip...
./scripts/linux-package.ps1           # in Docker, on Ubuntu 22.04 (.sh on Linux): build/linux-packages/
```

## Commands

A running game takes commands, from a script or from a local connection: pause it, advance it step by
step, press its keys, read its state, save what it shows. Each answers with one line of JSON:

```sh
./build/debug/bin/blink --listen 7777 &       # PowerShell: Start-Process .\build\debug\bin\blink.exe "--listen 7777"
./build/debug/bin/reborn-cmd 7777 pause "step 10" status
```
```text
{"id":1,"ok":true,"from":"socket","line":"pause","result":{"step":212}}
{"id":2,"ok":true,"from":"socket","line":"step 10","result":{"ran":10,"step":222}}
{"id":3,"ok":true,"from":"socket","line":"status","result":{"frame":431,"step":222,"paused":true,...}}
```

`help` lists them all. How to use them, and the engine's one by one:
[docs/features/commands.md](docs/features/commands.md); each game's own are in its README.

## Tests

Build first: the list of tests is refreshed after every build, so a new test needs no re-configure.

```sh
cmake --build --preset debug
ctest --preset debug                  # every test, each in its own process, in parallel
```

Use `debug-asan` often: AddressSanitizer and UBSan catch bugs that no check asserts.

| Command | What it does |
|---|---|
| `ctest --preset debug -R version` | only tests whose name matches `version` |
| `ctest --preset debug -j1` | one test at a time |
| `ctest --preset debug --rerun-failed` | only the tests that failed last time |
| `ctest --preset debug -V` | full output, passing tests included |
| `./build/debug/bin/reborn_tests` | every test in one process |
| `./build/debug/bin/reborn_tests --list` | test names (`suite.name`) |
| `./build/debug/bin/reborn_tests --run version.string_matches_header` | one test (use this in a debugger) |

Each `ctest` run also writes a JUnit report to `build/<preset>/junit.xml`.

To add a test, create it under `tests/` at the same path as the code in `engine/src/` (e.g.
`tests/core/memory/test_arena.c`), list it in `reborn_add_test_executable(reborn_tests ...)` in
`tests/CMakeLists.txt`, and rebuild. Each game and each module has its own tests (`blink_tests`,
`reborn_tilemap_tests`), run by the same `ctest`. Macros and design:
[docs/features/unit-testing.md](docs/features/unit-testing.md).

## Layout

```
engine/include/reborn/   public API   → #include <reborn/...>
engine/src/              implementation
modules/                 what a game asks for when it needs it: tile maps, localization
sandbox/                 the engine's showcase, hall by hall
games/                   our games, one folder each
tools/                   programs beside the games: reborn-cmd (commands), reborn-qoa (music files)
tests/                   unit tests (mirrors engine/src/) and the rb_test framework
cmake/                   CMake modules
docker/, scripts/        development tooling, not needed to build
docs/                    architecture, feature pages, decisions, conventions
```

How it fits together, in three figures: [docs/architecture.md](docs/architecture.md). Names, comments
and where a file goes: [docs/conventions.md](docs/conventions.md). Versions follow
[SemVer](https://semver.org/).

## License

[MIT](LICENSE) © 2026 Vittorio Belardo
