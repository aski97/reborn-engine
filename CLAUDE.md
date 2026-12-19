# Reborn Engine — notes for LLM agents

C17 + Vulkan game engine for Windows and Linux, built step by step as a learning project:
every architectural choice is approved by the owner.

## Workflow
- Before introducing a new architectural choice, present the alternatives with pros/cons
  and let the owner decide. Record the decision in `docs/adr/`: one ADR per topic, *Proposed*
  (editable) until implemented, then *Accepted* (immutable decision; editorial fixes allowed).
  When a change touches a part of an accepted ADR, the same commit adds it to that ADR's header,
  under *Changed by*, and leaves its text alone, old names and paths too: `docs/adr/README.md`.
- Docs and code never cite roadmap sections by number: name the work ("the game loop").
- Build supporting pieces (data structures, threading, interfaces, abstractions) only when the
  feature being implemented needs them, as part of that feature: built ahead of a concrete use,
  they fit guesses instead of our needs. Until then they stay in the `TODO.md` backlog, with the
  feature or condition that will call for them.
- When a feature does need an interface or a data path, recommend the general shape that later
  additions extend without breaking anything (a struct whose new fields default to zero, one
  function instead of a variant per case) over the smallest one for today's case: changing it later
  touches every caller. The features that shape could carry still wait for a user.
- From v0.2.0 the roadmap is a ladder of our own games under `games/`: engine tasks come from what
  the current game needs.
- The sandbox is the engine's showcase, not a game: every engine feature adds a visible
  demonstration there, even when a game brought it (fonts: the whole atlas and a sample line, not a
  game HUD), and to its replay session (`sandbox/tests/replay/`).
- When proposing a feature, say where it goes (README's *Scope*): the engine, a game, or out of
  scope.
- What goes into the engine: what is always true. It works in one right way, whatever the game: two
  games may give it different values, neither would want it to work differently (how a button is
  pressed). Where there are several good ways (how it looks), the choice is the game's, however many
  games make the same one: code repeated in two games is not a reason to move it.
- A workaround in a game is the sign of a missing engine feature: find which one, and propose that,
  in the subsystem that can do it well for everyone; never move the workaround. Orbit's rounded
  button, two discs and a quad, is right only while opaque: what is missing is rounded rectangles.
- Every proposal of a public function, type or behavior says why there is no other right way, or
  which workaround shows that it is missing. In doubt it stays in the game.
- An engine feature that replaces code a game already has includes that game's migration, as a
  sub-task in the same version: the game behaves as before, its tests stay green. Whether an
  existing game should also adopt a new feature (sounds in Blink once audio exists) is proposed to
  the owner case by case.
- Every game is built in layers: rules (pure, actions in, events out), input, view, sound (when it
  has any: events choose the sounds, then it plays them), save (when it has any: the state to a
  document and back, events say when to write, then it reads and writes the file), glue, `main.c`;
  rules, input, the sounds' choice and the save's document tested in `games/<name>/tests/`, the
  whole game by a recorded session in `tests/replay/` (`docs/features/replay-tests.md`). Its
  `CMakeLists.txt` is one call, `reborn_add_game` (`games/README.md`). Each game has a `README.md`
  (how it plays, how to build and run it, its commands), listed in `games/README.md`. The engine's
  commands are listed in the main `README.md`: keep both lists in step with the code.
- No external libraries without explicit approval.
- Keep `CHANGELOG.md` (`[Unreleased]`) and `TODO.md` up to date. `[Unreleased]` is the difference
  from the last release (*Added*, *Changed*, *Fixed*, *Removed*): a change to something added
  since then edits its existing entry instead of adding a new one. Within a section, entries on
  the same subject sit together, each opening with its label (`Renderer:`, `Files:`, `Orbit:`):
  the engine's subsystems first, from the lowest layer up (`Project`, `Build`, `Tests`, `Core`,
  `Containers`, `Log`, `Platform`, `Clock`, `Memory`, `Threads`, `Files`, `JSON`, `App`, `Math`, `Color`,
  `Renderer`, `Image`, `Camera`, `Text`, `UI`, `Audio`, `Random`, `Commands`, `Tools`, `Docs`), then the
  games, then `Sandbox:` last.
- `TODO.md` holds concepts, not details (those go in the ADRs, the feature pages and the changelog).
  A task with parts lists them as sub-tasks, each checked when done; one that waits says for what
  ("when...", "with...").
- Every major feature has a page in `docs/features/` (from `_template.md`). Create it with the
  feature, update it (including the *History* table) when the feature changes, and update the index.
- Everything in the repository is in English. Docs are concise.

## Build
```sh
cmake --preset debug && cmake --build --preset debug
./build/debug/bin/sandbox
./build/debug/bin/blink   # the games: games/README.md
ctest --preset debug      # unit tests, the games' too; JUnit in build/debug/junit.xml
```
Driving a running game (`docs/features/commands.md`): start it with `--listen <port>` (or
`--script <file>`), then `./build/debug/bin/reborn-cmd <port> help "blink.state" "step 10"`:
one JSON reply per line, exit code 0 when all succeeded. `screen.capture <file>.png` saves what the
window shows, to open and look at. Play a game with the `input.*` commands; a command that is
missing gets added. Always add `--save-dir <scratch folder>`: the player's saves stay untouched,
and the log is there too (`logs/<name>.log.jsonl`).
New engine code gets tests in `tests/` (same path as in `engine/src/`), see `docs/features/unit-testing.md`.
`sh tests/source/check_source_rules.sh .` checks rules the compiler does not see (a test on Linux).
Run only the tests of what changed (`ctest --preset debug -R "^blink"`). The full suite and the
Docker check run once at the end, and only when the engine changed: a change confined to a game
runs that game's tests alone, and its replay: in the Linux container (`linux-build.ps1 release`). A
change on purpose to what a game does or shows needs new references: look at the images in
`build/linux-replay/<game>/`, then copy its files over `games/<game>/tests/replay/` (the sandbox's:
`sandbox/tests/replay/`).
`build/<preset>/compile_commands.json` lists the exact flags for every file.
Linux check from Windows (Docker): `./scripts/linux-build.ps1 debug release debug-asan`
(tests only, the windows on a display in memory; the sandbox runs on a Linux desktop). Changes that
touch windows, events or input are also checked on a Linux desktop, not only with `ctest`.
Packages for players (`docs/features/packaging.md`): `cpack --preset release` after a release
build; the Linux ones with `./scripts/linux-package.ps1` (built on Ubuntu 22.04). The CI builds
them too, and drafts a release when a tag `v*` is pushed (*Releasing*, same page).

## Code conventions
- C17, no extensions. Use `<reborn/core/defines.h>` types (`u32`, `f32`, `usize`...) when size
  matters.
- Prefixes: functions and types `rb_`, macros `RB_`; `static` functions a short one without `rb_`
  (`log_write`); a game its own name (`blink_`).
- Names (`docs/adr/0057-names.md`, with the verbs):
  - Functions: `rb_<type>_<verb>_<detail>`, the type being the one acted on (`rb_sound_play`).
    `get_` to read an object's state, never to compute or convert; `is_`, `was_`, `has_` for yes/no.
  - Verbs: `startup`/`shutdown` a system, `create`/`destroy` what the engine owns, `init`/`deinit` a
    struct of the caller's, `make` a plain value. The others are in the ADR.
  - Constants outside functions in upper case; globals that change `g_`, a thread's own `t_`.
  - Enum values begin with their type's name: `RB_UI_STATE_HELD` of `rb_ui_state`.
  - The system's services `rb_os_`; what is of one system or backend `rb_win32_`, `rb_xlib_`,
    `rb_vk_`.
  - `2d` and `3d` only where the same name would mean two things (`rb_camera2d`).
  - Types: `_config` starts a system, `_desc` describes an object or an operation.
- Public functions live in `engine/include/reborn/` and are marked `RB_API`.
- Layout (`docs/adr/0058-source-layout.md`): one folder per subsystem, the same in
  `include/reborn/`, `src/` and `tests/`; subfolders only where the code is.
  - Layers, each using only those below: `app`; `ui`; `text`, `command`; `renderer`, `audio`;
    `platform` (windows and input); `image`; `core`, the base everyone uses and which uses no one.
  - The system's services (console, memory, files, libraries, threads, sockets, clock) in
    `core/os/`, their headers `os_<subject>.h`, the code in `win32/` and `linux/`.
  - A *backend* is one implementation behind a public API, in its subsystem's folder
    (`audio/wasapi/`); a *module* is an optional library in `modules/`.
  - Header guards follow the path: `RB_RENDERER_CAMERA2D_H`.
- System calls only in `core/os/<os>/`, in `platform/<os>/` and in a subsystem's backend; their
  files carry the prefix (`win32_file.c`, `wasapi_audio.c`).
- Includes: `<reborn/core/log.h>` and system headers with `<>`, internal headers with `""` relative
  to `engine/src/` (`"core/containers/ring.h"`).
- File-local functions are `static`.
- Diagnostics go through `<reborn/core/log.h>` (`RB_LOG_*`), never `printf`, see
  `docs/features/logging.md`.
- Files go through `<reborn/core/file.h>` (UTF-8 paths, a game's assets in `games/<name>/assets/`),
  never `fopen` outside `core/os/`, see `docs/features/files.md`.
- Threads (`docs/features/threads.md`): engine code belongs to the main thread unless its doc
  comment says otherwise; shared data through `<stdatomic.h>`, other threads reach a main-thread
  system by messages (the log's queues), never by locks taken on the audio thread.
- `RB_ASSERT` only for bugs in the calling code: required pointers at public entry points, and
  invariants whose violation would silently corrupt state. Failures caused by input or the
  environment (missing file, no X server, bad title) are logged and returned, never asserted.
  Conditions must have no side effects (not evaluated in release).
- Comments (`docs/adr/0056-comments.md`, with an example).
  - Every C file and shader opens with the two SPDX lines (copyright, license), then its
    description. No `@author`, `@date` or the like.
  - Public functions and types: `/** */`, what it does first, then `@param` and `@return` only for
    what the signature does not say (NULL allowed, units, limits, ownership, what a failure leaves).
    Internal ones: a plain comment, when the name is not enough.
  - Inside the code they explain *why* (constraints, trade-offs, pitfalls), not what it does.
  - Code never cites an ADR: the comment gives the reason in words, the feature's page lists the
    ADRs. No TODOs either: they go in `TODO.md`.
- Decorative dividers to separate sections are welcome:
  ```c
  /* ============================================================================
   * Section name
   * ========================================================================== */
  ```
  In CMake: `# ---...---` lines around the section name.
- Formatting: `.clang-format` (never run it on `*.in` templates: it breaks `@VAR@` placeholders).
- Commits: Conventional Commits.
