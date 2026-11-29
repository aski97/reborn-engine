/*
 * OS threads (ADR 0033): start one with a name, wait for it to end. Stateless
 * like platform_os.h, implemented by win32/win32_thread.c and
 * linux/linux_thread.c. The engine's threads go through core/thread.c, which
 * adds the per-thread log queue; this layer only talks to the OS.
 */
#ifndef RB_PLATFORM_THREAD_H
#define RB_PLATFORM_THREAD_H

#include <reborn/defines.h>

typedef void (*rb_platform_thread_fn)(void *arg);

/*
 * The new thread reads `fn` and `arg` from here: the OS entry points have
 * their own signatures, and keeping the pair in the caller's struct spares an
 * allocation. So the struct must not move until it is joined.
 */
typedef struct rb_platform_thread {
    u64                   handle; /* a HANDLE on Windows, a pthread_t on Linux */
    rb_platform_thread_fn fn;
    void                 *arg;
} rb_platform_thread;

/*
 * Runs fn(arg) on a new thread named `name` (UTF-8). The OS may keep fewer
 * bytes of the name (Linux: 15) or none (Windows before 10 1607): it only
 * labels the thread in debuggers and profilers. False on failure (logged).
 */
bool rb_platform_thread_start(rb_platform_thread *out, rb_platform_thread_fn fn, void *arg,
                              const char *name);

/* Waits until the thread's function has returned, then releases the thread. */
void rb_platform_thread_join(rb_platform_thread *thread);

#endif /* RB_PLATFORM_THREAD_H */
