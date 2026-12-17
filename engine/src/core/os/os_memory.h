/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Memory from the OS: pages of the address space, and the C runtime's heap
 * with any alignment. Stateless, implemented by win32/win32_memory.c and
 * linux/linux_memory.c.
 */
#ifndef RB_CORE_OS_OS_MEMORY_H
#define RB_CORE_OS_OS_MEMORY_H

#include <reborn/core/defines.h>

/* ============================================================================
 * Virtual memory (ADR 0010, A1)
 *
 * Reserving claims a range of addresses and costs no RAM; committing backs
 * pages of a reserved range with memory, zero-filled on first touch. Touching
 * a reserved page that is not committed crashes, which is what catches
 * overruns. Sizes and pointers are whole pages (RB_ASSERT): rounding is the
 * caller's job, so it knows exactly what it got.
 * ========================================================================== */

/* Bytes per page: the unit of commit and decommit. A power of two, 4 KiB on x64. */
usize rb_os_get_page_size(void);

/*
 * Alignment of every reservation's start: 64 KiB on Windows, the page size on
 * Linux. A multiple of the page size.
 */
usize rb_os_get_reserve_granularity(void);

/* `size` > 0, whole pages. NULL on failure (logged): no address range that large is free. */
void *rb_os_memory_reserve(usize size);

/*
 * Pages of a reserved range become readable and writable. Committing pages
 * already committed keeps their contents. False on failure (logged): the system
 * is out of memory (RAM plus page file / swap).
 */
bool rb_os_memory_commit(void *ptr, usize size);

/* Gives the pages' memory back; they stay reserved and read as zero once committed again. */
void rb_os_memory_decommit(void *ptr, usize size);

/* `ptr` and `size` exactly as reserved: the whole range is freed, committed or not. */
void rb_os_memory_release(void *ptr, usize size);

/* ============================================================================
 * Aligned heap (ADR 0010, J1)
 *
 * The C runtime's heap with any power-of-two alignment: _aligned_malloc on
 * Windows (the UCRT lacks C11 aligned_alloc, as its aligned blocks cannot be
 * freed with plain free()), posix_memalign on Linux. Sizes are > 0: what
 * malloc does with 0 differs between runtimes. Failures are not logged here:
 * the allocator knows what was asked.
 * ========================================================================== */

/* NULL when the heap has no memory left. */
void *rb_os_heap_alloc(usize size, usize align);

/*
 * Keeps the first min(old, new) bytes, may move. `align` as allocated. NULL on
 * failure, the old block still valid.
 */
void *rb_os_heap_resize(void *ptr, usize old_size, usize new_size, usize align);

/* A block from rb_os_heap_alloc or _resize, never NULL. */
void rb_os_heap_free(void *ptr);

#endif /* RB_CORE_OS_OS_MEMORY_H */
