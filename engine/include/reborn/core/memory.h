/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Memory: the allocator interface and its tags, arenas, the heap allocator.
 *
 *   rb_arena arena;
 *   if (!rb_arena_init(&arena, RB_GIB(1))) { ... }   // addresses only, no RAM yet
 *   rb_player *player = RB_ARENA_PUSH_TYPE(&arena, rb_player);
 *   u32 *ids = RB_ARENA_PUSH_ARRAY(&arena, u32, count);
 *   ...
 *   rb_arena_reset(&arena);                            // everything gone at once
 *   rb_arena_deinit(&arena);
 *
 *   rb_allocator heap = rb_heap_allocator();           // or rb_arena_allocator(&arena)
 *   u32 *items = RB_ALLOC_ARRAY(heap, u32, count, RB_MEMORY_TAG_GAME);
 *   RB_FREE_ARRAY(heap, items, u32, count, RB_MEMORY_TAG_GAME);   // size and tag passed back
 *
 * An arena hands out memory by moving a position forward and frees it only all
 * together (reset) or back to a saved position (temp scopes). It never moves:
 * pointers stay valid until reset, temp end or deinit. Two allocations are not
 * guaranteed to be adjacent. Code that must not care where its memory comes
 * from takes an rb_allocator. Main thread only.
 */
#ifndef RB_CORE_MEMORY_H
#define RB_CORE_MEMORY_H

#include <reborn/core/defines.h>
#include <reborn/core/string.h>

/* ============================================================================
 * Tags and stats
 *
 * Every allocation through the interface names what it belongs to; the
 * helpers below count it under that tag, whichever allocator serves it.
 * ========================================================================== */

/** What an allocation belongs to. A subsystem adds its tag when it starts allocating. */
typedef enum rb_memory_tag {
    RB_MEMORY_TAG_GENERAL,  /* no subsystem: tools, tests */
    RB_MEMORY_TAG_PLATFORM, /* platform state */
    RB_MEMORY_TAG_GAME,     /* the game's own allocations */
    RB_MEMORY_TAG_RENDERER, /* renderer state, Vulkan queries */
    RB_MEMORY_TAG_TEXT,     /* fonts and their atlas pixels before upload */
    RB_MEMORY_TAG_IMAGE,    /* loaded images, what encoding and decoding work in, captured frames */
    RB_MEMORY_TAG_FILE,     /* files read whole, until freed; those waiting to be written */
    RB_MEMORY_TAG_THREAD,   /* threads and their log queues */
    RB_MEMORY_TAG_AUDIO,    /* the audio system, its device state, the sounds' samples */
    RB_MEMORY_TAG_COMMAND,  /* the command registry's map */
    RB_MEMORY_TAG_JSON,     /* JSON documents and writers, until freed */
    RB_MEMORY_TAG_ASSET,    /* the table of the assets loaded, not the assets */
    RB_MEMORY_TAG_MODULE,   /* the modules' own, whichever: the engine does not know them */
    RB_MEMORY_TAG_COUNT
} rb_memory_tag;

/**
 * One tag's counts since startup, through the rb_alloc... helpers only: what is
 * pushed on an arena directly is not counted.
 */
typedef struct rb_memory_stats {
    usize live_bytes;  /* allocated and not yet freed */
    usize peak_bytes;  /* highest live_bytes so far */
    usize live_blocks; /* blocks not yet freed: above 0 at shutdown is a leak */
    u64   alloc_count; /* successful allocations, resizes of NULL included */
    u64   free_count;
} rb_memory_stats;

/** The tag's name: "platform", "game"...; "unknown" out of range. */
RB_API rb_string rb_memory_tag_name(rb_memory_tag tag);

/** The counts of `tag` as they are now. */
RB_API rb_memory_stats rb_memory_get_stats(rb_memory_tag tag);

/**
 * The whole process as the OS sees it: everything, not only what the tags count
 * (the GPU driver, the C runtime, the code).
 */
typedef struct rb_process_memory {
    usize resident_bytes;      /* in RAM now: working set (Win32), VmRSS (Linux) */
    usize peak_resident_bytes; /* highest so far: PeakWorkingSetSize, VmHWM */
} rb_process_memory;

/**
 * Asks the OS how much memory the process uses.
 *
 * @return false, `*out` zeroed, when the OS does not tell
 */
RB_API bool rb_process_get_memory(rb_process_memory *out);

/* ============================================================================
 * Allocator interface
 *
 * Every operation is sized: the caller passes back the size and alignment it
 * allocated with, so no allocator needs a header per block. Rules shared by
 * every allocator:
 * - `align` is a power of two (asserted), and the same in alloc, resize, free.
 * - `tag` is the same in alloc, resize and free: a free under another tag
 *   skews both tags' counters.
 * - Failure returns NULL and is logged by the allocator; after a failed resize
 *   the old block is untouched and still the caller's.
 * - A size of 0 gives a valid pointer that must not be dereferenced and is
 *   freed like any other. Freeing NULL does nothing.
 * ========================================================================== */

/**
 * The functions an allocator is made of; `ctx` is its own state. Call them
 * through the rb_alloc... helpers below, which add zeroing, overflow checks and
 * the NULL cases.
 */
typedef struct rb_allocator_vtable {
    /* `size` bytes, uninitialized. */
    void *(*alloc)(void *ctx, usize size, usize align);
    /* Keeps the first min(old, new) bytes, may move; the rest is uninitialized. */
    void *(*resize)(void *ctx, void *ptr, usize old_size, usize new_size, usize align);
    void (*free)(void *ctx, void *ptr, usize size, usize align);
} rb_allocator_vtable;

/**
 * Where memory comes from. Two pointers, passed and stored by value: the state
 * behind `ctx` must outlive every copy.
 */
typedef struct rb_allocator {
    void                      *ctx;
    const rb_allocator_vtable *vtable;
} rb_allocator;

/**
 * Allocates `size` bytes, zeroed.
 *
 * @param size 0: a valid pointer, not to be dereferenced
 * @param align a power of two; needed again, as `tag` is, to resize or free
 * @return NULL on failure (logged)
 */
RB_API void *rb_alloc(rb_allocator allocator, usize size, usize align, rb_memory_tag tag);

/** As rb_alloc without zeroing: for buffers about to be fully overwritten. */
RB_API void *rb_alloc_uninit(rb_allocator allocator, usize size, usize align, rb_memory_tag tag);

/**
 * Allocates `count` elements of `elem_size` bytes, zeroed.
 *
 * @return NULL on failure, a total that overflows included (logged)
 */
RB_API void *rb_alloc_array(rb_allocator allocator, usize elem_size, usize align, usize count,
                            rb_memory_tag tag);

/**
 * Grows or shrinks a block, keeping its first min(old, new) bytes; grown bytes
 * are zeroed.
 *
 * @param ptr NULL, with `old_size` 0: a new block
 * @param old_size as allocated, or as last resized
 * @return the block, which may have moved: `ptr` is no longer valid. NULL on
 *     failure (logged): `ptr` still is
 */
RB_API void *rb_resize(rb_allocator allocator, void *ptr, usize old_size, usize new_size,
                       usize align, rb_memory_tag tag);

/** As rb_resize, grown bytes left uninitialized. */
RB_API void *rb_resize_uninit(rb_allocator allocator, void *ptr, usize old_size, usize new_size,
                              usize align, rb_memory_tag tag);

/**
 * Gives a block back to the allocator it came from.
 *
 * @param ptr NULL does nothing
 * @param size as allocated, or as last resized; `align` and `tag` as allocated
 */
RB_API void rb_free(rb_allocator allocator, void *ptr, usize size, usize align, rb_memory_tag tag);

/**
 * rb_alloc and rb_free for one `T`, or for an array of `count`: the size and
 * the alignment come from the type. An array is freed with the `count` it has.
 */
#define RB_ALLOC_TYPE(allocator, T, tag) ((T *)rb_alloc((allocator), sizeof(T), _Alignof(T), (tag)))
#define RB_ALLOC_ARRAY(allocator, T, count, tag)                                                   \
    ((T *)rb_alloc_array((allocator), sizeof(T), _Alignof(T), (count), (tag)))
#define RB_FREE_TYPE(allocator, ptr, T, tag)                                                       \
    rb_free((allocator), (ptr), sizeof(T), _Alignof(T), (tag))
/* No overflow check: this `count` was allocated, so the product fits. */
#define RB_FREE_ARRAY(allocator, ptr, T, count, tag)                                               \
    rb_free((allocator), (ptr), sizeof(T) * (count), _Alignof(T), (tag))

/* ============================================================================
 * Arena
 * ========================================================================== */

/**
 * An arena, owned by the caller (a local, a struct member). The fields are
 * public only so it can live there: read them in tests and debugging, never
 * write them.
 */
typedef struct rb_arena {
    u8   *base;
    usize pos;       /* bytes handed out, from base */
    usize committed; /* bytes usable without asking the OS, from base */
    usize reserved;  /* upper bound: the reservation, or the buffer's size */
    usize floor;     /* innermost open temp scope's pos: rb_arena_allocator never frees below */
    usize peak;      /* highest pos so far, never lowered: what the reservation must hold */
    bool  owns_memory;
} rb_arena;

/**
 * Reserves a range of addresses and commits nothing: RAM is taken as
 * allocations reach it, in 64 KiB steps.
 *
 * @param reserve_size above 0, rounded up to the OS's granularity. Pick an
 *     upper bound, not an expected size: the arena never grows past it
 * @return false on failure (logged); `*arena` is then zeroed
 */
RB_API bool rb_arena_init(rb_arena *arena, usize reserve_size);

/**
 * Makes an arena over memory the caller owns (a static array, a block from
 * another allocator): fixed size, nothing is committed or freed.
 *
 * @param buffer must outlive the arena; NULL only when `size` is 0
 */
RB_API void rb_arena_init_from_buffer(rb_arena *arena, void *buffer, usize size);

/** Releases the reservation (a buffer is left to its owner) and zeroes `*arena`. */
RB_API void rb_arena_deinit(rb_arena *arena);

/**
 * Allocates `size` bytes, zeroed.
 *
 * @param size 0: a valid pointer, not to be dereferenced
 * @param align a power of two
 * @return NULL when the reservation is full or the OS has no memory left
 *     (logged)
 */
RB_API void *rb_arena_push(rb_arena *arena, usize size, usize align);

/** As rb_arena_push without zeroing: for buffers about to be fully overwritten. */
RB_API void *rb_arena_push_uninit(rb_arena *arena, usize size, usize align);

/**
 * Allocates `count` elements of `elem_size` bytes, zeroed.
 *
 * @return NULL as rb_arena_push, and when the total overflows (logged)
 */
RB_API void *rb_arena_push_array(rb_arena *arena, usize elem_size, usize align, usize count);

/**
 * rb_arena_push for one `T`, or for an array of `count`: the size and the
 * alignment come from the type.
 */
#define RB_ARENA_PUSH_TYPE(arena, T) ((T *)rb_arena_push((arena), sizeof(T), _Alignof(T)))
#define RB_ARENA_PUSH_ARRAY(arena, T, count)                                                       \
    ((T *)rb_arena_push_array((arena), sizeof(T), _Alignof(T), (count)))

/**
 * Frees everything: the position goes back to the start. Committed memory stays
 * committed, so refilling it (next frame) costs no system call.
 */
RB_API void rb_arena_reset(rb_arena *arena);

/* ============================================================================
 * Temp scopes
 *
 *   rb_arena_temp temp = rb_arena_temp_begin(&arena);
 *   char *scratch = rb_arena_push(&arena, 4096, 1);
 *   ...
 *   rb_arena_temp_end(temp);   // scratch and everything after it is gone
 *
 * Scopes nest; end them in reverse order of begin, and not after a reset that
 * went below them (both are bugs, asserted).
 * ========================================================================== */

/** Where an arena was when a scope began. */
typedef struct rb_arena_temp {
    rb_arena *arena;
    usize     pos;
    usize     floor; /* the arena's floor before this scope, restored at end */
} rb_arena_temp;

/** Begins a scope; its end frees what was pushed since. */
RB_API rb_arena_temp rb_arena_temp_begin(rb_arena *arena);
RB_API void          rb_arena_temp_end(rb_arena_temp temp);

/* ============================================================================
 * Arena as an allocator
 *
 * Code taking an rb_allocator can use an arena. Free gives memory back only
 * when the block is the arena's last allocation (the position moves back);
 * any other block stays used until reset or temp end. Resize shrinks in place,
 * grows in place when the block is the last one and fits, and otherwise copies
 * to a new block. Neither moves the position below an open temp scope's start,
 * so a block allocated before the scope is never popped inside it.
 * ========================================================================== */

/**
 * The arena as an rb_allocator, for code that takes one.
 *
 * @param arena must outlive the allocator
 */
RB_API rb_allocator rb_arena_allocator(rb_arena *arena);

/* ============================================================================
 * Heap allocator
 *
 * The C runtime's aligned allocation: for objects freed one at a time, any
 * alignment. Stateless: every call returns an equivalent value.
 * ========================================================================== */

/** The heap as an rb_allocator: the default wherever one is left zero. */
RB_API rb_allocator rb_heap_allocator(void);

#endif /* RB_CORE_MEMORY_H */
