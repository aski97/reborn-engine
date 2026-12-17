/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Virtual memory and aligned heap, Win32 (ADR 0010, A1, J1).
 */
#include "core/os/os_memory.h"
#include "core/os/win32/win32_error.h"

#include <reborn/core/assert.h>
#include <reborn/core/memory.h>

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
/* After windows.h, which it needs. */
#include <psapi.h>

#include <malloc.h>

/* Read on every call, as the clock does (ADR 0009, C1): stateless and cheap. */
usize rb_os_get_page_size(void) {
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    return info.dwPageSize;
}

/*
 * Larger than a page for historical reasons (Alpha CPUs): VirtualAlloc
 * rounds a reservation's start down to it, so the space between two small
 * reservations is lost address space.
 */
usize rb_os_get_reserve_granularity(void) {
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    return info.dwAllocationGranularity;
}

void *rb_os_memory_reserve(usize size) {
    RB_ASSERT(size > 0 && size % rb_os_get_page_size() == 0);
    /*
     * PAGE_NOACCESS is ignored for a reservation (its pages cannot be touched
     * anyway) but the parameter must be a valid protection.
     */
    void *ptr = VirtualAlloc(NULL, size, MEM_RESERVE, PAGE_NOACCESS);
    if (ptr == NULL) {
        RB_WIN32_LOG_LAST_ERROR("VirtualAlloc(MEM_RESERVE)");
    }
    return ptr;
}

bool rb_os_memory_commit(void *ptr, usize size) {
    usize page = rb_os_get_page_size();
    RB_ASSERT(ptr != NULL && (usize)ptr % page == 0);
    RB_ASSERT(size > 0 && size % page == 0);
    /*
     * Charged at once against the commit limit (RAM plus page file) even
     * though the RAM itself is taken on first touch: this is where Windows says
     * "out of memory", not later at an unlucky write.
     */
    if (VirtualAlloc(ptr, size, MEM_COMMIT, PAGE_READWRITE) == NULL) {
        RB_WIN32_LOG_LAST_ERROR("VirtualAlloc(MEM_COMMIT)");
        return false;
    }
    return true;
}

void rb_os_memory_decommit(void *ptr, usize size) {
    usize page = rb_os_get_page_size();
    RB_ASSERT(ptr != NULL && (usize)ptr % page == 0);
    RB_ASSERT(size > 0 && size % page == 0);
    if (!VirtualFree(ptr, size, MEM_DECOMMIT)) {
        RB_WIN32_LOG_LAST_ERROR("VirtualFree(MEM_DECOMMIT)");
    }
}

void rb_os_memory_release(void *ptr, usize size) {
    RB_ASSERT(ptr != NULL && size > 0);
    /* Windows remembers the reservation's size: MEM_RELEASE requires 0. */
    RB_UNUSED(size);
    if (!VirtualFree(ptr, 0, MEM_RELEASE)) {
        RB_WIN32_LOG_LAST_ERROR("VirtualFree(MEM_RELEASE)");
    }
}

/* ============================================================================
 * Aligned heap
 *
 * _aligned_malloc stores the real block's address just before the pointer it
 * returns, so only the _aligned_ family can resize or free it.
 * ========================================================================== */

void *rb_os_heap_alloc(usize size, usize align) {
    RB_ASSERT(size > 0 && align > 0 && (align & (align - 1)) == 0);
    return _aligned_malloc(size, align);
}

void *rb_os_heap_resize(void *ptr, usize old_size, usize new_size, usize align) {
    RB_ASSERT(ptr != NULL && new_size > 0 && align > 0 && (align & (align - 1)) == 0);
    /* The CRT knows the old size: it is needed only by the Linux side. */
    RB_UNUSED(old_size);
    /* A size of 0 would free the block and return NULL, which reads as a failure. */
    return _aligned_realloc(ptr, new_size, align);
}

void rb_os_heap_free(void *ptr) {
    RB_ASSERT(ptr != NULL);
    _aligned_free(ptr);
}

/* ============================================================================
 * Process memory (ADR 0025, M2)
 * ========================================================================== */

/*
 * K32GetProcessMemoryInfo lives in kernel32 since Windows 7: no psapi.lib.
 * psapi.h maps GetProcessMemoryInfo to it, but only for some PSAPI_VERSION
 * values; naming it directly does not depend on the SDK's defaults.
 */
bool rb_process_get_memory(rb_process_memory *out) {
    RB_ASSERT(out != NULL);
    *out = (rb_process_memory){0};
    PROCESS_MEMORY_COUNTERS counters = {.cb = sizeof(counters)};
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) {
        return false;
    }
    out->resident_bytes = counters.WorkingSetSize;
    out->peak_resident_bytes = counters.PeakWorkingSetSize;
    return true;
}
