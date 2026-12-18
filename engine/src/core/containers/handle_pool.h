/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Generational handle pool.
 *
 * Hands out u32 ids that name a slot and detect stale use: every slot has a
 * generation that changes when it is freed, and an id is valid only while its
 * generation matches the slot's. The pool stores no user data: each system
 * keeps its own arrays indexed by rb_handle_index(id).
 */
#ifndef RB_CORE_CONTAINERS_HANDLE_POOL_H
#define RB_CORE_CONTAINERS_HANDLE_POOL_H

#include <reborn/core/defines.h>

/* ============================================================================
 * Id encoding
 * ========================================================================== */

/*
 * id = generation << 20 | index. 20 index bits name a million slots, enough
 * for entities; 12 generation bits run out after 4095 uses of a slot, which is
 * then retired: wrapping would make old ids valid again.
 */
#define RB_HANDLE_INDEX_BITS      20u
#define RB_HANDLE_GENERATION_BITS 12u
#define RB_HANDLE_INDEX_MASK      ((1u << RB_HANDLE_INDEX_BITS) - 1u)
#define RB_HANDLE_CAPACITY_MAX    (1u << RB_HANDLE_INDEX_BITS)
#define RB_HANDLE_GENERATION_MAX  ((1u << RB_HANDLE_GENERATION_BITS) - 1u)

/* Generations start at 1, so no live id is ever 0: zeroed handles are invalid. */
#define RB_HANDLE_INVALID 0u

RB_INLINE u32 rb_handle_index(u32 id) {
    return id & RB_HANDLE_INDEX_MASK;
}

RB_INLINE u32 rb_handle_generation(u32 id) {
    return id >> RB_HANDLE_INDEX_BITS;
}

/* ============================================================================
 * Pool
 * ========================================================================== */

typedef struct rb_handle_pool {
    /* Current generation of each slot; RB_HANDLE_GENERATION_MAX + 1 marks a retired slot. */
    u16 *generations;
    /* Stack of free slot indices: the top is at free_slots[free_count - 1]. */
    u32 *free_slots;
    u32  capacity;
    u32  free_count;
    u32  retired_count;
} rb_handle_pool;

/*
 * Both arrays must hold `capacity` elements and outlive the pool: the caller
 * owns the memory. Fails if capacity is 0 or above RB_HANDLE_CAPACITY_MAX.
 * Slots are handed out from index 0 upwards.
 */
bool rb_handle_pool_init(rb_handle_pool *pool, u16 *generations, u32 *free_slots, u32 capacity);

/* Returns RB_HANDLE_INVALID when every slot is in use or retired. */
u32 rb_handle_pool_alloc(rb_handle_pool *pool);

/* Returns false, and changes nothing, if the id is not live (stale, freed twice, garbage). */
bool rb_handle_pool_free(rb_handle_pool *pool, u32 id);

bool rb_handle_pool_is_valid(const rb_handle_pool *pool, u32 id);

/* Number of live ids. */
u32 rb_handle_pool_get_count(const rb_handle_pool *pool);

#endif /* RB_CORE_CONTAINERS_HANDLE_POOL_H */
