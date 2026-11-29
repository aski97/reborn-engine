/*
 * Threads (ADR 0033): an OS thread plus the queue its log records wait in.
 */
#include <reborn/thread.h>

#include <reborn/assert.h>
#include <reborn/log.h>

#include <string.h>

#include "core/log_internal.h"
#include "platform/platform_thread.h"
#include "text/utf8.h"

struct rb_thread {
    /* Read by the new thread through its address: the struct never moves (it is allocated). */
    rb_platform_thread platform;
    rb_thread_fn       fn;
    void              *user;
    rb_allocator       allocator;
    rb_log_queue      *log;
    char               name[RB_THREAD_NAME_MAX];
};

/* On the new thread. The queue pointer is thread-local: it ends with the thread. */
static void thread_entry(void *arg) {
    rb_thread *thread = arg;
    rb_log_queue_attach(thread->log);
    thread->fn(thread->user);
}

rb_thread *rb_thread_start(const rb_thread_desc *desc) {
    RB_ASSERT(desc != NULL && desc->name != NULL && desc->fn != NULL);
    rb_allocator allocator = desc->allocator.vtable != NULL ? desc->allocator : rb_heap_allocator();
    u32 capacity = desc->log_capacity != 0 ? desc->log_capacity : RB_THREAD_LOG_CAPACITY_DEFAULT;

    rb_thread *thread = RB_ALLOC_TYPE(allocator, rb_thread, RB_MEMORY_TAG_THREAD);
    if (thread == NULL) {
        return NULL;
    }
    thread->fn = desc->fn;
    thread->user = desc->user;
    thread->allocator = allocator;
    usize length = rb_utf8_prefix_length(desc->name, RB_THREAD_NAME_MAX - 1);
    memcpy(thread->name, desc->name, length);
    thread->name[length] = '\0';

    thread->log = rb_log_queue_create(allocator, capacity, thread->name);
    if (thread->log == NULL) {
        RB_FREE_TYPE(allocator, thread, rb_thread, RB_MEMORY_TAG_THREAD);
        return NULL;
    }
    if (!rb_platform_thread_start(&thread->platform, thread_entry, thread, thread->name)) {
        rb_log_queue_destroy(thread->log);
        RB_FREE_TYPE(allocator, thread, rb_thread, RB_MEMORY_TAG_THREAD);
        return NULL;
    }
    RB_LOG_DEBUG("Thread '%s' started (log queue: %u records)", thread->name, capacity);
    return thread;
}

void rb_thread_join(rb_thread *thread) {
    if (thread == NULL) {
        return;
    }
    rb_platform_thread_join(&thread->platform);
    /* The thread has ended: nothing writes the queue any more. */
    rb_log_queue_destroy(thread->log);
    RB_LOG_DEBUG("Thread '%s' joined", thread->name);
    RB_FREE_TYPE(thread->allocator, thread, rb_thread, RB_MEMORY_TAG_THREAD);
}

const char *rb_thread_name(const rb_thread *thread) {
    RB_ASSERT(thread != NULL);
    return thread->name;
}

rb_thread_stats rb_thread_get_stats(const rb_thread *thread) {
    RB_ASSERT(thread != NULL);
    rb_thread_stats stats = {0};
    rb_log_queue_stats(thread->log, &stats.log_queued, &stats.log_capacity, &stats.log_dropped);
    return stats;
}
