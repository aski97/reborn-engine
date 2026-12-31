# Replay tests

| | |
|---|---|
| **Status** | Stable |
| **Since** | v0.4.0 (2026-12-13) |
| **Code** | `tests/replay/`, `cmake/RebornReplay.cmake`, `cmake/RebornTesting.cmake` (`reborn_add_replay_test`), `docker/build-and-test.sh`, `games/*/tests/replay/`, `sandbox/tests/replay/` |
| **ADRs** | [0055](../adr/0055-replay-tests.md) |

## Summary
Each game, and the sandbox, plays a recorded session again and must give the same states, the same
save and the same images as its reference: so we know that a change to the engine or to a game
changed nothing a player would notice.

## Use

```powershell
./scripts/linux-build.ps1 release    # the results land in build/linux-replay/, passed or not
```

- **It failed, and nothing should have changed:** a regression. Compare the images in
  `build/linux-replay/<name>/` with the reference's; in the replies the first
  difference counts, the others follow from it.
- **The change is wanted:** look at the new images, then copy the folder's files over the reference
  and commit them with the change.
- **A new field in a game's state command** is a difference too: new references.
- **A new hall in the sandbox:** add it to `sandbox/tests/replay/session.txt`, written by hand: what
  it shows does not depend on how well it is played.

Recording a game's session again, when changed rules leave the old one covering little:
1. `./scripts/linux-build.ps1 -Shell`, then in the container, from a folder that can be written (the
   sources cannot): `cd /tmp` and
   `xvfb-run -a -s -noreset /src/build/release/bin/<name> --listen 7777 --save-dir /tmp/saves &`.
2. Play it with `/src/build/release/bin/reborn-cmd` (or a program on that port) and keep each line
   sent: `input.real off`, `pause`, `<name>.restart <seed>`, then input and `step`s decided from the
   state; now and then the state command, and `screen.capture <what it shows>.png` on each screen.
   End with `quit`.
3. Save the lines as `session.txt`, run `linux-build`, look at the images and copy the results.

A new game gets `tests/replay/session.txt`; `reborn_add_game` adds the test. The first run fails and
leaves the files to copy. Two folders beside it, when they are needed:
- `assets/`: files that take the place of the game's own for the session, as Seedling's numbers: a
  game being tuned then keeps its reference.
- `saves/`: what the player's folder holds from the start, as a save of an earlier version.

## Spec
- One test per game and one for the sandbox, `<name>_replay.session`, in the Linux container only
  (`scripts/linux-build`, the CI), in the three presets.
- State, saves and settings, for the games that write them: every field, numbers exactly. Captures:
  each color channel within 2 of 255.
- A difference is reported as `replies.jsonl:29 "blink.state": result.square.side: expected
  1.3444703, got 1.3532122`, or `star.png: 2400 pixels differ, from (776, 36) to (1179, 148)...`:
  at most 20, then how many more.
- The sandbox's session goes through every hall, with its keys and clicks: the engine's parts no
  game uses. No image of the audio device's hall, which shows measured times: there only the replies
  are compared, and `debug-asan` watches the memory.
- Not covered: sounds, the pace of real time (the gallery's flights, the overlay), other systems.

## Design

```mermaid
flowchart LR
    S["session.txt<br/>(commands)"] --> G["a copy of the game<br/>--script, lavapipe"]
    A["assets/, saves/<br/>if there are"] --> G
    G --> R["results<br/>replies.jsonl, the save, *.png"]
    R --> C["reborn_replay_check"]
    REF["reference<br/>the game's tests/replay/"] --> C
    C --> V["same: passed<br/>different: what and where"]
    R --> O["build/linux-replay/&lt;name&gt;/"]
```

The session pauses the game first: steps run only by `step`, so the machine's speed changes
nothing. Real input is off. A picture is the same at each run only if what it shows follows the
steps, not the clock, and any random numbers come from a seed in the session.

## History
| Version | What it brought |
|---|---|
| v0.4.0 | Blink, Orbit and the sandbox |
| v0.5.0 | Seedling; files and saves of a session's own |
