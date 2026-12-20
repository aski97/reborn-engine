/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The ring between two threads: its index logic on one thread, then a producer and a consumer. */
#include "rb_test.h"

#include <reborn/core/thread.h>

#include <stdatomic.h>

#include "core/containers/spsc_ring.h"

/* ============================================================================
 * One thread: the index logic
 * ========================================================================== */

RB_TEST(spsc_ring, peek_fails_when_empty) {
    rb_spsc_ring ring;
    rb_spsc_ring_init(&ring, 4);
    u32 index = 0;
    RB_EXPECT(!rb_spsc_ring_peek(&ring, &index));
    RB_EXPECT_EQ_UINT(rb_spsc_ring_get_count(&ring), 0);
}

RB_TEST(spsc_ring, reserve_fails_when_full_and_uses_every_slot) {
    rb_spsc_ring ring;
    rb_spsc_ring_init(&ring, 3);
    u32 index = 0;
    for (u32 i = 0; i < 3; ++i) {
        RB_REQUIRE(rb_spsc_ring_reserve(&ring, &index));
        RB_EXPECT_EQ_UINT(index, i);
        rb_spsc_ring_commit(&ring);
    }
    RB_EXPECT(!rb_spsc_ring_reserve(&ring, &index));
    RB_EXPECT_EQ_UINT(rb_spsc_ring_get_count(&ring), 3);
}

RB_TEST(spsc_ring, zero_capacity_is_full_and_empty) {
    rb_spsc_ring ring;
    rb_spsc_ring_init(&ring, 0);
    u32 index = 0;
    RB_EXPECT(!rb_spsc_ring_reserve(&ring, &index));
    RB_EXPECT(!rb_spsc_ring_peek(&ring, &index));
}

RB_TEST(spsc_ring, reserved_slot_is_invisible_until_commit) {
    rb_spsc_ring ring;
    rb_spsc_ring_init(&ring, 2);
    u32 index = 0;
    RB_REQUIRE(rb_spsc_ring_reserve(&ring, &index));
    RB_EXPECT(!rb_spsc_ring_peek(&ring, &index));
    rb_spsc_ring_commit(&ring);
    RB_EXPECT(rb_spsc_ring_peek(&ring, &index));
}

RB_TEST(spsc_ring, peeked_slot_stays_queued_until_release) {
    rb_spsc_ring ring;
    rb_spsc_ring_init(&ring, 1);
    u32 index = 0;
    RB_REQUIRE(rb_spsc_ring_reserve(&ring, &index));
    rb_spsc_ring_commit(&ring);
    RB_REQUIRE(rb_spsc_ring_peek(&ring, &index));
    RB_EXPECT(!rb_spsc_ring_reserve(&ring, &index));
    rb_spsc_ring_pop(&ring);
    RB_EXPECT(rb_spsc_ring_reserve(&ring, &index));
}

/* Positions wrap at twice the capacity: go round many times, with a capacity that is not 2^n. */
RB_TEST(spsc_ring, keeps_fifo_order_across_many_wraps) {
    rb_spsc_ring ring;
    u32          values[5];
    rb_spsc_ring_init(&ring, RB_ARRAY_COUNT(values));

    u32 next_in = 0;
    u32 next_out = 0;
    u32 index = 0;
    for (u32 round = 0; round < 100; ++round) {
        /* 3 in, 2 out: the fill level sweeps from empty to full and back. */
        for (u32 i = 0; i < 3; ++i) {
            if (rb_spsc_ring_reserve(&ring, &index)) {
                values[index] = next_in++;
                rb_spsc_ring_commit(&ring);
            }
        }
        for (u32 i = 0; i < 2 + (round % 3 == 0 ? 3 : 0); ++i) {
            if (rb_spsc_ring_peek(&ring, &index)) {
                RB_EXPECT_EQ_UINT(values[index], next_out);
                ++next_out;
                rb_spsc_ring_pop(&ring);
            }
        }
        RB_EXPECT_EQ_UINT(rb_spsc_ring_get_count(&ring), next_in - next_out);
    }
    RB_EXPECT(next_out > 200);
}

/* ============================================================================
 * Two threads: the point of the ring
 * ========================================================================== */

#define SPSC_STRESS_COUNT 200000u

typedef struct spsc_stress {
    rb_spsc_ring ring;
    u32          values[7]; /* small and not 2^n: full and empty, and every wrap, happen often */
} spsc_stress;

static void spsc_stress_producer(void *user) {
    spsc_stress *s = user;
    u32          index = 0;
    for (u32 next = 0; next < SPSC_STRESS_COUNT;) {
        if (rb_spsc_ring_reserve(&s->ring, &index)) {
            s->values[index] = next++;
            rb_spsc_ring_commit(&s->ring);
        }
    }
}

/*
 * Without the release-acquire pairs the consumer could see the new tail
 * before the value written ahead of it, and find a stale number in the slot.
 */
RB_TEST(spsc_ring, another_thread_sees_every_value_once_and_in_order) {
    spsc_stress s;
    rb_spsc_ring_init(&s.ring, RB_ARRAY_COUNT(s.values));
    rb_thread *producer = rb_thread_start(&(rb_thread_desc){
        .name = RB_STRING("spsc-producer"), .fn = spsc_stress_producer, .user = &s});
    RB_REQUIRE(producer != NULL);

    u32 expected = 0;
    u32 wrong = 0;
    u32 index = 0;
    while (expected < SPSC_STRESS_COUNT) {
        if (rb_spsc_ring_peek(&s.ring, &index)) {
            wrong += s.values[index] != expected;
            ++expected;
            rb_spsc_ring_pop(&s.ring);
        }
    }
    rb_thread_join(producer);
    RB_EXPECT_EQ_UINT(wrong, 0);
    RB_EXPECT(!rb_spsc_ring_peek(&s.ring, &index));
}
