/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * PNG files built in memory, for the decoder's tests: every kind of pixel, and
 * the ways a file can be wrong, without files in the repository.
 *
 *   static const u8 rows[] = {0, 10, 20};   // one row: its filter, two grays
 *   u8    bytes[256];
 *   usize size = rb_test_png_build(bytes, sizeof(bytes),
 *                                  &(rb_test_png_desc){.width = 2, .height = 1, .depth = 8,
 *                                                      .rows = rows, .rows_size = 3});
 */
#ifndef RB_TEST_PNG_BYTES_H
#define RB_TEST_PNG_BYTES_H

#include <reborn/core/defines.h>

typedef struct rb_test_png_desc {
    u32       width;
    u32       height;
    u32       depth;
    u32       color; /* 0 gray, 2 RGB, 3 palette, 4 gray with alpha, 6 RGBA */
    const u8 *rows;  /* each row after its filter's number, not compressed */
    u32       rows_size;
    const u8 *palette; /* PLTE; NULL: none */
    u32       palette_size;
    const u8 *transparency; /* tRNS; NULL: none */
    u32       transparency_size;
    u32       split;      /* bytes of each IDAT; 0: one with all of them */
    bool      interlaced; /* what the header says; the rows stay as they are */
    /* A chunk of this type, with no data, after the header; NULL: none. */
    const char *extra;
} rb_test_png_desc;

/* The file into `out`; its size, or 0 if it does not fit in `capacity`. */
usize rb_test_png_build(u8 *out, usize capacity, const rb_test_png_desc *desc);

#endif /* RB_TEST_PNG_BYTES_H */
