/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Fuzzing of the QOA decoder, as fuzz_png.c does: what rb_qoa_parse accepts must
 * be read to its end without a check, as the audio thread reads it.
 */
#include <reborn/core/assert.h>

#include <string.h>

#include "audio/qoa.h"
#include "core/bytes.h"

/* The names libFuzzer calls, and the mutation it lends us. */
int    LLVMFuzzerTestOneInput(const u8 *data, size_t size);
size_t LLVMFuzzerCustomMutator(u8 *data, size_t size, size_t max_size, unsigned int seed);
size_t LLVMFuzzerMutate(u8 *data, size_t size, size_t max_size);

/*
 * The headers made to agree with the file's size: nearly every change breaks
 * them, and the predictors and the slices after them would never be decoded.
 */
static void repair(u8 *data, usize size) {
    usize at = RB_QOA_HEADER_SIZE;
    if (size < at + 8) {
        return;
    }
    u32 channels = 1u + (data[at] & 1u);
    u32 frames = 0;
    while (size - at >= rb_qoa_block_size(1, channels)) {
        usize slices = (size - at - 8 - 16u * channels) / (8u * channels);
        u32   block = slices < 256 ? (u32)slices * RB_QOA_SLICE_FRAMES : (u32)RB_QOA_BLOCK_FRAMES;
        /* The last slice often not full. */
        if (block < RB_QOA_BLOCK_FRAMES) {
            block -= data[at + 5] % RB_QOA_SLICE_FRAMES;
        }
        u32 block_size = rb_qoa_block_size(block, channels);
        rb_bytes_write_u32_be(data + at, channels << 24 | 48000u);
        rb_bytes_write_u16_be(data + at + 4, (u16)block);
        rb_bytes_write_u16_be(data + at + 6, (u16)block_size);
        at += block_size;
        frames += block;
        if (block < RB_QOA_BLOCK_FRAMES) {
            break;
        }
    }
    memcpy(data, "qoaf", 4);
    rb_bytes_write_u32_be(data + 4, frames);
}

size_t LLVMFuzzerCustomMutator(u8 *data, size_t size, size_t max_size, unsigned int seed) {
    size = LLVMFuzzerMutate(data, size, max_size);
    /* Now and then left broken: the checks of the headers are code too. */
    if (seed % 8 != 0) {
        repair(data, size);
    }
    return size;
}

int LLVMFuzzerTestOneInput(const u8 *data, size_t size) {
    rb_qoa_info info;
    if (rb_qoa_parse(data, size, RB_STRING("fuzz"), &info)) {
        rb_qoa_decoder decoder;
        rb_qoa_decoder_init(&decoder, &info);
        u32 total = 0;
        for (u32 frames; (frames = rb_qoa_decoder_read(&decoder)) > 0; total += frames) {
            for (u32 i = 0; i < frames * info.channels; ++i) {
                RB_ASSERT(decoder.samples[i] >= -1.0f && decoder.samples[i] < 1.0f);
            }
        }
        RB_ASSERT(total == info.frames);
    }
    return 0;
}
