/*
 * Threads (ADR 0033).
 *
 *   static atomic_bool quit;
 *   static void mix(void *user) {
 *       while (!atomic_load(&quit)) { ...; RB_LOG_DEBUG("filled"); }
 *   }
 *
 *   rb_thread *audio = rb_thread_start(&(rb_thread_desc){.name = "audio", .fn = mix});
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
#ifndef RB_THREAD_H
#define RB_THREAD_H

#include <reborn/defines.h>
#include <reborn/memory.h>

typedef struct rb_thread rb_thread;

typedef void (*rb_thread_fn)(void *user);

/* Longer names are cut (at a UTF-8 character boundary). Linux shows its debuggers 15 bytes. */
#define RB_THREAD_NAME_MAX 32u

/* Log messages a thread can queue between two drains when its descriptor says 0. */
#define RB_THREAD_LOG_CAPACITY_DEFAULT 64u

/* Fields added later default to zero. */
typedef struct rb_thread_desc {
    const char  *name; /* required: in debuggers, profilers and the thread's log records */
    rb_thread_fn fn;   /* required: runs on the new thread; the thread ends when it returns */
    void        *user; /* passed to fn */
    u32          log_capacity; /* 0: RB_THREAD_LOG_CAPACITY_DEFAULT; about 2 KiB each */
    rb_allocator allocator;    /* the thread's bookkeeping and log queue; zero: the heap */
} rb_thread_desc;

/* Main thread only. NULL on failure (logged): out of memory, or the OS refused. */
RB_API rb_thread *rb_thread_start(const rb_thread_desc *desc);

/*
 * Main thread only. Waits until the thread's function returns, delivers the
 * log records it left queued and frees the thread. NULL does nothing.
 */
RB_API void rb_thread_join(rb_thread *thread);

/* The name as stored: cut to RB_THREAD_NAME_MAX - 1 bytes. */
RB_API const char *rb_thread_name(const rb_thread *thread);

typedef struct rb_thread_stats {
    u32 log_queued;   /* waiting for the next drain: a snapshot, it moves while read */
    u32 log_capacity; /* the most it can queue */
    u64 log_dropped;  /* lost since the start because the queue was full */
} rb_thread_stats;

/* From any thread. */
RB_API rb_thread_stats rb_thread_get_stats(const rb_thread *thread);

#endif /* RB_THREAD_H */
