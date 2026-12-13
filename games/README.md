# Games

Our own small games, simplest first: each one decides which engine pieces come next (ADR 0014).
Each folder has a `README.md` with how the game plays, how to build and run it, and the commands
it adds to the engine's (`--listen` / `reborn-cmd`, see the [main README](../README.md#commands)).

| Game | Folder | Since | Status | In short |
|---|---|---|---|---|
| Blink | [blink/](blink/README.md) | v0.2.0 | Playable | Click the square before it vanishes; bonuses, traps, combos and levels; coins for a shop |
| Orbit | [orbit/](orbit/README.md) | v0.3.0 | Playable | Turn an arc along a shrinking ring to keep a bouncing ball in; stars, power-ups, combos and levels |

Planned, in order (see `TODO.md`): Seedling, Hollow, Swarm, Gallery, Archipelago.

## Building all of them

Games are built with the engine (`REBORN_BUILD_GAMES`, on by default), from the repository root:

```sh
cmake --preset debug && cmake --build --preset debug
ctest --preset debug        # the engine's tests and every game's
```

Executables land in `build/<preset>/bin/`. Each writes its log to `logs/<game>.log.jsonl` in the
player's folder, beside the saves (`%APPDATA%\reborn\<game>\`, `~/.local/share/reborn/<game>/`, or
`--save-dir`): the full path is in its first lines, on the console too.

## Assets

A game's files (sounds, images, levels) go in `games/<name>/assets/`. One line in its
`CMakeLists.txt`, `reborn_add_assets(<name> assets)`, copies them into
`build/<preset>/bin/assets/<name>/` at every build that changes one; the game reads them from
there with `rb_file_read(path, &(rb_file_read_desc){.root = RB_FILE_ROOT_ASSETS}, ...)`, wherever
it is started from ([files.md](../docs/features/files.md), ADR 0032).

## Packages

Each game becomes one archive a player downloads, extracts anywhere and runs (ADR 0050,
[packaging.md](../docs/features/packaging.md)): `cpack --preset release` after a release build
writes `build/release/packages/<name>-<version>-windows-x64.zip` (`.tar.gz` on Linux, built on
Ubuntu 22.04 by `scripts/linux-package.ps1` or `.sh`). One call in the game's `CMakeLists.txt`,
after its assets, says what goes in besides the executable and the assets:
`reborn_add_game_package`, as in Blink's.
`package/README.txt` is for the player: how to start and play, the requirements, where the saves
are; plain text, 72 columns.

The icon is in `icon/`: `<name>.ico` for the Windows executable (`reborn_add_windows_resources`),
`<name>.png` for Linux, where `package/<name>.desktop` describes the game to the applications menu
and the archive's `add-to-menu.sh` puts it there. It is the picture the view draws for the window:
`reborn_add_icon_test` and a test keep them equal.

## Structure of a game

Every game is built in the same layers (ADR 0014), each depending only on those before it:

```
input (events → actions) ──► rules (state, fixed step, events out) ──► view (draws, reports)
                                                                   ├──► sound (plays, ADR 0036)
                                                                   └──► save (writes, ADR 0048)
                     <game>_game.c: the engine callbacks that connect them; main.c: the entry point
```

A game with sounds has a sound layer: the step's events choose the sounds (a pure function), then
it plays them. A game that keeps something between runs has a save layer, built the same way: what
outlives a session becomes a JSON document and back (pure), the step's events say when to write,
then it reads and writes the file in the player's saves folder (ADR 0046, 0048). The rules, the
input, those choices and documents have no window, device or file: their tests in `<game>/tests/`
run in `ctest`, on Linux in Docker too. Agents that play a game add `--save-dir <scratch folder>`:
the player's saves stay untouched.
