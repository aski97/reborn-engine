# 0038 — Hash map and name hashes

- **Status:** Accepted
- **Changed by:** [0068](0068-strings.md) (`rb_hash_cstr` is `rb_hash_string`, of a text with its
  length)
- **Date:** 2026-12-06

## Context
The command registry finds a command by a linear scan of its table (ADR 0022, F1): fine for a
few dozen names, and planned to move to a hash map once one exists. The same lookup, "from a name
or a number to its thing", comes back in every later game:

| User | When | Key → value |
|---|---|---|
| Commands, console variables | now, then soon | name → index in a table |
| Glyphs | fonts beyond ASCII | codepoint → glyph |
| Asset manager | Seedling | path → handle |
| Levels, saves, scenes | Hollow (serialization) | names stored in files |
| Neighbour queries, read by jobs | Swarm | cell → creatures, read from several threads |
| Replays, the refactoring's scripts | v0.4.0 | same seed, same run |

So the choices are weighed against those users: what can change later behind the interface stays
simple; what cannot (values in files, the interface every caller uses, guarantees callers build on)
is settled now.

Constraints:
- C has no generics (ADR 0007 left `void *` vs macros to the first container that owns memory).
- Allocation through `rb_allocator` (ADR 0010); a failure is logged and returned.
- Names hashed now will be written in files: the name hash can never change.
- The games rely on determinism: the same inputs give the same run, on Windows and Linux.

## Options
**A. Making the map generic**
1. `void *` + sizes, hash and equality as function pointers — any key and value; no type
   checking, a call through a pointer and a `memcpy` per probe.
2. Macros generating typed code (`khash`, `stb_ds`) — typed and fast; unreadable errors, code
   the debugger cannot show.
3. `u64` key → `u64` value — every user above has a key that fits (a hash, a codepoint, packed
   cell coordinates, a handle id); the data stays in the user's typed array and the map holds its
   index, as ADR 0007's containers. A string enters as its hash, the finder compares the real name.

**B. Collisions**
1. Separate chaining (Java's `HashMap`) — an allocation per entry, a cache miss per link.
2. Open addressing, linear probing — one flat array, a collision takes the next slot; removal by
   tombstones or by backward shift.
3. Robin Hood probing — evener probe lengths; more code, the gain shows at high load.
4. Swiss table (control bytes, SIMD) — fastest at scale; SIMD and complexity not needed yet.

**C. Capacity**
1. Grows, doubling past a load limit, through its allocator; an initial capacity avoids the
   doublings when the count is known.
2. Fixed at creation, full is an error — every user guesses a maximum.

**D. Name hash** (stable across platforms, builds and runs)
1. FNV-1a 64 — a byte at a time, an XOR and a multiply; any tool recomputes it in three lines;
   slow on long inputs, weak low bits.
2. xxHash (XXH64, XXH3) — fast on long inputs, excellent quality; hundreds to thousands of lines.
3. wyhash, rapidhash — fast and short; need a 64×64→128-bit multiply C17 lacks (per-compiler
   intrinsics).
4. SipHash — resists keys chosen to collide (hash flooding) through a per-run secret seed: our keys
   come from our code, and the seed breaks stability.

**E. Visibility**
1. Internal (`engine/src/`), as ADR 0007's containers — free to change; the sandbox, which uses
   only the public API, cannot show it.
2. Public (`reborn/`) — the sandbox shows a live map, games can use it; a change is an API change.

## Decision
**A3, B2 with backward shift, C1, D1, E2.**

- **Name hash** (`reborn/hash.h`): `rb_hash_bytes(data, size)`, FNV-1a 64 over the bytes, no
  seed; `rb_hash_cstr(text)` for NUL-terminated text, the same value as over its bytes. Bytes and a
  length, so it serves any future string type and data that is not text. Frozen: the published
  test vectors are in the tests, and a change needs a new ADR and a migration of every file that
  stores hashes. 64 bits because 32 collide too soon: among 10 000 names, two share a 32-bit hash
  with a probability of 1.2%, a 64-bit one 3·10⁻¹²; among 100 000, ~70% against 3·10⁻¹⁰.
  A faster hash for large data (xxHash) is added next to it when such data needs one.
- **Hash map** (`reborn/hash_map.h`): `u64` keys, `u64` values.
  - `rb_hash_map_init(map, &desc)` with `rb_hash_map_desc` (allocator, tag, capacity), every field
    defaulting to zero: the heap, `RB_MEMORY_TAG_GENERAL`, nothing allocated until the first key.
    Later options are new fields, no caller changes.
  - `rb_hash_map_set` (insert or replace), `rb_hash_map_get`, `rb_hash_map_remove`,
    `rb_hash_map_count`, `rb_hash_map_destroy`; `rb_hash_map_get_slot` reads one slot (key, value,
    distance from its home slot), for tests and debug views.
  - Slots: a power of two (at least 8), the home slot `mix(key) & (slots - 1)`, linear probing.
    The map grows (doubling) before an insert would pass ¾ of the slots. One allocation holds the
    keys, the values and an occupancy byte per slot: no key value is reserved for "empty" (0 is a
    codepoint and a cell).
  - Every key goes through a mixer (MurmurHash3's `fmix64`) before the slot is chosen: keys in a
    pattern spread out (numbers in a row would fill one long run, coordinates packed in the high
    bits would share a slot), and FNV-1a's weak low bits, the ones `& (slots - 1)` keeps, are
    mixed.
    The mixer is internal: a stored ID is the raw name hash, so the map's algorithm can change
    (Robin Hood, Swiss table) without touching any file.
  - Removal by backward shift: the entries after the hole that sit past their home slot move back.
    No tombstones, so lookups never slow down with churn.
  - Guarantees: deterministic (no seed, the layout depends only on the operations); a lookup never
    writes, so threads may read an unchanging map together; values are copied out, nothing points
    into the map, so growing invalidates nothing. A failed growth returns false and leaves the map
    as it was.
- **Command registry** (ADR 0022, F2): the table stays, in registration order for `help`; a map
  from the name's hash to the table's index finds a command. A name whose hash belongs to another
  name is refused, logged. The map is sized for the table's 64 commands and never grows. A new
  memory tag, `RB_MEMORY_TAG_COMMAND`, counts it.
- **Sandbox:** a hall in the system area shows a live map, its slots coloured by distance from
  their home, the load and the doublings; keys added and removed by hand.

## Consequences
- Lookups by name or number cost a probe or two whatever the count; the registry's scan goes.
- Names can be stored as 64-bit IDs (in files, in replies) from now on, and stay valid forever.
- Users keep their data in their own arrays: removing from a packed array (moving the last
  element into the hole) means updating the moved element's value in the map.
- Two strings with the same 64-bit hash cannot both be keys: practically never, and detected where
  the user compares the real name.
- No iteration, `clear` or multi-values yet: added with the first user (Swarm may prefer a sorted
  grid to a map anyway).
- Public: changing the interface is an API change; the refactoring's header layout moves these
  headers with all the others.
