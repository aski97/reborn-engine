# blink-0004 — Blink: waves to click, a swarm that costs the combo, a bomb that only helps

- **Status:** Accepted
- **Date:** 2026-12-06
- **Formerly:** 0045

## Context
ADR blink-0002 left one target that costs a life when missed, the solid square; the trap costs one
when clicked, the rest are gifts. Its swarm of small frames was free to lose, and a bomb came with
three small frames of its own (option H1), so that its blast always caught something. Playing it
showed two gaps: the swarm costs nothing at all, though it is squares like the others; and
with a single square to click, a bomb has nothing worth cleaning, its own frames aside. A bomb is
meant as a help that clears what the player must or wants to click, not a bonus that brings its
own work.

## Options
**A. The swarm**
1. A frame missed resets the combo; lives stay the solid squares'. The swarm tests speed, the
   combo is what speed earns.
2. A whole swarm missed costs a life: five frames spread out plus the square get hard later on.
3. Each frame missed costs a life: a swarm could end a game in a second.

**B. More to click: a family of solid squares, each with a trait of its own**
1. A wave first: small solid squares together, in place of the next square; one missed costs one
   life for the whole wave, the rest of it goes. Later, one at a time: armored (two clicks),
   moving, one that splits.
2. More solid squares at once in the chain: the same target, only more of it.

**C. The bomb**
1. A help on its own: no frames of its own; a bonus bomb lands where its blast catches the most
   (the best of several spots); a swarm or a wave gathered around a bomb, now and then, stay
   what they are (the bomb only clears them).
2. Its frames go with it when it vanishes, free: still a bomb that brings its own work.

## Decision
**A1, B1, C1.** A solid square must be clicked, a frame may be, an X must not:
- **Kinds' tuning:** `costs_life` (the chain's square, a wave's) and `costs_combo` (the swarm's),
  so a later kind takes either with a field. A level's change still clears the field without cost.
  The vanish event says when it broke a running combo (`combo_lost`), for the log.
- **Wave:** drawn as a bonus after a chain hit (its kind's weights, from level 4), it takes the
  next square's place: `wave_count` (4) small solid squares of one color, spread or gathered
  around a bomb (2 to 1). Their times follow the hand's path from the last click, each move to the
  nearest square left (Fitts's law as for the square, one reaction for the path), plus the detours
  and the margin: left alone, the first on the path runs out first. Taken whole, by clicks or
  blasts, it is a step of the chain; one missed costs one life, the rest of it vanishes and the
  square comes back.
- **Bomb:** a bonus bomb comes alone and tries 12 spots, the one whose blast catches the most wins
  (traps aside). A swarm or a wave gathered around a bomb lies within `group_reach` (2.4) of it,
  inside its blast.

## Consequences
- More than one thing to click, and a reason for a bomb: a wave around one is taken with a click.
- A bonus bomb on an empty field, early on, catches nothing again (ADR blink-0002's H finding): a
  gift of a point, and a help as soon as the field fills.
- Silent losses: a frame's combo goes without a sound, the multiplier leaves the HUD. A sound of
  its own can follow if play shows it goes unnoticed.
- Replaces ADR blink-0002's free swarm and the bomb's cargo (H1); the rest of blink-0002 stands.
