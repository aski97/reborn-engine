/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The zlib format (RFC 1950): a DEFLATE stream between a 2-byte header and an
 * Adler-32 of the uncompressed bytes. PNG stores its pixels this way; so can
 * any file of ours that wants compression.
 */
#ifndef RB_CORE_COMPRESSION_ZLIB_H
#define RB_CORE_COMPRESSION_ZLIB_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>

/* Bytes no zlib output of `size` input bytes can exceed. */
usize rb_zlib_bound(usize size);

/*
 * As rb_deflate_compress, with the header and the checksum around it; at most
 * RB_DEFLATE_INPUT_MAX bytes, `capacity` at least rb_zlib_bound(size). Returns
 * the bytes written; 0 on failure (logged).
 */
usize rb_zlib_compress(const u8 *in, usize size, u8 *out, usize capacity, rb_allocator scratch);

/*
 * As rb_deflate_decompress, the header and the checksum verified too; bytes
 * after the stream are ignored. False is not logged.
 */
bool rb_zlib_decompress(const u8 *in, usize size, u8 *out, usize capacity, usize *written);

#endif /* RB_CORE_COMPRESSION_ZLIB_H */
