/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Threads, Linux: POSIX threads.
 */

/*
 * pthread_setname_np is a GNU extension: with -std=c17 glibc hides it unless
 * asked. Must come before any system header, included ones too.
 */
#define _GNU_SOURCE

#include "core/os/os_thread.h"
#include "core/utf8.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <pthread.h>
#include <string.h>

/* The kernel keeps 16 bytes of a thread's name, the terminator included. */
#define LINUX_THREAD_NAME_MAX 16u

_Static_assert(sizeof(pthread_t) <= sizeof(u64), "pthread_t must fit rb_os_thread.handle");

/* The signature pthread_create wants; it hands the work to the portable function. */
static void *linux_thread_entry(void *arg) {
    rb_os_thread *thread = arg;
    thread->fn(thread->arg);
    return NULL;
}

/* A longer name makes pthread_setname_np fail: keep what fits. */
static void linux_thread_name(pthread_t thread, const char *name) {
    char short_name[LINUX_THREAD_NAME_MAX];
    rb_utf8_copy(short_name, sizeof(short_name), rb_string_from_cstr(name));
    pthread_setname_np(thread, short_name);
}

bool rb_os_thread_start(rb_os_thread *out, rb_os_thread_fn fn, void *arg, const char *name) {
    RB_ASSERT(out != NULL && fn != NULL && name != NULL);
    out->fn = fn;
    out->arg = arg;

    pthread_t thread;
    /* pthreads report errors as the return value, not in errno. */
    int error = pthread_create(&thread, NULL, linux_thread_entry, out);
    if (error != 0) {
        RB_LOG_ERROR("Cannot start thread '%s' (%s)", name, strerror(error));
        return false;
    }
    out->handle = 0;
    memcpy(&out->handle, &thread, sizeof(thread));
    linux_thread_name(thread, name);
    return true;
}

void rb_os_thread_join(rb_os_thread *thread) {
    RB_ASSERT(thread != NULL);
    pthread_t handle;
    memcpy(&handle, &thread->handle, sizeof(handle));
    int error = pthread_join(handle, NULL);
    if (error != 0) {
        RB_LOG_ERROR("Cannot join a thread (%s)", strerror(error));
    }
    thread->handle = 0;
}
