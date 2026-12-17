/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sample rate conversion (ADR 0036, P3): the length, a constant kept exact, a
 * sine at the same pitch, and what going down in rate must remove. Checked
 * away from the ends, where the kernel reaches past the sound into silence.
 */
#include "rb_test.h"

#include <reborn/core/math.h>

#include <math.h>
#include <string.h>

#include "audio/resample.h"
#include "failing_allocator.h"

/* Output frames this far from either end are free of the silence beyond. */
#define RESAMPLE_TEST_EDGE 160u

static f32 *resample_test_alloc(u64 count) {
    return RB_ALLOC_ARRAY(rb_heap_allocator(), f32, (usize)count, RB_MEMORY_TAG_GENERAL);
}

static void resample_test_free(f32 *samples, u64 count) {
    RB_FREE_ARRAY(rb_heap_allocator(), samples, f32, (usize)count, RB_MEMORY_TAG_GENERAL);
}

/* A mono sine of `hz` at `rate`, `frames` long, at amplitude `amp`. */
static f32 *resample_test_sine(f32 hz, u32 rate, u32 frames, f32 amp) {
    f32 *samples = resample_test_alloc(frames);
    for (u32 i = 0; i < frames; ++i) {
        samples[i] = amp * (f32)sin(2.0 * (f64)RB_PI * (f64)hz * (f64)i / (f64)rate);
    }
    return samples;
}

/* The largest |sample| between the edges. */
static f32 resample_test_peak(const f32 *samples, u64 frames) {
    f32 peak = 0.0f;
    for (u64 i = RESAMPLE_TEST_EDGE; i + RESAMPLE_TEST_EDGE < frames; ++i) {
        peak = fmaxf(peak, fabsf(samples[i]));
    }
    return peak;
}

RB_TEST(resample, the_length_is_kept) {
    RB_EXPECT_EQ_UINT(rb_resample_frames(44100, 44100, 48000), 48000);
    RB_EXPECT_EQ_UINT(rb_resample_frames(96000, 96000, 48000), 48000);
    RB_EXPECT_EQ_UINT(rb_resample_frames(8000, 8000, 48000), 48000);
    RB_EXPECT_EQ_UINT(rb_resample_frames(1, 44100, 48000),
                      2); /* rounded up: the frame is covered */
    RB_EXPECT_EQ_UINT(rb_resample_frames(4096, 48000, 48000), 4096);
    RB_EXPECT_EQ_UINT(rb_resample_frames(UINT32_MAX, 8000, 48000), (u64)UINT32_MAX * 6);
}

RB_TEST(resample, equal_rates_copy) {
    const f32 in[6] = {0.1f, -0.2f, 0.3f, -0.4f, 0.5f, -0.6f};
    f32       out[6] = {0};
    RB_REQUIRE(rb_resample(
        &(rb_resample_desc){
            .in = in, .frames = 3, .channels = 2, .in_rate = 48000, .out_rate = 48000},
        out, rb_heap_allocator()));
    RB_EXPECT(memcmp(in, out, sizeof(in)) == 0);
}

RB_TEST(resample, a_constant_stays_exact_on_both_channels) {
    const u32 frames = 2000;
    f32      *in = resample_test_alloc(2 * frames);
    for (u32 i = 0; i < frames; ++i) {
        in[2 * i] = 0.5f;
        in[2 * i + 1] = -0.25f;
    }
    u64  out_frames = rb_resample_frames(frames, 44100, 48000);
    f32 *out = resample_test_alloc(2 * out_frames);
    RB_REQUIRE(rb_resample(
        &(rb_resample_desc){
            .in = in, .frames = frames, .channels = 2, .in_rate = 44100, .out_rate = 48000},
        out, rb_heap_allocator()));
    f32 worst = 0.0f;
    for (u64 i = RESAMPLE_TEST_EDGE; i + RESAMPLE_TEST_EDGE < out_frames; ++i) {
        worst = fmaxf(worst, fabsf(out[2 * i] - 0.5f));
        worst = fmaxf(worst, fabsf(out[2 * i + 1] + 0.25f));
    }
    RB_EXPECT_NEAR(worst, 0.0, 1e-6);
    resample_test_free(in, 2 * frames);
    resample_test_free(out, 2 * out_frames);
}

/* A sine converted matches the same sine computed at the new rate: same pitch, same phase. */
static void resample_test_sine_matches(f32 hz, u32 in_rate, u32 out_rate, f32 tolerance) {
    const u32 frames = in_rate / 10;
    f32      *in = resample_test_sine(hz, in_rate, frames, 0.8f);
    u64       out_frames = rb_resample_frames(frames, in_rate, out_rate);
    f32      *out = resample_test_alloc(out_frames);
    f32      *expected = resample_test_sine(hz, out_rate, (u32)out_frames, 0.8f);
    RB_REQUIRE(rb_resample(
        &(rb_resample_desc){
            .in = in, .frames = frames, .channels = 1, .in_rate = in_rate, .out_rate = out_rate},
        out, rb_heap_allocator()));
    f32 worst = 0.0f;
    for (u64 i = RESAMPLE_TEST_EDGE; i + RESAMPLE_TEST_EDGE < out_frames; ++i) {
        worst = fmaxf(worst, fabsf(out[i] - expected[i]));
    }
    RB_EXPECT_NEAR(worst, 0.0, tolerance);
    resample_test_free(in, frames);
    resample_test_free(out, out_frames);
    resample_test_free(expected, out_frames);
}

RB_TEST(resample, a_sine_keeps_its_pitch_going_up) {
    resample_test_sine_matches(1000.0f, 44100, 48000, 1e-4f);
    resample_test_sine_matches(2000.0f, 11025, 48000, 1e-4f);
    resample_test_sine_matches(3000.0f, 22050, 48000, 1e-4f);
    resample_test_sine_matches(440.0f, 8000, 48000, 1e-4f);
}

RB_TEST(resample, a_sine_keeps_its_pitch_going_down) {
    resample_test_sine_matches(1000.0f, 96000, 48000, 1e-4f);
    resample_test_sine_matches(5000.0f, 192000, 48000, 1e-4f);
}

/* 47 999 Hz falls on 48 000 places between input frames: weights computed frame by frame. */
RB_TEST(resample, a_rate_with_many_places_computes_weights_per_frame) {
    resample_test_sine_matches(1000.0f, 47999, 48000, 1e-4f);
    resample_test_sine_matches(1000.0f, 48001, 48000, 1e-4f);
}

/*
 * 30 kHz at 96 kHz cannot exist at 48 kHz (its limit is 24): it must vanish.
 * Picking samples, or straight lines, would fold it back as an 18 kHz tone at
 * almost full amplitude.
 */
RB_TEST(resample, going_down_removes_what_the_new_rate_cannot_hold) {
    const u32 frames = 9600;
    f32      *in = resample_test_sine(30000.0f, 96000, frames, 0.8f);
    u64       out_frames = rb_resample_frames(frames, 96000, 48000);
    f32      *out = resample_test_alloc(out_frames);
    RB_REQUIRE(rb_resample(
        &(rb_resample_desc){
            .in = in, .frames = frames, .channels = 1, .in_rate = 96000, .out_rate = 48000},
        out, rb_heap_allocator()));
    RB_EXPECT(resample_test_peak(out, out_frames) < 0.8f * 1e-3f); /* below -60 dB */
    resample_test_free(in, frames);
    resample_test_free(out, out_frames);
}

RB_TEST(resample, no_memory_for_the_weights_fails) {
    const f32            in[4] = {0.0f, 0.1f, 0.2f, 0.3f};
    f32                  out[8];
    rb_failing_allocator failing;
    rb_failing_allocator_init(&failing, rb_heap_allocator(), 1);
    RB_EXPECT(!rb_resample(
        &(rb_resample_desc){
            .in = in, .frames = 4, .channels = 1, .in_rate = 24000, .out_rate = 48000},
        out, rb_failing_allocator_get(&failing)));
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
}
