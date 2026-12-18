/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The test tone: the phase and the gain moved frame by frame.
 */
#include "audio/audio_tone.h"

#include <reborn/core/assert.h>
#include <reborn/core/math.h>

#include <math.h>

/* In double: RB_PI is a float, and the phase is kept in double (see rb_audio_tone). */
#define AUDIO_TONE_TWO_PI 6.283185307179586

void rb_audio_tone_fill(rb_audio_tone *tone, f32 hz, u32 sample_rate, u32 channels, f32 *samples,
                        u32 count) {
    RB_ASSERT(tone != NULL && sample_rate > 0 && (samples != NULL || count == 0));
    /* A new frequency takes over at once (the phase carries on, no break); off keeps the last. */
    if (hz > 0.0f) {
        tone->hz = hz;
    }
    f32 target = hz > 0.0f ? 1.0f : 0.0f;
    f32 fade = 1.0f / (f32)RB_AUDIO_FADE_FRAMES;
    f64 step = (f64)tone->hz / (f64)sample_rate;
    for (u32 i = 0; i < count; ++i) {
        if (tone->gain < target) {
            tone->gain = rb_clamp(tone->gain + fade, 0.0f, 1.0f);
        } else if (tone->gain > target) {
            tone->gain = rb_clamp(tone->gain - fade, 0.0f, 1.0f);
        }
        f32 value = 0.0f;
        if (tone->gain > 0.0f) {
            value =
                RB_AUDIO_TONE_AMPLITUDE * tone->gain * (f32)sin(AUDIO_TONE_TWO_PI * tone->phase);
            tone->phase += step;
            tone->phase -= floor(tone->phase);
        }
        for (u32 c = 0; c < channels; ++c) {
            samples[i * channels + c] = value;
        }
    }
}
