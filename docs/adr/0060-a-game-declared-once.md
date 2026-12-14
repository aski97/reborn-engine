# 0060 — A game declared once in CMake

- **Status:** Accepted
- **Date:** 2026-12-14

## Context
A game is more than its sources: compiler options, no console window, icon and version, assets, a
package, the icon's test, the replay. Blink and Orbit each made the same eight calls in their
`CMakeLists.txt`, and Seedling would copy them a third time. A call that every game should gain
must be added to each file, and one forgotten gives no error: without `reborn_hide_console`, the
player sees a console behind the game.

The name people read was also in three places that nothing compared: CMake (Windows' version block),
the `.desktop` file (Linux's applications menu) and the window's title in the code.

Each game stays a story of its own: what they share must not stop one from being different.

## Options
**A. The declaration**
1. One function, the files that every game has in fixed places — a game says only what is its own;
   the places have to be known (`games/README.md`).
2. One function, every path written — nothing to know, but the same paths in each game.
3. Variables set by the game, then a common file included — the closest to a parent and its
   children; a mistyped variable is one more that nobody reads, with no error.
4. Each game makes its own calls, as today.

**B. The name in the code**
1. A macro defined by CMake — one line; the C source does not show where it comes from.
2. A generated header, as `<reborn/version.h>` — easier to find and fit for more data; a file for
   one string today.
3. Written in each place, a test compares them — explicit, the repetition stays.

**C. The entry in Linux's menu**
1. Written from the name and the comment given to CMake — the two `.desktop` files differed in
   nothing else.
2. A `.desktop` file per game, without its name — room for translations and other keys; one more
   file per game, incomplete by itself.

## Decision
**A1, B1, C1.** C1 replaces the game's `.desktop` file of [ADR 0050](0050-game-packages.md) (F1);
the script in the archive stays.

- **`reborn_add_game(<target> NAME COMMENT LAYERS SOURCES TESTS)`** in `cmake/RebornGame.cmake`,
  called by `games/<target>/CMakeLists.txt`. `LAYERS` are the sources the tests share, `SOURCES`
  the game's alone.
- **Wrong calls stop CMake:** an unknown parameter, a missing one, a missing icon, README or
  credits.
- **`<target>` and `<target>_tests` are ordinary targets:** after the call a game adds what no
  other needs. A difference that several games need becomes an optional parameter. The functions it
  calls stay usable alone: the sandbox, with no package and no layers, does so.
- **`RB_GAME_NAME`** is the name in the game's C code.
- **The menu's categories** are the same for every game, `Game;ArcadeGame;`, until one is of another
  kind.

Checked on both systems: the packages of Blink and Orbit hold the same files as before, the same
bytes but for the executables' link identity and the line numbers of a few log calls.

## Consequences
- A new game is one call and its files. Its icon, README and credits are asked for from its first
  build.
- What every game gains is written once.
- Renaming a game changes one word, plus the texts written for people (READMEs, logo).
