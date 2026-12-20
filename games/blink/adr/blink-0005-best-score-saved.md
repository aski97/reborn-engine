# blink-0005 — Blink: the best score saved, a save layer for the games

- **Status:** Accepted
- **Date:** 2026-12-07
- **Formerly:** 0048

## Context
Blink's best score lives in its rules and goes with the process: every launch starts from 0.
The engine now has a saves folder written durably (ADR 0046) and JSON (ADR 0047). What a game
keeps between runs will grow (coins next), so the shape chosen here is the one every game's save
follows: what goes in the file, which layer turns the state into it, when it is written, how it
is tested without a disk.

## Options
**A. Where the save code lives**
1. A layer of its own (`blink_save.c`): the progress to a JSON document and back, text in and
   text out, tested like the rules; the glue reads the file at launch and writes it when the
   events ask. One more layer in every game that saves.
2. In the glue — fewer files; the conversion goes untested.

**B. How the best score reaches the rules**
1. `blink_start` takes what outlives a session (`blink_progress`, NULL for a first run): the rules
   keep the best of every run; `GAME_OVER` says when it was beaten.
2. The rules keep the session's best, the glue the all-time one — two bests to keep in step.

**C. Games begun from a later level** (`blink.restart <seed> <level>`, to try a late kind)
1. Do not count for the best score: a practice mode, not the same measure.
2. Count like the others.

**D. When the file is written**
1. At game over, only when the best is beaten: the screen stands still for a second anyway, a
   write's 10–100 ms go unseen, and a crash after it loses nothing.
2. At quit — a crash loses the record.

**E. The file**
1. One `save.json` for everything Blink keeps (`{"version": 1, "best": 87}`): coins become more
   keys, which older files read as their default.
2. A file per thing — more writes, no shared version.

**F. JSON files in the engine**
1. `rb_json_read_file` and `rb_json_write_file`: the read, the parse, the frees and the checks
   once, for every game and the sandbox.
2. Each caller writes those lines itself.

**G. What the player sees**
1. NEW BEST at game over when beaten; BEST under the title's buttons once there is one.
2. Only the save: the screens unchanged.

## Decision
**A1, B1, C1, D1, E1, F1, G1.**
- **Engine:** `rb_json_read_file(path, &file_desc, &json_desc, &doc)` reads and parses a file:
  true with `doc` NULL for an optional file that is missing (as `rb_file_read`), false (logged)
  when it cannot be read or is not JSON; the document is named by its path in the log unless the
  JSON descriptor names it. `rb_json_write_file(writer, path, &file_desc)` writes a whole
  writer's text with `rb_file_write`; false (logged) when the document is not whole or the write
  fails. The sandbox's saves hall uses both.
- **Rules:** `blink_progress` holds what outlives a session (today `best`; its new fields default
  to zero). `blink_start(state, tuning, seed, progress)` copies it, NULL meaning none. At game
  over a score above the best, in a game begun at level 1, becomes the best: `GAME_OVER` carries
  `new_best`, and the state's `new_best` stays set until the next game.
- **Save layer:** `blink_save.c`: `blink_save_write` (the progress into a JSON writer, a
  `"version": 1` first), `blink_save_read` (a document's root into a progress, every key missing
  or of another type at its default), `blink_save_wanted` (the step's events ask for a write):
  pure, tested without a file. Then, as the sound layer plays, it reads and writes the file:
  `blink_save_load` (`save.json` from the saves root, at launch) and `blink_save_store` (pretty),
  which the glue calls when the events ask. A file that cannot be read is logged and the game
  starts from nothing, saving over it at the next record.
- **Commands:** `blink.state` replies `new_best`; `blink.restart` keeps the progress. Agents run
  with `--save-dir`.
- **View:** NEW BEST in yellow under the game over's score; BEST N under the title's buttons.

## Consequences
- The next things Blink keeps (coins, unlocked kinds) are a field in `blink_progress`, a key in
  `blink_save_write` and a getter in `blink_save_read`; `version` waits for a change of meaning.
- CLAUDE.md's layers gain *save* (when a game has any), tested like the sound layer's choice.
- A save broken by hand is replaced at the next record, its content lost: acceptable for a score.
