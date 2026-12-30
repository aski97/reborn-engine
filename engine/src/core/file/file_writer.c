/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The thread that writes files in the background.
 *
 * A fixed queue between two threads: the main one fills the slots, the writer
 * goes through them in the same order and says in each how it went; the main one
 * then frees what they hold, as the allocators are its own. A semaphore for each
 * direction, `queued` and `written`, says how many slots changed hands: a slot
 * has one owner at a time, so it holds plain data.
 */
#include "core/file/file_writer.h"

#include <reborn/core/assert.h>
#include <reborn/core/clock.h>
#include <reborn/core/hash.h>
#include <reborn/core/log.h>
#include <reborn/core/memory.h>
#include <reborn/core/thread.h>

#include <string.h>

#include "core/containers/ring.h"
#include "core/file/file_internal.h"
#include "core/os/os_semaphore.h"

/*
 * A line a file, two when Linux cannot flush its folder. The log is drained as
 * each file is given back, so those of a whole queue are the most that wait.
 */
#define FILE_WRITER_LOG_CAPACITY (2u * RB_FILE_WRITER_CAPACITY)

/* One allocation: the path with its '\0', then the bytes. */
typedef struct file_job {
    char *block;
    usize block_size;
    usize path_size;
    u64   path_hash;
    bool  create_folders;
    bool  ok; /* the thread's answer */
} file_job;

static struct {
    rb_thread      *thread;  /* NULL: not started */
    rb_os_semaphore queued;  /* one for each job given to the thread, one more to end it */
    rb_os_semaphore written; /* one for each job it is done with */
    file_job        jobs[RB_FILE_WRITER_CAPACITY];
    rb_ring         ring; /* main thread: the slots of `jobs` not yet given back */
    bool            quit; /* set before the last post of `queued` */
} g_file_writer;

/*
 * Main thread, after the thread's end too: the files whose last write failed, by the hash of
 * their path, the oldest first. There are none as a rule.
 */
static u64 g_file_failures[RB_FILE_WRITER_FAILURES];
static u32 g_file_failure_count;

static void file_writer_note(u64 path_hash, bool ok) {
    u32 kept = 0;
    for (u32 i = 0; i < g_file_failure_count; ++i) {
        if (g_file_failures[i] != path_hash) {
            g_file_failures[kept++] = g_file_failures[i];
        }
    }
    if (!ok) {
        if (kept == RB_FILE_WRITER_FAILURES) {
            memmove(g_file_failures, g_file_failures + 1, (kept - 1) * sizeof(g_file_failures[0]));
            --kept;
        }
        g_file_failures[kept++] = path_hash;
    }
    g_file_failure_count = kept;
}

void rb_file_writer_remember(rb_string path, bool ok) {
    file_writer_note(rb_hash_string(path), ok);
}

static void file_writer_run(void *user) {
    RB_UNUSED(user);
    for (u32 next = 0;; next = (next + 1) % RB_FILE_WRITER_CAPACITY) {
        rb_os_semaphore_wait(&g_file_writer.queued);
        if (g_file_writer.quit) {
            return;
        }
        file_job *job = &g_file_writer.jobs[next];
        usize     size = job->block_size - job->path_size;
        u64       start = rb_time_now();
        /* A failure is logged there, with the file's name. */
        job->ok =
            rb_file_write_now(job->block, job->block + job->path_size, size, job->create_folders);
        if (job->ok) {
            RB_LOG_DEBUG("File \"%s\": %zu bytes written in %.1f ms", job->block, size,
                         rb_time_to_seconds(rb_time_now() - start) * 1000.0);
        }
        rb_os_semaphore_post(&g_file_writer.written);
    }
}

static bool file_writer_start(void) {
    if (!rb_os_semaphore_init(&g_file_writer.queued)) {
        return false;
    }
    if (!rb_os_semaphore_init(&g_file_writer.written)) {
        rb_os_semaphore_deinit(&g_file_writer.queued);
        return false;
    }
    /* The thread starts from the first slot. */
    rb_ring_init(&g_file_writer.ring, RB_FILE_WRITER_CAPACITY);
    g_file_writer.quit = false;
    g_file_writer.thread = rb_thread_start(&(rb_thread_desc){
        .name = RB_STRING("files"),
        .fn = file_writer_run,
        .log_capacity = FILE_WRITER_LOG_CAPACITY,
    });
    if (g_file_writer.thread == NULL) {
        rb_os_semaphore_deinit(&g_file_writer.queued);
        rb_os_semaphore_deinit(&g_file_writer.written);
        return false;
    }
    return true;
}

/* The oldest job's memory given back, after a wait on `written` took it. */
static void file_writer_free_oldest(void) {
    u32 slot = 0;
    rb_ring_pop_index(&g_file_writer.ring, &slot);
    file_job *job = &g_file_writer.jobs[slot];
    file_writer_note(job->path_hash, job->ok);
    rb_free(rb_heap_allocator(), job->block, job->block_size, 1, RB_MEMORY_TAG_FILE);
    *job = (file_job){0};
    /* Why it failed, if it did, is only in the log: not to be dropped by those that follow. */
    rb_log_drain();
}

/* Those the thread is done with, without waiting for the others. */
static void file_writer_free_done(void) {
    while (g_file_writer.ring.count > 0 && rb_os_semaphore_try_wait(&g_file_writer.written)) {
        file_writer_free_oldest();
    }
}

rb_file_write_state rb_file_writer_get_state(rb_string path) {
    file_writer_free_done();
    const u64 hash = rb_hash_string(path);
    for (u32 i = 0; i < RB_FILE_WRITER_CAPACITY; ++i) {
        /* Neither field is ever written by the thread; a slot given back is zeroed. */
        const file_job *job = &g_file_writer.jobs[i];
        if (job->block != NULL && job->path_hash == hash) {
            return RB_FILE_WRITE_WAITING;
        }
    }
    for (u32 i = 0; i < g_file_failure_count; ++i) {
        if (g_file_failures[i] == hash) {
            return RB_FILE_WRITE_FAILED;
        }
    }
    return RB_FILE_WRITE_DONE;
}

bool rb_file_writer_queue(rb_string path, const void *bytes, usize size, bool create_folders) {
    RB_ASSERT(path.data != NULL && (bytes != NULL || size == 0));
    if (g_file_writer.thread == NULL && !file_writer_start()) {
        return false;
    }
    file_writer_free_done();
    if (g_file_writer.ring.count == RB_FILE_WRITER_CAPACITY) {
        rb_os_semaphore_wait(&g_file_writer.written);
        file_writer_free_oldest();
    }

    file_job job = {.path_size = path.length + 1,
                    .path_hash = rb_hash_string(path),
                    .create_folders = create_folders};
    job.block_size = job.path_size + size;
    job.block = rb_alloc_uninit(rb_heap_allocator(), job.block_size, 1, RB_MEMORY_TAG_FILE);
    if (job.block == NULL) {
        return false;
    }
    memcpy(job.block, path.data, path.length);
    job.block[path.length] = '\0';
    if (size > 0) {
        memcpy(job.block + job.path_size, bytes, size);
    }
    /* A free slot is certain, from the wait above. */
    u32 slot = 0;
    rb_ring_push_index(&g_file_writer.ring, &slot);
    g_file_writer.jobs[slot] = job;
    rb_os_semaphore_post(&g_file_writer.queued);
    return true;
}

void rb_file_writer_wait(void) {
    while (g_file_writer.ring.count > 0) {
        rb_os_semaphore_wait(&g_file_writer.written);
        file_writer_free_oldest();
    }
}

void rb_file_writer_stop(void) {
    if (g_file_writer.thread == NULL) {
        return;
    }
    rb_file_writer_wait();
    g_file_writer.quit = true;
    rb_os_semaphore_post(&g_file_writer.queued);
    rb_thread_join(g_file_writer.thread);
    g_file_writer.thread = NULL;
    rb_os_semaphore_deinit(&g_file_writer.queued);
    rb_os_semaphore_deinit(&g_file_writer.written);
}
