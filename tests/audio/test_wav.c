/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * WAV decoding: every sample format scaled to -1..1, the chunk shapes real
 * files take, and the files refused, from bytes built in memory. Writing: float
 * files read back unchanged.
 */
#include "rb_test.h"

#include <string.h>

#include "audio/wav.h"
#include "wav_bytes.h"

#define WAV_TEST_CAPACITY 512u

typedef struct wav_test_file {
    u8    bytes[WAV_TEST_CAPACITY];
    usize size;
} wav_test_file;

static wav_test_file wav_test_build(const rb_test_wav_desc *desc) {
    wav_test_file file = {0};
    file.size = rb_test_wav_build(file.bytes, sizeof(file.bytes), desc);
    return file;
}

/* Into the caller's `file`: `info->data` points into its bytes. */
static bool wav_test_parse(wav_test_file *file, const rb_test_wav_desc *desc, rb_wav_info *info) {
    *file = wav_test_build(desc);
    return file->size > 0 && rb_wav_parse(file->bytes, file->size, RB_STRING("test"), info);
}

/* Four 16-bit mono samples: a plain file the shape tests bend. */
static const u8 WAV_TEST_PCM16[8] = {0x00, 0x00, 0x00, 0x40, 0x00, 0xC0, 0xFF, 0x7F};

static rb_test_wav_desc wav_test_plain(void) {
    return (rb_test_wav_desc){.format = 1,
                              .channels = 1,
                              .rate = 44100,
                              .bits = 16,
                              .data = WAV_TEST_PCM16,
                              .data_size = sizeof(WAV_TEST_PCM16)};
}

/* ============================================================================
 * Sample formats
 * ========================================================================== */

RB_TEST(wav, pcm16_mono_is_read_and_scaled) {
    rb_test_wav_desc desc = wav_test_plain();
    wav_test_file    file = wav_test_build(&desc);
    rb_wav_info      info;
    RB_REQUIRE(rb_wav_parse(file.bytes, file.size, RB_STRING("test"), &info));
    RB_EXPECT_EQ_UINT(info.sample_rate, 44100);
    RB_EXPECT_EQ_UINT(info.channels, 1);
    RB_EXPECT_EQ_UINT(info.bits, 16);
    RB_EXPECT(!info.is_float);
    RB_EXPECT_EQ_UINT(info.frames, 4);
    f32 out[4];
    RB_REQUIRE(rb_wav_decode(&info, RB_STRING("test"), out));
    RB_EXPECT_NEAR(out[0], 0.0, 0.0);
    RB_EXPECT_NEAR(out[1], 0.5, 0.0);
    RB_EXPECT_NEAR(out[2], -0.5, 0.0);
    RB_EXPECT_NEAR(out[3], 32767.0 / 32768.0, 0.0);
}

RB_TEST(wav, pcm8_is_unsigned_around_128) {
    const u8      data[4] = {128, 0, 255, 192};
    wav_test_file file;
    rb_wav_info   info;
    RB_REQUIRE(wav_test_parse(
        &file,
        &(rb_test_wav_desc){
            .format = 1, .channels = 1, .rate = 22050, .bits = 8, .data = data, .data_size = 4},
        &info));
    f32 out[4];
    RB_REQUIRE(rb_wav_decode(&info, RB_STRING("test"), out));
    RB_EXPECT_NEAR(out[0], 0.0, 0.0);
    RB_EXPECT_NEAR(out[1], -1.0, 0.0);
    RB_EXPECT_NEAR(out[2], 127.0 / 128.0, 0.0);
    RB_EXPECT_NEAR(out[3], 0.5, 0.0);
}

RB_TEST(wav, pcm24_is_sign_extended) {
    u8 data[12];
    rb_test_wav_put_u24(data, 0x400000);     /* 0.5 */
    rb_test_wav_put_u24(data + 3, 0xC00000); /* -0.5 */
    rb_test_wav_put_u24(data + 6, 0x800000); /* -1 */
    rb_test_wav_put_u24(data + 9, 0xFFFFFF); /* the smallest negative step */
    wav_test_file file;
    rb_wav_info   info;
    RB_REQUIRE(wav_test_parse(&file,
                              &(rb_test_wav_desc){.format = 1,
                                                  .channels = 2,
                                                  .rate = 48000,
                                                  .bits = 24,
                                                  .data = data,
                                                  .data_size = sizeof(data)},
                              &info));
    RB_EXPECT_EQ_UINT(info.frames, 2);
    f32 out[4];
    RB_REQUIRE(rb_wav_decode(&info, RB_STRING("test"), out));
    RB_EXPECT_NEAR(out[0], 0.5, 0.0);
    RB_EXPECT_NEAR(out[1], -0.5, 0.0);
    RB_EXPECT_NEAR(out[2], -1.0, 0.0);
    RB_EXPECT_NEAR(out[3], -1.0 / 8388608.0, 0.0);
}

RB_TEST(wav, pcm32_integers_are_scaled) {
    u8 data[8];
    rb_test_wav_put_u32(data, 0x40000000u);
    rb_test_wav_put_u32(data + 4, 0x80000000u);
    wav_test_file file;
    rb_wav_info   info;
    RB_REQUIRE(wav_test_parse(&file,
                              &(rb_test_wav_desc){.format = 1,
                                                  .channels = 1,
                                                  .rate = 48000,
                                                  .bits = 32,
                                                  .data = data,
                                                  .data_size = sizeof(data)},
                              &info));
    f32 out[2];
    RB_REQUIRE(rb_wav_decode(&info, RB_STRING("test"), out));
    RB_EXPECT_NEAR(out[0], 0.5, 0.0);
    RB_EXPECT_NEAR(out[1], -1.0, 0.0);
}

RB_TEST(wav, floats_are_kept_even_beyond_one) {
    u8 data[8];
    rb_test_wav_put_f32(data, 0.25f);
    rb_test_wav_put_f32(data + 4, -1.5f);
    wav_test_file file;
    rb_wav_info   info;
    RB_REQUIRE(wav_test_parse(&file,
                              &(rb_test_wav_desc){.format = 3,
                                                  .channels = 1,
                                                  .rate = 96000,
                                                  .bits = 32,
                                                  .data = data,
                                                  .data_size = sizeof(data)},
                              &info));
    RB_EXPECT(info.is_float);
    f32 out[2];
    RB_REQUIRE(rb_wav_decode(&info, RB_STRING("test"), out));
    RB_EXPECT_NEAR(out[0], 0.25, 0.0);
    RB_EXPECT_NEAR(out[1], -1.5, 0.0);
}

RB_TEST(wav, a_float_that_is_not_a_number_fails_the_decode) {
    u8 data[8];
    rb_test_wav_put_f32(data, 0.25f);
    rb_test_wav_put_u32(data + 4, 0x7FC00000u); /* a quiet NaN */
    wav_test_file file;
    rb_wav_info   info;
    RB_REQUIRE(wav_test_parse(&file,
                              &(rb_test_wav_desc){.format = 3,
                                                  .channels = 1,
                                                  .rate = 48000,
                                                  .bits = 32,
                                                  .data = data,
                                                  .data_size = sizeof(data)},
                              &info));
    f32 out[2];
    RB_EXPECT(!rb_wav_decode(&info, RB_STRING("test"), out));
}

RB_TEST(wav, the_extensible_header_names_its_format_in_a_guid) {
    u8 data[6];
    rb_test_wav_put_u24(data, 0x400000);
    rb_test_wav_put_u24(data + 3, 0xC00000);
    rb_test_wav_desc desc = {.format = 1,
                             .channels = 2,
                             .rate = 44100,
                             .bits = 24,
                             .data = data,
                             .data_size = sizeof(data),
                             .extensible = true};
    wav_test_file    file;
    rb_wav_info      info;
    RB_REQUIRE(wav_test_parse(&file, &desc, &info));
    RB_EXPECT_EQ_UINT(info.bits, 24);
    RB_EXPECT_EQ_UINT(info.frames, 1);
    RB_EXPECT(!info.is_float);

    desc.bad_guid = true;
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));
}

/* ============================================================================
 * Chunks
 * ========================================================================== */

RB_TEST(wav, unknown_chunks_are_skipped_odd_sizes_padded) {
    rb_test_wav_desc desc = wav_test_plain();
    desc.extra_chunks = true;
    wav_test_file file;
    rb_wav_info   info;
    RB_REQUIRE(wav_test_parse(&file, &desc, &info));
    RB_EXPECT_EQ_UINT(info.frames, 4);
    f32 out[4];
    RB_REQUIRE(rb_wav_decode(&info, RB_STRING("test"), out));
    RB_EXPECT_NEAR(out[1], 0.5, 0.0);
}

RB_TEST(wav, data_may_come_before_the_format) {
    rb_test_wav_desc desc = wav_test_plain();
    desc.data_first = true;
    wav_test_file file;
    rb_wav_info   info;
    RB_REQUIRE(wav_test_parse(&file, &desc, &info));
    RB_EXPECT_EQ_UINT(info.frames, 4);
}

RB_TEST(wav, a_wrong_riff_size_is_ignored) {
    rb_test_wav_desc desc = wav_test_plain();
    desc.riff_size_field = 0xFFFFFFFFu; /* what a writer that streams leaves */
    wav_test_file file;
    rb_wav_info   info;
    RB_REQUIRE(wav_test_parse(&file, &desc, &info));
    RB_EXPECT_EQ_UINT(info.frames, 4);
}

RB_TEST(wav, a_data_chunk_longer_than_the_file_is_cut_to_whole_frames) {
    const u8         data[7] = {0, 0, 0, 0x40, 0, 0xC0, 0x12}; /* three frames and half a fourth */
    rb_test_wav_desc desc = {.format = 1,
                             .channels = 1,
                             .rate = 44100,
                             .bits = 16,
                             .data = data,
                             .data_size = sizeof(data),
                             .data_size_field = 1000};
    wav_test_file    file = wav_test_build(&desc);
    rb_wav_info      info;
    /* Without the padding byte the builder adds: the file ends inside the samples. */
    RB_REQUIRE(rb_wav_parse(file.bytes, file.size - 1, RB_STRING("test"), &info));
    RB_EXPECT_EQ_UINT(info.frames, 3);
}

/* ============================================================================
 * Refused
 * ========================================================================== */

RB_TEST(wav, files_that_are_not_wav_are_refused) {
    rb_wav_info info = {.frames = 7};
    RB_EXPECT(!rb_wav_parse((const u8 *)"RIFF\0\0\0\0AVI ", 12, RB_STRING("test"), &info));
    RB_EXPECT_EQ_UINT(info.frames, 0);
    RB_EXPECT(!rb_wav_parse((const u8 *)"RIFF", 4, RB_STRING("test"), &info));
    RB_EXPECT(!rb_wav_parse(NULL, 0, RB_STRING("test"), &info));
}

RB_TEST(wav, formats_we_do_not_read_are_refused) {
    wav_test_file    file;
    rb_wav_info      info;
    rb_test_wav_desc desc = wav_test_plain();
    desc.format = 2; /* Microsoft ADPCM */
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));

    desc = wav_test_plain();
    desc.channels = 3;
    desc.data_size = 6;
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));

    desc = wav_test_plain();
    desc.format = 3;
    desc.bits = 64; /* 64-bit float */
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));

    desc = wav_test_plain();
    desc.bits = 12;
    desc.block = 2;
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));

    desc = wav_test_plain();
    desc.rate = 4000;
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));

    desc = wav_test_plain();
    desc.block = 4; /* stereo's size for a mono file */
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));
}

RB_TEST(wav, files_missing_a_chunk_or_samples_are_refused) {
    wav_test_file    file;
    rb_wav_info      info;
    rb_test_wav_desc desc = wav_test_plain();
    desc.no_format = true;
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));

    desc = wav_test_plain();
    desc.no_data = true;
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));

    desc = wav_test_plain();
    desc.data_size = 1; /* half a frame */
    RB_EXPECT(!wav_test_parse(&file, &desc, &info));
}

/* ============================================================================
 * Writing
 * ========================================================================== */

RB_TEST(wav, float_files_written_are_read_back_unchanged) {
    const f32 samples[6] = {0.0f, -1.0f, 0.25f, 1.5f, -0.125f, 1e-7f}; /* 3 stereo frames */
    u8        bytes[128];
    usize     size = rb_wav_float_size(3, 2);
    RB_REQUIRE(size <= sizeof(bytes));
    RB_EXPECT_EQ_UINT(size, 58 + sizeof(samples));
    rb_wav_write_float(samples, 3, 2, 48000, bytes);
    /* The RIFF size counts what follows its field; fmt of 18 bytes, as non-PCM formats carry. */
    RB_EXPECT_EQ_UINT(
        (u32)bytes[4] | (u32)bytes[5] << 8 | (u32)bytes[6] << 16 | (u32)bytes[7] << 24, size - 8);
    RB_EXPECT_EQ_UINT(bytes[16], 18);
    RB_EXPECT(memcmp(bytes + 38, "fact", 4) == 0);

    rb_wav_info info;
    RB_REQUIRE(rb_wav_parse(bytes, size, RB_STRING("test"), &info));
    RB_EXPECT(info.is_float);
    RB_EXPECT_EQ_UINT(info.bits, 32);
    RB_EXPECT_EQ_UINT(info.channels, 2);
    RB_EXPECT_EQ_UINT(info.sample_rate, 48000);
    RB_EXPECT_EQ_UINT(info.frames, 3);
    f32 out[6];
    RB_REQUIRE(rb_wav_decode(&info, RB_STRING("test"), out));
    RB_EXPECT(memcmp(out, samples, sizeof(samples)) == 0);
}
