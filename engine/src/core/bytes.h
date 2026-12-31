/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Numbers inside files: read and written byte by byte, so that the file's order
 * counts and not the machine's, at any address, aligned or not.
 *
 *   u32 width = rb_bytes_read_u32_be(header);
 *
 * `le`: little-endian, the lowest byte first (WAV). `be`: big-endian, the
 * highest first (PNG, zlib, QOA). From any thread.
 */
#ifndef RB_CORE_BYTES_H
#define RB_CORE_BYTES_H

#include <reborn/core/defines.h>

static inline u16 rb_bytes_read_u16_le(const u8 *at) {
    return (u16)(at[0] | at[1] << 8);
}

static inline u32 rb_bytes_read_u32_le(const u8 *at) {
    return (u32)at[0] | (u32)at[1] << 8 | (u32)at[2] << 16 | (u32)at[3] << 24;
}

static inline u16 rb_bytes_read_u16_be(const u8 *at) {
    return (u16)(at[0] << 8 | at[1]);
}

static inline u32 rb_bytes_read_u32_be(const u8 *at) {
    return (u32)at[0] << 24 | (u32)at[1] << 16 | (u32)at[2] << 8 | (u32)at[3];
}

static inline void rb_bytes_write_u16_le(u8 *at, u16 value) {
    at[0] = (u8)value;
    at[1] = (u8)(value >> 8);
}

static inline void rb_bytes_write_u32_le(u8 *at, u32 value) {
    at[0] = (u8)value;
    at[1] = (u8)(value >> 8);
    at[2] = (u8)(value >> 16);
    at[3] = (u8)(value >> 24);
}

static inline void rb_bytes_write_u16_be(u8 *at, u16 value) {
    at[0] = (u8)(value >> 8);
    at[1] = (u8)value;
}

static inline void rb_bytes_write_u32_be(u8 *at, u32 value) {
    at[0] = (u8)(value >> 24);
    at[1] = (u8)(value >> 16);
    at[2] = (u8)(value >> 8);
    at[3] = (u8)value;
}

#endif /* RB_CORE_BYTES_H */
