# orbit-0002 — Orbit: stars, combos, levels, power-ups

- **Status:** Accepted
- **Date:** 2026-12-13
- **Formerly:** 0053

## Context
Orbit asks one thing of the player: to be where the ball arrives. Where on the arc it hits decides
where it goes next, yet nothing rewards choosing: the safest play is always the middle. The game
speeds up once, then stays the same until the last life.

It has no menu, no legend and no credits, and its best score goes with the process.

## Options
**A. What gives a reason to aim**
1. Stars inside the ring, one at a time, worth points and needed to go on; the ball takes them by
   passing through.
2. Targets on the ring — the arc's own place: going for one means leaving the ball.
3. Points for style only (the middle) — still nothing to aim at.

**B. The combo**
1. Every flight must count: a bounce on the arc's middle and a star each raise it; a ball back at
   the arc after a bounce away from the middle, with nothing taken, breaks it. The safe play and the
   ambitious one both feed it; what breaks it is a bounce that led nowhere.
2. Bounces on the middle in a row, nothing else — it punishes aiming at stars.
3. Stars in a row within a time — a star far from the path breaks it by luck.

**C. How it gets harder**
1. Levels of five stars: each a faster ball, a ring that shrinks faster, a narrower arc, bumpers
   from the third; between two, the ring grows back.
2. One long ramp, as today, steeper — no goal in sight, no rest.

**D. Power-ups**
1. Inside the ring like the stars, after about one star in two, drawn by weight (ADR 0042); their
   time runs only while the ball moves. Wide arc, slow balls, a shield for one ball, three balls.
2. Given at once with a star — nothing to aim at.

**E. Bumpers**: still discs, reflecting without points, against discs that orbit the center. Still:
the path stays readable, and the player learns to use them.

**F. Several balls**: a life goes only with the last one; the others leave for free.

**G. The save layer, Blink's and Orbit's**
1. Orbit has its own, shaped like Blink's: the document, the events that ask for a write, the file.
2. A common one in the engine — what the two share is already there (`rb_json_read_file`,
   `rb_json_write_file`, the saves root, ADR 0046, 0047, blink-0005); the rest is each game's
   progress and its events. Around them, about thirty lines that load and store are alike in both:
   two games are too few to say which of them will stay so.

## Decision
**A1, B1, C1, D1, E still, F, G1**, with the numbers in `orbit_default_tuning`:
- **Stars:** 20 points running down to 5 over 10 s of life, the next 0.8 s after. They appear
  between 0.8 units and 0.8 of the ring, as it will be when they go, from the center: a bounce can
  be turned by up to 60°, so from anywhere on the ring every point within 0.87 of it can be reached.
- **Combo:** x2 from 4, x3 from 8, on the stars alone: straight bounces feed it, a star cashes it
  in. On bounces too (1 point each), with stars of a fixed 10, a player who never aimed scored more
  than one who did. With several balls in play it cannot break.
- **Levels:** +0.5 units per second to the ball's first and top speed (5.5 and 9 at most), +0.01 to
  the ring's shrinking, −2° of arc (50° at least); one bumper from level 3, two from 5, three from
  7. After a miss the ball starts again from the level's first speed; the ring carries on.
- **Power-ups:** WIDE (×1.6, 10 s, widening and narrowing smoothly), SLOW (×0.6, 8 s), SHIELD (until
  used: the ball goes back through the center, no points), SPLIT (two more balls, 25° either side);
  the last two from level 2. One that would be of no use is not drawn.
- **Contacts:** as ADR orbit-0001's, the exact time to the ring, to a bumper, to a pickup; in each
  step a ball meets them in order.
- **Screens:** PLAY, LEGEND, CREDITS on the title, a pause button, RESUME, MENU at game over, with
  the engine's interface (ADR 0052). A click beside the buttons no longer starts a game from the
  title. Resuming shows READY for 0.8 s, everything still.
- **Save:** `orbit_progress {best}` in `save.json`, written at game over when beaten. Games begun at
  a later level (`orbit.restart <seed> <level>`) are practice and never count.
- **View:** balls matched by id between two states, so a new one does not slide in from another's
  place; a trail, the camera's shake on a ball lost (ADR 0043).
- **Sounds:** eight new ones, synthesized for the game.

Balance was measured with simulated players (a delay and an error in aiming): from about a minute
and level 2 for a beginner to three and a half and level 13 for an expert. Going for the stars
scores more, in less time, than the straight bounces. A player who aims exactly never misses, at any
level: a test.

## Consequences
- The same seed plays another game than in v0.3.2.
- `orbit.state` describes lists (`balls`, `pickups`, `bumpers`), each point with its window pixels,
  in place of one `ball` and a `pixels` object.
- The save code the two games repeat is weighed again with the third game that saves.
- Bumpers that move, other power-ups and skins stay ideas.
