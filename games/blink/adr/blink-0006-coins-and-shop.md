# blink-0006 — Blink: coins and a shop, variety more than power

- **Status:** Accepted
- **Changed by:** [0052](../../../docs/adr/0052-user-interface.md) (`blink.state` says `widgets` and `disabled`, not
  `buttons` and `dim`)
- **Date:** 2026-12-08
- **Formerly:** 0049

## Context
Blink keeps the best score between runs (ADR blink-0005), and nothing else: a game lost leaves
nothing to a player who does not beat the record. A currency earned in every game and spent between
games (a meta-progression, as in roguelites) gives each game a use. The risk is the one every such
game meets: if coins buy power, the best score measures time played, not skill. So the shop sells
variety more than power, and the power it sells is small and can be turned off.

## Options
**A. How coins are earned**
1. A share of the score at game over: one coin every 10 points. Tied to skill, one number to tune.
2. The gold diamond gives a coin besides its points: visible in play, but luck (about one hit in
   9).
3. Both: more sources, more numbers to balance.

**B. What coins buy**
1. Room for more lives, and kinds that only come once bought (an hourglass first, ADR blink-0002's
   idea: it slows the targets' time).
2. Only new kinds: no power at all.
3. Today's bonuses locked until bought: cheap, but a new player would find a poorer Blink.

**C. Where they are spent**
1. A SHOP page on the title, beside LEGEND and CREDITS; the game over gains a MENU button to reach
   it (a click elsewhere still starts a new game).
2. A SHOP button on the game over: quicker, a crowded screen.

**D. Purchases**
1. Permanent, a finite list with rising prices.
2. Permanent and switchable in the shop (on, off): who wants the plain Blink still has it.
3. Consumed by the next game: coins always useful, the best score bought.

**E. Practice games** (begun at a later level)
1. No coins, as they set no best score.
2. Coins as any game: a farm.

**F. The best score**
1. One: the only power is the lives' room, and it counts only when hearts are caught.
2. One per set of purchases: fairer, harder to show and to save.

## Decision
**A1, B1, C1, D2, E1, F1**, with a change to B1: a game holds **3 lives at most**,
as many as it starts with; the 4th and the 5th are bought (two EXTRA LIFE items). Today's room
for 5 becomes the most the shop sells.
- **Rules:** `blink_progress` gains `coins` and, per item, `owned` and `off` (zero: not owned, on
  once bought). Items are an enum with a `NONE` at 0; the tuning gives each a price, its
  prerequisite (the second life the first) and the lives it adds. A kind's tuning names the item it
  `needs` (`NONE`: always). `blink_max_lives(state)` is the tuning's 3 plus the lives of the items
  owned and on. The shop's action names an item: on the title's shop page it buys it (enough coins,
  its requirement owned) or, once owned, switches it; `BOUGHT` and `SWITCHED` say so. At game over
  a game begun at level 1 earns `score / coin_points` (10) coins, in `GAME_OVER` and the state's
  `earned`. A page action at game over goes back to the title.
- **Hourglass:** a bonus (weight 45, from level 1) once bought: hit, the targets' time runs at
  half speed for 4 s (`slow_factor`, `slow_time`); another one restarts the 4 s. Levels and new
  games end it. Drawn as two bulbs of glass whose sand runs down with its own time; the field
  tinted while the time is slow.
- **Prices:** 20 coins for the first extra life, 40 for the hourglass, 60 for the second extra
  life: 120 coins, about seventeen games of 75 points.
- **Save:** `coins` and an `items` object, one key per item owned, `"on"` or `"off"`; written also
  when coins are earned, bought or switched. Older files read as no coins and nothing owned: the
  `version` stays 1.
- **View:** the menu's buttons PLAY, SHOP, LEGEND, CREDITS, the best score and the coins under
  them; the shop page lists every item (its look, name, what it does) with a button: BUY and the
  price (dimmed when it cannot be bought), then ON or OFF. The game over shows the coins earned
  and MENU once a click may restart. The legend shows the hourglass. Keys: S for the shop, Esc
  back to the menu from a title's page or the game over.
- **Commands:** `blink.state` replies `coins`, `earned`, `max_lives`, `slow_left` and `items`
  (by name: `locked`, `too_dear`, `for_sale`, `on`, `off`, with the price); every button its `label` and `dim`,
  the shop's keyed by item name.

## Consequences
- Every game leaves something; the record still measures skill, with at most two lives of room.
- A player who loses lives early now has less room for hearts than before (3, not 5) until the
  shop sells it: the start of the game is harder than in v0.3.1, on purpose.
- More kinds for the shop are a row in the item table and a `needs` on the kind; the items read
  from and written to the save by name, so their order may change.
