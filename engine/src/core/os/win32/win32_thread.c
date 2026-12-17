/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Threads, Win32 (ADR 0033).
 */
#include "core/os/os_thread.h"
#include "core/os/win32/win32_error.h"
#include "core/os/win32/win32_utf8.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>

#include <errno.h>
#include <process.h>
#include <string.h>

/* Far above the names the engine gives; a longer one is simply not shown. */
#define WIN32_THREAD_NAME_MAX 64

/* The signature _beginthreadex wants; it hands the work to the portable function. */
static unsigned __stdcall win32_thread_entry(void *arg) {
    rb_os_thread *thread = arg;
    thread->fn(thread->arg);
    return 0;
}

/*
 * SetThreadDescription exists since Windows 10 1607. Looked up at run time so
 * the engine still starts on older systems, where threads just stay unnamed.
 */
typedef HRESULT(WINAPI *win32_set_thread_description_fn)(HANDLE, PCWSTR);

static void win32_thread_name(HANDLE handle, const char *name) {
    wchar_t wide[WIN32_THREAD_NAME_MAX];
    if (!rb_win32_utf8_to_wide(name, wide, WIN32_THREAD_NAME_MAX)) {
        return;
    }
    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    if (kernel32 == NULL) {
        return;
    }
    /* Through a void pointer: ISO C does not convert between function pointer types directly. */
    FARPROC                         proc = GetProcAddress(kernel32, "SetThreadDescription");
    win32_set_thread_description_fn set_description;
    memcpy(&set_description, &proc, sizeof(set_description));
    if (set_description != NULL) {
        set_description(handle, wide);
    }
}

bool rb_os_thread_start(rb_os_thread *out, rb_os_thread_fn fn, void *arg, const char *name) {
    RB_ASSERT(out != NULL && fn != NULL && name != NULL);
    out->fn = fn;
    out->arg = arg;

    /*
     * _beginthreadex rather than CreateThread: the C runtime sets up its
     * per-thread data (errno, the locale strtod and printf use) for threads it
     * starts itself. Stack size 0: the executable's default, 1 MiB.
     */
    uintptr_t handle = _beginthreadex(NULL, 0, win32_thread_entry, out, 0, NULL);
    if (handle == 0) {
        RB_LOG_ERROR("Cannot start thread '%s' (%s)", name, strerror(errno));
        return false;
    }
    out->handle = (u64)handle;
    win32_thread_name((HANDLE)handle, name);
    return true;
}

void rb_os_thread_join(rb_os_thread *thread) {
    RB_ASSERT(thread != NULL && thread->handle != 0);
    HANDLE handle = (HANDLE)(uintptr_t)thread->handle;
    if (WaitForSingleObject(handle, INFINITE) != WAIT_OBJECT_0) {
        RB_WIN32_LOG_LAST_ERROR("WaitForSingleObject on a thread");
    }
    CloseHandle(handle);
    thread->handle = 0;
}
