/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Allocation tracking by tag. The allocator helpers call in here for every
 * operation that succeeds, so any allocator is counted, once.
 */
#include "core/memory/memory_internal.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <stdatomic.h>
#include <stdio.h>

/* rb_memory_stats, a field at a time. */
typedef struct memory_counters {
    atomic_size_t live_bytes;
    atomic_size_t peak_bytes;
    atomic_size_t live_blocks;
    _Atomic(u64)  alloc_count;
    _Atomic(u64)  free_count;
} memory_counters;

/*
 * Global, like the logger: every allocator value, whatever its source, counts
 * into the same table. Atomic because the engine's own threads take memory from
 * the heap too (a capture being encoded). Relaxed: each is a count of its own,
 * and nothing else is read on the strength of it.
 */
static memory_counters g_memory_counters[RB_MEMORY_TAG_COUNT];

static const rb_string MEMORY_TAG_NAMES[RB_MEMORY_TAG_COUNT] = {
    [RB_MEMORY_TAG_GENERAL] = RB_STRING("general"),
    [RB_MEMORY_TAG_PLATFORM] = RB_STRING("platform"),
    [RB_MEMORY_TAG_GAME] = RB_STRING("game"),
    [RB_MEMORY_TAG_RENDERER] = RB_STRING("renderer"),
    [RB_MEMORY_TAG_TEXT] = RB_STRING("text"),
    [RB_MEMORY_TAG_IMAGE] = RB_STRING("image"),
    [RB_MEMORY_TAG_FILE] = RB_STRING("file"),
    [RB_MEMORY_TAG_THREAD] = RB_STRING("thread"),
    [RB_MEMORY_TAG_AUDIO] = RB_STRING("audio"),
    [RB_MEMORY_TAG_COMMAND] = RB_STRING("command"),
    [RB_MEMORY_TAG_JSON] = RB_STRING("json"),
    [RB_MEMORY_TAG_ASSET] = RB_STRING("asset"),
    [RB_MEMORY_TAG_MODULE] = RB_STRING("module"),
};

/*
 * The cast to unsigned folds a negative value into a huge one: one comparison
 * rejects both ends (an enum may be signed).
 */
static bool memory_tag_is_valid(rb_memory_tag tag) {
    return (unsigned)tag < RB_MEMORY_TAG_COUNT;
}

/* ============================================================================
 * Queries
 * ========================================================================== */

rb_string rb_memory_tag_name(rb_memory_tag tag) {
    return memory_tag_is_valid(tag) ? MEMORY_TAG_NAMES[tag] : RB_STRING("unknown");
}

rb_memory_stats rb_memory_get_stats(rb_memory_tag tag) {
    RB_ASSERT(memory_tag_is_valid(tag));
    memory_counters *counters = &g_memory_counters[tag];
    return (rb_memory_stats){
        .live_bytes = atomic_load_explicit(&counters->live_bytes, memory_order_relaxed),
        .peak_bytes = atomic_load_explicit(&counters->peak_bytes, memory_order_relaxed),
        .live_blocks = atomic_load_explicit(&counters->live_blocks, memory_order_relaxed),
        .alloc_count = atomic_load_explicit(&counters->alloc_count, memory_order_relaxed),
        .free_count = atomic_load_explicit(&counters->free_count, memory_order_relaxed),
    };
}

/* ============================================================================
 * Counting
 * ========================================================================== */

static void memory_add_bytes(memory_counters *counters, usize size) {
    usize live =
        atomic_fetch_add_explicit(&counters->live_bytes, size, memory_order_relaxed) + size;
    usize peak = atomic_load_explicit(&counters->peak_bytes, memory_order_relaxed);
    /* A failed exchange reloads `peak`: another thread's may be higher already. */
    while (live > peak &&
           !atomic_compare_exchange_weak_explicit(&counters->peak_bytes, &peak, live,
                                                  memory_order_relaxed, memory_order_relaxed)) {
    }
}

/*
 * A tag giving back more than it holds can only come from a wrong size or tag
 * passed back: the unsigned counters would wrap to huge values instead.
 */
static void memory_remove_bytes(rb_memory_tag tag, memory_counters *counters, usize size) {
    usize live = atomic_fetch_sub_explicit(&counters->live_bytes, size, memory_order_relaxed);
    RB_ASSERT_MSG(size <= live, RB_STRING_FMT " frees %zu bytes, only %zu allocated",
                  RB_STRING_ARG(rb_memory_tag_name(tag)), size, live);
    (void)tag;
    (void)live;
}

void rb_memory_track_alloc(rb_memory_tag tag, usize size) {
    memory_counters *counters = &g_memory_counters[tag];
    memory_add_bytes(counters, size);
    atomic_fetch_add_explicit(&counters->live_blocks, 1, memory_order_relaxed);
    atomic_fetch_add_explicit(&counters->alloc_count, 1, memory_order_relaxed);
}

void rb_memory_track_resize(rb_memory_tag tag, usize old_size, usize new_size) {
    memory_counters *counters = &g_memory_counters[tag];
    if (new_size >= old_size) {
        memory_add_bytes(counters, new_size - old_size);
    } else {
        memory_remove_bytes(tag, counters, old_size - new_size);
    }
}

void rb_memory_track_free(rb_memory_tag tag, usize size) {
    memory_counters *counters = &g_memory_counters[tag];
    usize blocks = atomic_fetch_sub_explicit(&counters->live_blocks, 1, memory_order_relaxed);
    RB_ASSERT_MSG(blocks > 0, RB_STRING_FMT " frees a block, none allocated",
                  RB_STRING_ARG(rb_memory_tag_name(tag)));
    (void)blocks;
    memory_remove_bytes(tag, counters, size);
    atomic_fetch_add_explicit(&counters->free_count, 1, memory_order_relaxed);
}

void rb_memory_stats_reset(void) {
    for (usize i = 0; i < RB_MEMORY_TAG_COUNT; ++i) {
        memory_counters *counters = &g_memory_counters[i];
        atomic_store_explicit(&counters->live_bytes, 0, memory_order_relaxed);
        atomic_store_explicit(&counters->peak_bytes, 0, memory_order_relaxed);
        atomic_store_explicit(&counters->live_blocks, 0, memory_order_relaxed);
        atomic_store_explicit(&counters->alloc_count, 0, memory_order_relaxed);
        atomic_store_explicit(&counters->free_count, 0, memory_order_relaxed);
    }
}

/* ============================================================================
 * Report
 * ========================================================================== */

const char *rb_memory_format_size(char *buf, usize buf_size, usize bytes) {
    static const struct {
        usize       size;
        const char *name;
    } units[] = {{RB_GIB(1), "GiB"}, {RB_MIB(1), "MiB"}, {RB_KIB(1), "KiB"}};

    for (usize i = 0; i < RB_ARRAY_COUNT(units); ++i) {
        if (bytes < units[i].size) {
            continue;
        }
        /* Exact for the round sizes configs use, so "256 MiB" does not read "256.00 MiB". */
        if (bytes % units[i].size == 0) {
            snprintf(buf, buf_size, "%zu %s", bytes / units[i].size, units[i].name);
        } else {
            snprintf(buf, buf_size, "%.2f %s", (double)bytes / (double)units[i].size,
                     units[i].name);
        }
        return buf;
    }
    snprintf(buf, buf_size, "%zu bytes", bytes);
    return buf;
}

static const char *memory_plural(u64 count, const char *one, const char *many) {
    return count == 1 ? one : many;
}

bool rb_memory_log_report(void) {
    bool clean = true;
    for (usize i = 0; i < RB_MEMORY_TAG_COUNT; ++i) {
        const rb_memory_stats  copy = rb_memory_get_stats((rb_memory_tag)i);
        const rb_memory_stats *stats = &copy;
        rb_string              name = MEMORY_TAG_NAMES[i];
        /* A tag nothing used would be a line of zeros. */
        if (stats->alloc_count == 0) {
            continue;
        }
        char peak[32];
        RB_LOG_INFO("Memory " RB_STRING_FMT ": peak %s, %llu %s, %llu %s", RB_STRING_ARG(name),
                    rb_memory_format_size(peak, sizeof(peak), stats->peak_bytes),
                    (unsigned long long)stats->alloc_count,
                    memory_plural(stats->alloc_count, "allocation", "allocations"),
                    (unsigned long long)stats->free_count,
                    memory_plural(stats->free_count, "free", "frees"));
        if (stats->live_blocks > 0) {
            char live[32];
            RB_LOG_ERROR("Memory leak (" RB_STRING_FMT "): %zu %s, %s never freed",
                         RB_STRING_ARG(name), stats->live_blocks,
                         memory_plural(stats->live_blocks, "block", "blocks"),
                         rb_memory_format_size(live, sizeof(live), stats->live_bytes));
            clean = false;
        }
    }
    return clean;
}
