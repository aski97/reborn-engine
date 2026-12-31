# Making a game from nothing

For who starts a new game here, an agent above all: in what order it is built and how each step is
tried. What a game is made of (layers, files, package) is in [README.md](README.md); how to build and
check, in [`CLAUDE.md`](../CLAUDE.md). It comes from Blink, Orbit and Seedling, mostly from what had
to be done twice.

**In short:** the rules on paper; the engine's missing pieces; a first step that already has its
tests, its commands and its replay; the core of the game; then all that is around it, the sounds
last. At every step the game runs, and somebody has looked at it.

## 1. Before anything

- Read `CLAUDE.md`, [README.md](README.md), [`docs/conventions.md`](../docs/conventions.md), the
  roadmap's section on the game. The feature pages stop at the last release: what is newer is in the
  changelog's `[Unreleased]`, to search and not to read whole.
- Then a game like yours, from its `<name>_game.c`: **Blink** if the player clicks or presses,
  **Orbit** if something moves while a key is held. Seedling is the largest: only for what they lack.
- Know what is yours to decide. **Asked first**, with the alternatives and a recommendation: what the
  game is, its style, a public function of the engine, what is written in files. **Decided alone** and
  told after: what is behind an interface.

## 2. The rules, on paper

An ADR of the game's, `games/<name>/adr/<name>-0001-...md`, from the
[template](../docs/adr/template.md) and with its line in the [index](../docs/adr/README.md). It is
*Proposed* until the game is there, and grows with it, a question at a time, each with its options.
Before the code it answers:

- **What does the player play for**, and what ends a game, if anything does.
- **What limits the player**, at the beginning and later on: each thing gained removes a limit
  and uncovers the next. If nothing does, there is no game yet.
- **What does the player do every few seconds**, with which keys. This is played the most: keep it
  short.
- **How do similar games do it:** look at some, for the pace and the numbers above all.
- **What it is not:** what waits for a later version, by name.
- **The style:** how large a pixel or a unit is, what the camera shows. Sizes are hard to change later.

## 3. What the engine has, and what it lacks

List what the rules ask for, then look for it in the public headers: they are the documentation of
the calls. Nearly all open with an example, and they say of every function what it guarantees, its
limits, who owns what. The [feature pages](../docs/features/README.md) say how the pieces work
together.

| For | Header, in `engine/include/reborn/` | Why that one |
|---|---|---|
| The loop, the window's size, all the rest from `app` | `app/app.h` | The engine owns the loop and calls the game: `update` at a fixed step, `render` between two of them. What moves is drawn between the last state and this one, both kept: `orbit_game.c` |
| Keys and mouse | `platform/platform.h` | Events, in `on_event`: `_input` turns them into actions, and keeps what is held from the presses and the releases. Not `rb_key_is_down`: a test could not feed it |
| Shapes, sprites, colors, a clip | `renderer/renderer.h`, `sprite_sheet.h`, `animation.h`, `core/color.h` | Shapes alike in a row are one draw: keep them together |
| What of the world is seen | `renderer/camera2d.h` | The rules have units of their own; the camera turns them into pixels, and a click back into units |
| Images, sounds, fonts from files | `asset/assets.h` | Loaded once, freed by the engine: no `create` and `destroy` by hand |
| Text | `text/text.h`, `font.h` | Measured, aligned, wrapped, cut to a width. `rb_font_create_builtin` needs no file |
| What is placed in the window (score, bars), buttons, sliders, pages that scroll | `ui/ui.h` | `rb_ui_layout` places by corners and sides, in units that grow with the window. How widgets behave, by mouse and keys, is the engine's; how they look is the game's |
| Sounds played | `audio/audio.h` | Started and forgotten: the voices are the engine's |
| Random numbers | `core/random.h` | The same from the same seed on every system: never `rand`. The first seed is `rb_time_now()`, logged |
| Vectors, rectangles, a value that follows another | `core/math.h` | `rb_damp` does the same at any frame rate |
| Strings, and memory for a frame | `core/string.h`, `memory.h` | Composed in the frame arena, never freed |
| Saves, settings, numbers from a file | `core/file.h`, `json.h` | Written whole or not at all, in the background if asked |
| The game's commands, its log | `command/command.h`, `core/log.h` | How an agent sees and drives the game |
| Maps drawn with Tiled; several languages | `modules/tilemap/`, `modules/localization/` | Asked for in the game's CMake |

How a call is used in a real game: search for it in `games/`; alone, in `sandbox/src/`.

For each piece missing, `CLAUDE.md`, *Where a feature goes*: the engine, a module or the game. The
large ones come before the game, tried in the sandbox on the game's real files: a first image, a first
map. The others when a step meets them: a workaround in the game is the sign of one.

Open a section for the game in `TODO.md`: first the engine's pieces, then the game's steps in the order
of 5. The changelog and the roadmap follow at each change, not at the end.

## 4. The first step

The smallest thing that moves by the player's hand: a square that walks, no title, no score. With it,
at once, all that is dear to add later:

1. **The folder**, with one call to `reborn_add_game` and a line in `games/CMakeLists.txt`. CMake
   stops until these are there: `icon/<name>.ico`, `assets/icon.png` (256x256), `assets/CREDITS.md`,
   `package/README.txt`. A copy of another game's icon does until there is art.
2. **The layers:** `<name>_rules`, `_input`, `_view`, `_game` and `main.c`. The rules see no key, no
   clock, no file and no window: actions (what is pressed), controls (what is held) and `dt` in, events
   out.
3. **The numbers** apart from the logic, in one struct the rules are given. In a JSON file as soon as
   somebody will tune them by playing; the tests have their own.
4. **Two commands:** `<name>.state`, all that a player can see and where it is in the window's pixels,
   and `<name>.restart <seed>`. Random numbers come from that seed alone, and what moves on screen
   follows the steps, not the clock: then a picture can be compared.
5. **Tests** of the rules, with `tests/framework/rb_test.h`, and `tests/replay/session.txt`: some
   lines that walk and look ([replay tests](../docs/features/replay-tests.md)).

From here each feature brings its fields in the state, its tests, and its lines in the session.

## 5. The order of the rest

| | What | Why there |
|---|---|---|
| 1 | The core: what is done every few seconds, whole | If it is not good, nothing after it helps |
| 2 | How the state is kept (cells, targets, what has an id) | The save writes it: after that, changing it breaks the players' files |
| 3 | The size of the world, with room for what the roadmap adds | A map made too small is made again, with all that stands on it |
| 4 | The style and the letters, then the interface | Every size in a menu comes from the letters' |
| 5 | What the player gains and spends | It needs the interface; its numbers need the core |
| 6 | The texts by key, if the game has more than one language | Each text added before is one to go back for. The names in commands and logs stay English |
| 7 | Save, title, pause, settings | They need all that is to be kept, and the pages of the interface |
| 8 | The hints: what to do, not only what is missing | They explain what no longer changes |
| 9 | Others play it (7, below), and what they stumble on is made plain | All is there to be seen, and can still change |
| 10 | The sounds | They follow what is seen, which has just stopped changing |

A game without letters of its own, or without languages, skips the row: the order stays.

## 6. Trying each step

- **The rules**, in unit tests: write each as a sentence (`a_pause_stops_the_time`). With every
  feature, what happens at its edges: twice in a step, with nothing left, during another one.
- **The game, driven** by commands, always with `--save-dir` (build `reborn-cmd` too): `input.real
  off`, `pause`, `<name>.restart 1`, then `input.*` and `step`, reading `<name>.state` after each.
- **The pictures, opened and looked at.** The state can be right and the screen wrong: a text out of
  its box, a thing hidden behind another, two colors that look the same. Look at a small window and
  at a narrow one too (`window.size 640 720`; sizes in the interface follow the height alone), and at
  the longest language.
- **The feel**, which steps and pictures do not show: how long a hand waits, whether the same key
  pressed twice does harm. Count the presses that the commonest action takes. Play it as it runs,
  **never paused**: hold, wait, let go, look (`input.key right down`, `wait 40`, `input.key right up`,
  `screen.capture now.png`). The game goes on while you think, as for a player. Not for a test: no two
  such games are the same, `pause` and `step` are.
- **The balance, by a game played whole in a test:** a simple player on the rules alone, with the real
  numbers, that logs when it gains what. It says how long the game is, where the player waits, what is
  never worth buying. The limits it checks are wide: it fails when the game breaks, not when it is
  tuned. Seedling's is `test_seedling_economy.c`.

## 7. Played by who does not know it

Before the sounds and the release, agents that have never seen the game, each a different person (in
a hurry, careful, new to games), **with keys and pictures alone**: no source, no `<name>.state`, no
commands that give things. Ask each for what it tried to do, where it stopped, what it believed and
was not true; not for ideas. What two of them stumble on is to be fixed.

Starting them is dear: ask first. And they cannot tell whether it is fun: only people can.

## 8. Closing

The game's `README.md` and the player's `package/README.txt`, as the game is now; the icon; a replay
session that goes through everything (compare what the replies contain with what the rules can do);
the packages opened and looked into; the ADR *Accepted*.

## 9. Done twice already

| What happened | Instead |
|---|---|
| Art taken from a free pack, then all replaced by our own | Choose whose art it is with the style, in the ADR |
| The garden's map enlarged once the game was on it | Draw it with the room the roadmap asks for |
| A key for each action, then one key and a menu | Think of the last thing the game will have, not of the first three |
| The key that filled the stall also closed it, pressed once more | After an action, the same key never undoes it, nor spends |
| "Needs a better axe" to who had none | Say the next step, not the last |
| A new kind of plant unlocked made the player poorer | Play the whole economy after each number |
| Blink and Orbit paused in two ways, and in one of them minimizing did not | Read how the other games do it first; if two do the same, propose it for the engine |
