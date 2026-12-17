/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Name hashes (ADR 0038): a 64-bit number for a name or any bytes, the same
 * on every platform, build and run. A name can then be stored or compared as
 * its hash, and used as a key of rb_hash_map.
 *
 *   u64 id = rb_hash_cstr("tiles/grass.png");
 *   u64 same = rb_hash_bytes("tiles/grass.png", 15);   // the same value
 *
 * FNV-1a 64 over the bytes as given (UTF-8 for text), with no seed. Frozen:
 * hashes end up in files, so the function never changes. Different inputs can
 * share a hash (rarely: among 10 000 names, 3 chances in 10^12): a user that
 * must tell them apart keeps the original and compares it. Not a checksum
 * (core/checksum.h) nor a protection against keys chosen to collide.
 */
#ifndef RB_CORE_HASH_H
#define RB_CORE_HASH_H

#include <reborn/core/defines.h>

/* `size` bytes from `data` (NULL only when `size` is 0). */
RB_API u64 rb_hash_bytes(const void *data, usize size);

/* The bytes of `text` before its NUL: rb_hash_bytes(text, strlen(text)). */
RB_API u64 rb_hash_cstr(const char *text);

#endif /* RB_CORE_HASH_H */
