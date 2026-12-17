# Containers

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.1.0 (2026-11-15) |
| **Updated** | v0.3.0 (2026-12-06) |
| **Code** | `engine/src/core/containers/`, `engine/include/reborn/core/hash_map.h`, `engine/include/reborn/core/hash.h`, `engine/src/core/hash.c` |
| **ADRs** | [0007](../adr/0007-index-only-containers.md), [0033](../adr/0033-threads-and-atomics.md), [0038](../adr/0038-hash-map-and-name-hashes.md) |

## Summary
Reusable data structures for engine systems. None touches the caller's elements, so the caller
keeps a typed array and no generics are needed: the handle pool and the rings manage slot indices,
the hash map turns a `u64` key (a name's hash, a codepoint) into a `u64` value, such as an index.

## Spec
- **Handle pool** (`handle_pool.h`): `u32` ids = 12-bit generation + 20-bit index.
  - Up to 2^20 slots; slots handed out from 0 upwards, freed slots reused last-in first-out.
  - Id 0 is never valid; stale ids (freed, double-freed, reused slot) are rejected.
  - A slot is retired after 4 095 reuses instead of wrapping its generation.
- **Ring** (`ring.h`): FIFO of indices, any capacity (0 = always full and empty). The newest
  element can be read without popping it, so a producer can merge into it (platform resize events).
- **SPSC ring** (`spsc_ring.h`, ADR 0033): the ring's indices shared by two threads, lock-free:
  one thread reserves, writes and commits, one other peeks, reads and pops. Any capacity; a
  count readable from either thread. Carries the log records of other threads.
- **Hash map** (`reborn/core/hash_map.h`, public, ADR 0038): `u64` keys to `u64` values.
  - Open addressing, linear probing; slots a power of two (at least 8), doubled before an insert
    would pass three quarters. One block holds the keys, the values and an occupancy byte per
    slot: every key value is valid, 0 included.
  - Each key is mixed (MurmurHash3's `fmix64`) before `& (slots - 1)` picks its home slot: keys
    in a pattern (in a row, differing only in their high bits) and FNV-1a's weak low bits spread
    out. The mixer is internal; stored IDs are
    the raw keys.
  - Removal by backward shift: the keys after the hole move back when that keeps them reachable.
    No tombstones.
  - Deterministic (the layout depends only on the operations); a lookup never writes; values are
    copied out. A failed growth (logged) leaves the map as it was. Not thread-safe to change.
- **Name hashes** (`reborn/core/hash.h`, ADR 0038): FNV-1a 64 over bytes and a length, or a C
  string, no seed. Frozen: the published test vectors are in `tests/core/test_hash.c`.
- The pool and the rings allocate nothing (the caller provides the memory) and are internal; the
  hash map allocates through its `rb_allocator` (the heap by default). Only the SPSC ring may be
  shared between threads, by exactly one producer and one consumer; a hash map may be read by
  several while none changes it.

## Design
```mermaid
flowchart LR
    subgraph system["A system (e.g. platform)"]
        P["rb_handle_pool<br/>generations + free slots"]
        D["typed data array<br/>windows[N]"]
    end
    U["caller"] -- "id" --> P
    P -- "rb_handle_index(id)" --> D
```
The same pattern holds for the ring: `rb_ring` decides the slot, `events[slot]` holds the data,
and for the hash map, whose value is the index into the caller's array:

```
item42 --rb_hash_cstr--> key 0x...  --mix, & 7--> home slot 2
slot:    0     1     2      3     ...     the key goes to the first free slot from home
        [ ]   [ ]  [key A] [key]          (here 3: slot 2 was taken), its value beside it
```

## API
```c
rb_handle_pool pool;
u16 generations[8];
u32 free_slots[8];
rb_handle_pool_init(&pool, generations, free_slots, 8);

u32 id = rb_handle_pool_alloc(&pool);              /* RB_HANDLE_INVALID if full */
if (rb_handle_pool_is_valid(&pool, id)) {
    windows[rb_handle_index(id)].width = 1280;
}
rb_handle_pool_free(&pool, id);                    /* id is now stale */
```
```c
rb_ring  ring;
rb_event events[256];
rb_ring_init(&ring, 256);

u32 i;
if (rb_ring_push_index(&ring, &i)) events[i] = ev;
while (rb_ring_pop_index(&ring, &i)) handle(&events[i]);
```

```c
rb_hash_map by_name;
rb_hash_map_init(&by_name, &(rb_hash_map_desc){.capacity = 64}); /* the heap, no regrowth to 64 */
rb_hash_map_set(&by_name, rb_hash_cstr(item->name), index);     /* false: could not grow */
u64 found;
if (rb_hash_map_get(&by_name, rb_hash_cstr("item42"), &found) &&
    strcmp(items[found].name, "item42") == 0) { /* the name settles a shared hash */ }
rb_hash_map_remove(&by_name, rb_hash_cstr("item42"));
rb_hash_map_deinit(&by_name);
```

## Decisions
- Index-only containers instead of `void *` or macro-generated code (ADR 0007).
- 20/12 bit split and slot retirement (ADR 0007).
- Free slots are a plain stack inside the pool, not a separate container.
- Ring stores a count instead of a tail index, so full and empty are distinguishable.
- The SPSC ring stores two positions modulo twice the capacity instead: a count would be written
  by both threads (ADR 0033).
- The hash map: fixed `u64` keys and values instead of `void *` or macros, linear probing with
  backward shift, growth through an allocator, public so the sandbox and the games can use it;
  FNV-1a 64 for names, frozen because hashes will be stored in files (ADR 0038).

## Future work
- Dynamic array: owns memory, needs an allocator (ADR 0010) and its own ADR.
- Hash map: iteration, `clear` keeping the slots, several values per key, each with its first user.

## History
| Version | Date | Change |
|---|---|---|
| v0.1.0 | 2026-11-15 | Handle pool and ring buffer |
| v0.1.0 | 2026-11-15 | `rb_ring_newest_index`, used to merge consecutive resize events |
| v0.3.0 | 2026-11-29 | Single-producer single-consumer ring (ADR 0033) |
| v0.3.0 | 2026-12-06 | Hash map and name hashes, public; the command registry uses them (ADR 0038) |
| v0.4.0 | 2026-12-17 | Names by the rules (ADR 0057): `rb_hash_map_deinit`, `rb_hash_map_get_count` |
