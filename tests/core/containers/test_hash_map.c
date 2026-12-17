/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Hash map (ADR 0038): probing, removal by backward shift, growth, failures. */
#include "rb_test.h"

#include <reborn/core/hash_map.h>
#include <reborn/core/random.h>

#include <string.h>

#include "failing_allocator.h"

/* ============================================================================
 * Helpers
 * ========================================================================== */

/* The slot holding `key`, or slot_count when it is not in. */
static u32 slot_of(const rb_hash_map *map, u64 key) {
    for (u32 i = 0; i < map->slot_count; ++i) {
        rb_hash_map_slot slot = rb_hash_map_get_slot(map, i);
        if (slot.used && slot.key == key) {
            return i;
        }
    }
    return map->slot_count;
}

/* The home slot of `key` in a map of 8 slots: where it lands alone. */
static u32 home_in_8(u64 key) {
    rb_hash_map map;
    RB_EXPECT(rb_hash_map_init(&map, &(rb_hash_map_desc){.capacity = 1}));
    RB_EXPECT_EQ_UINT(map.slot_count, 8);
    RB_EXPECT(rb_hash_map_set(&map, key, 0));
    u32 home = slot_of(&map, key);
    rb_hash_map_deinit(&map);
    return home;
}

/* `count` keys, from `start` upwards, whose home in 8 slots is `home`. */
static void keys_with_home(u32 home, u64 start, u64 *keys, u32 count) {
    u64 key = start;
    for (u32 found = 0; found < count; ++key) {
        if (home_in_8(key) == home) {
            keys[found++] = key;
        }
    }
}

/* ============================================================================
 * Basics
 * ========================================================================== */

RB_TEST(hash_map, an_empty_map_finds_nothing) {
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){0}));
    RB_EXPECT_EQ_UINT(map.slot_count, 0); /* nothing allocated before the first key */
    RB_EXPECT(!rb_hash_map_get(&map, 42, NULL));
    RB_EXPECT(!rb_hash_map_remove(&map, 42));
    RB_EXPECT_EQ_UINT(rb_hash_map_get_count(&map), 0);
    rb_hash_map_deinit(&map);
}

RB_TEST(hash_map, set_inserts_then_replaces) {
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){0}));
    RB_EXPECT(rb_hash_map_set(&map, 7, 100));
    RB_EXPECT(rb_hash_map_set(&map, 7, 200));
    RB_EXPECT_EQ_UINT(rb_hash_map_get_count(&map), 1);
    u64 value = 0;
    RB_EXPECT(rb_hash_map_get(&map, 7, &value));
    RB_EXPECT_EQ_UINT(value, 200);
    rb_hash_map_deinit(&map);
}

/* No key value means "empty": 0 is a codepoint and a cell like any other. */
RB_TEST(hash_map, zero_and_the_largest_key_are_keys) {
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){0}));
    RB_EXPECT(!rb_hash_map_get(&map, 0, NULL));
    RB_EXPECT(rb_hash_map_set(&map, 0, 1));
    RB_EXPECT(rb_hash_map_set(&map, UINT64_MAX, 2));
    u64 value = 0;
    RB_EXPECT(rb_hash_map_get(&map, 0, &value));
    RB_EXPECT_EQ_UINT(value, 1);
    RB_EXPECT(rb_hash_map_get(&map, UINT64_MAX, &value));
    RB_EXPECT_EQ_UINT(value, 2);
    RB_EXPECT(rb_hash_map_remove(&map, 0));
    RB_EXPECT(!rb_hash_map_get(&map, 0, NULL));
    rb_hash_map_deinit(&map);
}

/* ============================================================================
 * Probing and removal
 * ========================================================================== */

/* Three keys sharing the last slot: the second and third wrap to the start. */
RB_TEST(hash_map, collisions_probe_forward_and_wrap) {
    u64 keys[3];
    keys_with_home(7, 0, keys, 3);
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){.capacity = 3}));
    for (u32 i = 0; i < 3; ++i) {
        RB_EXPECT(rb_hash_map_set(&map, keys[i], i));
    }
    const u32 slots[3] = {7, 0, 1};
    for (u32 i = 0; i < 3; ++i) {
        rb_hash_map_slot slot = rb_hash_map_get_slot(&map, slots[i]);
        RB_EXPECT(slot.used);
        RB_EXPECT_EQ_UINT(slot.key, keys[i]);
        RB_EXPECT_EQ_UINT(slot.distance, i);
        u64 value = 99;
        RB_EXPECT(rb_hash_map_get(&map, keys[i], &value));
        RB_EXPECT_EQ_UINT(value, i);
    }
    rb_hash_map_deinit(&map);
}

/* Emptying the first slot of the run alone would make the other two unreachable. */
RB_TEST(hash_map, removal_moves_the_run_back) {
    u64 keys[3];
    keys_with_home(7, 0, keys, 3);
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){.capacity = 3}));
    for (u32 i = 0; i < 3; ++i) {
        RB_EXPECT(rb_hash_map_set(&map, keys[i], i));
    }
    RB_EXPECT(rb_hash_map_remove(&map, keys[0]));
    RB_EXPECT_EQ_UINT(slot_of(&map, keys[1]), 7);
    RB_EXPECT_EQ_UINT(slot_of(&map, keys[2]), 0);
    RB_EXPECT(!rb_hash_map_get_slot(&map, 1).used);
    RB_EXPECT(!rb_hash_map_get(&map, keys[0], NULL));
    RB_EXPECT(rb_hash_map_get(&map, keys[1], NULL));
    RB_EXPECT(rb_hash_map_get(&map, keys[2], NULL));
    RB_EXPECT_EQ_UINT(rb_hash_map_get_count(&map), 2);
    rb_hash_map_deinit(&map);
}

/* A key at its home stays there: moving it before its home would hide it. */
RB_TEST(hash_map, removal_keeps_a_key_at_its_home) {
    u64 at_6;
    u64 at_7;
    keys_with_home(6, 0, &at_6, 1);
    keys_with_home(7, 0, &at_7, 1);
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){.capacity = 2}));
    RB_EXPECT(rb_hash_map_set(&map, at_6, 6));
    RB_EXPECT(rb_hash_map_set(&map, at_7, 7));
    RB_EXPECT(rb_hash_map_remove(&map, at_6));
    RB_EXPECT_EQ_UINT(slot_of(&map, at_7), 7);
    RB_EXPECT(rb_hash_map_get(&map, at_7, NULL));
    rb_hash_map_deinit(&map);
}

/* ============================================================================
 * Capacity and growth
 * ========================================================================== */

RB_TEST(hash_map, capacity_avoids_growing) {
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){.capacity = 64}));
    RB_EXPECT_EQ_UINT(map.slot_count, 128); /* 64 keys at three quarters */
    for (u64 key = 0; key < 64; ++key) {
        RB_EXPECT(rb_hash_map_set(&map, key, key));
    }
    RB_EXPECT_EQ_UINT(map.slot_count, 128);
    rb_hash_map_deinit(&map);
}

RB_TEST(hash_map, grows_past_three_quarters_and_keeps_every_key) {
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){0}));
    for (u64 key = 0; key < 6; ++key) {
        RB_EXPECT(rb_hash_map_set(&map, key, key * 10));
    }
    RB_EXPECT_EQ_UINT(map.slot_count, 8); /* 6 of 8: three quarters exactly */
    RB_EXPECT(rb_hash_map_set(&map, 6, 60));
    RB_EXPECT_EQ_UINT(map.slot_count, 16);
    for (u64 key = 0; key < 10000; ++key) {
        RB_EXPECT(rb_hash_map_set(&map, key, key * 10));
    }
    RB_EXPECT_EQ_UINT(rb_hash_map_get_count(&map), 10000);
    RB_EXPECT_EQ_UINT(map.slot_count, 16384);
    for (u64 key = 0; key < 10000; ++key) {
        u64 value = 0;
        RB_EXPECT(rb_hash_map_get(&map, key, &value) && value == key * 10);
    }
    rb_hash_map_deinit(&map);
}

RB_TEST(hash_map, a_capacity_too_large_is_refused) {
    rb_hash_map map;
    RB_EXPECT(!rb_hash_map_init(&map, &(rb_hash_map_desc){.capacity = RB_HASH_MAP_MAX_COUNT + 1}));
    RB_EXPECT_EQ_UINT(map.slot_count, 0);
}

/* ============================================================================
 * Allocation failures
 * ========================================================================== */

RB_TEST(hash_map, init_fails_cleanly) {
    rb_failing_allocator failing;
    rb_failing_allocator_init(&failing, rb_heap_allocator(), 1);
    rb_hash_map map;
    RB_EXPECT(
        !rb_hash_map_init(&map, &(rb_hash_map_desc){.allocator = rb_failing_allocator_get(&failing),
                                                    .capacity = 10}));
    RB_EXPECT_EQ_UINT(map.slot_count, 0);
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
}

/* The growth fails: the map keeps its old slots and every key in them. */
RB_TEST(hash_map, a_failed_growth_leaves_the_map_unchanged) {
    rb_failing_allocator failing;
    rb_failing_allocator_init(&failing, rb_heap_allocator(), 2);
    rb_hash_map map;
    RB_REQUIRE(
        rb_hash_map_init(&map, &(rb_hash_map_desc){.allocator = rb_failing_allocator_get(&failing),
                                                   .tag = RB_MEMORY_TAG_GAME}));
    for (u64 key = 0; key < 6; ++key) {
        RB_EXPECT(rb_hash_map_set(&map, key, key)); /* allocation 1: 8 slots */
    }
    RB_EXPECT(!rb_hash_map_set(&map, 6, 6)); /* allocation 2: 16 slots, fails */
    RB_EXPECT_EQ_UINT(failing.failure_count, 1);
    RB_EXPECT_EQ_UINT(map.slot_count, 8);
    RB_EXPECT_EQ_UINT(rb_hash_map_get_count(&map), 6);
    for (u64 key = 0; key < 6; ++key) {
        RB_EXPECT(rb_hash_map_get(&map, key, NULL));
    }
    RB_EXPECT(!rb_hash_map_get(&map, 6, NULL));
    /* Replacing a value never needs to grow. */
    RB_EXPECT(rb_hash_map_set(&map, 5, 50));
    rb_hash_map_deinit(&map);
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
}

/*
 * Keys that differ only in their high bits (a cell's x packed above its y)
 * would all share one home slot without the mixer: a single run of 96.
 */
RB_TEST(hash_map, keys_in_a_pattern_spread_out) {
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){.capacity = 96}));
    for (u64 x = 0; x < 96; ++x) {
        RB_EXPECT(rb_hash_map_set(&map, x << 32, x));
    }
    u32 longest = 0;
    for (u32 i = 0; i < map.slot_count; ++i) {
        rb_hash_map_slot slot = rb_hash_map_get_slot(&map, i);
        longest = slot.distance > longest ? slot.distance : longest;
    }
    /* 95 without the mixer; 14 with fmix64, a usual longest run at three quarters. */
    RB_EXPECT(longest < 32);
    rb_hash_map_deinit(&map);
}

/* ============================================================================
 * Against a reference
 * ========================================================================== */

#define REFERENCE_KEYS 512u

/*
 * Random sets and removes over a small key range, so keys collide, runs form
 * and break, and the map grows; checked after each against a plain array.
 */
RB_TEST(hash_map, random_operations_match_a_reference) {
    static bool present[REFERENCE_KEYS];
    static u64  values[REFERENCE_KEYS];
    memset(present, 0, sizeof(present));
    rb_rng      rng = rb_rng_make(38);
    rb_hash_map map;
    RB_REQUIRE(rb_hash_map_init(&map, &(rb_hash_map_desc){0}));
    u32 count = 0;
    for (u32 op = 0; op < 20000; ++op) {
        u32 key = rb_rng_range_u32(&rng, 0, REFERENCE_KEYS);
        if (rb_rng_range_u32(&rng, 0, 3) != 0) {
            u64 value = rb_rng_u32(&rng);
            RB_REQUIRE(rb_hash_map_set(&map, key, value));
            count += present[key] ? 0 : 1;
            present[key] = true;
            values[key] = value;
        } else {
            RB_REQUIRE(rb_hash_map_remove(&map, key) == present[key]);
            count -= present[key] ? 1 : 0;
            present[key] = false;
        }
    }
    RB_EXPECT_EQ_UINT(rb_hash_map_get_count(&map), count);
    for (u32 key = 0; key < REFERENCE_KEYS; ++key) {
        u64 value = 0;
        RB_EXPECT(rb_hash_map_get(&map, key, &value) == present[key]);
        RB_EXPECT(!present[key] || value == values[key]);
    }
    /* No gap inside a run: every key's slots from home to it are occupied. */
    for (u32 i = 0; i < map.slot_count; ++i) {
        rb_hash_map_slot slot = rb_hash_map_get_slot(&map, i);
        for (u32 back = 1; slot.used && back <= slot.distance; ++back) {
            RB_EXPECT(rb_hash_map_get_slot(&map, (i - back) & (map.slot_count - 1)).used);
        }
    }
    rb_hash_map_deinit(&map);
}

/* Same operations, same layout: two maps at different addresses end up identical. */
RB_TEST(hash_map, the_layout_is_deterministic) {
    rb_hash_map a;
    rb_hash_map b;
    RB_REQUIRE(rb_hash_map_init(&a, &(rb_hash_map_desc){0}));
    RB_REQUIRE(rb_hash_map_init(&b, &(rb_hash_map_desc){0}));
    for (u64 key = 0; key < 100; ++key) {
        RB_EXPECT(rb_hash_map_set(&a, key * 7919, key));
        RB_EXPECT(rb_hash_map_set(&b, key * 7919, key));
    }
    RB_REQUIRE(a.slot_count == b.slot_count);
    RB_EXPECT(memcmp(a.keys, b.keys, a.slot_count * sizeof(u64)) == 0);
    RB_EXPECT(memcmp(a.used, b.used, a.slot_count) == 0);
    rb_hash_map_deinit(&a);
    rb_hash_map_deinit(&b);
}
