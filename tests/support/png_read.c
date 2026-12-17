/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* A PNG reader for tests: see png_read.h. */
#include "png_read.h"

#include <string.h>

#include <reborn/core/memory.h>

#include "core/checksum.h"
#include "inflate.h"

static u32 read_u32_be(const u8 *at) {
    return ((u32)at[0] << 24) | ((u32)at[1] << 16) | ((u32)at[2] << 8) | at[3];
}

static u8 paeth(u8 a, u8 b, u8 c) {
    int p = (int)a + b - c;
    int pa = p > a ? p - a : a - p;
    int pb = p > b ? p - b : b - p;
    int pc = p > c ? p - c : c - p;
    if (pa <= pb && pa <= pc) {
        return a;
    }
    return pb <= pc ? b : c;
}

bool rb_test_png_decode(const u8 *png, usize size, rb_test_png *out) {
    static const u8 signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    *out = (rb_test_png){0};
    if (size < 8 || memcmp(png, signature, 8) != 0) {
        return false;
    }
    const u8 *idat = NULL;
    u32       idat_size = 0;
    bool      ended = false;
    for (usize at = 8; at < size;) {
        if (at + 12 > size || ended) {
            return false;
        }
        u32 length = read_u32_be(png + at);
        if (at + 12 + length > size) {
            return false;
        }
        const u8 *type = png + at + 4;
        const u8 *data = png + at + 8;
        if (rb_crc32(0, type, 4 + (usize)length) != read_u32_be(data + length)) {
            return false;
        }
        if (out->chunk_count == 0) {
            if (memcmp(type, "IHDR", 4) != 0 || length != 13 || data[8] != 8) {
                return false;
            }
            out->width = read_u32_be(data);
            out->height = read_u32_be(data + 4);
            out->color_type = data[9];
        } else if (memcmp(type, "IDAT", 4) == 0) {
            idat = data;
            idat_size = length;
        } else if (memcmp(type, "IEND", 4) == 0) {
            ended = true;
        }
        ++out->chunk_count;
        at += 12 + (usize)length;
    }
    if (!ended || idat == NULL || (out->color_type != 2 && out->color_type != 6)) {
        return false;
    }
    usize channels = out->color_type == 2 ? 3 : 4;
    usize row_bytes = out->width * channels;
    usize raw_size = (row_bytes + 1) * out->height;
    u8   *raw = RB_ALLOC_ARRAY(rb_heap_allocator(), u8, raw_size + 1, RB_MEMORY_TAG_GENERAL);
    usize raw_got = 0;
    bool  ok = raw != NULL &&
               rb_test_zlib_decompress(idat, idat_size, raw, raw_size + 1, &raw_got) &&
               raw_got == raw_size;
    if (ok) {
        out->rgba = RB_ALLOC_ARRAY(rb_heap_allocator(), u8, (usize)out->width * out->height * 4,
                                   RB_MEMORY_TAG_GENERAL);
        ok = out->rgba != NULL;
    }
    /* Undo the filters in place: each row's bytes become the pixel bytes. */
    for (u32 y = 0; ok && y < out->height; ++y) {
        u8       *row = raw + y * (row_bytes + 1);
        const u8 *above = y > 0 ? raw + (y - 1) * (row_bytes + 1) + 1 : NULL;
        u8        filter = row[0];
        ok = filter <= 4;
        for (usize i = 0; ok && i < row_bytes; ++i) {
            u8 a = i >= channels ? row[1 + i - channels] : 0;
            u8 b = above != NULL ? above[i] : 0;
            u8 c = above != NULL && i >= channels ? above[i - channels] : 0;
            u8 predicted = filter == 1   ? a
                           : filter == 2 ? b
                           : filter == 3 ? (u8)(((u32)a + b) / 2)
                           : filter == 4 ? paeth(a, b, c)
                                         : 0;
            row[1 + i] = (u8)(row[1 + i] + predicted);
        }
        for (u32 x = 0; ok && x < out->width; ++x) {
            u8 *pixel = out->rgba + ((usize)y * out->width + x) * 4;
            memcpy(pixel, row + 1 + x * channels, channels);
            if (channels == 3) {
                pixel[3] = 255;
            }
        }
    }
    RB_FREE_ARRAY(rb_heap_allocator(), raw, u8, raw_size + 1, RB_MEMORY_TAG_GENERAL);
    return ok;
}

void rb_test_png_free(rb_test_png *png) {
    RB_FREE_ARRAY(rb_heap_allocator(), png->rgba, u8, (usize)png->width * png->height * 4,
                  RB_MEMORY_TAG_GENERAL);
}
