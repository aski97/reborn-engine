/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Single-producer single-consumer ring, lock-free (ADR 0033).
 *
 * The index logic of rb_ring (ADR 0007) shared by two threads: one thread only
 * pushes, one other thread only pops, neither ever waits. Like rb_ring it never
 * touches elements: the caller owns a typed array of `capacity` slots.
 *
 *   producer                                consumer
 *   u32 i;                                  u32 i;
 *   if (rb_spsc_ring_reserve(&r, &i)) {     while (rb_spsc_ring_peek(&r, &i)) {
 *       slots[i] = value;                       use(&slots[i]);
 *       rb_spsc_ring_commit(&r);                rb_spsc_ring_pop(&r);
 *   }                                       }
 *
 * Two steps on each side because the slot is written (or read) between them:
 * commit publishes a slot only once it is complete, pop hands it back only once
 * it has been read. With a second producer or consumer, it breaks.
 */
#ifndef RB_CORE_CONTAINERS_SPSC_RING_H
#define RB_CORE_CONTAINERS_SPSC_RING_H

#include <reborn/core/defines.h>

#include <stdatomic.h>

/*
 * Positions run from 0 to 2 * capacity - 1, and a slot is a position modulo
 * capacity. Twice the range tells a full ring (positions `capacity` apart) from
 * an empty one (equal positions) with no count, which both threads would have
 * to write, and no slot left unused. Any capacity works, as with rb_ring.
 */
typedef struct rb_spsc_ring {
    _Atomic(u32) head; /* oldest element; written by the consumer only */
    _Atomic(u32) tail; /* next slot to fill; written by the producer only */
    u32          capacity;
} rb_spsc_ring;

/* Before either thread uses it. A capacity of 0 is always full and empty. Up to 2^31 - 1. */
void rb_spsc_ring_init(rb_spsc_ring *ring, u32 capacity);

/* Producer: the slot to write next, in *out_index. False if full. Nothing changes until commit. */
bool rb_spsc_ring_reserve(rb_spsc_ring *ring, u32 *out_index);

/* Producer: publishes the reserved slot. After a successful reserve only. */
void rb_spsc_ring_commit(rb_spsc_ring *ring);

/* Consumer: the oldest slot, in *out_index. False if empty. It stays queued until pop. */
bool rb_spsc_ring_peek(rb_spsc_ring *ring, u32 *out_index);

/* Consumer: removes the slot peek returned. After a successful peek only. */
void rb_spsc_ring_pop(rb_spsc_ring *ring);

/*
 * The elements queued, from either thread: a snapshot the other thread may
 * already have changed. For statistics, not for decisions.
 */
u32 rb_spsc_ring_get_count(rb_spsc_ring *ring);

#endif /* RB_CORE_CONTAINERS_SPSC_RING_H */
