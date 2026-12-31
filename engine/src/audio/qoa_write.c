/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * QOA encoding: the samples are decoded as they are written, so that each guess
 * is made from what a decoder will have, not from the original.
 */
#include "audio/qoa.h"

#include <reborn/core/assert.h>

#include <string.h>

#include "core/bytes.h"

/* What an error is divided by at each scale, about (index + 1) to the power 2.75. */
static const i32 QOA_SCALES[16] = {1,   7,   21,  45,  84,   138,  211,  304,
                                   421, 562, 731, 928, 1157, 1419, 1715, 2048};

/* From the error divided, -8 to 8, to the 3 bits whose value is nearest. */
static const u8 QOA_CODES[17] = {7, 7, 7, 5, 5, 3, 3, 1, 0, 0, 2, 2, 4, 4, 6, 6, 6};

/* Rounded, but never to 0: the 3 bits have no zero, and the sign must be right. */
static u32 qoa_choose_code(i32 error, u32 scale) {
    /* The format's own encoder multiplies by 65536 / scale, rounded up: the same files from both.
     */
    i32 reciprocal = (65536 + QOA_SCALES[scale] - 1) / QOA_SCALES[scale];
    i32 divided = (i32)(((i64)error * reciprocal + 32768) >> 16);
    if (divided == 0) {
        divided = (error > 0) - (error < 0);
    }
    divided = divided < -8 ? -8 : divided > 8 ? 8 : divided;
    return QOA_CODES[divided + 8];
}

/*
 * Large weights are punished: they fit 16 bits in the next block's header, and a
 * guess that runs away is heard as a click.
 */
static u64 qoa_weights_penalty(const rb_qoa_predictor *predictor) {
    i64 sum = 0;
    for (u32 i = 0; i < 4; ++i) {
        sum += (i64)predictor->weights[i] * predictor->weights[i];
    }
    i64 over = (sum >> 18) - 0x8FF;
    return over > 0 ? (u64)(over * over) : 0u;
}

/* One slice at one scale. */
typedef struct qoa_attempt {
    u64              slice;
    u64              cost; /* the squared errors, and the penalty */
    rb_qoa_predictor predictor;
} qoa_attempt;

/* `samples` of one channel, `stride` apart. Left half way once worse than `best`. */
static qoa_attempt qoa_try_scale(const i16 *samples, u32 frames, u32 stride,
                                 const rb_qoa_predictor *predictor, u32 scale, u64 best) {
    qoa_attempt attempt = {.slice = scale, .predictor = *predictor};
    for (u32 i = 0; i < frames && attempt.cost <= best; ++i) {
        i32 sample = samples[(usize)i * stride];
        i32 guess = rb_qoa_predict(&attempt.predictor);
        u32 code = qoa_choose_code(sample - guess, scale);
        i32 error = RB_QOA_ERRORS[scale][code];
        i32 decoded = rb_qoa_clamp_sample(guess + error);
        i64 off = sample - decoded;
        attempt.cost += (u64)(off * off) + qoa_weights_penalty(&attempt.predictor);
        rb_qoa_learn(&attempt.predictor, decoded, error);
        attempt.slice = attempt.slice << 3 | code;
    }
    /* The samples a last slice does not have are its lowest bits, zero. */
    attempt.slice <<= 3 * (RB_QOA_SLICE_FRAMES - frames);
    return attempt;
}

/* The scale of the slice before is tried first: often the best, it makes the others give up soon.
 */
static u64 qoa_encode_slice(const i16 *samples, u32 frames, u32 stride, rb_qoa_predictor *predictor,
                            u32 *scale) {
    qoa_attempt best = {.cost = UINT64_MAX};
    u32         best_scale = 0;
    for (u32 i = 0; i < 16; ++i) {
        u32         tried = (*scale + i) % 16u;
        qoa_attempt attempt = qoa_try_scale(samples, frames, stride, predictor, tried, best.cost);
        if (attempt.cost < best.cost) {
            best = attempt;
            best_scale = tried;
        }
    }
    *predictor = best.predictor;
    *scale = best_scale;
    return best.slice;
}

static u8 *qoa_put_u16(u8 *at, u32 value) {
    at[0] = (u8)(value >> 8);
    at[1] = (u8)value;
    return at + 2;
}

static u8 *qoa_put_u32(u8 *at, u32 value) {
    rb_bytes_write_u32_be(at, value);
    return at + 4;
}

usize rb_qoa_size(u32 frames, u32 channels) {
    u32   whole = frames / RB_QOA_BLOCK_FRAMES;
    u32   rest = frames % RB_QOA_BLOCK_FRAMES;
    usize size =
        RB_QOA_HEADER_SIZE + (usize)whole * rb_qoa_block_size(RB_QOA_BLOCK_FRAMES, channels);
    return rest > 0 ? size + rb_qoa_block_size(rest, channels) : size;
}

void rb_qoa_write(const i16 *samples, u32 frames, u32 channels, u32 sample_rate, u8 *out) {
    RB_ASSERT(samples != NULL && out != NULL && frames > 0);
    RB_ASSERT(channels == 1 || channels == 2);
    RB_ASSERT(sample_rate > 0 && sample_rate <= 0xFFFFFFu);
    /* The weights the format begins with: the next sample goes on as the last two did. */
    rb_qoa_predictor predictors[RB_QOA_MAX_CHANNELS];
    u32              scales[RB_QOA_MAX_CHANNELS] = {0};
    for (u32 c = 0; c < channels; ++c) {
        predictors[c] = (rb_qoa_predictor){.weights = {0, 0, -8192, 16384}};
    }
    memcpy(out, "qoaf", 4);
    u8 *at = qoa_put_u32(out + 4, frames);
    for (u32 done = 0; done < frames;) {
        u32 left = frames - done;
        u32 block = left < RB_QOA_BLOCK_FRAMES ? left : RB_QOA_BLOCK_FRAMES;
        at = qoa_put_u32(at, channels << 24 | sample_rate);
        at = qoa_put_u16(at, block);
        at = qoa_put_u16(at, rb_qoa_block_size(block, channels));
        for (u32 c = 0; c < channels; ++c) {
            for (u32 i = 0; i < 4; ++i) {
                at = qoa_put_u16(at, (u32)predictors[c].history[i]);
            }
            for (u32 i = 0; i < 4; ++i) {
                at = qoa_put_u16(at, (u32)predictors[c].weights[i]);
            }
        }
        for (u32 i = 0; i < block; i += RB_QOA_SLICE_FRAMES) {
            u32 slice_frames = block - i < RB_QOA_SLICE_FRAMES ? block - i : RB_QOA_SLICE_FRAMES;
            const i16 *slice = samples + (usize)(done + i) * channels;
            for (u32 c = 0; c < channels; ++c) {
                u64 bits =
                    qoa_encode_slice(slice + c, slice_frames, channels, &predictors[c], &scales[c]);
                at = qoa_put_u32(at, (u32)(bits >> 32));
                at = qoa_put_u32(at, (u32)bits);
            }
        }
        done += block;
    }
}
