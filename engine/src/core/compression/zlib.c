/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The zlib format (RFC 1950): the header and the checksum around DEFLATE.
 */
#include "core/compression/zlib.h"

#include <reborn/core/assert.h>

#include "core/bytes.h"
#include "core/checksum.h"
#include "core/compression/deflate.h"

/* Header and trailing Adler-32. */
#define ZLIB_OVERHEAD 6u

usize rb_zlib_bound(usize size) {
    return rb_deflate_bound(size) + ZLIB_OVERHEAD;
}

usize rb_zlib_compress(const u8 *in, usize size, u8 *out, usize capacity, rb_allocator scratch) {
    RB_ASSERT(out != NULL && capacity >= rb_zlib_bound(size));
    /*
     * CMF 0x78: method 8 (DEFLATE), a 32 KiB window. FLG 0x01: no preset
     * dictionary, level "fastest" (informative only), and the check bits that
     * make 0x7801 a multiple of 31, which readers verify.
     */
    out[0] = 0x78;
    out[1] = 0x01;
    usize written = rb_deflate_compress(in, size, out + 2, capacity - ZLIB_OVERHEAD, scratch);
    if (written == 0) {
        return 0;
    }
    /* Big-endian, unlike DEFLATE's bits: zlib's own fields follow network order. */
    rb_bytes_write_u32_be(out + 2 + written, rb_adler32(1, in, size));
    return written + ZLIB_OVERHEAD;
}

bool rb_zlib_decompress(const u8 *in, usize size, u8 *out, usize capacity, usize *written) {
    RB_ASSERT((in != NULL || size == 0) && written != NULL);
    *written = 0;
    /* Method 8, a window within DEFLATE's, the check bits, no preset dictionary. */
    if (size < ZLIB_OVERHEAD || (in[0] & 0x0Fu) != 8 || in[0] >> 4 > 7 ||
        rb_bytes_read_u16_be(in) % 31 != 0 || (in[1] & 0x20u) != 0) {
        return false;
    }
    usize size_out;
    usize consumed;
    if (!rb_deflate_decompress(in + 2, size - ZLIB_OVERHEAD, out, capacity, &size_out, &consumed) ||
        rb_bytes_read_u32_be(in + 2 + consumed) != rb_adler32(1, out, size_out)) {
        return false;
    }
    *written = size_out;
    return true;
}
