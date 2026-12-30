# 0077 — Files written in the background

- **Status:** Accepted
- **Date:** 2026-12-25
- **Changed by:** [0094](0094-the-outcome-of-a-files-last-write.md) (B1: how a file's last write went
  can be asked, by its path)

## Context
`rb_file_write` returns once the disk has the file (ADR 0046): 7–10 ms most of the time, 60–170 ms in
some runs, for a few bytes. At 60 frames a second a frame has 16.7 ms: the game stands still for up to
ten of them. Blink and Orbit save at game over, while the last effects move; Seedling saves while the
player walks. A faster write would give up what the wait is for, so the wait moves to another thread.

Four things then need an answer: the data may change while it is written, the outcome comes after the
call, the game may close with a write halfway, and two writes of one file must not swap.

## Options
**A. How a game asks for it**
1. A field of `rb_file_write_desc`, `background` — one more field in the call the games have, JSON's
   too; whoever does not ask waits as before (`screen.capture` answers once the file is there). `true`
   then means accepted, not written, and the engine has a thread the game does not see.
2. An object of its own, `rb_file_writer`, from the app as the audio is — its owner is plain, and it can
   grow (state, progress); a second way to write files, to be repeated for JSON, for what nobody asks.
3. A thread of each game's — no code in the engine; the copy, the order and the closing written again
   in every game, where the mistakes are.

**B. How a failure is known**
1. In the log only — the games ignore the result today; a player with a full disk is not told.
2. A count of the writes waiting and failed — simple to read each frame; not which file.
3. A state in a variable of the game's — which file; the variable must outlive the write.
4. A callback — the most flexible; the game's saving is split in two places.

**C. How the thread waits for work**
1. Looking every few milliseconds — nothing new; the processor wakes hundreds of times a second for a
   save every minute.
2. A semaphore — asleep until there is a file; a new service of the system's in `core/os/`.
3. A thread per write — no waiting to build; the order between two needs more, and each write pays
   for a thread.

## Decision
**A1, B1, C2.**

- **The call** resolves the path and copies the bytes: what is wrong at once (a path, a document not
  whole) still returns false. What the disk refuses later is an error in the log, and the old file
  stays.
- **One thread, `files`,** started by the first such write: the files are written one at a time, in the
  order asked for.
- **A read, or a write not in the background, waits** for those queued, whatever their file: nobody
  reads an old file, and two writes never share a temporary one.
- **Eight files at most** wait; one more waits for the oldest. A pause is better than a save lost.
- **No thread, or no memory for the copy:** the call writes the file itself, as without the field.
- **`rb_app_run`** writes what is left before it returns, once the window is closed.
- **`core/os/os_semaphore.h`** is internal. Two of them pass the queue's slots from one thread to the
  other and back, so the slots are plain data and the allocators stay the main thread's.
- **Blink and Orbit** save this way.

## Consequences
- Blink's step that saves takes 0.2–0.6 ms instead of 4–7 (release, Windows, an SSD).
- A crash right after a save may lose it, while before it was on the disk. The file it was to replace
  is whole.
- A game that loads files while it plays may wait for a save under way.
- B2 or B3 can be added without breaking a call. It is due with Seedling, whose player loses hours to a
  full disk, when what its screens need is known.
- The semaphore is there for the job system.
