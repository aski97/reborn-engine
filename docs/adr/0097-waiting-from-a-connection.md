# 0097 — Waiting from a connection: a game driven at its own pace

- **Status:** Accepted
- **Date:** 2026-12-31

## Context
Who drives a game from a connection has two ways. With `pause` and `step` the steps are exact, and the
game jumps from one picture to the next: who watches sees it still. Without the pause it flows, and
nothing says how long a key stays down: each call of `reborn-cmd` starts a program, 65 to 80 ms of
play that no one decided.

`wait <steps>` answers this in a script, and is refused from a connection
([ADR 0022](0022-command-system.md)): there the lines received in a frame all run in that frame.
`reborn-cmd` sends a line, waits for its reply, then sends the next.

## Options
**A. When `wait` replies**
1. At once, as in a script, the next lines held until its end — the connection stays free; a `wait`
   alone, or the last of a call, does nothing: the client leaves before it is over.
2. When it is over — the client waits with the game, so a call that ends with a `wait` ends when the
   game is there; a client must be ready for a late reply, as it is for a long `step`.

**B. How long it may be**
1. As in a script, no limit — past 60 seconds `reborn-cmd` gives the game up for lost.
2. At most 1800 steps, 30 seconds of a game at 60 steps a second — half the client's patience, for a
   game that runs slower; a longer wait is two.

**C. A pause while it waits** (the script's: the connection is waiting)
1. The wait ends with an error — the client knows at once.
2. It goes on after the pause — the client may wait forever.

## Decision
**A2, B2, C1.**

```sh
reborn-cmd 7777 "input.key right down" "wait 40" "input.key right up" "input.tap space" "wait 20"
```

- The reply says the step it ended at: `{"step":1284}`. In a script nothing changes: it replies at once,
  with `until_step`, and has no limit.
- While a connection waits, a script goes on; no other line of the connection runs.
- A client that leaves ends its wait. A key it held stays down, as today, until somebody lets it go.
  Two limits, for programs of one's own (`reborn-cmd` sends a line at a time and reads its reply):
  - one that only closes its sending side, as `nc -N`, looks the same from here: no reply to the
    `wait`, and its next lines are lost;
  - one that sent over 1 KB of lines ahead is not seen to leave: the next client waits for the end
    of the `wait`. Seeing it takes other calls on each system, for a case our tools never meet.
- Refused while paused, as in a script.

## Consequences
- An agent plays while somebody watches, and tries the pace: how long a hand waits, what is too fast.
- Not exact: between a reply and the next line the game goes on for a frame or two. Tests and
  recorded sessions stay with `pause` and `step`.
- A capture stopped the game while it was written, about 0.1 s:
  [ADR 0098](0098-captures-written-by-a-thread.md) gives that to a thread, with the late reply made
  here.
- A game that asks for answers faster than an agent gives them (Blink) wants a program that plays, on
  the same connection.
