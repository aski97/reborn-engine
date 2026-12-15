# 0064 — A command's reply is written with the JSON writer, and its lists are arrays

- **Status:** Accepted
- **Date:** 2026-12-15

## Context
A command's reply had functions of its own (`rb_command_reply_u64`...), from before the engine had a
JSON writer ([ADR 0022](0022-command-system.md), E1). Since [ADR 0047](0047-json.md) each of the
eight only called the writer's function of the same name. The writer could do arrays; the replies
could not, because nobody had added that copy.

So six lists were written as objects with made-up names, the numbers of their items as text: Blink's
`targets`, Orbit's `balls`, `pickups` and `bumpers`, `audio.sounds`, `thread.stats`. JSON lets a
reader change the order of an object's members, and the order of `targets` says which one is on top:
sorted as text, 10 comes before 9. Every later game would have done the same
([ADR 0061](0061-what-goes-into-the-engine.md): a workaround is the sign of a missing feature).

## Options
**A. How a reply writes an array**
1. Two more functions, `rb_command_reply_array_begin` and `_end` — a small change; ten copies to
   keep in step with the writer, the next thing missing already known (`null`).
2. The reply hands out its writer, the copies go — one way to write JSON, for saves and replies, and
   what the writer learns reaches both; about 320 calls to change, a line more in each handler.

**B. Which lists become arrays**
1. Those whose items are told by a number or by their place; what has a unique name stays an object —
   `widgets.PLAY` is found by its name; the order of what stays an object is not promised.
2. The widgets too, their name inside — their drawing order is promised; finding PLAY is a search.

## Decision
**A2, B1.**
- `rb_command_reply_get_json(reply)` returns the writer, inside the "result" object, which the engine
  opens and closes. `rb_command_reply_error` stays: an error drops whatever was written, also from
  the middle of a list.
- A handler that leaves something open, or breaks another of the writer's rules, has a bug: asserted,
  and in release the reply is an error, still valid JSON.
- The limit of 8 levels goes away; the writer has its own (64).
- Items with a number carry it as `id`; Orbit's bumpers have none, their place is enough.

## Consequences
- The replies of `blink.state`, `orbit.state`, `audio.sounds` and `thread.stats` change shape: a
  script reads `targets[0]`, not `targets["1"]`.
- A new list: an array when its items are looked up by place, by number or all together; an object
  when by name.
- One function could write the same data to a save and to a reply.
