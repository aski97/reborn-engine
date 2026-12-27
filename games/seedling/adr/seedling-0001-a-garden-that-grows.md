# seedling-0001 — Seedling: a garden that grows

- **Status:** Proposed
- **Date:** 2026-12-20

## Context
Seedling is the third game: a character walks a garden seen from above, plants and waters. Blink and
Orbit are short games a player loses; this one is to be relaxed, a simulator where the garden, the
money and the tools keep growing. Such a game has no natural end: what the first version holds must
be drawn here. The style of its art is chosen here too, as the engine's images, sprites and maps are
built on Seedling's real files.

## Options
**A. What the player plays for**
1. Lives: three plants withered and the game is over. Simple; growing one plant at a time, without
   risk, is the best way to play.
2. Days: each asks for a number of flowers, higher every time. Short games, a difficulty easy to
   tune; a third game of skill and pressure.
3. Growth: no defeat; plants are sold, the money buys better tools and more land. Unlike the other
   two games; needs more content, and a save of the whole garden.

**B. A plant left without water**
1. It stops growing until watered: no loss at all, water is only speed.
2. It stops, then is dying, then is dead and must be removed: time to make up for it, a reason to
   come back and to buy sprinklers.

**C. Where things grow**
1. In beds drawn on the map: little to store, a garden that always looks the same.
2. On any tile of the player's land: the garden is the player's own; each tile has a state, to draw
   and to save.

**D. While the game is closed**
1. The garden stands still.
2. It grows by the computer's clock: something to find on return; trusts a clock the player can
   change, rewards waiting over playing, and plants would die unseen.

**E. The art**
1. Pixel art, tiles of 16x16: many free packs, easy to change; enlarged by whole factors only.
2. Smooth art: any scale; needs mipmaps, and no fitting free pack was found.

**F. How pixel art reaches the window**
1. The camera at a whole zoom (ADR 0035), textures with the nearest filter: exists already, the view
   scrolls by the window's pixels; a turned sprite leaves the art's grid.
2. Everything drawn at a low resolution, then enlarged (ADR 0021): one grid for all, the view
   scrolls in steps of an art pixel (4 at 1280x720); needs offscreen images.

**G. How the farmer moves**
1. Freely, in eight directions — fluid; needs real collisions, and to show which tile is worked.
2. From tile to tile — always on an exact tile, collisions for free; stiff, in a game of walking.

**H. What stops the farmer**
1. The rules' own grid of solid cells, copied from the map: it changes as the game goes on, and the
   rules run without a window.
2. The map, asked at every step, by a function of the tile maps' module — nothing copied; the map
   does not change, while a fence must go when its plot is bought.
3. A physics of boxes in the engine — Hollow's, which needs gravity and thin platforms.

**I. Where the game's numbers are**
1. In a file, and only there: one place that has them, changed without compiling again; the game
   does not start without it.
2. In the code, the file changing some of them: it always starts; two values for the same thing.

**J. A mistake in that file**
1. The game does not start, and says what is wrong.
2. A default in its place, as for a save: a number is changed, nothing happens, nobody knows why.

**K. How the garden's cells are kept in memory** (later the land grows by pieces, on any side)
1. One grid, read through a function that takes any coordinates — the simplest; it becomes the first
   piece when others come, and only what is behind the function changes.
2. Only the cells worked, in a list with a hash map — no edges; two structures to keep in step, and
   the trees of a generated land will ask for pieces anyway.
3. Pieces of a fixed size from now on — ready for land without end; their size, what makes them and
   when they are saved depend on rules not decided yet.

**L. Where a cell is, in the save**
1. Its place in the array — compact; every cell moves when the garden gets wider.
2. A piece and a place in it — follows the garden as it grows; fixes the pieces' size today.
3. Its column and row from the map's top left, negative too, for the cells worked only — true
   whatever side the garden grows on; a piece is found from it with a division.

**M. How far a plant is**
1. The seconds it has grown — a plant half way goes back to a quarter when its time is doubled, a
   ripe one is no longer ripe.
2. A part of the whole, from 0 to 1 — other numbers change how fast it goes on, not how far it is.

**N. How the player says what to do**
1. A menu on the cell each time, with what can be done there — explains itself; forty plants to
   water are forty menus.
2. A bar of tools — fast; the player must know which one is needed.
3. The menu, and its last choice stays in hand: a key does it again on the next cell. Most cells
   ask for one thing only, so the menu would often have one entry, and be opened again to gather
   after watering.
4. A key does what the cell asks for; the menu only where there are several things, and its last
   choice stays in hand. On the wrong cell the key still does something: a seed or a dose lost.

**O. Which cell is worked**
1. The one in front of the farmer, outlined — played with the keyboard alone, as walking is.
2. The one clicked with the mouse — precise; needs how far the farmer reaches, or a walk there.

## Decision
**A3, B2, C2, D1, E1, F1, G1, H1, I1, J1, K1, L3, M2, N4, O1.** All the numbers are first values,
tuned by playing.

- **The loop:** hoe a tile, plant, water, harvest, sell at the stall; the money buys seeds, tools,
  land. The watering can holds a few doses and is filled at the well. Wild seeds, carrots, appear in
  the meadow for free: who runs out of money can always start again.
- **Each purchase removes a toil and uncovers a larger one:**

| Stage | What limits the player | What is bought |
|---|---|---|
| By hand, a tile at a time | The water | A larger can |
| Tools that work several tiles | The space | More land |
| Sprinklers that water by themselves | What a plant is worth | Dearer seeds |

- **Plants:**

| Plant | Seed | Sold for | Grows in |
|---|---|---|---|
| Carrot | 5 | 12 | 40 s |
| Tulip | 20 | 55 | 90 s |
| Pumpkin | 100 | 300 | 4 min |

- **Water**, for a plant not yet ripe:

| State | What happens | Lasts |
|---|---|---|
| Watered | It grows | 30 s a watering |
| Thirsty | It stands still | 60 s |
| Dying | It stands still, darker | 30 s |
| Dead | The seed is lost; it takes up its tile | Until removed |

  Watered while thirsty or dying, it goes on from where it stopped. Removing a dead plant leaves the
  tile hoed. A ripe plant needs no water and waits to be harvested. A seed just planted is thirsty:
  the soil is dry.
- **What a cell keeps:** the plant, how far it is (0 to 1), the seconds since it was watered (a seed
  just planted begins where a watering ends); thirsty and dying are worked out from these. Dead is
  kept: other numbers do not bring a plant back, nor water one.
- **Working a cell:** hoe, water, gather (what is ripe, what is dead, wild seeds), plant one of the
  three; at the well, fill the can. The rules take an action and find the cell themselves;
  what cannot be done does nothing, and the outline of the cell says it before.
- **Space and the menu:** Space does the last choice if the cell takes it; or else the only thing that
  can be done; with several (today, the seeds in hoed soil) it opens the menu. A corner of the window
  says first what it would do. Enter opens the menu again, to change seed; with one thing to do it
  does it, as Space. The menu lists what the cell is for, beside it; what has run out stays, disabled,
  so that no entry changes place. No key for each tool or seed: it does not hold with more crops.
- **The interface** is half as large as the garden's pixels, rounded up to a whole factor: it covers
  less of the garden.
- **Wild seeds** appear one at a time on a free cell of the meadow, up to a few; the farmer also
  starts with some of each kind.
- **Walking:** 72 units a second, four tiles and a half, the same on a diagonal. What meets the solid
  cells is the feet, 10x6 units, not the whole figure: the head passes in front of a fence, and a gap
  of one tile is easy to enter. An axis at a time, so the farmer slides along a wall. A solid cell is
  solid whole: beside an upright fence some units stay empty.
- **Time stands still** while the game is paused, the menu or the stall's shop is open, or the game is
  closed.
- **The land:** one map made with Tiled holds the ground, what is solid, the well, the stall and the
  plots for sale. What stands on each tile of the player's land is the game's state, not the map's.
- **The save:** the money, the seeds and the harvest carried, the tools, the plots owned, the
  character, and every tile worked with its plant, by column and row (`{"x": 20, "y": 14, "plant":
  "carrot", "grown": 0.4, "dry": 12.5}`). It is written while playing: a write may take
  over 100 ms (ADR 0046), so it moves to another thread.
- **The numbers:** `assets/tuning.json`, an object for each subject (`farmer.walk_speed`), read at
  the start, and again by a command, the garden left as it is. It holds what is tuned by playing:
  prices, times, speeds. What the art or the collisions depend on (the feet's box) stays in the
  code. Strict JSON, without comments: a unit that is not plain is in the key (`grow_seconds`). A
  key missing, unknown, written twice or out of its range is an error. One table in the code
  describes each number (key, place, limits); a JSON Schema beside the file says the same to a text
  editor, and a test keeps the two equal. The rules' tests and the replay have numbers of their own:
  they check the code, whatever the game is tuned to.
- **Left for later:** helpers, orders, a greenhouse, seasons, day and night, animals.

## Consequences
- No defeat: what keeps a player is the next purchase, so prices and times matter more than in the
  other games. The rules run without a window, so a whole economy can be played in a test.
- Hundreds of plants on screen: the batched renderer has its user.
- The shop needs lists, panels and prices on screen: the interface comes before it.
- Plants dying makes a garden larger than its owner can water a loss, until the sprinklers: the
  player grows in steps.
- The map in Tiled may grow to the right and down, never to the left or up: it would move every
  saved cell. New land goes beside it.
- One map, so no scenes; a second area (the greenhouse) would ask for going between maps.
- The window shows whole factors only: at sizes in between, more or less of the garden, not larger
  tiles.
