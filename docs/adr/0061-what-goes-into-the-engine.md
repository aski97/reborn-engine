# 0061 — What goes into the engine

- **Status:** Accepted
- **Date:** 2026-12-14

## Context
Until now a piece started in a game and moved into the engine "when a second game needs it". Two
games doing the same thing does not say that it belongs there: Blink and Orbit both draw rising
numbers and a title with a legend, yet those are each game's own.

A public function is also a standard: it tells every later game how a thing is done. A wrong one
costs every caller to change, and bends the games to it in the meantime.

The opposite happens too: a game works around something the engine lacks. Orbit draws a button with
rounded ends as two discs and a quad, right only while the color is opaque. Moving that function
into the engine would make the workaround the standard.

## Options
**A. What lets a piece in**
1. A second game needs it, as before — one fact to check; whatever two games happen to do alike
   gets in, their look and their feel included.
2. Every game of its kind would use it — closer; it still counts users, and useful pieces that some
   games never need (a camera's zoom) fail it.
3. It is always true: it has one right way to work, whatever the game — nobody is counted; it takes
   a judgement each time.
4. Only what a game cannot do by itself (the system, the GPU, the audio device) — the smallest
   engine; every game writes again how a button is pressed.

**B. A workaround in a game**
1. It stays there until someone notices — nothing to do; every game invents its own.
2. It is the sign of a missing feature: the engine gets the feature, in the subsystem that can do it
   well, and the workaround goes away.
3. It moves into the engine as it is — the quickest; its limits become everyone's.

**C. In doubt**
1. It stays in the game — some lines written twice; moving it later is easy.
2. It goes in — nothing written twice; taking it out later touches every game.

## Decision
**A3, B2, C1.**

- **The engine holds what is always true.** It works in one right way, whatever the game: two games
  may give it different values, neither would want it to work differently. Where there are several
  good ways, the choice is the game's, however many games make the same one.
- **A workaround is the sign of a missing feature.** When a game goes around something the engine
  does not do, the question is which feature is missing. The engine gets that one, if it is always
  true; never the workaround.
- **Its place** is the subsystem that owns its data, or a new one when there is none. "Helpers for
  games" is not a subsystem.
- **When:** with the game that needs it, as any other feature. Until then `TODO.md` keeps the note,
  with the workarounds it would remove.
- **In doubt** it stays in the game.

A piece with both sides is split: what is always true in the engine, the choice in the game.

| Piece | Where | Why |
|---|---|---|
| The center of a rectangle | Engine | One right answer |
| How a button is pressed, held, let go | Engine | One right way: the one people know from every program |
| How a button looks | Game | Many good ways |
| Effects, rising numbers, title pages | Game | Many good ways, even where two games chose the same |
| Orbit's rounded button from two discs and a quad | Neither | A workaround: rounded rectangles are missing |
| A rectangle around a center, to place a turned sprite | Neither | A workaround: a sprite cannot be placed by its center |

What no game sees is outside this rule: engine code repeated inside the engine is written once when
its copies must change together or the single one is clearer, in the file whose job it is.

## Consequences
- The games keep some code that looks the same. That is not a debt to pay.
- Each proposal of a public function says why there is no other right way, or which workaround shows
  that it is missing.
- The public functions written before this rule are read again with it
  ([ADR 0062](0062-public-functions-read-again.md)).
