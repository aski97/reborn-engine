/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * QOA files: samples worked out by hand from the format's rules, what is written
 * read back, and every way a file can be wrong refused before anything plays it.
 */
#include "rb_test.h"

#include <reborn/core/assert.h>

#include <math.h>
#include <string.h>

#include "audio/qoa.h"

/* Two whole blocks and a last slice of 7 frames. */
#define QOA_TEST_FRAMES (2u * RB_QOA_BLOCK_FRAMES + 47u)

static i16 g_qoa_samples[QOA_TEST_FRAMES * 2];
static u8  g_qoa_bytes[64u * 1024u];

/* A mono file of one slice, at 48 kHz, the predictor as every file begins. */
static usize qoa_test_one_slice(u32 frames, u64 slice) {
    static const u8 head[] = {'q',  'o',  'a',  'f',  0,    0, 0,    0,  /* the frames */
                              1,    0x00, 0xBB, 0x80, 0,    0, 0,    32, /* mono, 48000, a block */
                              0,    0,    0,    0,    0,    0, 0,    0,  /* the history */
                              0x00, 0x00, 0x00, 0x00, 0xE0, 0, 0x40, 0}; /* 0, 0, -8192, 16384 */
    memcpy(g_qoa_bytes, head, sizeof(head));
    g_qoa_bytes[7] = (u8)frames;
    g_qoa_bytes[13] = (u8)frames;
    for (u32 i = 0; i < 8; ++i) {
        g_qoa_bytes[sizeof(head) + i] = (u8)(slice >> (56 - 8 * i));
    }
    return sizeof(head) + 8;
}

/* The scale, then the codes of the first four samples. */
static u64 qoa_test_slice(u64 scale, u64 a, u64 b, u64 c, u64 d) {
    return scale << 60 | a << 57 | b << 54 | c << 51 | d << 48;
}

RB_TEST(qoa, samples_are_the_guess_plus_the_error) {
    /* Errors 1, 3, -1. Guesses: 0; 2 * 1; 2 * 5 - 1. */
    usize       size = qoa_test_one_slice(3, qoa_test_slice(0, 0, 2, 1, 0));
    rb_qoa_info info;
    RB_REQUIRE(rb_qoa_parse(g_qoa_bytes, size, RB_STRING("test"), &info));
    RB_EXPECT_EQ_UINT(info.sample_rate, 48000);
    RB_EXPECT_EQ_UINT(info.channels, 1);
    RB_EXPECT_EQ_UINT(info.frames, 3);
    rb_qoa_decoder decoder;
    rb_qoa_decoder_init(&decoder, &info);
    RB_REQUIRE_EQ_UINT(rb_qoa_decoder_read(&decoder), 3);
    RB_EXPECT(decoder.samples[0] == 1.0f / 32768.0f);
    RB_EXPECT(decoder.samples[1] == 5.0f / 32768.0f);
    RB_EXPECT(decoder.samples[2] == 8.0f / 32768.0f);
    RB_EXPECT_EQ_UINT(rb_qoa_decoder_read(&decoder), 0);
}

RB_TEST(qoa, the_weights_learn_and_a_sample_stays_in_16_bits) {
    /*
     * Errors 14336, -14336, 14336, 14336: each moves the four weights by 896, all
     * up as no sample is negative, then all down, up. The guesses: 0;
     * (17280 * 14336) >> 13 = 30240; 17472; 54498, over what 16 bits hold.
     */
    usize       size = qoa_test_one_slice(4, qoa_test_slice(15, 6, 7, 6, 6));
    rb_qoa_info info;
    RB_REQUIRE(rb_qoa_parse(g_qoa_bytes, size, RB_STRING("test"), &info));
    rb_qoa_decoder decoder;
    rb_qoa_decoder_init(&decoder, &info);
    RB_REQUIRE_EQ_UINT(rb_qoa_decoder_read(&decoder), 4);
    RB_EXPECT(decoder.samples[0] == 14336.0f / 32768.0f);
    RB_EXPECT(decoder.samples[1] == 15904.0f / 32768.0f);
    RB_EXPECT(decoder.samples[2] == 31808.0f / 32768.0f);
    RB_EXPECT(decoder.samples[3] == 32767.0f / 32768.0f);
}

/* Two notes, another on each side: left 440 Hz, right 660 Hz. */
static usize qoa_test_write(u32 frames, u32 channels) {
    for (u32 i = 0; i < frames; ++i) {
        f32 t = (f32)i / 48000.0f;
        for (u32 c = 0; c < channels; ++c) {
            f32 hz = c == 0 ? 440.0f : 660.0f;
            g_qoa_samples[i * channels + c] = (i16)(12000.0f * sinf(6.2831853f * hz * t) +
                                                    3000.0f * sinf(6.2831853f * 97.0f * t));
        }
    }
    usize size = rb_qoa_size(frames, channels);
    RB_ASSERT(size <= sizeof(g_qoa_bytes));
    rb_qoa_write(g_qoa_samples, frames, channels, 48000, g_qoa_bytes);
    return size;
}

RB_TEST(qoa, what_is_written_is_read_back_close_to_what_it_was) {
    for (u32 channels = 1; channels <= 2; ++channels) {
        usize       size = qoa_test_write(QOA_TEST_FRAMES, channels);
        rb_qoa_info info;
        RB_REQUIRE(rb_qoa_parse(g_qoa_bytes, size, RB_STRING("test"), &info));
        RB_EXPECT_EQ_UINT(info.frames, QOA_TEST_FRAMES);
        RB_EXPECT_EQ_UINT(info.channels, channels);
        rb_qoa_decoder decoder;
        rb_qoa_decoder_init(&decoder, &info);
        u32 at = 0;
        f64 sound = 0.0;
        f64 lost = 0.0;
        for (u32 frames; (frames = rb_qoa_decoder_read(&decoder)) > 0; at += frames) {
            RB_REQUIRE(at + frames <= QOA_TEST_FRAMES);
            for (u32 i = 0; i < frames * channels; ++i) {
                f64 original = (f64)g_qoa_samples[at * channels + i] / 32768.0;
                f64 off = original - (f64)decoder.samples[i];
                sound += original * original;
                lost += off * off;
            }
        }
        RB_EXPECT_EQ_UINT(at, QOA_TEST_FRAMES);
        RB_EXPECT(10.0 * log10(sound / lost) > 40.0);
    }
}

RB_TEST(qoa, a_file_is_a_fifth_of_its_samples) {
    /* An hour of stereo: 691 MB in 16 bits. */
    f64 raw = 48000.0 * 3600.0 * 2.0 * 2.0;
    RB_EXPECT_NEAR(raw / (f64)rb_qoa_size(48000u * 3600u, 2), 5.0, 0.05);
    /* The header, a block's own, a predictor, a slice of a frame. */
    RB_EXPECT_EQ_UINT(rb_qoa_size(1, 1), 8 + 8 + 16 + 8);
    RB_EXPECT_EQ_UINT(rb_qoa_size(RB_QOA_BLOCK_FRAMES, 2), 8 + 8 + 2 * (16 + 256 * 8));
}

RB_TEST(qoa, a_file_cut_anywhere_is_refused) {
    /* A block and a bit: cuts in every header and in the slices. */
    usize       size = qoa_test_write(RB_QOA_BLOCK_FRAMES + 30u, 1);
    rb_qoa_info info;
    RB_REQUIRE(rb_qoa_parse(g_qoa_bytes, size, RB_STRING("whole"), &info));
    static const usize cuts[] = {0, 3, 4, 8, 15, 16, 31, 40, 2071, 2072, 2080, 2100};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cuts); ++i) {
        RB_EXPECT(!rb_qoa_parse(g_qoa_bytes, cuts[i], RB_STRING("cut"), &info));
        RB_EXPECT(info.blocks == NULL);
    }
    RB_EXPECT(!rb_qoa_parse(g_qoa_bytes, size - 1, RB_STRING("cut"), &info));
    /* More after the end is not looked at. */
    RB_EXPECT(rb_qoa_parse(g_qoa_bytes, size + 5, RB_STRING("longer"), &info));
}

/* The file with one byte changed is refused; then it is put back. */
static bool qoa_test_is_refused_with(usize size, usize at, u8 value) {
    u8 was = g_qoa_bytes[at];
    g_qoa_bytes[at] = value;
    rb_qoa_info info;
    bool        parsed = rb_qoa_parse(g_qoa_bytes, size, RB_STRING("changed"), &info);
    g_qoa_bytes[at] = was;
    return !parsed;
}

RB_TEST(qoa, headers_that_do_not_agree_are_refused) {
    usize size = qoa_test_write(RB_QOA_BLOCK_FRAMES + 30u, 1);
    usize second = 8 + 8 + 16 + 256 * 8;
    RB_EXPECT(qoa_test_is_refused_with(size, 0, 'Q'));
    RB_EXPECT(qoa_test_is_refused_with(size, 7, 0xFF));          /* more frames than there are */
    RB_EXPECT(qoa_test_is_refused_with(size, 8, 0));             /* no channels */
    RB_EXPECT(qoa_test_is_refused_with(size, 8, 3));             /* three */
    RB_EXPECT(qoa_test_is_refused_with(size, 8, 2));             /* two, in a block for one */
    RB_EXPECT(qoa_test_is_refused_with(size, 13, 1));            /* a block too long */
    RB_EXPECT(qoa_test_is_refused_with(size, 15, 0));            /* its size */
    RB_EXPECT(qoa_test_is_refused_with(size, second, 2));        /* the channels change */
    RB_EXPECT(qoa_test_is_refused_with(size, second + 3, 0x81)); /* so does the rate */
    RB_EXPECT(qoa_test_is_refused_with(size, second + 5, 31));
    /* A stream, which does not say how long it is. */
    memset(g_qoa_bytes + 4, 0, 4);
    rb_qoa_info info;
    RB_EXPECT(!rb_qoa_parse(g_qoa_bytes, size, RB_STRING("stream"), &info));
}
