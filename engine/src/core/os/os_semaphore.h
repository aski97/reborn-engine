/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Semaphores: a count that threads raise and lower, and sleep on while it is
 * zero, taking no processor time. Implemented by win32/win32_semaphore.c and
 * linux/linux_semaphore.c.
 *
 *   the thread with work to give        the thread that does it
 *   jobs[i] = job;                      rb_os_semaphore_wait(&queued);
 *   rb_os_semaphore_post(&queued);      work(jobs[i]);
 *
 * What a thread wrote before a post is seen by the one whose wait took it: the
 * data handed over this way needs no atomics. Never waited on by the audio
 * thread, which must not depend on another one.
 */
#ifndef RB_CORE_OS_OS_SEMAPHORE_H
#define RB_CORE_OS_OS_SEMAPHORE_H

#include <reborn/core/defines.h>

/*
 * Room for the system's own: a HANDLE on Windows, a sem_t on Linux. Threads
 * wait on its address: it must not move between init and deinit.
 */
typedef struct rb_os_semaphore {
    u64 storage[4];
} rb_os_semaphore;

/* A count of zero. False on failure (logged). */
bool rb_os_semaphore_init(rb_os_semaphore *out);

/* No thread may be waiting on it. */
void rb_os_semaphore_deinit(rb_os_semaphore *semaphore);

/* The count up by one: a thread that waits, if any, wakes up. From any thread. */
void rb_os_semaphore_post(rb_os_semaphore *semaphore);

/* The count down by one, once it is above zero: sleeps until then. From any thread. */
void rb_os_semaphore_wait(rb_os_semaphore *semaphore);

/* As wait, without sleeping: false, nothing changed, when the count is zero. From any thread. */
bool rb_os_semaphore_try_wait(rb_os_semaphore *semaphore);

#endif /* RB_CORE_OS_OS_SEMAPHORE_H */
