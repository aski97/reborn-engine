# Reborn Engine

[![CI](https://github.com/aski97/reborn-engine/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/aski97/reborn-engine/actions/workflows/ci.yml)

A game engine written in C17 with Vulkan, built step by step as a learning project.
2D first, 3D later. Platforms: Windows and Linux.

**Status: pre-alpha.** v0.1.0 has the foundations (windows, input, memory, game loop, a Vulkan
renderer drawing colored quads). v0.2.0 adds a 2D camera, textures and text, and Blink, the first
of [our games](games/README.md); an agent can drive it through commands, injected input and screen
captures. v0.3.0 adds sprites, circles, files, threads, audio and Orbit, the second game; Blink
gets sounds and a lower input latency. v0.3.1 makes Blink livelier and fair as it gets harder
(levels, bonuses, combos, a title screen) and adds the camera's shake. v0.3.2 adds saves (Blink's
best score, coins and a shop) and packages that run on a PC without development tools. v0.3.3 makes
Orbit livelier (stars, combos, levels, power-ups, a title screen, its best score saved) and moves
the buttons' behavior into the engine. Not yet meant for games of your own.
See the [roadmap](TODO.md).

- **No external libraries**, except where building them makes no sense (e.g. the Vulkan loader).
- **Every decision is documented** in [`docs/`](docs/README.md).
- **LLM-friendly**: engine state and logs are designed to be inspected and driven by agents.

## Scope

The engine provides the minimal, general features games need, built with care: what has one right way
to work, whatever the game ([why](docs/adr/0061-what-goes-into-the-engine.md)): windows, input,
memory, rendering, text, audio, assets... The rest lives elsewhere:

- **In the game** (`games/<name>/`): its rules, its content, how it looks and feels: whatever has
  more than one good way, even when another game chose the same.
- **Out of scope**: store and platform-service SDKs (Steam, GOG, consoles) and anything tied to a
  single shipped title. They belong in the repositories of the games that ship with them.

## Requirements

| Tool       | Version | Notes |
|------------|---------|-------|
| Clang      | ≥ 17    | compiler, called `clang` by the presets |
| CMake      | ≥ 3.25  | build system |
| Ninja      | any     | build executor used by the presets |
| Vulkan     | ≥ 1.3   | headers, loader, validation layers, `glslc`, a GPU driver |
| Windows    | 10, 11  | the Windows SDK and C runtime, from Visual Studio or its Build Tools |
| Linux      |         | the headers of Xlib and PulseAudio |

A script installs what is missing and leaves alone what is there.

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
./build/debug/bin/sandbox             # every engine feature on show
./build/debug/bin/blink               # the games: see games/README.md
./build/debug/bin/orbit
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

A running game takes commands: the engine's own (`help`, `status`, `pause`, `resume`, `step`,
`quit`, `wait`, and the `input.*` and `screen.*` groups) and the game's (`blink.state`, `orbit.state`...). Each answers with one
JSON line. Start the game
listening on a local port, then send commands with `reborn-cmd`, one argument per command:

```sh
./build/debug/bin/blink --listen 7777 &       # PowerShell: Start-Process .\build\debug\bin\blink.exe "--listen 7777"
./build/debug/bin/reborn-cmd 7777 pause "step 10" status
```
```text
{"id":1,"ok":true,"from":"socket","line":"pause","result":{"step":212}}
{"id":2,"ok":true,"from":"socket","line":"step 10","result":{"ran":10,"step":222}}
{"id":3,"ok":true,"from":"socket","line":"status","result":{"frame":431,"step":222,"paused":true,...}}
```

`reborn-cmd` exits with 0 when every command succeeded, 1 when one failed (`"ok":false` and an
`"error"`), 2 when no game answers. `help` lists every command with its arguments. A game driven
this way should also get `--save-dir <folder>`: its saves and log go there instead of the player's.

The engine's commands, in every game (each game's README lists its own):

| Command | What it does | Result |
|---|---|---|
| `help [name]` | every command, or one | `commands`: name → `usage`, `summary` |
| `status` | the state of the run | `frame`, `step`, `paused`, `game_time`, `step_seconds`, `window` (`width`, `height`, `minimized`) |
| `pause` | stops the updates; events and rendering go on | `step` |
| `resume` | starts the updates again | `step` |
| `step [count]` | pauses, then runs `count` steps (1 by default, at most 100000) at once | `ran`, `step` |
| `quit` | ends the run | — |
| `wait <steps>` | scripts only: runs the next line after this many steps | `until_step` |
| `input.key <key> <down\|up>` | presses or releases a key in the next step | `step` |
| `input.tap <key>` | presses a key in the next step, releases it in the one after | `step`, `release_step` |
| `input.button <button> <down\|up> [<x> <y>]` | presses or releases a mouse button in the next step, at a point if given | `step` |
| `input.click <x> <y> [button]` | moves there and presses (left) in the next step, releases in the one after | `step`, `release_step` |
| `input.mouse <x> <y>` | moves the mouse in the next step | `step` |
| `input.wheel <dy> [dx]` | turns the wheel in the next step (notches, positive up and right) | `step` |
| `input.real [on\|off]` | turns keyboard and mouse on or off at once; no argument: as now | `real` |
| `input.sampling [late\|early]` | reads the input after the frame's waits (late, the default) or before them, to compare; no argument: as now | `sampling` |
| `input.state` | what the engine sees | `keys` and `buttons` down (`real` or `injected`), `mouse` (`x`, `y`, `in_window`), `real`, `waiting`, `next_step` |
| `screen.capture [path]` | renders a frame now and saves it as PNG (`screenshot-<frame>.png` by default) | `path`, `width`, `height`, `bytes`, `frame`, `step` |
| `stats` | frame statistics of the last second | `seconds`, `frames`, `steps`, `fps`, `steps_per_second`, `frame_ms` (`avg`, `p99`, `max`), `work_ms`, `update_ms`, `render_ms`, `input_age_ms` (`avg`, `max`) |
| `memory.stats` | memory by tag, the arenas, the process | `tags` (name → `live`, `peak`, `blocks`), `arenas` (`persistent`, `frame` → `used`, `peak`, `committed`, `reserved`), `process` (`resident`, `peak_resident`) |
| `thread.stats` | the threads alive (not the main thread) | `count`, `threads` (each: `id`, `name`, `running`, `log` (`queued`, `capacity`, `dropped`), `log_call_us` (`calls`, `last`, `avg`, `max`)) |
| `audio.state` | what plays and how well | `backend`, `device`, `sample_rate`, `channels`, `buffer_frames`, `buffer_ms`, `frames`, `writes`, `underruns`, `longest_gap_ms`, `devices_lost`, `retrying`, `peak`, `tone_hz`, `sounds`, `voices`, `voices_taken`, `voices_dropped`, `commands_dropped`, `clipped`, `volume_db` |
| `audio.sounds` | the sounds alive | `count`, `sounds` (each: `id`, `name`, `frames`, `seconds`, `channels`; loaded from a file: `source_rate`, `source_bits`, `source_float`) |
| `audio.capture [path] [seconds]` | saves the last seconds played (5, at most 10) as a 32-bit float WAV, by default `capture-<frame>.wav` | `path`, `frames`, `seconds`, `peak`, `bytes`, `frame`, `step` |
| `audio.volume <db>` | sets the master volume: 0 as recorded, -80 silent, at most +12 | `volume_db` |
| `audio.tone <hz\|off>` | plays the test tone, a sine (20..20000 Hz), or stops it | `tone_hz` |
| `audio.stall <ms>` | the audio thread sleeps once (at most 1000 ms): an underrun when longer than the buffer | `stall_ms` |
| `renderer.info` | what the renderer runs on | `backend` (`vulkan`, `null`), `gpu` (`name`, `type`), `present_mode`, `vsync` (`on`, `off`), `swapchain` (`width`, `height`, `images`), `validation` (`enabled`, `errors`, `warnings`) |
| `renderer.vsync [on\|off]` | asks for vsync on or off; the swapchain follows at the next frame; no argument: as now | `vsync`, `present_mode` (still the old one right after a change) |

Keys are named as `rb_key_name` spells them, any case, `_` for a space (`space`, `a`, `f1`,
`left_ctrl`, `keypad_1`); buttons `left`, `right`, `middle`, `x1`, `x2`; positions in window
pixels. Injected input waits for the next step, so a paused game sees it at the next `step`.
`screen.capture` shows the game as the player sees it: a PNG an agent can open, rendered at the
moment of the command (`reborn-cmd 7777 "step 30" "screen.capture after.png"`).

The same commands can come from a file, one per line (`#` starts a comment), with the replies on
stdout:

```sh
printf 'pause\nstep 60\nblink.state\nquit\n' > test.txt
./build/debug/bin/blink --script test.txt > replies.jsonl
```

Details and the full list: [docs/features/commands.md](docs/features/commands.md).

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
`tests/CMakeLists.txt`, and rebuild. Each game has its own tests (`blink_tests`, `orbit_tests`), run
by the same `ctest`. Macros and design:
[docs/features/unit-testing.md](docs/features/unit-testing.md).

## Layout

```
engine/include/reborn/   public API   → #include <reborn/...>
engine/src/              implementation
sandbox/                 test application using the engine; its assets/ copied next to it
games/                   our games, one folder each (games/README.md)
tools/                   programs that work with the games (reborn-cmd)
tests/                   unit tests (mirrors engine/src/) and the rb_test framework
cmake/                   CMake modules
docker/, scripts/        development tooling, not needed to build
docs/features/           one page per engine feature
docs/adr/                architecture decision records
```

## Conventions

- `rb_` prefix for functions and types, `RB_` for macros.
- [Conventional Commits](https://www.conventionalcommits.org/) and [SemVer](https://semver.org/).
- Changes are tracked in [CHANGELOG.md](CHANGELOG.md), the roadmap in [TODO.md](TODO.md).

## License

[MIT](LICENSE) © 2026 Vittorio Belardo
