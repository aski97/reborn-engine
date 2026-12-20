/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Fuzzing of the PNG decoder, and of the zlib and DEFLATE ones under it:
 * libFuzzer changes files at random, keeps those that reach new code, and stops
 * at the first that makes the sanitizers complain.
 *
 *   ./scripts/linux-build.ps1 -Fuzz 60      # seconds
 *
 * The file it stops at is left in build/linux-fuzz/: it becomes a test.
 */
#include <string.h>

#include <reborn/core/memory.h>
#include <reborn/image/image.h>

#include "core/bytes.h"
#include "core/checksum.h"
#include "core/compression/deflate.h"
#include "image/png_format.h"
#include "image/png_read.h"

/* The names libFuzzer calls, and the mutation it lends us. */
int    LLVMFuzzerTestOneInput(const u8 *data, size_t size);
size_t LLVMFuzzerCustomMutator(u8 *data, size_t size, size_t max_size, unsigned int seed);
size_t LLVMFuzzerMutate(u8 *data, size_t size, size_t max_size);

/* Enough for the rows of the small images worth trying; a larger one keeps its wrong checksum. */
#define ROWS_MAX (256u * 1024u)

/* The zlib stream's checksum made right, when the rest of the stream is. */
static void repair_pixels(u8 *stream, usize size) {
    static u8 rows[ROWS_MAX];
    usize     written;
    usize     consumed;
    if (size >= 6 &&
        rb_deflate_decompress(stream + 2, size - 6, rows, sizeof(rows), &written, &consumed)) {
        rb_bytes_write_u32_be(stream + 2 + consumed, rb_adler32(1, rows, written));
    }
}

/*
 * The checksums of a changed file made right again: nearly every change breaks
 * one, and the decoder would stop there, never reaching what comes after.
 */
static void repair(u8 *data, usize size) {
    for (usize at = RB_PNG_SIGNATURE_SIZE; at <= size && size - at >= RB_PNG_CHUNK_OVERHEAD;) {
        u8 *chunk = data + at;
        u32 length = rb_bytes_read_u32_be(chunk);
        if (length > size - at - RB_PNG_CHUNK_OVERHEAD) {
            return;
        }
        if (memcmp(chunk + 4, "IDAT", 4) == 0) {
            repair_pixels(chunk + 8, length);
        }
        rb_bytes_write_u32_be(chunk + 8 + length, rb_crc32(0, chunk + 4, 4 + (usize)length));
        at += RB_PNG_CHUNK_OVERHEAD + (usize)length;
    }
}

size_t LLVMFuzzerCustomMutator(u8 *data, size_t size, size_t max_size, unsigned int seed) {
    size = LLVMFuzzerMutate(data, size, max_size);
    /* Now and then left broken: the checks of the checksums are code too. */
    if (seed % 16 != 0) {
        repair(data, size);
    }
    return size;
}

int LLVMFuzzerTestOneInput(const u8 *data, size_t size) {
    rb_image_data image;
    if (rb_png_decode(data, size, RB_STRING("fuzz"), rb_heap_allocator(), rb_heap_allocator(),
                      &image)) {
        /* Every pixel read: one never written would be seen by a memory checker. */
        (void)rb_crc32(0, image.image.pixels, (usize)image.image.width * image.image.height * 4);
        rb_image_data_free(&image);
    }
    return 0;
}
