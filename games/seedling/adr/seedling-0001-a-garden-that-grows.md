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
   does not change, while a fence must go when its lot is bought.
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

**P. How the land is divided**
1. Plots drawn on the map wherever there is room: each a case of its own, fields far apart.
2. Lots all of one size, on a grid that starts from the player's land: known by column and row,
   those made by hand and those generated later.

**Q. A lot not bought yet**
1. Open: one walks in it, nothing can be done there. Why not must be explained.
2. Fenced: seen from outside, never entered. The fence drawn by the game around what is closed, not
   on the map: it goes when the lot is bought, and a generated lot has one too.

**R. New land, once it is there**
1. Ready to be hoed: only money stands between the player and a larger garden.
2. Covered with weeds, trees and stones, each cleared with its own tool: a goal before the first
   purchase too, and tools worth buying; more to draw, and slow if there is too much of it.

**S. How long a job takes** (hoeing, planting, watering, gathering, filling the can, clearing)
1. No time: pressed and done. Work is only the walk between two cells.
2. As long as the key is held: direct; tiring with tens of plants.
3. Pressed, and the farmer stands still until the end: simple; a mistake on a tree costs seconds.
4. Pressed, and another direction interrupts it: comfortable, a mistake can be left; one rule more.

**T. How the harvest is sold**
1. At once, from a menu at the stall: simple and clear; the stall is only a button.
2. Put on the stall's shelves, and bought by customers who come on foot: the garden is alive, the
   stall has a purpose; characters to draw, a pace to tune.
3. Both, at once for less: a choice between money now and more later; two ways to balance.

**U. Space during a job**
1. Ignored, and only a press counts: the simplest; a row asks for a press in time at every cell, in
   front for 0.22 s only.
2. Remembered, and done after the job: three quick presses hoe, plant and water a cell; one too many
   opens the menu or plants, and a row is no easier.
3. Ignored, but held it does the same work again at the next cells: a row is worked by holding two
   keys, a single press still does one job; one rule more in the input.

**V. The tools the farmer has** (saved)
1. A level for each: 0 without it, 1 the first, 2 a better one: the shop raises a number.
2. A yes or no for each object, the axe and the better axe: every improvement is a new entry, and a
   better axe without the first one a state to refuse.

**W. The actions that clear**
1. One, "clear", the tool told by the obstacle: a held Space goes from weeds to a tree.
2. One for each tool (pull, chop, break, mow): a held Space goes on with the same tool only.

**X. How the player learns that something is missing**
1. In the corner of the window, before Space: said in full, far from where one looks.
2. In a bubble over the cell, when Space is pressed: where one looks, known only by trying.
3. Both.

**Y. Whose art, and in what style**
1. Kenney's sheets, with some tiles of ours: there already; what the game needs next (crops,
   customers, a farmer who works) is in no pack, and has to be drawn like theirs.
2. Ours, no outline, pastel: restful; plants and weeds are lost on the grass, and their state is what
   the player looks at.
3. Ours, small figures with an outline almost black: the clearest, and the most like what there was.
4. Ours, warm colors, each thing outlined in a darker shade of its own: clear on the grass, softer
   than black; more work for each drawing.

**Z. How tall things are**, on cells of 16x16
1. No more than a cell: nothing is ever hidden; no room for a farmer who works, a tree is a bush.
2. The farmer 24, the trees up to 34, the buildings as they need: a figure hides what is right behind
   it.

**AA. Where the art is changed**
1. In the images, with an editor: made for hands and eyes; who changes them here works on text.
2. In text and code, the images written by a script: a pixel, a color, a cell of the map is a line
   changed and seen in a diff; a script to keep, and the images are not to be touched by hand.

**AB. What the interface is made of**
1. Paper, cream with a thin dark outline: the easiest to read; a large page is bare.
2. Wood, a frame of planks around paper: like the stall and the fences; around a small box the frame
   takes the room of what is inside.
3. Dark soil with light letters: close to the plain boxes there were; heavy in a relaxed game.
4. Wood for a page that is all there is to look at (the shop, the title, the pause), paper for what
   lies over the garden (the menu, the corner, the bubble): two panels to draw.

**AC. What a customer buys**
1. Any piece on the shelves: the simplest; only the dearest plant is worth growing (three sales in
   four, in a model of the economy), and the last purchases come too fast.
2. One kind, decided before coming, the dear ones seldom: every plant is worth growing; a rule more
   to make plain. Hay Day's visitors do so.

**AD. When it is not on the shelves**
1. The customer takes something else: nobody leaves without, and what they want matters less.
2. The customer goes, and shows what was wanted; nothing else is lost: it tells what to plant.

**AE. Who sets the price**
1. The game, fixed.
2. The player, by the customers' faces, as in Moonlighter: a game of its own, with its screen.
3. The game, lower as more of the same is sold, as in Graveyard Keeper: asks for variety as AC2
   does, but punishes who sells a lot.

**AF. In what order the garden grows**
1. Tools and land, then sprinklers: by hand a farmer keeps 24-40 cells watered, and more are free from
   the start, so land would be bought that nobody can work.
2. Water first, then land, when there is a use for it.

**AG. Better cans**
1. One larger, later one that waters several cells: two kinds of purchase, each felt a little.
2. Each one both larger and wider, as Stardew Valley's: fewer purchases, each felt at once.

**AH. When the stall sells**
1. Always: customers come from the first second, to shelves nobody has filled yet.
2. By itself, when there is something on the shelves: nothing to decide.
3. When the player opens it, until the player closes it: after the first time there is no reason to.
4. When the player opens it, until all is sold or the player closes it: grow, prepare, open, sell.

**AI. Who passes by a closed stall**
1. Nobody: calm, but nothing says that it can be opened.
2. Now and then someone, who stops, says that it is closed and will come another time: it tells that
   people are waiting. Nothing is lost by it.

**AJ. How the harvest goes on the shelves**
1. All that fits, with Space, a piece of each kind in turn: quick, nothing to choose.
2. A small menu, as the seeds': fill, open. Little work, still nothing to choose.
3. A page of the stall, its places on one side and the harvest on the other, piece by piece, with a
   button that fills it and one that opens: with few places what is shown matters. The page can hold
   what is bought too.

**AK. What a plant gives**
1. A piece: simple; a seed for a fruit, and a dozen cells give all that the customers can buy.
2. Some pieces, a number for each plant, sold for less each: a harvest that is seen to be one, and
   more to put on the shelves.
3. A number drawn each time: surprises; what a seed is worth is harder to understand, and to tune.

**AL. How much a customer buys**
1. A piece: simple; the stall sells one every 8 seconds, however much is grown.
2. Some of its kind, more at a larger stall, or what there is: a larger garden has who buys what it
   grows.

**AM. Where seeds and tools are bought**
1. In a page of the stall: a single place; who sells flowers also sells axes.
2. In a shop, a building of its own beside it: each has one purpose, and the map tells which.

**AN. What the shop shows**
1. Only what can be bought now: short; nothing says what to earn for.
2. All there is, what is locked with what unlocks it: goals from the first minute; a long page when
   the wares are many.

**AO. How a plant is unlocked**
1. With its first seed: one price, no difference between a plant and a seed.
2. Paid once, then its seeds have their own price: a purchase that is felt.

**AP. How a better can waters**
1. The cells before the farmer, one behind the other: waters what is out of reach.
2. The cell in front and those beside it, 3 then 5: a row is watered walking along it.

**AQ. The price of a lot**
1. The same for all: the last costs nothing beside what is earned by then.
2. More for each one bought, whichever it is: a goal each time, no order to follow.

**AR. How a lot is bought**
1. With Space at its fence, at once: a press too many spends all there is.
2. From a menu there with one entry, its price: a press more, for something that cannot be undone.

**AS. What the seeds' menu and the bar show**
1. Every plant unlocked, what has run out disabled: no entry ever changes place; with ten plants
   most of it is of what is not there.
2. What the farmer has, and in the bar the seed chosen last too, when it runs out: short however many
   plants there will be; the entries move as the seeds run out.

**AT. How the shop's wares are arranged**
1. A single list that scrolls: nothing hidden; eight rows all alike already, twice as many with wells,
   sprinklers and more plants.
2. The same list, a heading for each category: all seen together; it grows as much.
3. A tab for each category, in a row over the wares: a short page however many there will be; a press
   to see the others, and room for four or five tabs.
4. The categories in a column at the left: room for ten; the rows lose the width they need in a small
   window.

**AU. Where a sprinkler has its water from**
1. Nowhere, it waters wherever it is: simple; once there are a few, a well is worth nothing.
2. A well or a pond within some cells: where to build is a choice, and wells have a second use; a
   rule more to make plain.

**AV. How something is built**
1. In a mode of its own, a cursor on the garden: made for large things; another screen to learn.
2. As a seed is planted: bought, carried, put in hoed soil from the same menu. Nothing new to learn.

**AW. What was built in the wrong place**
1. Stays there: a mistake costs its price.
2. Is taken back for nothing, from a menu: the garden can be laid out again as it grows.

**AX. What a lot is for**, when the first land has more cells than are needed
1. Soil of its own, better or for other plants: a reason that is felt; a rule more, and more to draw.
2. More room, because it runs out: larger stalls sell more, the plants worth more take longer, the
   first land is half under trees, stones, trunks and boulders. Only numbers and the map change.

**AY. How many gardens are saved**
1. One: who opens the game goes on with a press; another begins in its place, after a question.
2. A few, each in its slot: another is tried without losing one, or several people play on one
   computer; a page more to draw.

**AZ. How a plant's thirst is saved**
1. The seconds since it was watered: what the rules keep; with a watering that lasts longer from the
   next version, the thirsty plants would be watered by reading the file.
2. Its condition and how much of it has passed, from 0 to 1, as its growth: other numbers change how
   fast it goes on, never where it is.

**BA. When the game saves**
1. When the player asks: known from old games; who forgets loses an evening.
2. At each thing done: nothing is ever lost; hundreds of writes for a row of plants.
3. Each minute of play, when the pause opens and on leaving: a power cut takes a minute at the most.

**BB. When the save cannot be read**
1. A new garden: simple; a damaged file costs hours of play.
2. The save of the run before, copied at the start once it has been read whole, and the title says
   so. A damaged file never takes the good copy's place.

**BC. What is behind the title**
1. A picture made for it: the same for all, and one more to draw.
2. The player's own garden, seen by a camera that goes slowly around: what was grown is what
   welcomes. The rules stand still: nothing grows, nothing dies. A garden nobody has touched the
   first time.

**BD. The language, before the player chooses one**
1. The system's, found again at each start; the file has a language only once the player chose it: who
   changes the computer's finds the game changed too.
2. The system's, written at the first start: the game stays in it whatever the computer does.

**BE. A save the disk refuses**
1. A notice over the garden until a save succeeds, tried again by itself: the player goes on, and
   knows. Leaving the garden waits for the disk, and asks when it refuses.
2. A page that stops the game: it cannot be missed; nothing is lost yet, and it would come back at
   each try.

**BF. What becomes of the file that was not read**
1. The next save takes its place: nothing more to keep; a good file, of a later version of the game,
   is lost by opening an older one.
2. It is kept beside the others as `save_<slot>.unread.json`, the last one: one file more, which who
   helps the player can look at.

**BG. How the opening scene goes on**
1. By itself, and Space skips it whole: nothing to learn; who reads slowly finds the words again in
   the pause.
2. Space goes to the next line, Esc skips: each at its own pace; what moves stops and waits.

**BH. How the scene is written**
1. By its time alone, as the title: a longer line moves all that comes after it, each to be corrected.
2. A list of steps, one after the other or together, each as long as it takes: a line changed moves
   the rest by itself.
3. The same list in a file: tuned without compiling; a format to define for a scene of 13 steps.

**BI. The stall shut for years**
1. A drawing of its own, gray and overgrown, that gets its colors back: the change is seen.
2. The closed stall there is: nothing to draw; only the words say that it was abandoned.

**BJ. Where the words are**
1. In a box at the top of the window, a narrator's: the hints will have the same place.
2. In bubbles over who is there: livelier, but it is not they who speak.

**BK. A game closed during the scene**
1. Nothing is saved until it is over: it is seen again, and the garden there was is lost only when the
   new one is played.
2. The new garden is saved at once: simple; the scene is not seen again.

**BL. Where a garden is chosen**, when there are a few
1. On a page opened from the title, which goes on with the one played last: who has one garden goes
   through nothing more.
2. On the title: a page less; a longer menu, and a choice each time.

**BM. The files of a few gardens**
1. One each, by the slot's number, with a copy of its own: a damaged one leaves the others.
2. One with all of them: damaged, they are all lost.

**BN. How the one played last is known**
1. Its slot in the settings; when it has no garden, the first slot that has one.
2. A date in each save: it could be shown too; it is as right as the computer's clock.

**BO. How a slot is freed**
1. A new garden begins in its place, after a question.
2. Emptied too: the engine has no function that removes a file, and the player gains nothing more.

**BP. Where it is kept which hints were told**
1. In the garden's save: three people on three gardens have each their own; who begins a second garden
   sees them again.
2. In the settings: once on a computer; whoever plays there next has none.

**BQ. When a hint leaves**
1. After some seconds: simple; it may stay when what it says is done already.
2. When it is done, or after some seconds.
3. With a key: surely read; it interrupts a game that wants to be relaxed.

**BR. Who gives the hints**
1. The words alone, as in the opening scene: still a narrator.
2. The farmer, its portrait beside them: it is clear who speaks, and the drawing is there already.

**BS. How the farmer turns to another cell without leaving its own**
1. A short press turns, a longer one walks: nothing to learn; who stands sets out a little later
   another way.
2. A key held to turn: no wait; it has to be found and remembered.
3. Steps of a whole cell: exact; the whole walk is another.

**BT. The window left but still in sight**
1. It pauses, always: nothing dies unseen; who keeps the garden beside other work cannot.
2. It pauses unless the player turns it off in the settings.

**BU. When customers ask for a plant**
1. As soon as it is unlocked: at once; half of them leave without the tulips that are still growing,
   and unlocking makes the player poorer.
2. While it is on the shelves: nearly nobody leaves without; what is grown no longer matters.
3. From the first one gathered, more often with each piece until as much as it can be: the saves
   count the pieces.
4. Some time after it is unlocked: the first problem again, later, for who has none yet.

**BV. Watering a plant that is still wet**
1. It starts its time again: nothing to learn; a dose is spent, and nobody sees for what.
2. It is refused, with the reason: the drop says when to water, and no water is lost.

## Decision
**A3, B2, C2, D1, E1, F1, G1, H1, I1, J1, K1, L3, M2, N4, O1, P2, Q2, R2, S4, T2, U3, V1, W2,
X3, Y4, Z2, AA2, AB4, AC2, AD2, AE1, AF2, AG2, AH4, AI2, AJ3, AK2, AL2, AM2, AN2, AO2, AP2, AQ2,
AR2, AS2, AT3, AU2, AV2, AW2, AX2, AY2, AZ2, BA3, BB2, BC2, BD1, BE1, BF2, BG1, BH2,
BI1, BJ1, BK1, BL1, BM1, BN1, BO1, BP1, BQ2, BR2, BS1, BT2, BU3, BV2.**
The numbers are tuned with a whole game played in a test.

- **The loop:** hoe a tile, plant, water, harvest, sell at the stall; the money buys seeds, tools,
  land. The watering can holds a few doses and is filled at the well. Wild seeds, carrots, appear in
  the meadow for free: who runs out of money can always start again.
- **Each purchase removes a toil and uncovers a larger one:**

| Stage | What limits the player | What is bought |
|---|---|---|
| Carrots alone | What a plant is worth | The tulip's seeds, later the pumpkin's |
| By hand, a tile at a time | The water | Two better cans, each larger and wider |
| More harvest than room for it | The stall | A larger one: more shelves, more customers |
| All the cells a farmer can water | The farmer's time | Sprinklers, and wells to feed them |
| The clean soil all worked | The trees, the stones, the space | An axe, a pickaxe, more land |

- **Plants:**

| Plant | Unlocked for | Seed | Gives | Sold for, each | Grows in |
|---|---|---|---|---|---|
| Carrot | - | 5 | 3 | 4 | 40 s |
| Tulip | 150 | 12 | 2 | 28 | 150 s |
| Pumpkin | 1500 | 40 | 2 | 90 | 8 min |

- **What else is bought:**

| | Price | What it does |
|---|---|---|
| Better can | 250 | 24 doses in place of 8, 3 cells side by side |
| Best can | 2000 | 60 doses, 5 cells |
| Larger stall | 500 | 60 pieces, not 24; a customer every 5 s, not 7, for up to 5, not 3 |
| Largest stall | 3500 | 160 pieces; a customer every 3 s, for up to 8 |
| Axe, pickaxe | 600 each | Trees; stones |
| Better axe, pickaxe | 4000 each | Large trunks; boulders; the rest in half the time |
| Scythe | 1500 | Brambles |
| Sprinkler | 300 | Waters the 8 cells around it |
| Well | 800 | Fills the can, and feeds the sprinklers up to 6 cells away |
| A lot | 2000 | Half as much again after each one bought |

- **The whole game, played in a test** by a player that is never distracted, on the game's map and with
  its numbers: all is bought in 66 to 73 minutes, so about an hour and a half for a person, and the
  longest wait between two purchases is of 5 to 8. What it showed, and what was changed for it:
  - Land did not run out: 40 cells grew all that was sold. Now more pumpkins are asked for, which
    take land and little work, and the first land has 69 clean cells and 57 that ask for better tools.
    Without the lots it runs out around the fiftieth minute, and about 100 cells are sown at the most,
    in place of 140 or more.
  - The farmer's time is then the limit. That is what sprinklers are worth: after an hour and a half
    the garden has earned from 1.4 to 1.7 times what it does without them, their cost taken away.
  - The lots do not pay back in that time: with the better tools the first land alone earns about as
    much. They are room, not more money; new crops may change this.
  - Hoeing takes 2 minutes in a hundred: a hoe that works several cells is not missed.

- **Water**, for a plant not yet ripe:

| State | What happens | Lasts |
|---|---|---|
| Watered | It grows | 60 s a watering |
| Thirsty | It stands still | 75 s |
| Dying | It stands still, darker | 45 s |
| Dead | The seed is lost; it takes up its tile | Until removed |

  Watered while thirsty or dying, it goes on from where it stopped; still wet, it takes no water.
  Removing a dead plant leaves the tile hoed. A ripe plant needs no water and waits to be harvested.
  A seed just planted is thirsty: the soil is dry.
- **What a cell keeps:** the plant, how far it is (0 to 1), the seconds since it was watered (a seed
  just planted begins where a watering ends); thirsty and dying are worked out from these. Dead is
  kept: other numbers do not bring a plant back, nor water one.
- **Working a cell:** hoe, water, gather (what is ripe, what is dead, wild seeds), plant one of the
  three, build, take back what was built, clear an obstacle; at a well, fill the can; at a lot, buy
  it. The rules take an action and find the cell themselves; what cannot be done does nothing, and
  the outline of the cell says it before. What is done in a page, at the stall and in the shop, is
  an order: it takes no time and needs no cell.
- **A wide can** waters what is thirsty of the cell in front, if a plant grows there, and of the
  nearest beside it, as long as there is water: a dose a plant, none where nothing is thirsty. The
  cells it would water are outlined.
- **A sprinkler** waters the eight cells around it every 6 seconds, all of them together, if there is
  water within 6 cells on both axes: the well, one built, the pond once its lot is bought. The farmer
  walks over it. Built where there is none it would do nothing, so it is refused there; one left dry,
  its well taken back, stays and shows a drop. The cells it waters, or a well feeds, are framed before
  it is built, in orange where it cannot be. **A well** built is as the map's: solid, it fills the can;
  the farmer steps back from it, whose feet may already be in its cell.
- **Building:** in hoed soil with nothing in it, from the menu, after the seeds. Never with a single
  Space, and neither is taking back: a press too many must do neither. The soil stays hoed.
- **Space and the menu:** Space plants the last seed chosen if the cell takes it; or else does the
  only thing that can be done; with several (the seeds in hoed soil), or for a lot, it opens the
  menu. At the stall and at the shop it opens their page. A corner of the window says first what it
  would do. Enter opens the menu again, to change seed; with one thing to do it does it, as Space. The
  menu lists what the cell is for, beside it. No key for each tool or seed: it does not hold with more
  crops.
- **The interface** is half as large as the garden's pixels, rounded up to a whole factor: it covers
  less of the garden. Its letters are ours too, strokes two pixels wide: with one they are lost beside
  figures that have an outline. On paper they are brown as the outlines, lighter for what cannot be
  had now; what is chosen is orange. The frames are cut in nine, so their details are in the corners:
  along a side they would become stripes. The bubble and the bar of a job are in the garden, and have
  its pixels.
- **Always on screen:** the money and the water at the top left, the seeds, what is to be built and
  the harvest at the bottom, only those there are and the seeds chosen last: nearly empty at first,
  it grows with the garden. The middle of the top is the hints'.
- **Turning:** who stands and is told another direction turns at once, and walks after 0.12 s; who walks
  already turns without a wait. In a tenth of a second the farmer walks nearly half a cell, enough to
  change the one in front.
- **Wild seeds** appear one at a time on a free cell of the meadow, never behind a tree, up to a
  few; the farmer also starts with some, of carrots only: the others are the first things to buy.
- **Walking:** 72 units a second, four tiles and a half, the same on a diagonal. What meets the
  solid cells is the feet, 10x6 units, not the whole figure: the head passes in front of a fence,
  and a gap of one tile is easy to enter. An axis at a time, so the farmer slides along a wall;
  where only a side of the feet meets a corner, it goes round it. Not where it has come to use the
  stall, the shop or a well, more than barely before it: there it stops, and works that one if the
  cell ahead has nothing to do. A solid cell is solid whole: beside an upright fence some units stay
  empty.
- **A job takes its time**, from less than half a second (planting) to a few seconds (a tree), and
  does its effect at the end: interrupted, it costs nothing and starts again from the beginning. A
  direction pressed after it began interrupts it; one already held does not, and the walk goes on
  when it ends. Space held does the same work again, never another, at each new cell that takes it,
  so a row is worked without stopping. Where it was just finished it does not, or a plant would be
  watered again as soon as it thirsts, with nobody asking; where it was interrupted it does, or a
  row begun with Space a moment before the direction would miss its first cell. Pressed where there
  is nothing to do, and held, it takes the first work it comes to, never a menu or a page: found by
  playing, a row begun a cell too early was left as it was. The garden goes on
  meanwhile: a job that its cell no longer takes (the plant died under the water) ends without
  effect.
- **A job is seen in the farmer:** the body has two poses for each way, arms raised and blow struck,
  and the tool is a picture of its own in its hands, so a new tool, or a better one, asks for no new
  figure of the farmer. It turns by a quarter, never by less: pixels stay whole. A job is a whole
  number of blows, about two a second, whatever its time is tuned to; the last lands at its end, and
  what is hit shakes. Only a job of a second or more has a bar.
- **The wind** crosses the garden in a wave: the plants watered or ripe, and the weeds, lean a pixel as
  it passes. The thirsty, the dying and the dead stand still, so the movement too says who wants
  water. It goes by the game's steps: with the menu open it stops, and a replay shows it the same.
  So does the pond's water, whose tiles are animated in the map, as Tiled does.
- **Obstacles**, on the player's land and in the lots, where the map puts them: a layer of the map
  for each kind, copied into the rules' cells. What is cleared does not grow back.

| Obstacle | Cleared with | Where |
|---|---|---|
| Weeds | Bare hands | Everywhere |
| Trees | The axe | The player's land, lot 1 |
| Stones | The pickaxe | The player's land, lot 2 |
| Large trunks | A better axe | The player's land, lot 1 |
| Boulders | A better pickaxe | The player's land, lot 2 |
| Brambles | The scythe | Lot 3, around the pond |

  Weeds are walked through; the others are solid, and can close off a part of the land. The well,
  the stall and some clean soil are reached from the start, so nobody is stuck without money.
  Clearing gives space only, for now: wood and stone come later. Each takes one cell, and a time of
  its own. The trunks and the boulders on the player's land show from the start what better tools are
  for.
- **What is missing:** the rules say it for an action whose cell is right (the tool or a better one,
  water, seeds, money). The outline of the cell is then orange, the corner of the window reads
  "needs an axe", and Space shows the thing in a bubble beside the cell for a second. So does Enter.
  Each level of a tool has its picture: the bubble shows what to look for in the shop, so for a
  large trunk the first axe, to who has none: the better one is sold after it.
- **The hints** say what to do, the farmer talking to itself at the top of the window while the
  garden goes on. Once each, for what is new: the keys (until a cell is hoed: nothing else names
  them), the first plant to water, the first one dying, the first harvest, the shelves filled with
  the stall closed, the first coins, the second kind of seeds. Twice each, for what is refused: a
  tool, water, seeds, money, a sprinkler far from water. One at a time: a refusal comes first, as it
  answers what was just asked, and the one it covers is told again after 4 seconds. A plant that
  dies comes before all but the empty can. Each leaves when it is done or after 8 seconds. They are
  told by how the garden is, not by what happened: what the player did already is not explained. How
  often each was told is in the save, by name: `"hints": {"keys": 1, "water": 2}`. The rules know
  nothing of them.
- **Where nothing can be done** Space says why, in the bubble and, as long as it lasts, in the
  corner: "not your land" (the meadow, the path, the wood), "no room for more water", "already
  watered". Only when asked, or the words would follow every walk in the meadow; the outline stays
  pale, as orange means that something can be got. Nothing is said of the other buildings. What can
  be worked is seen first: the land and the lots are dry grass, the meadow green and full of flowers.
- **Time stands still** while the game is paused, the menu, the stall's page or the shop's is open, or
  the game is closed.
- **The art:** `art/` has the palette, the figures, the letters, the interface and the map as text, a
  character a pixel or a cell, and what is drawn by code, the ground's tiles, the trees, the
  buildings. `art/build.py` writes the images, the icon, the map in Tiled's format and
  `src/seedling_sheets.h`, the pictures' names, the font's characters, measures and colors, the
  frames' cuts for the code: no cell is counted by hand. It needs Python alone, and only who changes
  the art runs it: what it writes is in the repository. What is of many sizes, the props and the
  interface's pieces, is in an atlas, its places in that header and not in a file: nobody tunes them,
  and a wrong name does not compile. The rest stays in cells, for the animations and the map; there a small
  copy of each prop, in a cell, says which one stands.
- **What covers what:** the ground and the hoed soil first, then what stands, row by row from the
  far one, the farmer and the customers among them: behind a tree they are covered, in front they
  cover. Over everything what must always be read: the drops of the thirsty plants, the outline of
  the cell in front, the bar, the bubbles, the lots' prices. The trees that stay alone in the meadow
  are pines, never those to chop. The wood is made of single trees, low where it closes the land
  from below, so that nothing is hidden there.
- **The land:** one map in Tiled's format, 64x48, holds the ground, what is solid, the well, the
  stall, the shop, the obstacles and the lots for sale. What stands on each tile of the player's land
  is the game's state, not the map's. The meadow, the well, the stall and the shop are along the
  north, so that the land can grow on the other three sides without end:

```
 wood |  meadow     well stall shop  barn  | wood
 -----+-----------+-----------+------------+-----
      |  lot 1    | the land  |  lot 2     |
      |  (-1, 0)  | (0, 0)    |  (1, 0)    |
 -----+-----------+-----------+------------+-----
      |           |  lot 3    |            |
      |           |  (0, 1)   |            |
```

  A lot is 16x12 cells, nearly what a window shows, as the player's own land. The three are made by
  hand; the next will be generated, in place of the wood.
- **Customers** are in the rules, not only drawn: each comes, stops at the stall, buys what it came
  for or not, pays and goes, the same in a test, in a replay and on screen. They walk along the
  path, which is straight, with nothing to go around. Each wants one kind among those the farmer has
  gathered, by how much it is asked for: carrot 35, always; tulip from 10 to 35 and pumpkin from 10
  to 30, as the pieces gathered go from the first to a hundred. Fewer leave without in the ten
  minutes after the tulips, 5 in a hundred and not 21, or 13 and not 31 for a slower player; asking
  for more than a hundred pieces only sells less. One comes every 7 seconds while the stall is open,
  every 45 while it is closed, the first sooner. Whether it is open counts when they have looked,
  not when they come: who set out to a closed stall buys if it was opened meanwhile, and who finds
  it closed says so and goes. When what is wanted is not there, nothing is lost but the sale. The
  numbers that draw what they want are not those of the wild seeds: tuning the customers moves no
  seed. They stop at the last cell of the stall, so as not to hide the farmer. Who each one looks
  like is not in the rules: the drawing takes it from how many came before.
- **The stall** is closed when a game starts. The player fills its shelves and opens it; it closes with
  the last piece sold or taken back, or when the player says so, and keeps what is on it. Empty, it
  does not open.
  Its page has a row for each plant, its harvest on one side and its shelves on the other: a press
  moves a piece, a button fills with a piece of each kind in turn. It opens on the next thing to do, so
  the same key opens the page, fills and opens the stall; it never comes to "close" by itself: filled
  again while it sells, the same key leaves. The shelves hold 24 pieces, a minute and a
  half of customers: long enough to work in the garden meanwhile. Open, its pieces are seen on it,
  twelve at the most, some of each kind; closed, the awning is rolled up and boards hide them.
- **The shop** is the building beside it. Its page has a row for each ware: the seeds of a plant or
  what unlocks them, by one and by five; the stall; the sprinkler and the well; each tool, whose row
  becomes the better one once it is bought. What is too dear can still be reached and read: how many
  coins are missing is a goal too. They are in three tabs: seeds; tools; garden, for the stall and
  what is built. It opens on the seeds, what is bought most often, and is as large in all three, so
  that nothing moves from one to the other. Q and E change tab from any row, as the arrows are for
  the wares. After a purchase the keys stay on the same button; when a ware has nothing more to buy
  they go to the tab, where a Space too many spends nothing.
- **Signs**, in English whatever the game's language: over the stall and the shop, one that says
  whether the stall is open, a board with what is sold, two posts along the path. Their letters are
  drawn in the art, three pixels wide, not the interface's.
- **Water** is taken at any cell marked as a well: the pond in lot 3 is one, larger.
- **The save:** the money, the seeds and the harvest carried, the pieces gathered of each plant,
  what is on the shelves, whether the stall is open and how large it is, the plants unlocked, the
  tools, the sprinklers and wells carried, the lots owned by column and row, the character, and
  every tile worked or cleared with its plant or what is built there, by column and row: `{"x": 30,
  "y": 20, "hoed": true, "plant": "carrot", "grown": 0.4, "condition": "thirsty", "part": 0.13}`.
  Not the customers on the road, nor a job half way. What is missing is as in a new garden, and so
  is what cannot be: a count over the most, a carrot in the wood. Only the pieces gathered are not:
  in a garden from before they were counted, a plant unlocked is asked for as much as it can be, as
  it was. A file of a later version of the game is not read, but kept (BF); one that another program
  holds open is tried again for about a second. The save is written while playing, by the engine's
  thread, as the disk may take over 100 ms (ADR 0046); preparing it takes about 3 ms with 600
  plants.
- **The title:** the game's name grows from the soil letter after letter over the garden, where the
  camera goes around, people pass on the road, butterflies fly and clouds cast their shadow. All of
  it goes by the screen's time alone: the rules know nothing of it. It continues the garden
  played last, or begins the first; then the camera glides to the farmer.
- **The gardens** are three, each in a slot, on a page from the title: a line for each, its coins and
  its lots, that plays it or begins one where there is none; beside it "start again", asked twice, as
  one in the place of a save that cannot be read. A garden the disk refused is in memory alone:
  another is not opened until it is saved, and the page says so; begun again in its own slot, it is
  lost as the scene starts, as nothing else holds it.
- **The opening scene**, about 18 seconds before a new garden: the stall gray and overgrown, an
  elder who slows down, looks and goes on, the farmer who comes the other way, pulls the weeds and
  gives it back its colors, then turns to the land. The stall stays closed: opening it is the
  player's, the first thing to aim for. The rules stand still, and the farmer ends where they have
  it, so who skips it, with Space or Esc, plays the same garden. It waits while the window is left,
  whatever the settings say, or the garden after it would be played, and saved over the old one,
  with nobody there. Its steps are a table in the code; how many seeds there are comes from the
  tuning. Under the title of who has no garden yet the stall is the abandoned one. Its four lines
  are in the pause too, a page of their own.
- **The pause** opens with Esc, and when the window loses the focus or is minimized: plants would die
  while nobody looks. The pause for the focus can be turned off in the settings
  (`"pause_unfocused": false`): then they may die in sight. A click beside it does not close it: it
  may be the one that comes back.
- **A garden saved** is told by a disk in a corner, for a moment, once the system has it written; words
  every minute would tire. The pause says it in words: it is where who wants to stop looks.
- **A save that fails** is told over the garden, and tried again after ten seconds of play instead of
  a minute. "Save and leave" writes before it leaves: refused, it asks whether to try again or leave
  without; the garden then stays in memory, to go on with, and closing the game tries once more. A
  window that is closed is not held.
- **The settings**, from the title and the pause: the language, a button that goes to the next one and
  is read in it at once; the whole screen, F11 anywhere too; the pause when the window is left. In
  `settings.json`
  ([ADR 0085](../../../docs/adr/0085-the-players-settings.md)), written when the page is left; the slot
  played last is there too, written when its garden is played. No
  vsync, always on: here nobody plays against time. The two volumes, `"music"` and `"effects"`,
  from 0 to 100.
- **The sounds** follow the rules' events and the job under way: a tool at each blow the view draws,
  water as it begins to pour. What withers, or a customer who goes without, makes none: it would be a
  reproach, or a hurry. Plants of a row that ripen one after the other are heard now and then. Two
  tracks take turns, a minute of quiet between them, over birds that never stop, very low and with
  the effects' volume. The pause lowers the music; the window left, when that pauses the garden, fades
  everything to silence.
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
- Once a save exists, the land and the lots stay where they are on the map: a saved cell must still
  be soil. If the map had to grow to the left or up, a point in it would say where cells are counted
  from, and the saves would hold.
- Every job has a time, so walking and working are both what the player's minutes go to: the times
  are tuned together with the prices.
- A farmer who faces up covers most of the cell worked: its outline and the corner of the window say
  what is there.
- One map, so no scenes; a second area (the greenhouse) would ask for going between maps.
- The window shows whole factors only: at sizes in between, more or less of the garden, not larger
  tiles.
