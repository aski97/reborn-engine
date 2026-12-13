# 0055 — Replay tests: a recorded session of each game, compared with its reference

- **Status:** Accepted
- **Date:** 2026-12-13

## Context
The unit tests check the pieces one by one; the refactoring of v0.4.0 moves those pieces and
changes how they are joined. Something has to answer for the whole game: does it still play and
look exactly as before?

Doom answered it in 1993: its demo files hold the input of each step, and the game, deterministic,
plays them again. Ports of its engine still run the old demos: a player who walks into a wall
means the rules changed. We have what that needs: a seeded generator (ADR 0019), a fixed step
(ADR 0011), commands that pause, step, inject input and reply with the state (ADR 0022, 0023),
captures (ADR 0024).

Measured by playing sessions of each game again:

| Compared | State | Captures |
|---|---|---|
| Two runs on one system | the same bits | the same bytes |
| `debug`, `release` (Windows, Linux), `debug-asan` (Linux) | the same bits | the same bytes |
| Windows and Linux | off from the 4th digit | different (GPU, window size) |

The last line is the math libraries' rounding (`sin`, `pow`), which grows step after step. A replay
of the final sessions (566 commands for Blink, 1775 for Orbit) takes 2 to 11 seconds.

## Options
**A. Where the session comes from**
1. Recorded once by playing through the commands, plus a walk through the menus — real games, every
   bonus met; a change to the rules on purpose may spoil it, and it is recorded again.
2. Written by hand — readable, covers little.
3. A player program that decides at each step — it would adapt to a regression and hide it.

**B. What it is compared with**
1. Reference files in the repository: replies, captures, the save (about 1.1 MB for both games) —
   a change on purpose updates them, and its commit shows what changed.
2. The previous version, built and run beside the new one — no files; twice the build, and nothing
   says that a change is wanted.
3. Hashes — tiny; they say *different*, never *what*.

**C. Where it runs**
1. The Linux container only, locally and in the CI — one window size, math library and driver.
2. Windows too — a second reference, for a CI that has no Vulkan there (ADR 0054).

**D. How equal**
1. The state exactly; the captures within a difference nobody sees — a new software driver may round
   a color differently.
2. All of it exactly — alarms for nothing at each update of the driver.

**E. Who compares**
1. A small C program run by CTest, on our JSON and PNG readers — it names the field or the pixels.
2. `diff` and `cmp` in a script — hardly any code, unreadable on 200 KB of JSON.

## Decision
**A1, B1, C1, D1, E1.**
- **Files:** `games/<name>/tests/replay/`: `session.txt` (the command script) and what it gives,
  `replies.jsonl`, `save.json` and the captures.
- **The test** `<name>_replay.session`, added by `reborn_add_replay_test(<name>)`, runs
  `cmake/RebornReplay.cmake`: the game plays the session with an empty player's folder and lavapipe
  as its only Vulkan driver, then `reborn_replay_check` compares. The set of files must be the same
  too. A crash, or a session that does not end within 50 s, shows the log's last lines.
- **Only with `REBORN_REPLAY_TESTS`**, off by default: `linux-build` turns it on in the container,
  where the references were made.
- **Compared:** every field of every reply and of the save, numbers exactly; each color channel of
  each pixel within 2 of 255. Not the size in bytes `screen.capture` replies with: near pixels
  compress differently. At most 20 differences are spelled out, as one early change alters all that
  follows.
- **The results** are copied to `build/linux-replay/<name>/`, passed or not: to look at beside the
  reference, or to copy over it when the change is wanted. The CI keeps them when a run fails.
- **The sessions** go through every page of the menus, a pause, levels, every kind of target and
  power-up, a game over, the best score, the shop (Blink), a practice game and the keys (Orbit).
- **Checked** on a copy with mistakes put in: a square's side from 1.50 to 1.51, a color, a key of
  the save, a crash and a session without its `quit` fail with a message that says so; a color
  moved by less than 1/255 passes.

## Consequences
- Each refactoring step is checked against whole games, under ASan too.
- A change on purpose to what a game does or shows comes with new references in the same commit:
  its images show what the change looks like. About 1 MB more in the history when all change.
- Changed rules may leave a session covering little (a click that misses ends the game early): it
  still says *different*, and is then recorded again ([how](../features/replay-tests.md)).
- The CI's processor may not be the local one, and the math library and lavapipe pick their
  instructions from it. Without FMA and AVX2 both games still gave the same states; the captures'
  tolerance is there for the driver.
- A new version of the container's math library can move the state: the references are then made
  again from unchanged code.
- Not covered: the sounds and the pace of real time (the sounds' choice and the game loop have
  tests of their own), loading a save from an earlier run, Windows' side of the platform layer.
