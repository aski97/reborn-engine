# 0094 — How a file's last write went, asked by its name

- **Status:** Accepted
- **Date:** 2026-12-30

## Context
What the disk refuses to a file written in the background is only in the log
([ADR 0077](0077-files-written-in-the-background.md)): the game was told that the write was accepted,
and its call is long over. Seedling's player loses hours to a full disk without knowing. The game is
to tell it, and to stop telling it once a save succeeds.

## Options
1. A function, asked by the file's path: waiting, written or failed — nothing for the game to keep,
   and any part of it can ask; the engine remembers the files that failed.
2. A variable of the game's in `rb_file_write_desc`, filled by the engine — nothing to remember; the
   variable must outlive the write, and one on the stack is a bug that shows rarely.
3. An event — it comes by itself; the game's saving is split in two places, and events are the app's,
   above the files.

## Decision
**1.** In `<reborn/core/file.h>`:

```c
rb_file_write_state rb_file_get_write_state(rb_string path, rb_file_root root);
```
- **`RB_FILE_WRITE_DONE`, `WAITING`, `FAILED`:** DONE is zero, and also what a file never written in
  this run gives. A game looks for FAILED.
- **It never waits** for the disk: a game asks at each frame.
- **Every write counts**, in the background or not. Of a file written again after a failure, only the
  last write is told.
- **Why** it failed stays in the log: the systems do not agree on the reasons, and a game says the
  same to the player.
- **The failures of 16 files** are remembered, by the hash of their path: past them the oldest is
  forgotten.

## Consequences
- A failure is told until the same file is written again. While a new try is WAITING, a game that
  shows the failure remembers it was showing it.
- Two paths for one file (`a.json`, `x/../a.json`) are two files here: a game asks as it wrote.
- Blink and Orbit do not ask: they save a best score, and their next game over tries again.
