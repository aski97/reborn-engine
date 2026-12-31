# Reborn Engine — notes for LLM agents

C17 + Vulkan game engine for Windows and Linux, built step by step as a learning project. The
roadmap is a ladder of our own games: engine tasks come from what the current game needs.

Where things are: the whole in `docs/architecture.md`, features and how to use them in
`docs/features/`, decisions by subject in `docs/adr/README.md`, names, layout and comments in
`docs/conventions.md`, how a game is made in `games/README.md`, and in what order, when one starts, in
`games/making-a-game.md`. What each document is for: `docs/README.md`.

## Decisions
What is hard to change later (public interfaces, data in files, dependencies, how subsystems are
split) is agreed before the code, with its alternatives, and recorded in an ADR:
`docs/adr/README.md`. No external library without approval.

## Where a feature goes
Every proposal says it: the engine, a module or the game.
- **The engine holds what has one right way to work** (how a button is pressed): two games may give
  it different values, neither would want it to work differently. Where there are several good ways
  (how it looks), the game chooses, even when two games choose the same. In doubt it stays in the
  game.
- **A module** (`modules/<name>/`) holds what an ordinary game can do without and no part of the
  engine needs. It uses the engine, never the reverse.
- **A workaround in a game is the sign of a missing engine feature:** propose the feature, in the
  subsystem that can do it well for everyone; never move the workaround.
- **A new public function, type or behavior** is proposed with its reason: why there is no other right
  way, or which workaround shows that it is missing.

## What a feature includes
- **Only what it needs now.** Abstractions, containers and threading come with their first user;
  until then they wait in `TODO.md`. What does come gets an interface that can grow without breaking
  its callers: a struct whose new fields default to zero, one function instead of a variant per case.
  What else that interface could carry still waits for its user.
- **Tests**, at the same path under `tests/` as the code in `engine/src/`; a module's or a game's in
  its own `tests/`.
- **A demonstration in the sandbox**, the engine's showcase, when there is something to see or hear:
  one that makes the feature plain, even when a game brought it (fonts: the whole atlas, not a game's
  HUD), also in its replay session (`sandbox/tests/replay/`).
- **The games that had their own code for it** migrate in the same version and behave as before.
  Whether another game should adopt it is proposed case by case.
- **A command**, when one is missing to drive or inspect a game.

## Writing code
`.claude/rules/c-code.md` loads with the first C file opened. What a proposal needs already:
- Functions `rb_<type>_<verb>_<detail>`, the type being the one acted on (`rb_sound_play`); macros
  `RB_`; a game its own name (`blink_`).
- Layers, each using only those below: `app`; `ui`, `asset`; `text`, `command`; `renderer`, `audio`;
  `platform`; `image`; `core`.

## Building and checking
```sh
cmake --preset debug && cmake --build --preset debug     # also release, debug-asan
ctest --preset debug -R "^blink"                         # only the tests of what changed
./scripts/linux-build.ps1 release debug-asan             # Linux in Docker: build, tests, replays
```
- **A game or the sandbox changed:** its tests (the sandbox has none), and its replay in the Linux
  container (`release` is enough).
- **The engine changed:** once at the end, the full suite and the container's `release` and
  `debug-asan`. The CI runs every preset on both systems at each push.
- **Calls to Vulkan or to the system changed:** also the Linux packages, `./scripts/linux-package.ps1`:
  they are built on the oldest system supported, whose headers are older.
- **`platform/linux/`, focus, minimizing or closing a window changed:** also a check on a Linux
  desktop: the container has no window manager.
- **What a game does or shows changed on purpose:** new references for its replay, after looking at
  the images (`docs/features/replay-tests.md`).
- The exact flags of every file: `build/<preset>/compile_commands.json`. Packages for players and
  releases: `docs/features/packaging.md`.

**Driving a running game** (`docs/features/commands.md`, with every engine command):
```sh
./build/debug/bin/blink --listen 7777 --save-dir <scratch folder>     # or --script <file>
./build/debug/bin/reborn-cmd 7777 help "blink.state" "step 10" "screen.capture now.png"
```
One JSON reply per line, exit code 0 when all succeeded. Play with the `input.*` commands; open the
capture to see the game. Always pass `--save-dir`: the player's saves stay untouched, and the log is
there too (`logs/<name>.log.jsonl`).

## Finishing
The same change updates only:
- `CHANGELOG.md`, under `[Unreleased]`: the difference from the last release. A change to something
  added since then edits its entry. Labels and order: `docs/conventions.md`.
- `TODO.md`: the task checked, its parts as sub-tasks. It holds concepts, not details; a task that
  waits says for what ("when...", "with...").

The architecture, feature pages, READMEs and lists of commands are brought up to date at each
release, not with the change: until then the public headers and `[Unreleased]` say what is new.

Everything in the repository is in English, and concise. READMEs and this file cite no ADR. Commits
follow Conventional Commits.
