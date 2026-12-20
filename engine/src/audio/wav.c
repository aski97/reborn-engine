/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * WAV decoding and writing. A RIFF file is chunks, each a four-letter id, a
 * little-endian u32 size and its bytes (plus one of padding when the size is
 * odd). Tools add chunks of their own (LIST, fact, cue...) wherever they like,
 * so the chunks are walked one by one, never read at fixed offsets.
 */
#include "audio/wav.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <math.h>
#include <string.h>

#define WAV_FORMAT_PCM        1u
#define WAV_FORMAT_FLOAT      3u
#define WAV_FORMAT_EXTENSIBLE 0xFFFEu

/*
 * WAVE_FORMAT_EXTENSIBLE names its format with a GUID: the classic code in the
 * first two bytes, then always these fourteen.
 */
static const u8 WAV_GUID_TAIL[14] = {0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80,
                                     0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71};

/* Assembled byte by byte: the file is little-endian whatever the host is. */
static u32 wav_u16(const u8 *p) {
    return (u32)p[0] | (u32)p[1] << 8;
}

static u32 wav_u32(const u8 *p) {
    return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}

/* ============================================================================
 * Chunks
 * ========================================================================== */

/* The `fmt ` chunk's `size` bytes at `chunk` into *info: false (logged) if we do not read it. */
static bool wav_read_format(const u8 *chunk, u32 size, rb_string name, rb_wav_info *info) {
    if (size < 16) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT
                     "\": its format chunk is %u bytes, at least 16 expected",
                     RB_STRING_ARG(name), size);
        return false;
    }
    u32 format = wav_u16(chunk);
    u32 channels = wav_u16(chunk + 2);
    u32 rate = wav_u32(chunk + 4);
    u32 block = wav_u16(chunk + 12);
    u32 bits = wav_u16(chunk + 14);
    if (format == WAV_FORMAT_EXTENSIBLE) {
        /* 16 classic bytes, the extension's size (22), valid bits, channel mask, the GUID. */
        if (size < 40 || wav_u16(chunk + 16) < 22) {
            RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": its extensible format chunk is too short",
                         RB_STRING_ARG(name));
            return false;
        }
        format = wav_u16(chunk + 24);
        if (memcmp(chunk + 26, WAV_GUID_TAIL, sizeof(WAV_GUID_TAIL)) != 0) {
            RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": an extensible format of unknown kind",
                         RB_STRING_ARG(name));
            return false;
        }
    }
    bool is_float = format == WAV_FORMAT_FLOAT;
    if (format != WAV_FORMAT_PCM && !is_float) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT
                     "\": format %u, only PCM (1) and float (3) are read: compressed "
                     "files are not",
                     RB_STRING_ARG(name), format);
        return false;
    }
    bool bits_read = is_float ? bits == 32 : bits == 8 || bits == 16 || bits == 24 || bits == 32;
    if (!bits_read) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": %u-bit %s samples, not read", RB_STRING_ARG(name),
                     bits, is_float ? "float" : "integer");
        return false;
    }
    if (channels != 1 && channels != 2) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": %u channels, 1 or 2 are read", RB_STRING_ARG(name),
                     channels);
        return false;
    }
    if (rate < RB_WAV_RATE_MIN || rate > RB_WAV_RATE_MAX) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": %u Hz, %u to %u are read", RB_STRING_ARG(name),
                     rate, RB_WAV_RATE_MIN, RB_WAV_RATE_MAX);
        return false;
    }
    if (block != channels * bits / 8) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": frames of %u bytes, %u expected",
                     RB_STRING_ARG(name), block, channels * bits / 8);
        return false;
    }
    info->sample_rate = rate;
    info->channels = channels;
    info->bits = bits;
    info->is_float = is_float;
    return true;
}

bool rb_wav_parse(const u8 *bytes, usize size, rb_string name, rb_wav_info *out) {
    RB_ASSERT((bytes != NULL || size == 0) && name.data != NULL && out != NULL);
    *out = (rb_wav_info){0};
    if (size < 12 || memcmp(bytes, "RIFF", 4) != 0 || memcmp(bytes + 8, "WAVE", 4) != 0) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": not a WAV file (no RIFF/WAVE header)",
                     RB_STRING_ARG(name));
        return false;
    }
    rb_wav_info info = {0};
    bool        have_format = false;
    const u8   *data = NULL;
    usize       data_size = 0;
    /* The RIFF size is not trusted: writers that stream leave it 0 or 0xFFFFFFFF. */
    usize at = 12;
    while (size - at >= 8) {
        const u8 *chunk = bytes + at;
        u32       chunk_size = wav_u32(chunk + 4);
        usize     left = size - at - 8;
        if (memcmp(chunk, "fmt ", 4) == 0) {
            if (chunk_size > left) {
                RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": its format chunk is cut short",
                             RB_STRING_ARG(name));
                return false;
            }
            if (!wav_read_format(chunk + 8, chunk_size, name, &info)) {
                return false;
            }
            have_format = true;
        } else if (memcmp(chunk, "data", 4) == 0 && data == NULL) {
            data = chunk + 8;
            data_size = chunk_size;
            if (data_size > left) {
                RB_LOG_WARN("WAV \"" RB_STRING_FMT
                            "\": its data chunk says %u bytes, the file holds %zu: cut",
                            RB_STRING_ARG(name), chunk_size, left);
                data_size = left;
            }
        }
        usize padded = (usize)chunk_size + (chunk_size & 1u);
        if (padded > left) {
            break;
        }
        at += 8 + padded;
    }
    if (!have_format) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": no format chunk", RB_STRING_ARG(name));
        return false;
    }
    if (data == NULL) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": no data chunk", RB_STRING_ARG(name));
        return false;
    }
    /* A last frame cut short by a truncated file is dropped. */
    usize frames = data_size / (info.channels * info.bits / 8);
    if (frames == 0) {
        RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": no samples", RB_STRING_ARG(name));
        return false;
    }
    info.frames = (u32)frames; /* data_size is a u32: the frames fit */
    info.data = data;
    *out = info;
    return true;
}

/* ============================================================================
 * Samples
 * ========================================================================== */

/*
 * A two's complement integer of `bits` (16, 24 or 32) held in the low bits of
 * `v`, as a signed value: its top bit is worth minus its weight. Done in i64
 * arithmetic, without shifting a negative value left (undefined in C).
 */
static i64 wav_signed(u32 v, u32 bits) {
    u64 top = (u64)1 << (bits - 1);
    return (i64)v - (i64)(((u64)v & top) << 1);
}

bool rb_wav_decode(const rb_wav_info *info, rb_string name, f32 *out) {
    RB_ASSERT(info != NULL && info->data != NULL && name.data != NULL && out != NULL);
    usize     count = (usize)info->frames * info->channels;
    const u8 *p = info->data;
    if (info->is_float) {
        for (usize i = 0; i < count; ++i) {
            u32 v = wav_u32(p + 4 * i);
            f32 sample;
            memcpy(&sample, &v, sizeof(sample));
            if (!isfinite(sample)) {
                RB_LOG_ERROR("WAV \"" RB_STRING_FMT "\": sample %zu is not a number",
                             RB_STRING_ARG(name), i);
                return false;
            }
            out[i] = sample;
        }
        return true;
    }
    if (info->bits == 8) {
        /* 8-bit WAV is unsigned: 128 is silence. */
        for (usize i = 0; i < count; ++i) {
            out[i] = ((f32)p[i] - 128.0f) / 128.0f;
        }
        return true;
    }
    /* Scaled by the container's full scale, so a 20-bit sample in 24 bits reads right too. */
    u32 bytes = info->bits / 8;
    f64 scale = 1.0 / (f64)((u64)1 << (info->bits - 1));
    for (usize i = 0; i < count; ++i) {
        const u8 *s = p + bytes * i;
        u32       v = 0;
        for (u32 b = 0; b < bytes; ++b) {
            v |= (u32)s[b] << (8 * b);
        }
        out[i] = (f32)((f64)wav_signed(v, info->bits) * scale);
    }
    return true;
}

/* ============================================================================
 * Writing
 * ========================================================================== */

/*
 * The header of a float file: RIFF, `fmt ` of 18 bytes (the 16 classic ones
 * and an extension size of 0, which formats other than PCM must carry) and
 * `fact`, the frame count, which the format asks of non-PCM files too.
 */
#define WAV_FLOAT_HEADER (12u + 8u + 18u + 8u + 4u + 8u)

static u8 *wav_put_u16(u8 *p, u32 v) {
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    return p + 2;
}

static u8 *wav_put_u32(u8 *p, u32 v) {
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
    return p + 4;
}

static u8 *wav_put_id(u8 *p, const char id[4]) {
    memcpy(p, id, 4);
    return p + 4;
}

usize rb_wav_float_size(u32 frames, u32 channels) {
    return WAV_FLOAT_HEADER + (usize)frames * channels * sizeof(f32);
}

void rb_wav_write_float(const f32 *samples, u32 frames, u32 channels, u32 rate, u8 *out) {
    RB_ASSERT((samples != NULL || frames == 0) && out != NULL && channels > 0);
    usize data_size = (usize)frames * channels * sizeof(f32);
    /* The RIFF size counts everything after its own field. */
    RB_ASSERT(data_size <= UINT32_MAX - WAV_FLOAT_HEADER);
    u32 block = channels * (u32)sizeof(f32);
    u8 *p = wav_put_id(out, "RIFF");
    p = wav_put_u32(p, (u32)(WAV_FLOAT_HEADER - 8u + data_size));
    p = wav_put_id(p, "WAVE");
    p = wav_put_id(p, "fmt ");
    p = wav_put_u32(p, 18);
    p = wav_put_u16(p, WAV_FORMAT_FLOAT);
    p = wav_put_u16(p, channels);
    p = wav_put_u32(p, rate);
    p = wav_put_u32(p, rate * block); /* bytes per second */
    p = wav_put_u16(p, block);
    p = wav_put_u16(p, 32);
    p = wav_put_u16(p, 0); /* no extension */
    p = wav_put_id(p, "fact");
    p = wav_put_u32(p, 4);
    p = wav_put_u32(p, frames);
    p = wav_put_id(p, "data");
    p = wav_put_u32(p, (u32)data_size);
    usize count = (usize)frames * channels;
    for (usize i = 0; i < count; ++i) {
        u32 v;
        memcpy(&v, &samples[i], sizeof(v));
        p = wav_put_u32(p, v);
    }
}
