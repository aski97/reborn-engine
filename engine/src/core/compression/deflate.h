/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * DEFLATE (RFC 1951): the format inside zlib, gzip, zip and PNG.
 * Two ideas together: LZ77 replaces a run of bytes seen shortly before with a
 * (length, distance) pair, "copy 258 bytes from 3 bytes back"; Huffman codes
 * then write frequent symbols in fewer bits.
 *
 * The encoder writes one block with the fixed Huffman codes of the standard:
 * no code tables to build or send, a little less compression than the dynamic
 * codes zlib picks. Any DEFLATE decoder reads it. The decoder reads every kind of
 * block.
 *
 *   usize capacity = rb_deflate_bound(size);
 *   u8   *out = ...capacity bytes...;
 *   usize written = rb_deflate_compress(in, size, out, capacity, scratch);
 */
#ifndef RB_CORE_COMPRESSION_DEFLATE_H
#define RB_CORE_COMPRESSION_DEFLATE_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>

/* The largest input accepted: positions are kept in 32 bits. */
#define RB_DEFLATE_INPUT_MAX ((usize)UINT32_MAX - 1u)

/* Bytes no compressed output of `size` input bytes can exceed. */
usize rb_deflate_bound(usize size);

/*
 * Compresses `size` bytes (at most RB_DEFLATE_INPUT_MAX) into `out`, whose
 * `capacity` is at least rb_deflate_bound(size). The match tables (256 KiB)
 * come from `scratch`, tag RB_MEMORY_TAG_IMAGE, and go back before the return.
 * Returns the bytes written; 0 when the tables could not be allocated (logged).
 */
usize rb_deflate_compress(const u8 *in, usize size, u8 *out, usize capacity, rb_allocator scratch);

/*
 * Decompresses `size` bytes into `out`, of `capacity` bytes. False, not logged,
 * when the stream is damaged or cut short, or gives more than `capacity`:
 * `*written` is then 0 and `out` holds anything. `*consumed` (may be NULL)
 * receives the bytes the stream took, its last partial one included: others may
 * follow. Any input is safe.
 */
bool rb_deflate_decompress(const u8 *in, usize size, u8 *out, usize capacity, usize *written,
                           usize *consumed);

#endif /* RB_CORE_COMPRESSION_DEFLATE_H */
