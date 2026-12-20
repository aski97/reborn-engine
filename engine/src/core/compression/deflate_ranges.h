/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * How DEFLATE writes a match's length and distance (RFC 1951, 3.2.5), for the
 * encoder and the decoder: a symbol for the range, plus extra bits for the
 * place inside it.
 */
#ifndef RB_CORE_COMPRESSION_DEFLATE_RANGES_H
#define RB_CORE_COMPRESSION_DEFLATE_RANGES_H

#include <reborn/core/defines.h>

#define RB_DEFLATE_LENGTH_COUNT   29u
#define RB_DEFLATE_DISTANCE_COUNT 30u

/*
 * Lengths, symbols 257 to 285: 3 to 10 have one each, then ranges double every
 * four symbols. 258, the longest, has its own (285).
 */
static const u16 RB_DEFLATE_LENGTH_BASE[RB_DEFLATE_LENGTH_COUNT] = {
    3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const u8 RB_DEFLATE_LENGTH_EXTRA[RB_DEFLATE_LENGTH_COUNT] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
/* Distances the same way, 1 to 32768. */
static const u16 RB_DEFLATE_DISTANCE_BASE[RB_DEFLATE_DISTANCE_COUNT] = {
    1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const u8 RB_DEFLATE_DISTANCE_EXTRA[RB_DEFLATE_DISTANCE_COUNT] = {
    0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

#endif /* RB_CORE_COMPRESSION_DEFLATE_RANGES_H */
