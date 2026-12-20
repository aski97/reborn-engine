/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Threads.
 *
 *   static atomic_bool quit;
 *   static void mix(void *user) {
 *       while (!atomic_load(&quit)) { ...; RB_LOG_DEBUG("filled"); }
 *   }
 *
 *   rb_thread *audio = rb_thread_start(&(rb_thread_desc){.name = RB_STRING("audio"), .fn = mix});
 *   ...
 *   atomic_store(&quit, true);   // the thread must be told to stop: join only waits
 *   rb_thread_join(audio);
 *
 * Shared data goes through C11 <stdatomic.h>. Everything in the engine belongs
 * to the main thread unless its documentation says otherwise; a thread started
 * here may also log with the RB_LOG_* macros: its records wait in a queue of
 * its own until the main thread delivers them (rb_log_drain, every frame in
 * rb_app_run).
 */
#ifndef RB_CORE_THREAD_H
#define RB_CORE_THREAD_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>

/** A thread started here, until it is joined. */
typedef struct rb_thread rb_thread;

/** What a thread runs. `user` is the descriptor's. */
typedef void (*rb_thread_fn)(void *user);

/* Longer names are cut (at a UTF-8 character boundary). Linux shows its debuggers 15 bytes. */
#define RB_THREAD_NAME_MAX 32u

/* Log messages a thread can queue between two drains when its descriptor says 0. */
#define RB_THREAD_LOG_CAPACITY_DEFAULT 64u

/* Threads alive at the same time: rb_thread_start fails past it. */
#define RB_THREAD_MAX_COUNT 16u

/** A thread to start. Fields added later default to zero. */
typedef struct rb_thread_desc {
    rb_string    name; /* required: in debuggers, profilers and the thread's log records */
    rb_thread_fn fn;   /* required: runs on the new thread; the thread ends when it returns */
    void        *user; /* passed to fn */
    u32          log_capacity; /* 0: RB_THREAD_LOG_CAPACITY_DEFAULT; about 2 KiB each */
    rb_allocator allocator;    /* the thread's bookkeeping and log queue; zero: the heap */
} rb_thread_desc;

/**
 * Starts a thread. Main thread only.
 *
 * @return the thread, to be joined with rb_thread_join. NULL (logged) when
 *     RB_THREAD_MAX_COUNT are alive, memory runs out or the OS refuses
 */
RB_API rb_thread *rb_thread_start(const rb_thread_desc *desc);

/**
 * Waits until the thread's function returns, delivers the log records it left
 * queued and frees the thread. Main thread only.
 *
 * @param thread NULL does nothing
 */
RB_API void rb_thread_join(rb_thread *thread);

/** The name as stored, until the join: cut to RB_THREAD_NAME_MAX - 1 bytes. */
RB_API rb_string rb_thread_get_name(const rb_thread *thread);

/** 1 for the first thread started, then 2...: never reused, unlike the OS's ids. */
RB_API u32 rb_thread_get_id(const rb_thread *thread);

/**
 * What a thread did. The counters move while they are read: each is whole,
 * together they may not match (a call counted, its time not yet). Times are of
 * the log calls that queued a record, formatting included; a dropped call
 * formats nothing and is only counted.
 */
typedef struct rb_thread_stats {
    bool running;      /* from the start until its function returns, joined or not */
    u32  log_queued;   /* waiting for the next drain */
    u32  log_capacity; /* the most it can queue */
    u64  log_dropped;  /* lost since the start because the queue was full */
    u64  log_calls;    /* that queued a record, since the start */
    u64  log_ns_total; /* for differences between two reads */
    u64  log_ns_avg;   /* log_ns_total / log_calls; 0 before the first */
    u64  log_ns_last;
    u64  log_ns_max; /* since the start, the first call's cold caches included */
} rb_thread_stats;

/** The thread's counters as they are now. From any thread. */
RB_API rb_thread_stats rb_thread_get_stats(const rb_thread *thread);

/**
 * The threads alive: started and not yet joined, in the order they started; the
 * main thread is not one of them. Main thread only. A thread is joined by
 * whoever started it, so readers get it const.
 *
 *   for (u32 i = 0; i < rb_thread_get_count(); ++i) {
 *       const rb_thread *thread = rb_thread_at(i);
 *       rb_thread_stats  stats = rb_thread_get_stats(thread);
 *   }
 */
RB_API u32              rb_thread_get_count(void);
RB_API const rb_thread *rb_thread_at(u32 index); /* index below rb_thread_get_count() */

#endif /* RB_CORE_THREAD_H */
