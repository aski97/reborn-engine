# Orbit

A ball bounces inside a ring. Turn the arc along the ring to keep it in: where the ball hits the
arc decides where it goes next. Every bounce is a point and makes the ball faster; the ring keeps
shrinking. A ball that gets past the arc costs a life.

## Build and play

From the repository root:

```sh
cmake --preset debug && cmake --build --preset debug
./build/debug/bin/orbit               # Windows: .\build\debug\bin\orbit.exe
```

Use `release` instead of `debug` for a build without validation layers and asserts. Only Orbit:
`cmake --build --preset debug --target orbit`.

The archive for players: see [Packages](../README.md#packages); its README is
[`package/README.txt`](package/README.txt).

The log goes to the console and to `logs/orbit.log.jsonl` in the player's folder
([where](../README.md#building-all-of-them)).

## How to play

| Input | Action |
|---|---|
| Left/Right arrows, A/D (held) | Turn the arc counterclockwise / clockwise |
| Mouse | The arc turns toward the mouse's direction from the ring's center, as fast as with the keys |
| Space, Enter or left click, title screen | First game |
| P or Escape | Pause or resume a game |
| Space or Enter, game over | New game |
| Left click, game over | New game, one second after the game over |
| Closing the window | Quit |

- **Keys or mouse:** the last one used leads: a turn key takes over from the mouse, moving the
  mouse takes it back. Near the ring's center the mouse gives no direction and the arc holds still.
- **Bounces:** off the arc's middle the ball goes straight back through the center; off its ends
  it leaves up to 60° to that side, as off a paddle, and reaches the ring nearer. Contacts are
  computed exactly, at any speed (ADR 0030): a ball touching the arc's very end is caught.
- **Speed-up:** the ball starts at 3.5 units per second; each bounce adds 5%, up to 9.
- **The ring:** 3.8 units across at first, it shrinks by 0.04 per second while the ball is in play,
  down to 2.4. The arc covers 70° of it whatever its size.
- **READY:** every ball waits 0.8 s at the center, then leaves toward the arc, up to 45° off its
  middle: turn the arc during READY to choose where.
- **Lives:** 3. A missed ball flies out of the ring with a red burst; the next one waits at the
  center. The ring and the speed carry over; a new game starts them again.
- **Pause:** P or Escape; the game also pauses when its window loses the focus, and waits for P or
  Escape to resume.
- **Title screen:** "ORBIT", how to play, "PRESS SPACE" blinking; the arc already turns, to try the
  controls.
- **HUD:** the score in the top left corner, the lives as yellow pips in the top right one (a lost
  one fades). In window pixels, the builtin font enlarged by a whole factor (x4 at 720p, x6 at
  1080p), as in Blink.
- **Game over:** the field turns dark red; "GAME OVER", the score and the session's best, then
  "CLICK OR SPACE" once a click may restart.
- **Smooth at any frame rate:** the ball, the arc and the ring are drawn between the last two
  steps (ADR 0011, ADR 0030).
- **Sounds:** a new game, the ball's launch, every bounce, a miss, the game over, pause and
  resume (one click for both). CC0 files from Freesound, in `assets/sounds/`, credited in
  [`assets/CREDITS.md`](assets/CREDITS.md). A file that cannot be loaded is logged and stays silent.
- **Log:** every bounce with the score, the speed, the ring and where on the arc it hit (`Bounce:
  score 4, speed 4.25, ring 3.71 (hit at +0.42 of the arc)`, -1 one end, +1 the clockwise one);
  every miss with how far beyond the arc's reach (`Missed by 12.5 degrees: 2 lives left`); new
  games, pauses and the game over. At debug level, only in `orbit.log.jsonl`: READY and each
  launch's direction.

## Replaying a session

The startup log prints `Seed: <number>`. The launch directions come from one random number
generator seeded with it (ADR 0019), restarts included: the same seed and the same input give the
same session. `orbit.restart <seed>` starts a session with a chosen one.

## Commands

Orbit takes the engine's commands (`help`, `status`, `pause`, `resume`, `step`, `quit`, `wait`,
`input.*`, `screen.capture`: listed in the [main README](../../README.md#commands)) and two of its
own, from a script or from `reborn-cmd` (ADR 0022, [commands.md](../../docs/features/commands.md)):

| Command | Reply |
|---|---|
| `orbit.state` | `phase` (`title`, `ready`, `playing`, `missed`, `game_over`), `paused`, `score`, `lives`, `best`, `phase_time`, `speed`, `ring_radius`, `arc_angle` (radians, the arc's middle, clockwise from +x on screen), `ball` (`x`, `y`, `vx`, `vy` in world units); while playing, `contact`: the `angle` where the ball will reach the ring and in how many `seconds` (the ring's shrink meanwhile left out); `pixels`: `center_x`, `center_y`, `ring_radius`, `ball_x`, `ball_y` and, while playing, `contact_x`, `contact_y`, that point of the ring in window pixels |
| `orbit.restart <seed>` | Back to the title, a new session from that seed |

An agent plays it with injected input (ADR 0023): the mouse at `pixels.contact_x`,
`pixels.contact_y` turns the arc to where the ball is going.

```sh
./build/debug/bin/orbit --listen 7777 &
./build/debug/bin/reborn-cmd 7777 "input.real off" pause "orbit.restart 42" "input.tap space" \
    "step 60" "orbit.state"                        # playing: pixels.contact_x, contact_y
./build/debug/bin/reborn-cmd 7777 "input.mouse 1176.6 495.1" "step 30" "orbit.state"   # the arc there
```

## Code

| File | Layer (ADR 0014) |
|---|---|
| `src/orbit_rules.c` | Rules: state, tuning (`orbit_default_tuning`), `orbit_start`, `orbit_step(actions, controls, dt)` → the step's events, in order; the exact time to the ring (`orbit_time_to_ring`) and the next contact (`orbit_next_contact`) |
| `src/orbit_input.c` | Input: keys and mouse → actions (start, click, pause) and, per step, the controls (turn or aim) |
| `src/orbit_sound.c` | Sound: per step, the events choose the sounds to play (`orbit_sound_cues`, each sound once a step at most); the WAV files loaded at init and played through the engine (ADR 0036) |
| `src/orbit_view.c` | View: the blend of the last two states; field, track, arc, effects and ball in world units; title, READY, PAUSED, HUD and game over in window pixels; per step, the events start effects (`orbit_view`) and log a line each; the window icon |
| `src/orbit_game.c` | Glue: the engine callbacks; actions gathered by `on_event`; each `update` copies the state, takes the controls, steps the rules and plays the step's sounds; `render` draws between the copy and the state; the icon drawn in `configure`; the builtin font; the `orbit.*` commands |
| `src/main.c` | Entry point |

The field is 16x9 world units through a 2D camera, the ring centered in it. The window icon (a ring,
a blue arc along its top and a yellow ball, on Blink's dark tile) is drawn in code at 16, 32 and 64
pixels (ADR 0020). The same picture is in `icon/`, for the executable and the Linux menu
(ADR 0050).

## Tests

`tests/` checks the rules (title, READY and the launch, the exact contact and the time to the ring,
bounces off the middle and the ends, the arc's reach, speed-up, the shrinking ring, an aiming
player who never misses, misses, lives, game over, restart, pause, the same seed playing the same
game), the input (actions, held keys, the mouse's aim, the device used last), the view (the
blend across ±π, effects, the icon) and the sounds (which event asks for which, once a step),
without a window or an audio device:

```sh
ctest --preset debug -R orbit
./build/debug/bin/orbit_tests          # all of them in one process
```

On Linux the tests run in Docker with the engine's (`./scripts/linux-build.ps1 debug`); the game
itself needs a desktop (or Xvfb).
