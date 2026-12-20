# blink-0002 — Blink: a fair curve, targets of several kinds, combos

- **Status:** Accepted
- **Changed by:** [blink-0004](blink-0004-waves-swarm-and-bomb.md) (H1: a bonus bomb comes alone; a
  swarm's square missed ends the combo);
  [blink-0006](blink-0006-coins-and-shop.md) (3 lives at most, up to 5 bought in the shop);
  [0062](../../../docs/adr/0062-public-functions-read-again.md) (the shake is Blink's, not the engine's);
  [0064](../../../docs/adr/0064-replies-written-in-json.md) (`targets` is an array)
- **Date:** 2026-12-06
- **Formerly:** 0041

## Context
Blink is plain and hard at once: players lose before 20 points. One square at a time, one kind,
one action; three lives that never come back.

The numbers say why. A square lasts 1.5 s × 0.95ⁿ after n hits, down to 0.6 s at the 18th. The
time to reach a target grows with the logarithm of its distance over its width (Fitts's law):
reaction plus about `0.1 + 0.15 · log2(distance / side + 1)` seconds with a mouse. A square
across the field (distance 18, side 1.5: 3.7 bits) takes about 0.9 s, one nearby (distance 3:
1.6 bits) about 0.6 s. From the 18th hit a far square cannot be reached by anyone: the game is
lost to luck, not to skill.

Bonuses such as a bomb that destroys what lies within a radius need more than one target on the
field.

## Options
**A. The difficulty curve**
1. Other numbers (×0.97 a hit, 0.8 s at least) — the wall moves further, it stays.
2. A lifetime from Fitts's law: the time to reach the square from the last click, times a margin
   that shrinks with the score toward a floor — a far square gets more time than a near one, every
   square stays reachable; skill is speed and precision. The constants are estimates, checked
   against the logged hit times.
3. Levels: every 10 hits a pause and a new level — rhythm, a breath, a place for new things.

**B. Targets on the field**
1. One at a time; now and then the next square is special — little change; a bomb has nothing
   to destroy.
2. Several: the chain of squares as today, plus bonuses with their own timers and, on higher
   levels, swarms of small squares — the rules hold an array of targets of several kinds.

**C. Kinds** (more can follow: armored, moving, an hourglass that slows time)
- Gold: small and quick, 3 points; nothing lost when it vanishes.
- Heart: a life back, up to 5; likelier after a life is lost.
- Bomb: clicked, it explodes; what lies within its radius counts as hit, a bomb explodes in turn,
  a trap is cleared without cost.
- Trap: must not be clicked: a click costs a life, letting it vanish costs nothing.
- Clear: rare; clicked, every target on the field is hit, traps cleared without cost.

**D. Combos**
1. Consecutive hits multiply the points; a click outside, a lost square or a trap resets — the
   clicks outside, free today, carry a risk.
2. No multiplier — simpler, one reason less to aim.

**E. Feedback** ("juice": reactions that make an action feel good)
1. Points rising from the hit, the bomb's shock wave, the combo's multiplier, a level banner, the
   screen shaking — the shake from the engine's camera (its own ADR), the rest in Blink's view.
2. The effects of ADR blink-0001 only.

**F. Time for a crowded field** (a first session: lives went right after chasing a bonus; the
square's time counted only the way from the last click to it)
1. A fixed extra for every other target on the field worth a click, in the curve before the
   margin; the bonus and the swarm spawn before the square, so its time counts them — the square
   shrinks at one pace from start to end.
2. The square's clock slows while other targets are on the field — it adapts as they come and go,
   but the timer speeds up and slows down under the eye.

**G. Clicks on a moving edge** (the same session: clicks 1 to 4 pixels outside a shrinking edge;
targets vanishing at 40% of their side, unannounced)
1. A margin around every target that still takes a click — ADR blink-0001 left it out ("accepts
   clicks visibly outside"); the edge moves about 45 pixels a second, faster than the eye and the
   hand catch up.
2. An announced end: a target fades out over its last quarter second, then takes a click at its
   last size for a moment more ("coyote time").
3. Shrinking less (to 60%) — a slower edge, a timer harder to read.

**H. A bomb with something to catch** (three sessions: 10 bombs of 14 caught nothing; a bonus bomb
comes with little else on the field, the swarm was spread over all of it)
1. Cargo: a bomb comes with small squares inside its radius (3 for a bonus bomb; now and then the
   level's swarm gathered around a bomb, otherwise spread without one, so a swarm stays mostly a
   test of speed) — every click on a bomb takes several targets, from the first level.
2. A wider radius (4.5) — catches more by chance, still a lottery on an empty field.
3. A bomb only where it would catch at least two — almost never early, where it is missing.
4. Extra points for each target a blast catches — pays a blast more, but there is still nothing
   to catch; it can sit on top of 1 later.

## Decision
**A2 + A3, B2, C (gold, heart, bomb, trap, clear), D1, E1, F1, G1 + G2, H1.**
- **Curve:** a chain square lasts `margin · (reaction + a + b · log2(d / side + 1) + c · n)`, `d`
  the distance from the last click (the field's center for a game's first square), `n` the other
  targets on the field worth a click (traps are not). Values: reaction 0.25 s, a 0.2 s, b 0.12 s
  (fitted on a session's logged hit times: 0.5 s at 1 bit, 0.85 s at 3), c 0.5 s; margin 2.0,
  ×0.98 a chain hit, down to 1.15. Each hit is logged at debug level with the time it took, to
  check the constants.
- **Fair clicks:** a target takes clicks 0.1 units around it (about 10 pixels). It fades out over
  its last 0.25 s; gone, it takes a click at its last size for 0.1 s more, after the 35 ms of
  latency (ADR blink-0001), then is lost.
- **Levels:** every 10 chain hits, LEVEL N over an empty field for 1.2 s, like READY; the bonuses
  still alive vanish without cost.
- **Targets:** an array of at most 16, each with a kind, a center, a side, its lifetime and the
  time left, a color; one of them is the chain's square, there while playing but in the pause
  after a clear. A
  click takes the topmost target under it (the last spawned): one target per click. New targets do
  not overlap the others (a few tries, then anywhere). The chain's square spawns after the bonus
  and the swarm, so its time counts them and it is drawn on top.
- **Bonuses:** after a chain hit, a chance of one bonus, the kind drawn by weight. Each kind has its
  level, with its full weight from it and an early one before: a rare surprise (a bomb before
  level 3, a clear before 5) or none (a trap before 2). Hearts likelier after a lost life, never at
  5 lives; a clear rarest. After a clear the field stays empty for 1 s, then the next square comes
  with all its time: the eye is on the wave (a life lost to it in play, with 0 s and again with
  0.5 s, the shake still on), so the wave and the shake end and the field is still a moment. A bomb
  brings 3 small squares (1 point each, nothing lost when they vanish) within 2.4 of its center,
  its blast 3: its spot is chosen first, the cargo clear of it, then the bomb on top, so a click
  on it takes the bomb. From level 3 each level starts with a swarm of five: spread over the field
  without a bomb two times in three, gathered around one the third (drawn by weight). The last
  place of the 16 is kept for the chain's square.
- **Looks:** each kind by its shape; the bonuses glow in their color, animated by their age (the
  rules' time, so a replay shows the same): a bomb's core blinks faster as its time runs out, a
  heart beats, a clear's star spins, a trap's border throbs. A clear's wave covers the field.
- **Combos:** every hit adds to the combo, the multiplier is ×2 from 5 and ×3 from 10; a click
  outside, a lost chain square or a trap reset it.
- **Events:** a hit carries the target's kind, the points, the multiplier and whether it raised
  it, whether a blast caught it (a bomb's hit is its explosion; a heart's, the life), and for the
  chain's square the time it took and the distance travelled. New: a trap clicked, a chain square
  lost (as today), another target vanished, a new level. Every target ends at most once in a step
  and each action brings at most the next square and a bonus bomb with its cargo (4 at most):
  `BLINK_MAX_EVENTS` is the 16 on the field, what each action brings and its click outside, and a
  start, a level and a game over.
- **`blink.state`:** `square` stays (the chain's), `targets` adds them all, keyed by a spawn
  number (as `audio.sounds` keys by handle); `level`, `combo`, `multiplier`.
- **Engine:** the weighted draw and the camera's shake are engine features, each with its ADR and
  its sandbox hall; particles stay in Blink's view until a second game needs them.

## Consequences
- Every square can be reached, also with bonuses around: losing is a matter of skill, and a good
  player goes much further.
- The margin around a target, left out by ADR blink-0001, is in: clicks a few pixels outside a
  target count. ADR blink-0001's latency compensation stays as it was.
- The rules' state changes shape: the tests, `blink.state` and the view follow; old seeds play a
  different game.
- New sounds (CC0, Freesound): gold, heart, bomb, clear, trap, a level, a multiplier. A bonus's
  sound replaces the hit's (a blast: the boom, then one pop for what it caught); the multiplier's
  chime plays over the hit that raised it.
- Tuning by playing: the logged hit times say whether Fitts's constants fit.
