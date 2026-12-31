/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * QOA decoding. Everything that can be wrong in a file is in its headers, and
 * is looked at once, on the main thread; the slices have no wrong value, so the
 * audio thread reads them without a check.
 */
#include "audio/qoa.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <string.h>

#include "core/bytes.h"

/* Each scale, about (index + 1) to the power 2.75, times 0.75, 2.5, 4.5 and 7, and their opposites:
 * the format's own numbers. */
const i16 RB_QOA_ERRORS[16][8] = {
    {1, -1, 3, -3, 5, -5, 7, -7},
    {5, -5, 18, -18, 32, -32, 49, -49},
    {16, -16, 53, -53, 95, -95, 147, -147},
    {34, -34, 113, -113, 203, -203, 315, -315},
    {63, -63, 210, -210, 378, -378, 588, -588},
    {104, -104, 345, -345, 621, -621, 966, -966},
    {158, -158, 528, -528, 950, -950, 1477, -1477},
    {228, -228, 760, -760, 1368, -1368, 2128, -2128},
    {316, -316, 1053, -1053, 1895, -1895, 2947, -2947},
    {422, -422, 1405, -1405, 2529, -2529, 3934, -3934},
    {548, -548, 1828, -1828, 3290, -3290, 5117, -5117},
    {696, -696, 2320, -2320, 4176, -4176, 6496, -6496},
    {868, -868, 2893, -2893, 5207, -5207, 8099, -8099},
    {1064, -1064, 3548, -3548, 6386, -6386, 9933, -9933},
    {1286, -1286, 4288, -4288, 7718, -7718, 12005, -12005},
    {1536, -1536, 5120, -5120, 9216, -9216, 14336, -14336},
};

/* ============================================================================
 * The headers
 * ========================================================================== */

bool rb_qoa_is_file(const u8 *bytes, usize size) {
    return size >= 4 && memcmp(bytes, "qoaf", 4) == 0;
}

typedef struct qoa_block {
    u32 channels;
    u32 sample_rate;
    u32 frames;
    u32 size; /* the header's included */
} qoa_block;

static qoa_block qoa_read_block(const u8 *at) {
    return (qoa_block){.channels = at[0],
                       .sample_rate = rb_bytes_read_u32_be(at) & 0xFFFFFFu,
                       .frames = rb_bytes_read_u16_be(at + 4),
                       .size = rb_bytes_read_u16_be(at + 6)};
}

bool rb_qoa_parse(const u8 *bytes, usize size, rb_string name, rb_qoa_info *out) {
    RB_ASSERT((bytes != NULL || size == 0) && name.data != NULL && out != NULL);
    *out = (rb_qoa_info){0};
    if (!rb_qoa_is_file(bytes, size) || size < RB_QOA_HEADER_SIZE + 8u) {
        RB_LOG_ERROR("QOA \"" RB_STRING_FMT "\": not a QOA file, or cut in its header",
                     RB_STRING_ARG(name));
        return false;
    }
    u32 frames = rb_bytes_read_u32_be(bytes + 4);
    if (frames == 0) {
        RB_LOG_ERROR("QOA \"" RB_STRING_FMT "\": it does not say its length, as a stream does not",
                     RB_STRING_ARG(name));
        return false;
    }
    const qoa_block first = qoa_read_block(bytes + RB_QOA_HEADER_SIZE);
    if (first.channels != 1 && first.channels != 2) {
        RB_LOG_ERROR("QOA \"" RB_STRING_FMT "\": %u channels, 1 or 2 are read", RB_STRING_ARG(name),
                     first.channels);
        return false;
    }
    usize at = RB_QOA_HEADER_SIZE;
    for (u32 left = frames; left > 0;) {
        u32 expected = left < RB_QOA_BLOCK_FRAMES ? left : RB_QOA_BLOCK_FRAMES;
        u32 expected_size = rb_qoa_block_size(expected, first.channels);
        if (size - at < expected_size) {
            RB_LOG_ERROR("QOA \"" RB_STRING_FMT "\": cut short, %u frames of %u are missing",
                         RB_STRING_ARG(name), left, frames);
            return false;
        }
        const qoa_block block = qoa_read_block(bytes + at);
        if (block.channels != first.channels || block.sample_rate != first.sample_rate ||
            block.frames != expected || block.size != expected_size) {
            RB_LOG_ERROR("QOA \"" RB_STRING_FMT
                         "\": the block at byte %zu does not follow from the others",
                         RB_STRING_ARG(name), at);
            return false;
        }
        at += expected_size;
        left -= expected;
    }
    *out = (rb_qoa_info){.sample_rate = first.sample_rate,
                         .channels = first.channels,
                         .frames = frames,
                         .blocks = bytes + RB_QOA_HEADER_SIZE};
    return true;
}

/* ============================================================================
 * The samples
 * ========================================================================== */

void rb_qoa_decoder_init(rb_qoa_decoder *decoder, const rb_qoa_info *info) {
    RB_ASSERT(decoder != NULL && info != NULL && info->blocks != NULL);
    *decoder = (rb_qoa_decoder){
        .next = info->blocks, .channels = info->channels, .frames_left = info->frames};
}

static i32 qoa_read_i16(const u8 *at) {
    i32 value = rb_bytes_read_u16_be(at);
    return value > INT16_MAX ? value - 65536 : value;
}

/* A block's header and predictors: up to its first slice. */
static void qoa_enter_block(rb_qoa_decoder *decoder) {
    decoder->block_left = qoa_read_block(decoder->next).frames;
    decoder->next += 8;
    for (u32 c = 0; c < decoder->channels; ++c) {
        rb_qoa_predictor *predictor = &decoder->predictors[c];
        for (u32 i = 0; i < 4; ++i) {
            predictor->history[i] = qoa_read_i16(decoder->next + 2 * i);
            predictor->weights[i] = qoa_read_i16(decoder->next + 8 + 2 * i);
        }
        decoder->next += 16;
    }
}

u32 rb_qoa_decoder_read(rb_qoa_decoder *decoder) {
    if (decoder->frames_left == 0) {
        return 0;
    }
    if (decoder->block_left == 0) {
        qoa_enter_block(decoder);
    }
    u32 frames =
        decoder->block_left < RB_QOA_SLICE_FRAMES ? decoder->block_left : RB_QOA_SLICE_FRAMES;
    for (u32 c = 0; c < decoder->channels; ++c) {
        rb_qoa_predictor *predictor = &decoder->predictors[c];
        /* The scale in the top 4 bits, then 3 for each sample. */
        u64        slice = (u64)rb_bytes_read_u32_be(decoder->next) << 32 |
                           rb_bytes_read_u32_be(decoder->next + 4);
        const i16 *errors = RB_QOA_ERRORS[slice >> 60];
        for (u32 i = 0; i < frames; ++i) {
            i32 error = errors[(slice >> (57 - 3 * i)) & 7u];
            i32 sample = rb_qoa_clamp_sample(rb_qoa_predict(predictor) + error);
            rb_qoa_learn(predictor, sample, error);
            decoder->samples[i * decoder->channels + c] = (f32)sample / 32768.0f;
        }
        decoder->next += 8;
    }
    decoder->block_left -= frames;
    decoder->frames_left -= frames;
    return frames;
}
