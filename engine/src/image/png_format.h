/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The PNG format, for the writer and the reader.
 *
 * A PNG file is an 8-byte signature followed by chunks, each one
 *
 *   length (4 bytes, big-endian) | type (4 letters) | data | CRC-32 of type and data
 *
 * first IHDR (size and pixel format), then the pixels in one IDAT or more,
 * compressed as one zlib stream, last IEND. Before compression each row goes
 * through one of five filters, whose number comes first in the row. All but
 * "none" turn the pixels into differences from their neighbors: smooth images
 * become runs of small values, which DEFLATE compresses far better than the
 * pixels themselves.
 */
#ifndef RB_IMAGE_PNG_FORMAT_H
#define RB_IMAGE_PNG_FORMAT_H

#include <reborn/core/defines.h>

#define RB_PNG_SIGNATURE_SIZE 8u
/* What a chunk adds to its data: length, type and CRC. */
#define RB_PNG_CHUNK_OVERHEAD 12u
/* IHDR's data. */
#define RB_PNG_HEADER_SIZE 13u

static const u8 RB_PNG_SIGNATURE[RB_PNG_SIGNATURE_SIZE] = {0x89, 'P',  'N',  'G',
                                                           '\r', '\n', 0x1A, '\n'};

/* What a pixel is made of, by the number IHDR stores. */
typedef enum rb_png_color {
    RB_PNG_COLOR_GRAY = 0,
    RB_PNG_COLOR_RGB = 2,
    RB_PNG_COLOR_PALETTE = 3, /* its place in PLTE's colors */
    RB_PNG_COLOR_GRAY_ALPHA = 4,
    RB_PNG_COLOR_RGBA = 6,
} rb_png_color;

/* A row's filter, by the number stored at its start. */
typedef enum rb_png_filter {
    RB_PNG_FILTER_NONE,
    RB_PNG_FILTER_SUB,     /* minus the pixel to the left */
    RB_PNG_FILTER_UP,      /* minus the pixel above */
    RB_PNG_FILTER_AVERAGE, /* minus the mean of left and above */
    RB_PNG_FILTER_PAETH,   /* minus whichever of left, above, above-left best predicts it */
    RB_PNG_FILTER_COUNT
} rb_png_filter;

/*
 * Paeth's predictor: estimate the byte as left + above - above_left (a plane
 * through the three neighbors), then take the neighbor closest to the estimate.
 */
static inline u8 rb_png_paeth(u8 left, u8 above, u8 above_left) {
    int estimate = (int)left + above - above_left;
    int to_left = estimate > left ? estimate - left : left - estimate;
    int to_above = estimate > above ? estimate - above : above - estimate;
    int to_corner = estimate > above_left ? estimate - above_left : above_left - estimate;
    if (to_left <= to_above && to_left <= to_corner) {
        return left;
    }
    return to_above <= to_corner ? above : above_left;
}

#endif /* RB_IMAGE_PNG_FORMAT_H */
