# Seedling

![Seedling: a customer carries away a tulip, just paid for at the stall](tests/replay/customer_pays.png)

A relaxed simulator, a garden seen from above: hoe, plant, water, harvest, and sell at a stall by the
road. The money buys other seeds, better tools, more land, sprinklers. There is no defeat and no end:
what the player works for is the next purchase. In English and in Italian.

To build it, its folder of saves and logs, its package: [Games](../README.md#build-and-play).

## How to play

| Input | Action |
|---|---|
| Arrows or WASD | Walk; a short press only turns, to choose another cell from there |
| Space | What the cell in front asks for: hoe, plant, water, gather, clear, fill the can at the well; at the stall and at the shop, their page. Held, the same work at the next cells |
| Enter | As Space, but it asks again when several things can be done: other seeds, a sprinkler, a well, taking one back |
| A direction, during a job | Leaves it: it costs nothing, and starts again from the beginning |
| Arrows, Space or Enter, the mouse, in a menu or a page | Choose |
| Q, E, in the shop | The tab before, the next one |
| Esc | Pause; closes a menu or a page; skips the opening scene, as Space does |
| F11 | Full screen, and back |
| The window minimized or losing the focus | Pause; for the focus it can be turned off in the settings |

The cell in front is outlined, and the corner at the bottom left says what Space would do there. In
orange something is missing (a tool, water, seeds, money): Space says what. The farmer, talking to
itself at the top, says what to do about it, the first times.

## The rules

Every number is in [`assets/tuning.json`](assets/tuning.json); the main ones are here.

### Growing

- **A plant** grows only while watered: 60 s a watering. Then it is thirsty for 75 s and dying for
  45, standing still, and goes on from where it was once watered. After that it is dead: the seed is
  lost, the cell taken until it is cleared. A seed just planted is thirsty at once; a ripe plant
  needs nothing more, and waits.

  | Plant | To unlock it | A seed | Ripe in | Gives | Sold for, each |
  |---|---|---|---|---|---|
  | Carrot | — | 5 | 40 s | 3 | 4 |
  | Tulip | 150 | 12 | 150 s | 2 | 28 |
  | Pumpkin | 1500 | 40 | 8 min | 2 | 90 |

- **The start:** six carrot seeds, a can for eight plants, no money. Wild carrot seeds appear in the
  meadow, so who is left with nothing can always begin again.
- **Water** comes from the well, the pond once its land is bought, and the wells the player builds.
- **Obstacles** cover much of the land. Weeds go by hand; trees want an axe, stones a pickaxe, large
  trunks and boulders the better ones, brambles a scythe. What is cleared does not grow back.

![Mowing the brambles around the pond, in a lot just bought](tests/replay/mowing.png)

### Selling

- **The stall** is filled from its page, a piece at a time or all that fits, then opened. It closes
  when all is sold, or when the player says so.
- **Customers** come along the road, each for some pieces of one kind: carrots from the start, the
  others from their first harvest, more often as more is gathered. Who does not find it, or finds the
  stall closed, goes on: nothing is lost but the sale.

### Buying

| | Price | What it does |
|---|---|---|
| Better cans | 250, then 2000 | Water for 24 and 60 plants, 3 and 5 cells side by side |
| Larger stalls | 500, then 3500 | 60 and 160 pieces on the shelves, not 24; more customers, who buy more |
| Axe, pickaxe | 600 each | Trees; stones |
| Better axe, pickaxe | 4000 each | Large trunks; boulders; the rest in half the time |
| Scythe | 1500 | Brambles |
| Sprinkler | 300 | Waters the 8 cells around it, with a well or the pond within 6 cells |
| Well | 800 | Fills the can, and feeds the sprinklers |
| A lot | 2000, each half as much again as the last | As much land as the first, from a menu at its fence |

Sprinklers and wells are built in hoed soil with Enter, and taken back for nothing. All of it takes
about an hour and a half.

**Time stands still** in the menus, in the pages of the stall and of the shop, in the pause and while
the game is closed.

## In the speakers

- **Sounds:** each blow of a tool, water, seeds, the harvest, a plant that ripens, a sale, a purchase,
  the stall's bell, the sprinklers, the pages, what cannot be done. Plants that ripen together are
  heard once, then one now and then.
- **Music:** two tracks that take turns, with a minute of quiet after each, over the birds of the
  morning, always there.
- **Two volumes** in the settings, from 0 to 100: the music's, and that of the effects with the birds.
  In the pause the music is lower; when the window is left all fades to silence, unless the garden
  goes on.

The files are CC0, from Freesound, credited in [`assets/CREDITS.md`](assets/CREDITS.md).

## Gardens and saves

There are three gardens, each in a slot; the title goes on with the one played last. A garden is saved
by itself: every minute, at the pause and on leaving. In the
[player's folder](../README.md#build-and-play):

| File | What it holds |
|---|---|
| `save_1.json`, `save_2.json`, `save_3.json` | A garden: what the farmer carries, the stall, the lots, the cells worked or cleared, the hints told |
| `save_1.backup.json`... | The garden as the last run found it, used when the save cannot be read |
| `save_1.unread.json`... | A save that could not be read, kept |
| `settings.json` | The language, the two volumes, the full screen, the pause for the focus, the slot played last |

A plant is kept by how far it is, not in seconds: other numbers in `tuning.json` leave a garden as it
was. A save the disk refuses is told to the player and tried again.

## Commands

Seedling adds its own to the engine's ([commands.md](../../docs/features/commands.md)); `help` tells
each one in full.

| Command | What it does |
|---|---|
| `seedling.state` | The farmer, the cell in front and what Space does there, the screen with its buttons, what is carried, the stall, the customers |
| `seedling.garden [<x> <y> <width> <height>]` | The cells worked, with wild seeds or an obstacle |
| `seedling.restart <seed>` | A new garden, played at once |
| `seedling.scene <seed>` | A new garden, from its opening scene |
| `seedling.save`, `seedling.load [1\|2\|3]` | Writes the garden; reads one and plays it |
| `seedling.give <plant> <count>`, `seedling.harvest <plant> <count>` | Seeds; pieces to sell |
| `seedling.money <coins>` | The farmer has that much |
| `seedling.tool <can\|axe\|pickaxe\|scythe> <level>` | A tool at a level, 0 none |
| `seedling.building <sprinkler\|well> <count>` | What there is to build |
| `seedling.retune` | Reads `tuning.json` again, the garden left as it is |
| `seedling.language [en\|it]` | The language, for this run |

Where wild seeds appear and what customers want come from the seed: the same one and the same input
play the same garden.

```sh
./build/debug/bin/seedling --listen 7777 --save-dir <scratch folder> &
./build/debug/bin/reborn-cmd 7777 "input.real off" pause "seedling.restart 1" "step 2" \
    "input.tap space" "step 40" "seedling.state"        # the cell in front, hoed
```

## Code

| File | Layer |
|---|---|
| `src/seedling_rules.c`, `seedling_trade.c` | Rules: the garden, the farmer, the customers, a step at a time; what is done at the stall and in the shop, while time stands still |
| `src/seedling_map.c`, `seedling_tuning.c` | The garden's map and the numbers, from their files to the rules |
| `src/seedling_hints.c` | What the farmer says to itself, from the rules' state and events |
| `src/seedling_input.c`, `seedling_page.c` | Input: events → actions, orders and what is held; the menu; the widgets of every page |
| `src/seedling_view.c`, `seedling_art.c`, `seedling_sheets.h` | View: the garden, the camera, a log line for each event; which picture stands for what, and where it is in the images |
| `src/seedling_interface.c` | View: what is over the garden, in the window |
| `src/seedling_title.c`, `seedling_scene.c` | What moves on the title screen; the opening scene, a list of steps |
| `src/seedling_sound.c`, `seedling_music.c` | Sound: which ones a step starts, how loud each group is; the tracks that take turns, the birds |
| `src/seedling_texts.c`, `seedling_names.c` | What the player reads, in the language in use; the names of the commands and the log, always in English |
| `src/seedling_save.c`, `seedling_settings.c` | The gardens and the settings, to JSON and back, then their files |
| `src/seedling_game.c`, `main.c` | Glue: the engine callbacks, when to save, the commands; the entry point |

It uses two modules, `Reborn::Tilemap` for the map and `Reborn::Localization` for the texts.

**The art** is text and code in `art/`: the palette, the figures, the letters, the interface, the map.
`python games/seedling/art/build.py` writes from them the images, the icon, the map in Tiled's format
and `src/seedling_sheets.h`; only who changes the art runs it.

**The texts** are in `assets/texts/`, a file for each language; a key that starts with `@` is a note
for who translates.

## Tests

`tests/` checks every layer without a window, the texts of both languages against the room they have,
and the economy: a whole game played on the real map with the real numbers. `tests/replay/` is the
recorded session ([replay tests](../../docs/features/replay-tests.md)), with numbers of its own, so
that tuning the game changes no reference.

```sh
ctest --preset debug -R "^seedling"
./build/debug/bin/seedling_tests          # all of them in one process
```
