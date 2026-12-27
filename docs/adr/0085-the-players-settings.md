# 0085 — The player's settings: a file of the game's, apart from the progress

- **Status:** Accepted
- **Date:** 2026-12-27

## Context
Volume, vsync and the camera's shake are to be chosen by the player, on a settings page, and to stay.
They are not progress: resetting a game should not bring its volume back, a save copied to another PC
should not carry that monitor's vsync, and one file broken should not take the other with it. The file
is on the players' PCs, so its place and its keys are hard to change later.

## Options
**A. Where the file is**
1. `settings.json` beside `save.json`, under the saves root — nothing new in the engine; `--save-dir`
   already keeps tests and agents away from it; one folder for the player to find. Godot keeps both
   together too.
2. A root of its own, `~/.config/reborn/<game>/` on Linux as XDG asks, the same `%APPDATA%` on Windows
   — right for who copies `~/.config` between PCs; one more public root, code for each system and a
   second folder to keep tests out of. ADR 0046 expected it.

**B. The volume and the shake**
1. Percentages, 0 to 100 — what the player chose; what 50 sounds like stays in the code and can change
   without touching the files.
2. Decibels for the volume — what the mixer takes; with another curve, old files put the slider in the
   wrong place.
3. The shake on or off — simpler; going to a percentage later changes what the key means.

**C. Who keeps them**
1. Each game: a struct, and JSON with a getter's default for a key that is missing — a misspelled field
   does not compile, and a value is in one place. Some forty lines around the file in each game, the
   same as around its save.
2. The engine, keys and values by name (Unity's `PlayerPrefs`, Java's `Preferences`): read into a map,
   changed there, written back — a wrapper over the JSON the games have. A misspelled key gives the
   default in silence, and the value is often copied into a variable too. It is worth it when whoever
   saves cannot touch the game's struct: an engine's tool, a mod.
3. The engine, a struct of its own that it loads and applies — the fewest lines; which settings a game
   has, and their names, would be the engine's choice.

## Decision
**A1, B1, C1.**

```json
{ "version": 1, "volume": 80, "vsync": true, "shake": 100 }
```

- **`<game>_settings.c`** in Blink and Orbit, made as their save layer: to JSON and back without a disk,
  then the file. The glue applies them at the start.
- **Without the file** a game is as it was: volume 100 (0 dB), vsync on, shake 100. A key missing or of
  another type is its default, by itself; above 100 is 100.
- **The volume's curve** is the percentage squared, as a gain: 50 is -12 dB, about half as loud.
- **The shake** scales how far the camera moves. Blink's clicks follow the camera as drawn; Orbit's mouse
  aims through the still one, as before.
- **Changed** on a page of each game, at once; written, in the background, when the page is left or the
  game closed on it: a slider dragged would write tens of times. No APPLY nor CANCEL for three values.
- **The page opens from the pause too:** that the volume is too loud is found while playing.
- **`blink.state` and `orbit.state`** have them, under `settings`.

## Consequences
- In the file a new setting is a field, a line that reads and one that writes. In the game it is also a
  row on the page and a line in the comparison that notices a change: without it, it may never be written.
- Saves copied between PCs, or by a store's cloud, can leave `settings.json` out by its name.
- Moving to A2 later means looking for the file in the old place too.
- The file is the same with C1 and C2: the engine can get the map later and the players' files stay
  good. The first reason would be a tool of the engine's with something to remember in every game, as
  the debug UI's windows.
- What is written twice, the lines around a file, serves the saves as well: it is weighed with
  Seedling's save.
