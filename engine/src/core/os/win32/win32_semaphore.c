/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Semaphores, Win32: the kernel's own.
 */
#include "core/os/os_semaphore.h"
#include "core/os/win32/win32_error.h"

#include <reborn/core/assert.h>

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>

#include <limits.h>
#include <stdint.h>

static HANDLE win32_semaphore_handle(const rb_os_semaphore *semaphore) {
    RB_ASSERT(semaphore != NULL && semaphore->storage[0] != 0);
    return (HANDLE)(uintptr_t)semaphore->storage[0];
}

bool rb_os_semaphore_init(rb_os_semaphore *out) {
    RB_ASSERT(out != NULL);
    HANDLE handle = CreateSemaphoreW(NULL, 0, LONG_MAX, NULL);
    *out = (rb_os_semaphore){{(u64)(uintptr_t)handle}};
    if (handle == NULL) {
        RB_WIN32_LOG_LAST_ERROR("CreateSemaphoreW");
        return false;
    }
    return true;
}

void rb_os_semaphore_deinit(rb_os_semaphore *semaphore) {
    CloseHandle(win32_semaphore_handle(semaphore));
    *semaphore = (rb_os_semaphore){0};
}

/* With a live handle these calls do not fail: a failure is a bug of the engine's. */

void rb_os_semaphore_post(rb_os_semaphore *semaphore) {
    BOOL ok = ReleaseSemaphore(win32_semaphore_handle(semaphore), 1, NULL);
    RB_ASSERT(ok);
    RB_UNUSED(ok);
}

void rb_os_semaphore_wait(rb_os_semaphore *semaphore) {
    DWORD result = WaitForSingleObject(win32_semaphore_handle(semaphore), INFINITE);
    RB_ASSERT(result == WAIT_OBJECT_0);
    RB_UNUSED(result);
}

bool rb_os_semaphore_try_wait(rb_os_semaphore *semaphore) {
    DWORD result = WaitForSingleObject(win32_semaphore_handle(semaphore), 0);
    RB_ASSERT(result == WAIT_OBJECT_0 || result == WAIT_TIMEOUT);
    return result == WAIT_OBJECT_0;
}
