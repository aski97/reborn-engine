/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The failing allocator: see failing_allocator.h.
 *
 * The parent is called through its vtable, not through rb_alloc and friends:
 * the helpers that called us already counted the allocation under its tag, and
 * calling them again would count it twice.
 */
#include "failing_allocator.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

/* Counts one allocation and says whether it is the one to fail. */
static bool failing_should_fail(rb_failing_allocator *failing) {
    ++failing->allocation_count;
    if (failing->allocation_count != failing->fail_at) {
        return false;
    }
    ++failing->failure_count;
    /* As a real allocator would: the log shows where the error path started. */
    RB_LOG_ERROR("Allocation %u failed on purpose (failing allocator)", failing->allocation_count);
    return true;
}

static void *failing_alloc(void *ctx, usize size, usize align) {
    rb_failing_allocator *failing = ctx;
    if (failing_should_fail(failing)) {
        return NULL;
    }
    void *ptr = failing->parent.vtable->alloc(failing->parent.ctx, size, align);
    if (ptr != NULL) {
        failing->live_bytes += size;
    }
    return ptr;
}

static void *failing_resize(void *ctx, void *ptr, usize old_size, usize new_size, usize align) {
    rb_failing_allocator *failing = ctx;
    if (new_size > old_size && failing_should_fail(failing)) {
        return NULL;
    }
    void *moved =
        failing->parent.vtable->resize(failing->parent.ctx, ptr, old_size, new_size, align);
    if (moved != NULL) {
        failing->live_bytes = failing->live_bytes - old_size + new_size;
    }
    return moved;
}

static void failing_free(void *ctx, void *ptr, usize size, usize align) {
    rb_failing_allocator *failing = ctx;
    /* More freed than allocated: a size passed back wrong, the bug sized frees invite. */
    RB_ASSERT_MSG(size <= failing->live_bytes, "freeing %zu bytes, only %zu allocated", size,
                  failing->live_bytes);
    ++failing->free_count;
    failing->live_bytes -= size;
    failing->parent.vtable->free(failing->parent.ctx, ptr, size, align);
}

void rb_failing_allocator_init(rb_failing_allocator *failing, rb_allocator parent, u32 fail_at) {
    RB_ASSERT(failing != NULL);
    RB_ASSERT(parent.vtable != NULL);
    *failing = (rb_failing_allocator){.parent = parent, .fail_at = fail_at};
}

rb_allocator rb_failing_allocator_get(rb_failing_allocator *failing) {
    RB_ASSERT(failing != NULL);
    static const rb_allocator_vtable vtable = {
        .alloc = failing_alloc,
        .resize = failing_resize,
        .free = failing_free,
    };
    return (rb_allocator){.ctx = failing, .vtable = &vtable};
}
