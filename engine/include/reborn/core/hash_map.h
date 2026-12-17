/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hash map: u64 keys to u64 values, found in a few steps whatever the count.
 *
 *   rb_hash_map map;
 *   if (!rb_hash_map_init(&map, &(rb_hash_map_desc){.capacity = 64})) { ... }
 *   rb_hash_map_set(&map, rb_hash_cstr("player"), player_index);
 *   u64 index;
 *   if (rb_hash_map_get(&map, rb_hash_cstr("player"), &index)) { ... players[index] ... }
 *   rb_hash_map_remove(&map, rb_hash_cstr("player"));
 *   rb_hash_map_deinit(&map);
 *
 * The map holds numbers, not your data: keep the data in your own typed array
 * and store its index (or a handle's id) as the value. A key is any u64: a
 * name's hash (reborn/core/hash.h; compare the real name when two names could
 * share one), a codepoint, packed coordinates. 0 is a key like any other.
 *
 * Guarantees: deterministic (the layout depends only on the operations, on
 * every platform); a lookup never writes, so threads may read a map nobody is
 * changing; values are copied out and nothing points into the map, so growing
 * invalidates nothing. Changing a map is not thread-safe.
 */
#ifndef RB_CORE_HASH_MAP_H
#define RB_CORE_HASH_MAP_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>

/** A map to make. Every field may be left zero. */
typedef struct rb_hash_map_desc {
    /* Where the slots come from; zero: rb_heap_allocator(). */
    rb_allocator  allocator;
    rb_memory_tag tag;
    /* Keys it holds without growing; 0: nothing allocated until the first key. */
    u32 capacity;
} rb_hash_map_desc;

/**
 * Public so it can live in your struct; change it only through the functions.
 * One block of slot_count keys, then slot_count values, then slot_count
 * occupancy bytes.
 */
typedef struct rb_hash_map {
    u64          *keys;
    u64          *values;
    u8           *used;
    u32           slot_count; /* 0 or a power of two, at least RB_HASH_MAP_MIN_SLOTS */
    u32           count;
    rb_allocator  allocator;
    rb_memory_tag tag;
} rb_hash_map;

#define RB_HASH_MAP_MIN_SLOTS 8u
/* Keys at most: slots stay a u32 power of two, filled to three quarters. */
#define RB_HASH_MAP_MAX_COUNT (3u << 29)

/**
 * Makes an empty map.
 *
 * @return false (logged) when `desc->capacity` is above RB_HASH_MAP_MAX_COUNT
 *     or its slots cannot be allocated; `*map` is then zeroed, with nothing to
 *     deinit
 */
RB_API bool rb_hash_map_init(rb_hash_map *map, const rb_hash_map_desc *desc);

/** Frees the slots and zeroes `*map`. A zeroed map does nothing. */
RB_API void rb_hash_map_deinit(rb_hash_map *map);

/**
 * Inserts the key, or replaces its value.
 *
 * @return false (logged) when the map had to grow and could not: out of memory,
 *     or past RB_HASH_MAP_MAX_COUNT. The map is then unchanged
 */
RB_API bool rb_hash_map_set(rb_hash_map *map, u64 key, u64 value);

/**
 * Looks a key up.
 *
 * @param value where the key's value goes, if not NULL; untouched when the key
 *     is not in
 * @return whether the key is in
 */
RB_API bool rb_hash_map_get(const rb_hash_map *map, u64 key, u64 *value);

/**
 * Takes a key out. Never allocates nor shrinks.
 *
 * @return false when the key was not in
 */
RB_API bool rb_hash_map_remove(rb_hash_map *map, u64 key);

/** Keys in the map. */
RB_API u32 rb_hash_map_get_count(const rb_hash_map *map);

/* ============================================================================
 * Inspection, for tests and debug views
 * ========================================================================== */

typedef struct rb_hash_map_slot {
    bool used;
    u64  key;
    u64  value;
    /* Slots past its home slot, where the key's lookup starts; 0 at home. */
    u32 distance;
} rb_hash_map_slot;

/**
 * A slot as it is now: the layout, not an order to rely on.
 *
 * @param index below `map->slot_count`
 */
RB_API rb_hash_map_slot rb_hash_map_get_slot(const rb_hash_map *map, u32 index);

#endif /* RB_CORE_HASH_MAP_H */
