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

## Decision
**A3, B2, C2, D1, E1, F1, G1, H1, I1, J1.** All the numbers are first values, tuned by playing.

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
| Dying | It stands still, its leaves bent | 30 s |
| Dead | The seed is lost; it takes up its tile | Until removed |

  Watered while thirsty or dying, it goes on from where it stopped. Removing a dead plant leaves the
  tile hoed. A ripe plant needs no water and waits to be harvested.
- **Walking:** 72 units a second, four tiles and a half, the same on a diagonal. What meets the solid
  cells is the feet, 10x6 units, not the whole figure: the head passes in front of a fence, and a gap
  of one tile is easy to enter. An axis at a time, so the farmer slides along a wall. A solid cell is
  solid whole: beside an upright fence some units stay empty.
- **Time stands still** while the game is paused, the stall's shop is open or the game is closed.
- **The land:** one map made with Tiled holds the ground, what is solid, the well, the stall and the
  plots for sale. What stands on each tile of the player's land is the game's state, not the map's.
- **The save:** the money, the seeds and the harvest carried, the tools, the plots owned, the
  character, and every tile worked with its plant. It is written while playing: a write may take
  over 100 ms (ADR 0046), so it moves to another thread.
- **The numbers:** `assets/tuning.json`, an object for each subject (`farmer.walk_speed`), read at
  the start. It holds what is tuned by playing: prices, times, speeds. What the art or the
  collisions depend on (the feet's box) stays in the code. Strict JSON, without comments: a unit
  that is not plain is in the key (`grow_seconds`). A key missing, unknown, written twice or out of
  its range is an error. The rules' tests and the replay have numbers of their own: they check the
  code, whatever the game is tuned to.
- **Left for later:** helpers, orders, a greenhouse, seasons, day and night, animals.

## Consequences
- No defeat: what keeps a player is the next purchase, so prices and times matter more than in the
  other games. The rules run without a window, so a whole economy can be played in a test.
- Hundreds of plants on screen: the batched renderer has its user.
- The shop needs lists, panels and prices on screen: the interface comes before it.
- Plants dying makes a garden larger than its owner can water a loss, until the sprinklers: the
  player grows in steps.
- One map, so no scenes; a second area (the greenhouse) would ask for going between maps.
- The window shows whole factors only: at sizes in between, more or less of the garden, not larger
  tiles.
