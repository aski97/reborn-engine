/*
 * Threads, Linux: POSIX threads (ADR 0033).
 */

/*
 * pthread_setname_np is a GNU extension: with -std=c17 glibc hides it unless
 * asked. Must come before any system header, included ones too.
 */
#define _GNU_SOURCE

#include "platform/platform_thread.h"
#include "text/utf8.h"

#include <reborn/assert.h>
#include <reborn/log.h>

#include <pthread.h>
#include <string.h>

/* The kernel keeps 16 bytes of a thread's name, the terminator included. */
#define LINUX_THREAD_NAME_MAX 16u

_Static_assert(sizeof(pthread_t) <= sizeof(u64), "pthread_t must fit rb_platform_thread.handle");

/* The signature pthread_create wants; it hands the work to the portable function. */
static void *linux_thread_entry(void *arg) {
    rb_platform_thread *thread = arg;
    thread->fn(thread->arg);
    return NULL;
}

/* A longer name makes pthread_setname_np fail: keep what fits. */
static void linux_thread_name(pthread_t thread, const char *name) {
    char  short_name[LINUX_THREAD_NAME_MAX];
    usize length = rb_utf8_prefix_length(name, LINUX_THREAD_NAME_MAX - 1);
    memcpy(short_name, name, length);
    short_name[length] = '\0';
    pthread_setname_np(thread, short_name);
}

bool rb_platform_thread_start(rb_platform_thread *out, rb_platform_thread_fn fn, void *arg,
                              const char *name) {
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

void rb_platform_thread_join(rb_platform_thread *thread) {
    RB_ASSERT(thread != NULL);
    pthread_t handle;
    memcpy(&handle, &thread->handle, sizeof(handle));
    int error = pthread_join(handle, NULL);
    if (error != 0) {
        RB_LOG_ERROR("Cannot join a thread (%s)", strerror(error));
    }
    thread->handle = 0;
}
