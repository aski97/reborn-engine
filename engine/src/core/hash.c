/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Name hashes (ADR 0038): FNV-1a 64, by Fowler, Noll and Vo.
 */
#include <reborn/core/assert.h>
#include <reborn/core/hash.h>

#include <string.h>

/*
 * The published 64-bit FNV parameters: the offset basis is the starting value,
 * the prime spreads every byte over the high bits. XOR first, then multiply
 * (the "1a" order): each byte then affects the result through the multiply.
 */
#define FNV64_OFFSET_BASIS 0xcbf29ce484222325ull
#define FNV64_PRIME        0x00000100000001b3ull

u64 rb_hash_bytes(const void *data, usize size) {
    RB_ASSERT(data != NULL || size == 0);
    const u8 *bytes = (const u8 *)data;
    u64       hash = FNV64_OFFSET_BASIS;
    for (usize i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= FNV64_PRIME; /* unsigned: wraps modulo 2^64, as the algorithm wants */
    }
    return hash;
}

u64 rb_hash_cstr(const char *text) {
    RB_ASSERT(text != NULL);
    return rb_hash_bytes(text, strlen(text));
}
