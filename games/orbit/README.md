# Orbit

A ball bounces inside a ring. Turn the arc along the ring to keep it in: where the ball hits the
arc decides where it goes next. Send it through the stars: five complete a level, and the next one
is faster, narrower and, from the third, has bumpers in the way (ADR 0053). Power-ups help; a ball
that gets past the arc costs a life.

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
| Space or Enter, title screen and game over | New game |
| Left click on a button | What it says: PLAY, LEGEND, CREDITS, BACK, the pause, RESUME, MENU |
| Left click elsewhere, game over | New game, one second after the game over |
| P or Escape, in a game | Pause or resume |
| L, C, title screen | The legend, the credits (again: the menu) |
| Escape, a title's page or game over | The menu |
| Closing the window | Quit |

- **Keys or mouse:** the last one used leads: a turn key takes over from the mouse, moving the
  mouse takes it back. Near the ring's center the mouse gives no direction and the arc holds still.
- **Bounces:** off the arc's middle the ball goes straight back through the center; off its ends
  it leaves up to 60° to that side, as off a paddle, and reaches the ring nearer. Contacts are
  computed exactly, at any speed (ADR 0030): a ball touching the arc's very end is caught.
- **Points:** 1 a bounce; a star 20 as it appears, running down to 5 as it goes, times the combo.
- **Stars:** one at a time, for 10 seconds (the frame around it runs out with them), the next 0.8 s
  after. Always where some bounce can send the ball, clear of the bumpers and of the ring as it will
  be then.
- **Combo:** a bounce on the arc's middle, its brighter stretch, adds one, and so does a star: x2
  from 4, x3 from 8. A ball back at the arc after a bounce away from the middle, with no star and no
  power-up taken, breaks it; so does a life lost. With several balls in play it never breaks.
  Straight bounces feed it, only a star cashes it in.
- **Levels:** five stars complete one; the ring grows back while LEVEL N shows.

  | | Level 1 | Each level | At most |
  |---|---|---|---|
  | The ball's first speed, units per second | 3.5 | +0.5 | 5.5 (level 5) |
  | Its top speed (+4% a bounce) | 6.5 | +0.5 | 9 (level 6) |
  | The ring's shrinking (from 3.8 to 2.4 units), per second | 0.04 | +0.01 | — |
  | The arc | 70° | −2° | 50° (level 11) |
  | Bumpers | 0 | one at levels 3, 5 and 7 | 3 |

- **Power-ups:** after a star, about one time in two, inside the ring for 8 seconds. Their time runs
  only while the ball moves; the seconds left are on the left side of the screen.

  | Power-up | From level | What it does |
  |---|---|---|
  | WIDE | 1 | The arc 1.6 times as wide, for 10 s |
  | SLOW | 1 | The balls at 0.6 of their speed, for 8 s |
  | SHIELD | 2 | The next ball the arc lets through goes back through the center; kept until used |
  | SPLIT | 2 | Two more balls; a life goes only with the last one |

- **Bumpers:** discs that turn the ball, without points. Still for the whole level, in a new place
  at the next.
- **READY:** every ball waits 0.8 s at the center, then leaves toward the arc, up to 45° off its
  middle: turn the arc during READY to choose where.
- **Lives:** 3. A missed ball flies out of the ring with a red burst; the next one waits at the
  center and starts again from the level's first speed, while the ring stays as it was.
- **Pause:** the button in the corner, P, Escape, or the window losing the focus or minimized.
  Resuming, READY shows for 0.8 s with everything still, the arc too.
- **Title screen:** PLAY, LEGEND (what is found in the ring, as it looks, and what it does),
  CREDITS; the best score once there is one. The arc already turns, to try the controls.
- **Best score:** kept between runs in `save.json`, in the player's folder
  ([where](../README.md#building-all-of-them)), written at game over when beaten (ADR 0048). Games
  begun at a later level (`orbit.restart <seed> <level>`) are practice and never count.
- **HUD:** score, level, its stars, multiplier and power-ups down the left side; the lives as
  yellow pips left of the pause button. In window pixels, the builtin font enlarged by a whole
  factor (x4 at 720p, x6 at 1080p), as in Blink.
- **Game over:** the field turns dark red; the score, the best one (or NEW BEST), the level, then
  "CLICK OR SPACE" and MENU once a click may restart.
- **Smooth at any frame rate:** the balls, the arc and the ring are drawn between the last two
  steps (ADR 0011, ADR 0030).
- **Sounds:** a new game, the launch, a bounce, a bumper, the shield, a miss, a ball lost among
  several, a star, a power-up and its end, the multiplier going up, a level, the game over, pause
  and resume (one click for both). In `assets/sounds/`, credited in
  [`assets/CREDITS.md`](assets/CREDITS.md). A file that cannot be loaded is logged and stays silent.
- **Log:** every bounce with its points, the score, the combo, the speed, the ring and where on the
  arc it hit (`Bounce: +1, score 47, combo 6, speed 4.26, ring 3.47 (hit at -0.09 of the arc)`, -1
  one end, +1 the clockwise one); every miss with how far beyond the arc's reach (`Missed by 12.5
  degrees: 2 lives left`); stars, power-ups, levels, the multiplier, new games, pauses and the game
  over. At debug level, only in `orbit.log.jsonl`: READY, each launch's direction, bumpers, what
  appears and expires.

## Replaying a session

The startup log prints `Seed: <number>`. The launch directions, the stars, the power-ups and the
bumpers' places come from one random number generator seeded with it (ADR 0019), restarts included:
the same seed and the same input give the same session. `orbit.restart <seed>` starts a session with
a chosen one.

## Commands

Orbit takes the engine's commands (`help`, `status`, `pause`, `resume`, `step`, `quit`, `wait`,
`input.*`, `screen.capture`: listed in the [main README](../../README.md#commands)) and two of its
own, from a script or from `reborn-cmd` (ADR 0022, [commands.md](../../docs/features/commands.md)):

| Command | Reply |
|---|---|
| `orbit.state` | `phase` (`title`, `ready`, `playing`, `missed`, `level`, `game_over`), `page` (the title's: `menu`, `legend`, `credits`), `paused`, `resume_wait` (seconds of READY left after a resume), `phase_time`, `score`, `lives`, `best` (of every run, from the save), `new_best` (the game just over beat it), `level`, `stars` (taken on this level), `combo`, `multiplier`, `wide_left`, `slow_left` (seconds), `shield`; `ring` (its center, `radius`, `arc_angle` in radians, the arc's middle clockwise from +x on screen, `arc_sweep`); the lists `balls` (`id`, `vx`, `vy`, `out`: past the arc), `pickups` (`id`, `kind`: `star`, `wide`, `slow`, `shield`, `split`; `remaining` seconds) and `bumpers`; while playing, `contact`: the point of the ring a ball will reach next (`angle`, in how many `seconds`, off the bumpers on its way, the ring's shrinking left out); `widgets`, the buttons on screen by label (`pause` for the pause button) with their `label`, `disabled` and window pixels (`x`, `y`, `width`, `height`, `center_x`, `center_y`). Every point has `x`, `y` in world units and `pixel_x`, `pixel_y` in the window |
| `orbit.restart <seed> [level]` | Back to the title, a new session from that seed, whose games begin at `level` (1); the best score stays |

An agent plays it with injected input (ADR 0023): the mouse at `contact.pixel_x`,
`contact.pixel_y` turns the arc to where the ball is going.

```sh
./build/debug/bin/orbit --listen 7777 &
./build/debug/bin/reborn-cmd 7777 "input.real off" pause "orbit.restart 42" "input.tap space" \
    "step 60" "orbit.state"                        # playing: contact.pixel_x, pixel_y
./build/debug/bin/reborn-cmd 7777 "input.mouse 1176.6 495.1" "step 30" "orbit.state"   # the arc there
```

## Code

| File | Layer (ADR 0014) |
|---|---|
| `src/orbit_rules.c` | Rules: state, tuning (`ORBIT_DEFAULT_TUNING`), `orbit_start`, `orbit_step(actions, controls, dt)` → the step's events, in order; the exact time to the ring and to a disc (`orbit_time_to_ring`, `orbit_time_to_disc`) and the next contact (`orbit_next_contact`) |
| `src/orbit_input.c` | Input: the buttons each state shows (`orbit_input_buttons`), as widgets of the engine's (ADR 0052); keys and mouse → actions (start, click, page, pause) and, per step, the controls (turn or aim) |
| `src/orbit_sound.c` | Sound: per step, the events choose the sounds to play (`orbit_sound_cues`, each sound once a step at most); the WAV files loaded at init and played through the engine (ADR 0036) |
| `src/orbit_save.c` | Save: the progress to JSON and back, the events that ask for a write; then `save.json` read at init and written (ADR 0048) |
| `src/orbit_view.c` | View: the blend of the last two states; field, ring, arc, bumpers, pickups, trails, effects and balls in world units; title's pages, HUD, banners, game over and the buttons' look in window pixels; the camera's shake; per step, the events start effects (`orbit_view`) and log a line each; the window icon |
| `src/orbit_game.c` | Glue: the engine callbacks; actions gathered by `on_event`; each `update` copies the state, takes the controls, steps the rules, plays the step's sounds and saves when its events ask; `render` draws between the copy and the state; the icon drawn in `configure`; the builtin font; the `orbit.*` commands |
| `src/main.c` | Entry point |

The field is 16x9 world units through a 2D camera, the ring centered in it. The window icon (a ring,
a blue arc along its top and a yellow ball, on Blink's dark tile) is drawn in code at 16, 32 and 64
pixels (ADR 0020). The same picture is in `icon/`, for the executable and the Linux menu
(ADR 0050).

## Tests

`tests/` checks the rules (title, READY and the launch, the exact contact with the ring and with a
disc, bounces, the arc's reach, the shrinking ring, an aiming player who never misses at any level,
stars that can always be reached, the combo, levels, each power-up, several balls, misses, lives,
game over, the best score, pause, the same seed playing the same game), the input (actions, held
keys, the mouse's aim, the device used last, the buttons of each screen), the save's document, the
view (the blend across ±π and ball by ball, effects, trails, the shake, the icon) and the sounds
(which event asks for which, once a step), without a window or an audio device:

```sh
ctest --preset debug -R orbit
./build/debug/bin/orbit_tests          # all of them in one process
```

On Linux the tests run in Docker with the engine's (`./scripts/linux-build.ps1 debug`), and there
Orbit also plays the session recorded in `tests/replay/`, which must give the same states, save and
images as its reference ([replay tests](../../docs/features/replay-tests.md)). The game itself needs
a desktop (or Xvfb).
