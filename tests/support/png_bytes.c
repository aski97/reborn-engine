/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* PNG files built in memory: see png_bytes.h. */
#include "png_bytes.h"

#include <string.h>

#include <reborn/core/memory.h>

#include "core/bytes.h"
#include "core/checksum.h"
#include "core/compression/zlib.h"

typedef struct png_output {
    u8   *bytes;
    usize capacity;
    usize size;
    bool  full;
} png_output;

static void png_put_chunk(png_output *out, const char *type, const u8 *data, usize size) {
    if (out->full || size + 12 > out->capacity - out->size) {
        out->full = true;
        return;
    }
    u8 *at = out->bytes + out->size;
    rb_bytes_write_u32_be(at, (u32)size);
    memcpy(at + 4, type, 4);
    if (size > 0) {
        memcpy(at + 8, data, size);
    }
    rb_bytes_write_u32_be(at + 8 + size, rb_crc32(0, at + 4, 4 + size));
    out->size += size + 12;
}

usize rb_test_png_build(u8 *out, usize capacity, const rb_test_png_desc *desc) {
    /* Written again here, not the engine's: a mistake there would go unseen. */
    static const u8 signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (capacity < sizeof(signature)) {
        return 0;
    }
    memcpy(out, signature, sizeof(signature));
    png_output output = {.bytes = out, .capacity = capacity, .size = sizeof(signature)};

    u8 header[13] = {0};
    rb_bytes_write_u32_be(header, desc->width);
    rb_bytes_write_u32_be(header + 4, desc->height);
    header[8] = (u8)desc->depth;
    header[9] = (u8)desc->color;
    header[12] = desc->interlaced ? 1 : 0;
    png_put_chunk(&output, "IHDR", header, sizeof(header));
    if (desc->extra != NULL) {
        png_put_chunk(&output, desc->extra, NULL, 0);
    }
    if (desc->palette != NULL) {
        png_put_chunk(&output, "PLTE", desc->palette, desc->palette_size);
    }
    if (desc->transparency != NULL) {
        png_put_chunk(&output, "tRNS", desc->transparency, desc->transparency_size);
    }

    usize bound = rb_zlib_bound(desc->rows_size);
    u8   *packed = RB_ALLOC_ARRAY(rb_heap_allocator(), u8, bound, RB_MEMORY_TAG_GENERAL);
    if (packed == NULL) {
        return 0;
    }
    usize size = rb_zlib_compress(desc->rows, desc->rows_size, packed, bound, rb_heap_allocator());
    usize split = desc->split != 0 ? desc->split : size;
    for (usize at = 0; at < size; at += split) {
        png_put_chunk(&output, "IDAT", packed + at, size - at < split ? size - at : split);
    }
    RB_FREE_ARRAY(rb_heap_allocator(), packed, u8, bound, RB_MEMORY_TAG_GENERAL);
    png_put_chunk(&output, "IEND", NULL, 0);
    return output.full ? 0 : output.size;
}
