# Blink

A colored square appears at a random spot and shrinks as its time runs out: click it before it
vanishes, or lose a life. Around it come bonuses to grab and traps to leave alone; hits in a row
multiply the points; every ten squares, a new level (ADR 0041). Every game earns coins, spent in a
shop between games on room for more lives and on new kinds (ADR 0049).

## Build and play

From the repository root:

```sh
cmake --preset debug && cmake --build --preset debug
./build/debug/bin/blink               # Windows: .\build\debug\bin\blink.exe
```

Use `release` instead of `debug` for a build without validation layers and asserts. Only Blink:
`cmake --build --preset debug --target blink`.

The archive for players: see [Packages](../README.md#packages); its README is
[`package/README.txt`](package/README.txt).

The log goes to the console and to `logs/blink.log.jsonl` in the player's folder
([where](../README.md#building-all-of-them)).

## How to play

| Input | Action |
|---|---|
| PLAY or Space, title screen | First game, after READY |
| SHOP or S, LEGEND or L, CREDITS or C, title screen | That page; BACK, Esc or the same key again, to the menu |
| An item's button, shop | BUY: the item, for its price; ON or OFF, once owned: switches it |
| Left click on a target | Its points, times the multiplier; on the solid square, the next one appears at once |
| The pause button (top right) or Esc, in a game | Pause: time stops, the field hides |
| RESUME or Esc, paused | READY for 0.6 s, then the game goes on |
| The window losing its focus or minimized, in a game | Pause |
| Space, game over | New game |
| Left click, game over | New game, one second after the game over |
| MENU or Esc, game over | The title's menu (S goes straight to the shop) |
| Closing the window | Quit |

- A target's size is its timer: it shrinks to 40% of its side as its time runs out, fading out
  over the last quarter second. It never becomes too small to click.
- **The square** (solid, in one of six colors) is the one that matters: there is always one, and
  losing it costs a life. Its time is what a hand needs to reach it from the last click (Fitts's
  law: a far square gets more than a near one), plus half a second for every other target on the
  field worth a click (detours for the bonuses), times a margin: 2 at first, 2% less at each
  square hit, down to 1.15. A miss does not change it. Every square stays reachable; the speed is
  the player's.
- **A wave** (ADR 0045), now and then from level 4, takes the next square's place: four small
  solid squares of one color, spread over the field, or gathered around a bomb one time in three.
  Their times follow the hand's path from the last click, each to the nearest one left: the first
  on it runs out first. Taken whole, by clicks or a blast, it counts as a square; one missed costs
  one life, the rest of the wave goes and the square comes back.
- **Bonuses**, now and then after a square hit (about one time in six at first, one in four from
  level 5), each with its own timer and a glow of its color; letting one vanish costs nothing.
  Some wait for their level and before it come only rarely, a surprise:

  | Target | Looks | Clicked |
  |---|---|---|
  | Gold | a gold diamond, small and quick | 3 points |
  | Heart | pink, a white cross, beating | a life back, up to 3 (5 with the shop's extra lives); likelier once one is lost |
  | Bomb | dark, a ring at its reach, a core blinking faster as its time runs out (from level 3, rarely before); a help with nothing of its own, it lands where its blast catches the most | it explodes: everything within 3 units is hit too, bombs explode in turn, traps are cleared harmlessly |
  | Trap | black, a red X, its border throbbing (from level 2) | a life lost; leave it alone |
  | Clear | a spinning white star, rare (from level 5, very rarely before) | every target on the field is hit; traps cleared harmlessly; the next square comes a second later, once its ring and the shake are over |
  | Hourglass | lavender, its sand running down with its time (only once bought in the shop, from level 1) | the targets' time runs at half speed for 4 s, the field tinted; another one starts the 4 s over; a new level ends it |

- **Combo:** every hit in a row counts; from the 5th the points are doubled (x2 under the score),
  from the 10th tripled. A click on nothing, a trap, a lost square or wave, or a small frame left
  to vanish resets it.
- **Levels:** every 10 squares, LEVEL N over an empty field for 1.2 s; the bonuses still around go
  without cost. From level 3 each level starts with a swarm: five small square frames worth a
  point each; one left to vanish costs no life, but the combo (ADR 0045). Spread over the field
  two times in three, gathered around a bomb the third (one click on it takes them all).
- **One target per click:** where targets overlap, the click takes the one on top (the newest).
- **READY:** every game begins with 0.6 s of READY over an empty field, then the first square.
- **Fair clicks:** what the screen shows left the game about 35 ms earlier, so a click is tested
  against the targets as they were then (ADR 0028). A click up to 0.1 units (about 10 pixels)
  outside a target still takes it: its edge moves as it shrinks, faster than the eye and hand
  catch up. A target gone from the screen still takes a click for 0.1 s more, at its last size
  (ADR 0041).
- **Feedback:** a hit flashes the target, whose outline grows and fades, and its points rise from
  it ("+2", in its color); the hit that raises the multiplier shows the new one above it, larger,
  in yellow. A bomb's ring grows out to its radius, a clear's over the whole field; a click on
  nothing leaves a small white outline where it landed; a lost square or a clicked trap flashes
  red. A bomb, a clear and a life lost shake the screen (the engine's camera shake, ADR 0043), a
  clear the most; blows close together add up. Clicks land where the targets show, shaking or
  not.
- **Title screen:** "BLINK" made of squares over four buttons: PLAY, SHOP (below), LEGEND (every
  kind drawn and animated as in play, at their sizes against each other, with what each does) and
  CREDITS (the sounds' authors, the font, the engine); a button brightens under the mouse. A click
  beside them does nothing. Shown at launch, and again from the game over's MENU.
- **Coins and the shop** (ADR 0049): a game over earns a coin for every 10 points (the rest is
  lost), shown in gold as "+5 COINS"; practice games earn none. The shop lists each item with its
  look, its name and what it does, and a button: BUY and the price (faded while the coins are
  short, or the item waits for another), then ON or OFF once owned: a switched-off item plays as
  if never bought. A game holds 3 lives at most; each EXTRA LIFE makes room for one more:

  | Item | Price | What it does |
  |---|---|---|
  | Extra life | 20 | room for a 4th life: hearts fill it |
  | Hourglass | 40 | the hourglass among the bonuses (above) |
  | Extra life | 60, after the first | room for a 5th |

  Everything costs 150 coins, about twenty games of 75 points. The best score stays one: the
  only power for sale is two lives of room, and it counts only when hearts are caught.
- **Pause** (ADR 0044): the field empties (no aiming while time stands still), PAUSED and RESUME
  show; resuming shows READY first. No target ever spawns in the top right corner, under the
  pause button.
- **HUD:** the score in the top left corner and the multiplier under it (from x2), the level in
  the middle, the lives as white pips left of the pause button (room for the most a game holds: 3,
  one more for each extra life on; the ones not held faded).
- **Game over:** the field turns dark red; "GAME OVER", the score and the best score in the
  middle, NEW BEST in yellow when this game beat it, the coins earned in gold, then "CLICK OR
  SPACE" and the MENU button once a click may restart.
- **Best score** (ADR 0048): kept between runs in the player's saves folder (below); shown under
  the title's buttons once there is one. Games begun at a later level (`blink.restart <seed>
  <level>`) are practice: they never set it.
- **Sharp at any window size:** the HUD is in window pixels, the builtin 8x8 font enlarged by a
  whole factor, one per 180 pixels of window height (x4 at 720p, x6 at 1080p): text never gets
  uneven pixels, and on common screens it keeps the same proportion (ADR 0021; the engine's
  `rb_text_pixel_scale`, ADR 0031).
- **Sounds:** a new game, a hit, a click on nothing (quieter: it costs only the combo), a lost
  square, the game over (alone when the last life goes); each bonus its own in place of the hit's
  (a coin, a heal, a boom, a sweep for the clear, a slowing whoosh for the hourglass), a buzzer for a trap, a level-up between levels,
  a rising chime over the hit that raised the multiplier; in the shop the coin for a purchase,
  the click for a switch. CC0
  files from Freesound, in `assets/sounds/`, credited in [`assets/CREDITS.md`](assets/CREDITS.md).
  A file that cannot be loaded is logged and stays silent.
- **Log:** every change of score and lives, for agents and replays (`Hit chain: +2 (x2), score 14`,
  `Blast swarm: +3 (x3), score 182`, `Combo x2`, `A life back: 4`, `Trap: 2 lives left`,
  `Missed: 1 life left`, `Slow time: 4.0 s at 50%`, `Level 3: score 52`,
  `Game over: score 4, best 4 (new best)`, `Coins: +5, 45 in all`); the shop's (`Bought hourglass:
  40 coins, 60 left`, `Switched hourglass off`); the save read at launch (`Save: best 87, 12 coins,
  from "save.json"`, or `Save: no "save.json" yet, a first run`) and each write (`Save: best 92,
  21 coins, in "save.json"`). At debug level, only
  in `blink.log.jsonl`: each square's time to reach it, against its distance (`Reached in 0.62 s,
  5.30 away (2.13 bits)`), what checks the curve; each click on nothing with its distance from the
  nearest target; each hit the grace allowed; each bonus that vanished.

## Saves

What Blink keeps between runs is in `save.json`, in the player's saves folder:
`%APPDATA%\reborn\blink\` on Windows, `~/.local/share/reborn/blink/` on Linux (ADR 0046):

```json
{
  "version": 1,
  "best": 87,
  "coins": 12,
  "items": {
    "extra_life": "on",
    "hourglass": "off"
  }
}
```

`items` holds the items owned, by name, `"on"` or `"off"`. The file is written at game over when
the best score was beaten or coins were earned (the screen stands still then, and a crash after
it loses nothing), and in the shop at each purchase or switch. A missing file is a first run, as
is a key missing (a save from before the shop has no coins and owns nothing); a file that cannot
be read is logged, the game starts from nothing and replaces it at the next write.
`--save-dir <folder>` keeps a run's save elsewhere: agents and tests always add it, so the
player's best score stays the player's.

## Replaying a session

The startup log prints `Seed: <number>`. Positions, colors and bonuses come from one random number
generator seeded with it (ADR 0019), restarts included: the same seed and the same clicks give the
same session. `blink.restart <seed>` starts a session with a chosen one; `blink.restart <seed> 8`
begins its games at level 8, as quick as if levels 1 to 7 had been played (to try a late kind
without playing up to it).

## Commands

Blink takes the engine's commands (`help`, `status`, `pause`, `resume`, `step`, `quit`, `wait`,
`input.*`: listed in the [main README](../../README.md#commands)) and two of its own, from a script
or from
`reborn-cmd` (ADR 0022, [commands.md](../../docs/features/commands.md)):

| Command | Reply |
|---|---|
| `blink.state` | `phase` (`title`, `ready`, `playing`, `level`, `game_over`), `page` (the title's: `menu`, `shop`, `legend`, `credits`), `paused`, `resume_wait` (seconds of READY left after a resume, 0 while waiting for one), `widgets`, the buttons on screen by label (`pause` for the pause button, the item's name for the shop's) with their `label`, `disabled` (a press does nothing now) and window pixels (`x`, `y`, `width`, `height`, `center_x`, `center_y`), `score`, `lives`, `max_lives`, `best` (of every run, from the save), `new_best` (the game just over beat it), `coins`, `earned` (by the game just over), `items` by name (`status`: `locked`, `too_dear`, `for_sale`, `on`, `off`; `price`), `level`, `combo`, `multiplier`, `phase_time`, `slow_left` (seconds of slow time left); `square` while playing (the next that costs a life: the chain's, or the wave's running out first) and `targets`, every target keyed by its spawn number, the topmost last: `id`, `kind` (`chain`, `wave`, `swarm`, `gold`, `trap`, `bomb`, `heart`, `clear`, `hourglass`), center `x`, `y` and `side` in world units, `remaining` seconds, and `pixels` (`x`, `y`, `width`, `height`, `center_x`, `center_y`) in window pixels |
| `blink.restart <seed> [level]` | Back to the title, a new session from that seed; its games begin at that level (default 1). The best score, the coins and the items stay |

An agent plays it with injected input (ADR 0023): paused, the targets wait, and a click at a
target's `pixels.center_x`, `pixels.center_y` takes it in the next step.

```sh
./build/debug/bin/blink --listen 7777 &
./build/debug/bin/reborn-cmd 7777 "input.real off" pause "blink.restart 42" "input.tap space" \
    "step 40" "blink.state"                    # past READY: the square's pixels
./build/debug/bin/reborn-cmd 7777 "input.click 1330.5 222.1" "step 2" "blink.state"   # those pixels: score 1
```

## Code

| File | Layer (ADR 0014) |
|---|---|
| `src/blink_rules.c` | Rules: state (the targets, in spawn order), tuning (`blink_default_tuning`, a block per kind and per item), `blink_start`, `blink_step(actions, dt)` → the step's events, in order, with where they happened; `blink_chain`, `blink_target_rect`, `blink_multiplier`, `blink_max_lives`, `blink_item_status_of` |
| `src/blink_input.c` | Input: the buttons each state shows, laid out in window pixels (`blink_input_buttons`, the view draws the same list: the shop's labels and disabled ones from the rules), as widgets of the engine's (ADR 0052); left press → that button's action, or a click in world units; Space → start, Esc → pause or resume (back to the menu from a page or the game over), S, L and C → the title's pages, focus lost or minimized → pause |
| `src/blink_sound.c` | Sound: per step, the events choose the sounds to play (`blink_sound_cues`, each sound once a step at most); the WAV files loaded at init and played through the engine (ADR 0036) |
| `src/blink_save.c` | Save: the progress (`blink_progress`, what outlives a session: the best score, the coins, the items owned) to a JSON document and back (`blink_save_write`, `blink_save_read`), the events that ask for a write (`blink_save_wanted`); `save.json` read at launch and written when asked (`blink_save_load`, `blink_save_store`) |
| `src/blink_view.c` | View: field, effects and targets (each kind by its shape) in world units; title, READY, LEVEL, HUD and game over in window pixels; per step, the events start effects (`blink_view`) and log a line each; the window icon |
| `src/blink_game.c` | Glue: the engine callbacks; the save loaded in `init`, before the rules start; actions gathered by `on_event`, used by the next `update`, whose events go to the view, the sound and the save layers; the icon drawn in `configure`; the builtin font created in `init`, destroyed in `shutdown`; the `blink.*` commands |
| `src/main.c` | Entry point |

The field is 16x9 world units through a 2D camera: the whole field is always visible, with bars
when the window's aspect differs. The window icon (a dark rounded tile with an orange square) is
drawn in code at 16, 32 and 64 pixels and given to the window at creation (ADR 0020).
The same picture is in `icon/`, for the executable and the Linux menu (ADR 0050).

## Tests

`tests/` checks the rules (title and its pages, pause and resume, the keep-out corner, READY, the curve, hits, the grace, shrinking targets, the topmost
target, each kind, blasts and their chains, where a bomb lands, waves (their path, one life,
taken whole), the clear and its pause, when bonuses
come and from which level, the combo, levels and swarms, the events, lives, game over, the best
score across runs and practice games, coins, the shop (buying, an item's requirement, switching,
only on its page), extra lives, the hourglass (only once bought, its slow time), restart, same
seed same game), the effects, the input mapping (the shop's buttons, MENU, the keys), the icon,
the sounds (which event asks for which, once a step, the game over alone) and the save (its
document, keys missing or unknown, an older save, when to write), without a window, an audio
device or a file:

```sh
ctest --preset debug -R blink
./build/debug/bin/blink_tests          # all of them in one process
```

On Linux the tests run in Docker with the engine's (`./scripts/linux-build.ps1 debug`), and there
Blink also plays the session recorded in `tests/replay/`, which must give the same states, save and
images as its reference ([replay tests](../../docs/features/replay-tests.md)). The game itself needs
a desktop (or Xvfb).
