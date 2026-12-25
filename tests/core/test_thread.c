/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Threads: start and join, what they log, the registry of the live ones. */
#include "rb_test.h"

#include <reborn/core/clock.h>
#include <reborn/core/log.h>
#include <reborn/core/memory.h>
#include <reborn/core/thread.h>

#include <stdatomic.h>
#include <stdio.h>

#include "core/log_internal.h"

/* ============================================================================
 * Helpers
 * ========================================================================== */

/* What a sink saw of the records other threads logged; main-thread records only counted. */
typedef struct thread_capture {
    u32          from_threads;
    u32          from_main;
    rb_log_level level;
    f64          time;      /* of the last thread record */
    f64          main_time; /* of the last main-thread record */
    u64          frame;     /* of the last thread record, as its step */
    u64          step;
    char         thread[RB_THREAD_NAME_MAX];
    char         message[RB_LOG_MESSAGE_MAX];
} thread_capture;

static void thread_capture_sink(const rb_log_record *record, void *user) {
    thread_capture *c = user;
    if (record->thread.data == NULL) {
        ++c->from_main;
        c->main_time = record->time;
        snprintf(c->message, sizeof(c->message), RB_STRING_FMT, RB_STRING_ARG(record->message));
        return;
    }
    ++c->from_threads;
    c->level = record->level;
    c->time = record->time;
    c->frame = record->frame;
    c->step = record->step;
    snprintf(c->thread, sizeof(c->thread), RB_STRING_FMT, RB_STRING_ARG(record->thread));
    snprintf(c->message, sizeof(c->message), RB_STRING_FMT, RB_STRING_ARG(record->message));
}

/* The thread's side of a test: what to do, and a flag it raises when done. */
typedef struct thread_job {
    u32         logs;  /* records to log */
    atomic_bool done;  /* raised after logging, so the test can look before it joins */
    atomic_bool leave; /* the test lets the thread end */
    u32         ran;   /* written by the thread, read after join: join orders the two */
    void       *seen_user;
} thread_job;

static void thread_job_run(void *user) {
    thread_job *job = user;
    job->seen_user = user;
    ++job->ran;
    for (u32 i = 0; i < job->logs; ++i) {
        RB_LOG_INFO("record %u from the thread", i);
    }
    atomic_store(&job->done, true);
    while (!atomic_load(&job->leave)) {
        rb_time_sleep(RB_NS_PER_MS / 10);
    }
}

static void thread_job_wait(thread_job *job) {
    while (!atomic_load(&job->done)) {
        rb_time_sleep(RB_NS_PER_MS / 10);
    }
}

/* ============================================================================
 * Start and join
 * ========================================================================== */

RB_TEST(thread, runs_its_function_with_the_user_pointer_and_join_waits_for_it) {
    thread_job job = {.leave = true};
    rb_thread *thread = rb_thread_start(
        &(rb_thread_desc){.name = RB_STRING("worker"), .fn = thread_job_run, .user = &job});
    RB_REQUIRE(thread != NULL);
    RB_EXPECT_EQ_STR(rb_thread_get_name(thread), "worker");
    rb_thread_join(thread);
    RB_EXPECT_EQ_UINT(job.ran, 1);
    RB_EXPECT(job.seen_user == &job);
}

RB_TEST(thread, long_name_is_cut_to_the_maximum) {
    const char *name = "abcdefghijklmnopqrstuvwxyz0123456789"; /* 36 bytes */
    thread_job  job = {.leave = true};
    rb_thread  *thread = rb_thread_start(
        &(rb_thread_desc){.name = rb_string_from_cstr(name), .fn = thread_job_run, .user = &job});
    RB_REQUIRE(thread != NULL);
    RB_EXPECT_EQ_STR(rb_thread_get_name(thread), "abcdefghijklmnopqrstuvwxyz01234");
    rb_thread_join(thread);
}

RB_TEST(thread, gives_its_memory_back_on_join) {
    rb_memory_stats before = rb_memory_get_stats(RB_MEMORY_TAG_THREAD);
    thread_job      job = {.leave = true};
    rb_thread      *thread = rb_thread_start(
        &(rb_thread_desc){.name = RB_STRING("worker"), .fn = thread_job_run, .user = &job});
    RB_REQUIRE(thread != NULL);
    RB_EXPECT(rb_memory_get_stats(RB_MEMORY_TAG_THREAD).live_bytes > before.live_bytes);
    rb_thread_join(thread);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_THREAD).live_bytes, before.live_bytes);
}

RB_TEST(thread, join_of_null_does_nothing) {
    rb_thread_join(NULL);
}

/* ============================================================================
 * Logging from the thread
 * ========================================================================== */

RB_TEST(thread, log_waits_in_the_queue_until_the_main_thread_drains_it) {
    thread_capture c = {0};
    RB_REQUIRE(rb_log_add_sink(thread_capture_sink, &c, RB_LOG_LEVEL_INFO));
    thread_job job = {.logs = 1};
    rb_thread *thread = rb_thread_start(
        &(rb_thread_desc){.name = RB_STRING("worker"), .fn = thread_job_run, .user = &job});
    RB_REQUIRE(thread != NULL);
    thread_job_wait(&job);

    RB_EXPECT_EQ_UINT(c.from_threads, 0);
    RB_EXPECT_EQ_UINT(rb_thread_get_stats(thread).log_queued, 1);
    /* Logged after the thread's record, delivered before it. */
    RB_LOG_INFO("after the thread, before the drain");
    rb_log_drain();
    RB_EXPECT_EQ_UINT(c.from_threads, 1);
    RB_EXPECT_EQ_STR(c.thread, "worker");
    RB_EXPECT_EQ_STR(c.message, "record 0 from the thread");
    RB_EXPECT_EQ_INT(c.level, RB_LOG_LEVEL_INFO);
    /* The time it was logged, not the time it was delivered. */
    RB_EXPECT(c.time <= c.main_time);
    RB_EXPECT_EQ_UINT(rb_thread_get_stats(thread).log_queued, 0);

    atomic_store(&job.leave, true);
    rb_thread_join(thread);
    rb_log_remove_sink(thread_capture_sink, &c);
}

/* Like the time: the frame it was logged in, not the one it was delivered in. */
RB_TEST(thread, a_record_keeps_the_frame_it_was_logged_in) {
    thread_capture c = {0};
    RB_REQUIRE(rb_log_add_sink(thread_capture_sink, &c, RB_LOG_LEVEL_INFO));
    rb_log_set_frame(7, 5);
    thread_job job = {.logs = 1, .leave = true};
    rb_thread *thread = rb_thread_start(
        &(rb_thread_desc){.name = RB_STRING("worker"), .fn = thread_job_run, .user = &job});
    RB_REQUIRE(thread != NULL);
    thread_job_wait(&job);
    rb_log_set_frame(8, 6);
    rb_thread_join(thread);
    rb_log_set_frame(0, 0);
    rb_log_remove_sink(thread_capture_sink, &c);
    RB_EXPECT_EQ_UINT(c.from_threads, 1);
    RB_EXPECT_EQ_UINT(c.frame, 7);
    RB_EXPECT_EQ_UINT(c.step, 5);
}

RB_TEST(thread, join_delivers_what_is_still_queued) {
    thread_capture c = {0};
    RB_REQUIRE(rb_log_add_sink(thread_capture_sink, &c, RB_LOG_LEVEL_INFO));
    thread_job job = {.logs = 3, .leave = true};
    rb_thread *thread = rb_thread_start(
        &(rb_thread_desc){.name = RB_STRING("worker"), .fn = thread_job_run, .user = &job});
    RB_REQUIRE(thread != NULL);
    rb_thread_join(thread);
    RB_EXPECT_EQ_UINT(c.from_threads, 3);
    RB_EXPECT_EQ_STR(c.message, "record 2 from the thread");
    rb_log_remove_sink(thread_capture_sink, &c);
}

RB_TEST(thread, full_queue_drops_counts_and_the_drain_warns) {
    thread_capture c = {0};
    RB_REQUIRE(rb_log_add_sink(thread_capture_sink, &c, RB_LOG_LEVEL_INFO));
    thread_job job = {.logs = 10};
    rb_thread *thread = rb_thread_start(&(rb_thread_desc){
        .name = RB_STRING("chatty"), .fn = thread_job_run, .user = &job, .log_capacity = 4});
    RB_REQUIRE(thread != NULL);
    thread_job_wait(&job);

    rb_thread_stats stats = rb_thread_get_stats(thread);
    RB_EXPECT_EQ_UINT(stats.log_capacity, 4);
    RB_EXPECT_EQ_UINT(stats.log_queued, 4);
    RB_EXPECT_EQ_UINT(stats.log_dropped, 6);
    /* Timed only when a record was queued. */
    RB_EXPECT_EQ_UINT(stats.log_calls, 4);
    RB_EXPECT(stats.log_ns_total >= stats.log_ns_max && stats.log_ns_max >= stats.log_ns_last);

    u32 main_before = c.from_main;
    rb_log_drain();
    RB_EXPECT_EQ_UINT(c.from_threads, 4);
    RB_EXPECT_EQ_UINT(c.from_main, main_before + 1);
    RB_EXPECT_EQ_STR(c.message, "Thread 'chatty': 6 log messages dropped, its queue holds 4");

    /* Reported once: the next drain has nothing new to say. */
    rb_log_drain();
    RB_EXPECT_EQ_UINT(c.from_main, main_before + 1);

    atomic_store(&job.leave, true);
    rb_thread_join(thread);
    rb_log_remove_sink(thread_capture_sink, &c);
}

RB_TEST(thread, default_log_capacity_applies_when_zero) {
    thread_job job = {.leave = true};
    rb_thread *thread = rb_thread_start(
        &(rb_thread_desc){.name = RB_STRING("worker"), .fn = thread_job_run, .user = &job});
    RB_REQUIRE(thread != NULL);
    RB_EXPECT_EQ_UINT(rb_thread_get_stats(thread).log_capacity, RB_THREAD_LOG_CAPACITY_DEFAULT);
    rb_thread_join(thread);
}

/* ============================================================================
 * The registry of live threads
 * ========================================================================== */

static rb_thread *start_worker(const char *name, thread_job *job) {
    return rb_thread_start(
        &(rb_thread_desc){.name = rb_string_from_cstr(name), .fn = thread_job_run, .user = job});
}

/* A join in the middle keeps the others' order; an id is never given twice. */
RB_TEST(thread, live_threads_are_listed_in_start_order_until_joined) {
    RB_REQUIRE(rb_thread_get_count() == 0);
    thread_job jobs[3] = {0};
    rb_thread *a = start_worker("a", &jobs[0]);
    rb_thread *b = start_worker("b", &jobs[1]);
    rb_thread *c = start_worker("c", &jobs[2]);
    RB_REQUIRE(a != NULL && b != NULL && c != NULL);
    RB_EXPECT_EQ_UINT(rb_thread_get_count(), 3);
    RB_EXPECT(rb_thread_at(0) == a && rb_thread_at(1) == b && rb_thread_at(2) == c);
    RB_EXPECT(rb_thread_get_id(a) < rb_thread_get_id(b) &&
              rb_thread_get_id(b) < rb_thread_get_id(c));

    atomic_store(&jobs[1].leave, true);
    rb_thread_join(b);
    RB_EXPECT_EQ_UINT(rb_thread_get_count(), 2);
    RB_EXPECT(rb_thread_at(0) == a && rb_thread_at(1) == c);

    u32        last = rb_thread_get_id(c);
    thread_job job = {0};
    rb_thread *d = start_worker("d", &job);
    RB_REQUIRE(d != NULL);
    RB_EXPECT(rb_thread_get_id(d) > last);
    RB_EXPECT(rb_thread_at(2) == d);

    atomic_store(&jobs[0].leave, true);
    atomic_store(&jobs[2].leave, true);
    atomic_store(&job.leave, true);
    rb_thread_join(a);
    rb_thread_join(c);
    rb_thread_join(d);
    RB_EXPECT_EQ_UINT(rb_thread_get_count(), 0);
}

RB_TEST(thread, no_thread_starts_past_the_maximum) {
    RB_REQUIRE(rb_thread_get_count() == 0);
    /* One each, as every thread writes in its own; the last is for the one refused. */
    thread_job jobs[RB_THREAD_MAX_COUNT + 1] = {0};
    for (u32 i = 0; i < RB_ARRAY_COUNT(jobs); ++i) {
        atomic_store(&jobs[i].leave, true);
    }
    rb_thread *threads[RB_THREAD_MAX_COUNT];
    u32        started = 0;
    while (started < RB_THREAD_MAX_COUNT) {
        threads[started] = start_worker("full", &jobs[started]);
        if (threads[started] == NULL) {
            break;
        }
        ++started;
    }
    RB_EXPECT_EQ_UINT(started, RB_THREAD_MAX_COUNT);
    RB_EXPECT(start_worker("one more", &jobs[RB_THREAD_MAX_COUNT]) == NULL);
    RB_EXPECT_EQ_UINT(rb_thread_get_count(), started);
    for (u32 i = 0; i < started; ++i) {
        rb_thread_join(threads[i]);
    }
}

/* What tells a thread that died from one still at work, before anyone joins it. */
RB_TEST(thread, running_until_its_function_returns) {
    thread_job job = {0};
    rb_thread *thread = start_worker("worker", &job);
    RB_REQUIRE(thread != NULL);
    thread_job_wait(&job);
    RB_EXPECT(rb_thread_get_stats(thread).running);

    atomic_store(&job.leave, true);
    u64 deadline = rb_time_now() + RB_NS_PER_S;
    while (rb_thread_get_stats(thread).running && rb_time_now() < deadline) {
        rb_time_sleep(RB_NS_PER_MS / 10);
    }
    RB_EXPECT(!rb_thread_get_stats(thread).running);
    RB_EXPECT_EQ_UINT(rb_thread_get_count(), 1); /* ended, still listed until joined */
    rb_thread_join(thread);
}
