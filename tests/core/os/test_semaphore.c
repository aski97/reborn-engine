/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Semaphores: the count, and a thread that sleeps on it. */
#include "rb_test.h"

#include <reborn/core/thread.h>

#include "core/os/os_semaphore.h"

RB_TEST(semaphore, starts_at_zero_and_counts_the_posts) {
    rb_os_semaphore semaphore;
    RB_REQUIRE(rb_os_semaphore_init(&semaphore));
    RB_EXPECT(!rb_os_semaphore_try_wait(&semaphore));
    rb_os_semaphore_post(&semaphore);
    rb_os_semaphore_post(&semaphore);
    rb_os_semaphore_wait(&semaphore);
    RB_EXPECT(rb_os_semaphore_try_wait(&semaphore));
    RB_EXPECT(!rb_os_semaphore_try_wait(&semaphore));
    rb_os_semaphore_deinit(&semaphore);
}

/* Plain numbers handed from one thread to the other and back, one at a time. */
typedef struct semaphore_exchange {
    rb_os_semaphore asked;
    rb_os_semaphore answered;
    u32             number;
} semaphore_exchange;

#define EXCHANGE_COUNT 1000u

static void exchange_run(void *user) {
    semaphore_exchange *exchange = user;
    for (u32 i = 0; i < EXCHANGE_COUNT; ++i) {
        rb_os_semaphore_wait(&exchange->asked);
        exchange->number *= 2;
        rb_os_semaphore_post(&exchange->answered);
    }
}

RB_TEST(semaphore, a_wait_sees_what_was_written_before_the_post) {
    semaphore_exchange exchange = {0};
    RB_REQUIRE(rb_os_semaphore_init(&exchange.asked));
    RB_REQUIRE(rb_os_semaphore_init(&exchange.answered));
    rb_thread *thread = rb_thread_start(
        &(rb_thread_desc){.name = RB_STRING("exchange"), .fn = exchange_run, .user = &exchange});
    RB_REQUIRE(thread != NULL);
    u32 wrong = 0;
    for (u32 i = 0; i < EXCHANGE_COUNT; ++i) {
        exchange.number = i;
        rb_os_semaphore_post(&exchange.asked);
        rb_os_semaphore_wait(&exchange.answered);
        wrong += exchange.number != 2 * i;
    }
    rb_thread_join(thread);
    RB_EXPECT_EQ_UINT(wrong, 0);
    rb_os_semaphore_deinit(&exchange.asked);
    rb_os_semaphore_deinit(&exchange.answered);
}
