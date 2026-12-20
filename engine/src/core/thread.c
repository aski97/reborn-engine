/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Threads: an OS thread plus the queue its log records wait in; the registry
 * of those alive.
 */
#include <reborn/core/thread.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <stdatomic.h>
#include <string.h>

#include "core/log_internal.h"
#include "core/os/os_thread.h"
#include "core/utf8.h"

struct rb_thread {
    /* Read by the new thread through its address: the struct never moves (it is allocated). */
    rb_os_thread  platform;
    rb_thread_fn  fn;
    void         *user;
    rb_allocator  allocator;
    rb_log_queue *log;
    u32           id;
    atomic_bool   running; /* written by the thread as it ends, read by anyone */
    rb_string     name;    /* in name_data, with the '\0' the system wants after it */
    char          name_data[RB_THREAD_NAME_MAX];
};

/* The threads started and not yet joined, in start order. Main thread only. */
static struct {
    rb_thread *alive[RB_THREAD_MAX_COUNT];
    u32        count;
    u32        last_id;
} g_threads;

/* On the new thread. The queue pointer is thread-local: it ends with the thread. */
static void thread_entry(void *arg) {
    rb_thread *thread = arg;
    rb_log_queue_attach(thread->log);
    thread->fn(thread->user);
    /* Relaxed: a flag for readers; join orders everything the thread wrote. */
    atomic_store_explicit(&thread->running, false, memory_order_relaxed);
}

rb_thread *rb_thread_start(const rb_thread_desc *desc) {
    RB_ASSERT(desc != NULL && desc->name.data != NULL && desc->fn != NULL);
    rb_allocator allocator = desc->allocator.vtable != NULL ? desc->allocator : rb_heap_allocator();
    u32 capacity = desc->log_capacity != 0 ? desc->log_capacity : RB_THREAD_LOG_CAPACITY_DEFAULT;

    rb_thread *thread = RB_ALLOC_TYPE(allocator, rb_thread, RB_MEMORY_TAG_THREAD);
    if (thread == NULL) {
        return NULL;
    }
    thread->fn = desc->fn;
    thread->user = desc->user;
    thread->allocator = allocator;
    thread->name = rb_utf8_copy(thread->name_data, sizeof(thread->name_data), desc->name);

    thread->log = rb_log_queue_create(allocator, capacity, thread->name);
    if (thread->log == NULL) {
        RB_FREE_TYPE(allocator, thread, rb_thread, RB_MEMORY_TAG_THREAD);
        return NULL;
    }
    /* Before the thread exists: it may end, and say so, before the start returns. */
    atomic_init(&thread->running, true);
    thread->id = ++g_threads.last_id; /* a failed start skips one: never reused still holds */
    if (!rb_os_thread_start(&thread->platform, thread_entry, thread, thread->name_data)) {
        rb_log_queue_destroy(thread->log);
        RB_FREE_TYPE(allocator, thread, rb_thread, RB_MEMORY_TAG_THREAD);
        return NULL;
    }
    /* A free place is certain: the thread has one of the log's queues, and there are as many. */
    RB_ASSERT(g_threads.count < RB_THREAD_MAX_COUNT);
    g_threads.alive[g_threads.count++] = thread;
    RB_LOG_DEBUG("Thread '" RB_STRING_FMT "' started, id %u (log queue: %u records)",
                 RB_STRING_ARG(thread->name), thread->id, capacity);
    return thread;
}

void rb_thread_join(rb_thread *thread) {
    if (thread == NULL) {
        return;
    }
    rb_os_thread_join(&thread->platform);
    for (u32 i = 0; i < g_threads.count; ++i) {
        if (g_threads.alive[i] == thread) {
            /* Shifted, not swapped with the last: the list stays in start order. */
            memmove(&g_threads.alive[i], &g_threads.alive[i + 1],
                    (g_threads.count - i - 1) * sizeof(g_threads.alive[0]));
            --g_threads.count;
            break;
        }
    }
    /* The thread has ended: nothing writes to the queue. */
    rb_log_queue_destroy(thread->log);
    RB_LOG_DEBUG("Thread '" RB_STRING_FMT "' joined", RB_STRING_ARG(thread->name));
    RB_FREE_TYPE(thread->allocator, thread, rb_thread, RB_MEMORY_TAG_THREAD);
}

rb_string rb_thread_get_name(const rb_thread *thread) {
    RB_ASSERT(thread != NULL);
    return thread->name;
}

u32 rb_thread_get_id(const rb_thread *thread) {
    RB_ASSERT(thread != NULL);
    return thread->id;
}

rb_thread_stats rb_thread_get_stats(const rb_thread *thread) {
    RB_ASSERT(thread != NULL);
    rb_thread_stats stats = {0};
    rb_log_queue_get_stats(thread->log, &stats);
    stats.log_ns_avg = stats.log_calls > 0 ? stats.log_ns_total / stats.log_calls : 0;
    stats.running = atomic_load_explicit(&thread->running, memory_order_relaxed);
    return stats;
}

u32 rb_thread_get_count(void) {
    return g_threads.count;
}

const rb_thread *rb_thread_at(u32 index) {
    RB_ASSERT(index < g_threads.count);
    return g_threads.alive[index];
}
