# 0076 — The log, for who reads it afterwards: frame and step, earlier files kept

- **Status:** Accepted
- **Date:** 2026-12-25

## Context
Two things are missing for who opens a log once the game has ended:
- **When, in the game.** A line has the time, `screen.capture` and `status` answer with the frame and
  the step: an image and the lines of its moment are matched by eye.
- **The run that matters.** The file is emptied at each start: a player who opens the game again after
  a crash loses the log of the crash. Two copies of a game write over each other: the second empties
  the file the first is writing, and leaves a hole of zeros in it.

## Options
**A. What a line says of the game's time**
1. The frame — shorter; but `step 600` runs its steps in one frame, and the frame of an event changes
   at every run.
2. The frame and the step — the frame matches a capture, the step is the same at every run with the
   same seed and input; about 25 bytes more on a line of 190.

**B. Earlier files**
1. Numbered: `blink.log.jsonl` is the last run's, `blink.log.1.jsonl` the one before — the last has
   always the same name, and the names are few and known; a file changes number at each start.
2. The date in the name — a name never changes; the last one must be looked for, and removing the old
   ones needs the listing of a folder, which the engine does not have.
3. One file, added to — nothing to move; it grows without end, and two copies mix their lines.

**C. Whether release builds write less in a line**
1. The same fields everywhere — who reads can count on them; a player's log cannot be made again with
   more in it.
2. Fewer in release, or an option — a few bytes less; two formats to read.

## Decision
**A2, B1, C1.** The level says how many lines there are, never what a line holds.

- **In the file only:** `"frame"` and `"step"`, after the times, on every line; 0 before the loop. The
  console stays short, for people. `rb_log_record` has both, for the other outputs.
- **The step** is, during an update and the events delivered to it, the one being run: the number that
  `input.click` answers with. Outside, the steps run so far, as in the commands' replies.
- **On other threads** a record takes the frame of when it was written, not of when it is delivered.
- **`rb_log_config.previous_files`:** how many earlier files are kept. 0 empties the file, as before;
  `rb_app_config_make` gives 5. It counts files, not runs: a limit to a file's size, when it comes,
  moves them the same way.
- **Two copies at once:** the second moves the first's file, which goes on being written under its new
  name. Linux allows it; on Windows whoever opened the file must have allowed it, so the engine now
  opens every file with `FILE_SHARE_DELETE`.
- **A move never overwrites:** it fails if the name is taken, as it may be when two copies start at the
  same instant. `rb_os_file_move` is apart from the saves' `rb_os_file_replace`, which overwrites and
  forces the disk: 8 to 13 ms at each start on Linux, for nothing a log needs.
- **When a file cannot be moved** (another program holds it, the name was taken) the run is added to the
  current file, with a warning. Only the oldest file is ever removed.

## Consequences
- The log of a crash is `<name>.log.1.jsonl` after the game is opened again, and lasts five starts.
- A log takes up to six times the space: 2 MB for the sandbox, which logs the most; far less for the
  games. A file still has no limit of its own (backlog).
- The oldest file is removed even if the copy that writes it is still running, after six more starts:
  that copy's lines are lost.
- On a Linux file system that cannot rename without overwriting (NFS), a move takes two steps: two
  copies that start at the same instant can still lose a file there.
