/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Semaphores, Linux: POSIX ones, unnamed, kept in the caller's struct.
 */

#include "core/os/os_semaphore.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <errno.h>
#include <semaphore.h>
#include <string.h>

_Static_assert(sizeof(sem_t) <= sizeof(rb_os_semaphore), "sem_t must fit rb_os_semaphore");
_Static_assert(_Alignof(sem_t) <= _Alignof(rb_os_semaphore), "and its alignment");

static sem_t *linux_semaphore(rb_os_semaphore *semaphore) {
    RB_ASSERT(semaphore != NULL);
    return (sem_t *)semaphore->storage;
}

bool rb_os_semaphore_init(rb_os_semaphore *out) {
    if (sem_init(linux_semaphore(out), 0, 0) != 0) {
        RB_LOG_ERROR("Cannot create a semaphore (%s)", strerror(errno));
        return false;
    }
    return true;
}

void rb_os_semaphore_deinit(rb_os_semaphore *semaphore) {
    sem_destroy(linux_semaphore(semaphore));
}

/* Once initialized these calls do not fail: a failure is a bug of the engine's. */

void rb_os_semaphore_post(rb_os_semaphore *semaphore) {
    int result = sem_post(linux_semaphore(semaphore));
    RB_ASSERT(result == 0);
    RB_UNUSED(result);
}

void rb_os_semaphore_wait(rb_os_semaphore *semaphore) {
    int result;
    /* A signal handled by this thread wakes it with nothing to take. */
    do {
        result = sem_wait(linux_semaphore(semaphore));
    } while (result != 0 && errno == EINTR);
    RB_ASSERT(result == 0);
}

bool rb_os_semaphore_try_wait(rb_os_semaphore *semaphore) {
    int result;
    do {
        result = sem_trywait(linux_semaphore(semaphore));
    } while (result != 0 && errno == EINTR);
    RB_ASSERT(result == 0 || errno == EAGAIN);
    return result == 0;
}
