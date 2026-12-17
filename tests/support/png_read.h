/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * A small PNG reader for tests (ADR 0024): enough for what the engine's
 * writer produces, 8-bit RGB or RGBA with one IDAT chunk.
 *
 *   rb_test_png png;
 *   if (rb_test_png_decode(bytes, size, &png)) {
 *       // png.rgba: png.width * png.height pixels
 *   }
 *   rb_test_png_free(&png);
 */
#ifndef RB_TEST_PNG_READ_H
#define RB_TEST_PNG_READ_H

#include <reborn/core/defines.h>

typedef struct rb_test_png {
    u32 width;
    u32 height;
    u32 color_type;
    u32 chunk_count;
    u8 *rgba; /* width * height * 4, from the heap */
} rb_test_png;

/*
 * Checks the signature, every chunk's CRC, the order IHDR, IDAT, IEND; inflates
 * IDAT, undoes the filters and expands to RGBA. False at the first problem.
 */
bool rb_test_png_decode(const u8 *png, usize size, rb_test_png *out);

/* Also after a failed decode. */
void rb_test_png_free(rb_test_png *png);

#endif /* RB_TEST_PNG_READ_H */
