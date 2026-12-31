# Games

Our own small games, simplest first: each one decides which engine pieces come next.

| Game | Since | In short |
|---|---|---|
| [Blink](blink/README.md) | v0.2.0 | Click the square before it vanishes; bonuses, traps, combos and levels; coins for a shop |
| [Orbit](orbit/README.md) | v0.3.0 | Turn an arc along a shrinking ring to keep a bouncing ball in; stars, power-ups, combos and levels |
| [Seedling](seedling/README.md) | v0.5.0 | Grow a garden and sell at a stall by the road; better tools, more land, sprinklers; no defeat and no end |

The next ones are in the [roadmap](../TODO.md). To start one, in what order and how each step is
tried: [Making a game from nothing](making-a-game.md).

## Build and play

Games are built with the engine (`REBORN_BUILD_GAMES`, on by default), from the repository root:

```sh
cmake --preset debug && cmake --build --preset debug    # only one: add --target blink
./build/debug/bin/blink                                 # Windows: .\build\debug\bin\blink.exe
ctest --preset debug -R "^blink"                        # its tests; without -R, the engine's too
```

`release` instead of `debug` gives a build without validation layers and asserts.

**The player's folder** holds the saves, the settings and, in `logs/<name>.log.jsonl`, the log (on the
console too), those of the 5 runs before beside it:

| System | Folder |
|---|---|
| Windows | `%APPDATA%\reborn\<name>\` |
| Linux | `~/.local/share/reborn/<name>/` |

`--save-dir <folder>` uses another one: agents and tests always pass it, so the player's saves stay
the player's.

**Driving a game** from outside, with `--listen` and `reborn-cmd`:
[commands.md](../docs/features/commands.md). Each game adds its state and a restart from a seed to
the engine's commands; the same seed and the same input play the same game.

## How a game is made

Every game is built in the same layers, each depending only on those before it:

```
input (events → actions) ──► rules (state, fixed step, events out) ──► view (draws, logs)
                                                                   ├──► sound (plays)
                                                                   └──► save (writes)
                     <name>_game.c: the engine callbacks that connect them; main.c: the entry point
```

- **Rules:** actions in, events out; no window, device or file.
- **Input:** the window's events become actions; the buttons each screen shows.
- **View:** draws the state; the step's events start effects and log a line each.
- **Sound**, when the game has any: the events choose the sounds (a pure function), then it plays
  them.
- **Save**, when something outlives a session: the state to a JSON document and back (pure), the
  events say when to write, then it reads and writes the file.
- **Settings**, what the player chose for this PC (volume, full screen): as the save, in a file of
  their own, `settings.json`.

The rules, the input, the choice of the sounds, the save's and the settings' documents are tested in
`<name>/tests/`. The whole game is tested by a recorded session, played again in the Linux container:
states, save and images must be those of its reference
([replay-tests.md](../docs/features/replay-tests.md)).

## Declaring a game

One call in the game's `CMakeLists.txt`, `reborn_add_game` (`cmake/RebornGame.cmake`), makes the
executable, its tests and its package from what is the game's own: its name, a line about it, its
sources. The other files have a fixed place:

| File | What it is |
|---|---|
| `README.md` | How it plays, its commands, its code |
| `icon/<name>.ico`, `assets/icon.png` | The icon, for Windows and for Linux |
| `assets/`, with `CREDITS.md` | What the game reads, and who made it |
| `package/README.txt` | For the player |
| `tests/replay/` | The recorded session; `assets/` and `saves/` in it, the files it plays with instead of the game's |
| `adr/` | Its decisions, `<name>-0001-...` and on ([index](../docs/adr/README.md)) |

What only one game needs is added after the call, on its targets `<name>` and `<name>_tests`: a module
too, with `target_link_libraries`, as Seedling does
([the modules](../docs/features/build-system.md#api)).

## Assets

A game's files go in `<name>/assets/`. The build copies them into `build/<preset>/bin/assets/<name>/`
whenever one changes; the game finds them there wherever it is started from. Images, sounds and fonts
come from the asset manager, `rb_app_get_assets` ([assets.md](../docs/features/assets.md)); the others
(numbers, levels) are read with `.root = RB_FILE_ROOT_ASSETS` ([files.md](../docs/features/files.md),
[json.md](../docs/features/json.md)).

## Packages

Each game becomes one archive a player downloads, extracts anywhere and runs
([packaging.md](../docs/features/packaging.md)): `cpack --preset release` after a release build, the
Linux ones with `scripts/linux-package.ps1` or `.sh`. `package/README.txt` tells the player how to
start and play, the requirements, where the saves are; plain text, 72 columns.

The window takes the program's icon with no code.
