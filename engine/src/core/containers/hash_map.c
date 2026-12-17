/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hash map (ADR 0038): open addressing, linear probing, removal by backward
 * shift, slots a power of two filled to three quarters at most.
 */
#include <reborn/core/assert.h>
#include <reborn/core/hash_map.h>
#include <reborn/core/log.h>

#include <stdint.h>
#include <string.h>

/* A key, a value and an occupancy byte per slot, in one block. */
#define SLOT_BYTES (sizeof(u64) + sizeof(u64) + sizeof(u8))

/* ============================================================================
 * Slots
 * ========================================================================== */

/*
 * MurmurHash3's finalizer: every input bit flips about half the output bits.
 * The home slot keeps only the low bits, so without it keys in a pattern would
 * crowd together: numbers in a row fill one long run, coordinates packed in the
 * high bits share a slot, and FNV-1a's low bits are its weakest. Internal:
 * stored IDs are the raw keys, so this can change with the map's algorithm.
 */
static u64 hash_map_mix(u64 key) {
    key ^= key >> 33;
    key *= 0xff51afd7ed558ccdull;
    key ^= key >> 33;
    key *= 0xc4ceb9fe1a85ec53ull;
    key ^= key >> 33;
    return key;
}

static u32 hash_map_home(const rb_hash_map *map, u64 key) {
    return (u32)(hash_map_mix(key) & (map->slot_count - 1u));
}

/* Steps from `from` forward to `to`, wrapping past the last slot. */
static u32 hash_map_steps(const rb_hash_map *map, u32 from, u32 to) {
    return (to - from) & (map->slot_count - 1u);
}

static usize hash_map_block_size(u32 slot_count) {
    return (usize)slot_count * SLOT_BYTES;
}

/* The block of `map`'s slots, from its own allocator; nothing when it has none. */
static void hash_map_free_block(const rb_hash_map *map) {
    if (map->slot_count != 0) {
        rb_free(map->allocator, map->keys, hash_map_block_size(map->slot_count), _Alignof(u64),
                map->tag);
    }
}

/* Fewest slots that hold `count` keys at three quarters: a power of two, at least the minimum. */
static u32 hash_map_slots_for(u32 count) {
    u64 slots = RB_HASH_MAP_MIN_SLOTS;
    while ((u64)count * 4u > slots * 3u) {
        slots *= 2u;
    }
    return (u32)slots;
}

/* The slot holding `key`, or the empty slot that ends its probe: the only probe loop. */
static bool hash_map_find(const rb_hash_map *map, u64 key, u32 *slot) {
    if (map->slot_count == 0) {
        return false;
    }
    u32 mask = map->slot_count - 1u;
    u32 i = hash_map_home(map, key);
    /* Ends: the map is never full, so an empty slot always comes. */
    while (map->used[i] != 0) {
        if (map->keys[i] == key) {
            *slot = i;
            return true;
        }
        i = (i + 1u) & mask;
    }
    *slot = i;
    return false;
}

/* `key` is known to be absent and a slot free: the probe's empty slot takes it. */
static void hash_map_insert_new(rb_hash_map *map, u64 key, u64 value) {
    u32  slot = 0;
    bool found = hash_map_find(map, key, &slot);
    RB_ASSERT(!found);
    (void)found;
    map->keys[slot] = key;
    map->values[slot] = value;
    map->used[slot] = 1;
    map->count += 1;
}

/*
 * A new block of `slot_count` slots, every key moved in. The old block is
 * freed only once the new one exists: a failure leaves the map as it was.
 */
static bool hash_map_resize(rb_hash_map *map, u32 slot_count) {
    if ((u64)slot_count > SIZE_MAX / SLOT_BYTES) {
        RB_LOG_ERROR("Hash map: %u slots do not fit in memory", slot_count);
        return false;
    }
    /* Zeroed: every occupancy byte starts empty. */
    u8 *block = rb_alloc(map->allocator, hash_map_block_size(slot_count), _Alignof(u64), map->tag);
    if (block == NULL) {
        return false;
    }
    rb_hash_map old = *map;
    map->keys = (u64 *)block;
    map->values = map->keys + slot_count;
    map->used = (u8 *)(map->values + slot_count);
    map->slot_count = slot_count;
    map->count = 0;
    /* In slot order: the new layout depends only on the old one, as determinism asks. */
    for (u32 i = 0; i < old.slot_count; ++i) {
        if (old.used[i] != 0) {
            hash_map_insert_new(map, old.keys[i], old.values[i]);
        }
    }
    hash_map_free_block(&old);
    return true;
}

/* ============================================================================
 * Map
 * ========================================================================== */

bool rb_hash_map_init(rb_hash_map *map, const rb_hash_map_desc *desc) {
    RB_ASSERT(map != NULL && desc != NULL);
    memset(map, 0, sizeof(*map));
    if (desc->capacity > RB_HASH_MAP_MAX_COUNT) {
        RB_LOG_ERROR("Hash map: capacity %u above %u", desc->capacity, RB_HASH_MAP_MAX_COUNT);
        return false;
    }
    map->allocator = desc->allocator.vtable != NULL ? desc->allocator : rb_heap_allocator();
    map->tag = desc->tag;
    if (desc->capacity != 0 && !hash_map_resize(map, hash_map_slots_for(desc->capacity))) {
        memset(map, 0, sizeof(*map));
        return false;
    }
    return true;
}

void rb_hash_map_deinit(rb_hash_map *map) {
    RB_ASSERT(map != NULL);
    hash_map_free_block(map);
    memset(map, 0, sizeof(*map));
}

bool rb_hash_map_set(rb_hash_map *map, u64 key, u64 value) {
    RB_ASSERT(map != NULL);
    /* A zeroed map was never initialized: it has no allocator to grow with. */
    RB_ASSERT(map->allocator.vtable != NULL);
    u32 slot = 0;
    if (hash_map_find(map, key, &slot)) {
        map->values[slot] = value;
        return true;
    }
    /* Grown before the insert that would pass three quarters: probes stay short. */
    if ((u64)(map->count + 1u) * 4u > (u64)map->slot_count * 3u) {
        if (map->count >= RB_HASH_MAP_MAX_COUNT) {
            RB_LOG_ERROR("Hash map: full at %u keys", RB_HASH_MAP_MAX_COUNT);
            return false;
        }
        u32 slots = map->slot_count == 0 ? RB_HASH_MAP_MIN_SLOTS : map->slot_count * 2u;
        if (!hash_map_resize(map, slots)) {
            return false;
        }
    }
    hash_map_insert_new(map, key, value);
    return true;
}

bool rb_hash_map_get(const rb_hash_map *map, u64 key, u64 *value) {
    RB_ASSERT(map != NULL);
    u32 slot = 0;
    if (!hash_map_find(map, key, &slot)) {
        return false;
    }
    if (value != NULL) {
        *value = map->values[slot];
    }
    return true;
}

/*
 * Emptying the slot alone would cut the probes that passed through it: a key
 * further on would look absent. So the keys after the hole move back into it
 * when that keeps them reachable from their home slot, until an empty slot
 * ends the run.
 */
bool rb_hash_map_remove(rb_hash_map *map, u64 key) {
    RB_ASSERT(map != NULL);
    u32 hole = 0;
    if (!hash_map_find(map, key, &hole)) {
        return false;
    }
    u32 mask = map->slot_count - 1u;
    for (u32 i = (hole + 1u) & mask; map->used[i] != 0; i = (i + 1u) & mask) {
        u32 home = hash_map_home(map, map->keys[i]);
        /* The hole lies between its home and it (cyclically): it may move back. */
        if (hash_map_steps(map, home, i) >= hash_map_steps(map, hole, i)) {
            map->keys[hole] = map->keys[i];
            map->values[hole] = map->values[i];
            hole = i;
        }
    }
    map->used[hole] = 0;
    map->count -= 1;
    return true;
}

u32 rb_hash_map_get_count(const rb_hash_map *map) {
    RB_ASSERT(map != NULL);
    return map->count;
}

rb_hash_map_slot rb_hash_map_get_slot(const rb_hash_map *map, u32 index) {
    RB_ASSERT(map != NULL && index < map->slot_count);
    rb_hash_map_slot slot = {0};
    if (map->used[index] != 0) {
        slot.used = true;
        slot.key = map->keys[index];
        slot.value = map->values[index];
        slot.distance = hash_map_steps(map, hash_map_home(map, slot.key), index);
    }
    return slot;
}
