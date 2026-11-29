/*
 * The test tone (ADR 0036): a sine faded in and out, continuous across blocks.
 */
#include "rb_test.h"

#include <math.h>
#include <string.h>

#include "audio/audio_tone.h"

#define TONE_RATE 48000u

/* Highest |sample| in frames [from, to) of a mono block. */
static f32 tone_peak(const f32 *samples, u32 from, u32 to) {
    f32 peak = 0.0f;
    for (u32 i = from; i < to; ++i) {
        peak = fmaxf(peak, fabsf(samples[i]));
    }
    return peak;
}

RB_TEST(audio_tone, off_from_the_start_is_silence) {
    audio_tone tone = {0};
    f32        samples[256];
    memset(samples, 0xff, sizeof(samples));
    audio_tone_fill(&tone, 0.0f, TONE_RATE, 1, samples, 256);
    RB_EXPECT_EQ_INT(tone_peak(samples, 0, 256) == 0.0f, 1);
}

RB_TEST(audio_tone, fades_in_over_the_fade_then_plays_at_full_amplitude) {
    audio_tone tone = {0};
    f32        samples[AUDIO_TONE_FADE_FRAMES + 480];
    audio_tone_fill(&tone, 1000.0f, TONE_RATE, 1, samples, RB_ARRAY_COUNT(samples));
    /* The first 48 frames (one cycle) are under a fifth of the way up. */
    RB_EXPECT(tone_peak(samples, 0, 48) <= AUDIO_TONE_AMPLITUDE * 48.0f / AUDIO_TONE_FADE_FRAMES);
    RB_EXPECT_NEAR((f64)tone_peak(samples, AUDIO_TONE_FADE_FRAMES, RB_ARRAY_COUNT(samples)),
                   (f64)AUDIO_TONE_AMPLITUDE, 1e-3);
    RB_EXPECT_NEAR((f64)tone.gain, 1.0, 1e-6);
}

RB_TEST(audio_tone, has_the_frequency_asked_for) {
    audio_tone tone = {.gain = 1.0f};
    static f32 samples[TONE_RATE / 10];
    audio_tone_fill(&tone, 1000.0f, TONE_RATE, 1, samples, RB_ARRAY_COUNT(samples));
    /* A tenth of a second of 1000 Hz: 100 upward zero crossings. */
    u32 crossings = 0;
    for (u32 i = 1; i < RB_ARRAY_COUNT(samples); ++i) {
        crossings += samples[i - 1] < 0.0f && samples[i] >= 0.0f;
    }
    RB_EXPECT(crossings >= 99 && crossings <= 100);
}

RB_TEST(audio_tone, puts_the_same_value_on_every_channel) {
    audio_tone tone = {.gain = 1.0f};
    f32        samples[64 * 2];
    audio_tone_fill(&tone, 440.0f, TONE_RATE, 2, samples, 64);
    for (u32 i = 0; i < 64; ++i) {
        RB_EXPECT_EQ_INT(samples[2 * i] == samples[2 * i + 1], 1);
    }
}

RB_TEST(audio_tone, blocks_continue_the_wave_without_a_break) {
    audio_tone whole = {0};
    audio_tone split = {0};
    f32        a[600];
    f32        b[600];
    audio_tone_fill(&whole, 440.0f, TONE_RATE, 1, a, 600);
    audio_tone_fill(&split, 440.0f, TONE_RATE, 1, b, 250);
    audio_tone_fill(&split, 440.0f, TONE_RATE, 1, b + 250, 350);
    for (u32 i = 0; i < 600; ++i) {
        RB_EXPECT_NEAR((f64)a[i], (f64)b[i], 1e-6);
    }
}

RB_TEST(audio_tone, off_fades_out_to_silence_and_stays_there) {
    audio_tone tone = {0};
    f32        samples[AUDIO_TONE_FADE_FRAMES + 100];
    /* Faded all the way in first: the block is longer than the fade. */
    audio_tone_fill(&tone, 440.0f, TONE_RATE, 1, samples, RB_ARRAY_COUNT(samples));
    audio_tone_fill(&tone, 0.0f, TONE_RATE, 1, samples, RB_ARRAY_COUNT(samples));
    /* Still sounding while it fades, a smooth way down instead of a click. */
    RB_EXPECT(tone_peak(samples, 0, 48) > 0.0f);
    RB_EXPECT_EQ_INT(tone_peak(samples, AUDIO_TONE_FADE_FRAMES, RB_ARRAY_COUNT(samples)) == 0.0f,
                     1);
    RB_EXPECT_EQ_INT(tone.gain == 0.0f, 1);
}
