/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Single-producer single-consumer ring.
 *
 * Each position has one writer, so no read-modify-write is ever needed: plain
 * atomic loads and stores, whose order does the synchronizing. A thread loads
 * its own position relaxed (nobody else changes it) and the other thread's
 * with acquire; it stores its own with release. Release-acquire pairs make
 * everything written before the store visible to the thread that loads it:
 * the producer's slot before its commit, the consumer's read before its pop
 * (so the producer never overwrites a slot still being read).
 *
 * head and tail share a cache line, so every store by one side makes the other
 * side's core fetch the line again (false sharing). Padding them apart is not
 * worth it for the few elements a frame the engine's queues carry.
 */
#include "core/containers/spsc_ring.h"

#include <reborn/core/assert.h>

static u32 spsc_count(u32 head, u32 tail, u32 capacity) {
    return tail >= head ? tail - head : tail + 2u * capacity - head;
}

static u32 spsc_next(u32 position, u32 capacity) {
    return position + 1u == 2u * capacity ? 0u : position + 1u;
}

static u32 spsc_slot(u32 position, u32 capacity) {
    return position >= capacity ? position - capacity : position;
}

void rb_spsc_ring_init(rb_spsc_ring *ring, u32 capacity) {
    RB_ASSERT(ring != NULL);
    /* Positions go up to 2 * capacity - 1, which must fit a u32. */
    RB_ASSERT(capacity <= 0x7FFFFFFFu);
    atomic_init(&ring->head, 0u);
    atomic_init(&ring->tail, 0u);
    ring->capacity = capacity;
}

bool rb_spsc_ring_reserve(rb_spsc_ring *ring, u32 *out_index) {
    RB_ASSERT(ring != NULL && out_index != NULL);
    u32 tail = atomic_load_explicit(&ring->tail, memory_order_relaxed);
    u32 head = atomic_load_explicit(&ring->head, memory_order_acquire);
    if (spsc_count(head, tail, ring->capacity) == ring->capacity) {
        return false;
    }
    *out_index = spsc_slot(tail, ring->capacity);
    return true;
}

void rb_spsc_ring_commit(rb_spsc_ring *ring) {
    RB_ASSERT(ring != NULL);
    u32 tail = atomic_load_explicit(&ring->tail, memory_order_relaxed);
    atomic_store_explicit(&ring->tail, spsc_next(tail, ring->capacity), memory_order_release);
}

bool rb_spsc_ring_peek(rb_spsc_ring *ring, u32 *out_index) {
    RB_ASSERT(ring != NULL && out_index != NULL);
    u32 head = atomic_load_explicit(&ring->head, memory_order_relaxed);
    u32 tail = atomic_load_explicit(&ring->tail, memory_order_acquire);
    if (head == tail) {
        return false;
    }
    *out_index = spsc_slot(head, ring->capacity);
    return true;
}

void rb_spsc_ring_pop(rb_spsc_ring *ring) {
    RB_ASSERT(ring != NULL);
    u32 head = atomic_load_explicit(&ring->head, memory_order_relaxed);
    atomic_store_explicit(&ring->head, spsc_next(head, ring->capacity), memory_order_release);
}

u32 rb_spsc_ring_get_count(rb_spsc_ring *ring) {
    RB_ASSERT(ring != NULL);
    u32 head = atomic_load_explicit(&ring->head, memory_order_acquire);
    u32 tail = atomic_load_explicit(&ring->tail, memory_order_acquire);
    return spsc_count(head, tail, ring->capacity);
}
