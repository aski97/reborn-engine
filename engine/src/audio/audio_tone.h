/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The test tone (ADR 0036): a sine wave, what the audio thread plays until the
 * mixer exists. Pure: frames in, frames out, so tests check it sample by sample.
 */
#ifndef RB_AUDIO_AUDIO_TONE_H
#define RB_AUDIO_AUDIO_TONE_H

#include <reborn/core/defines.h>

#include "audio/audio_mixer.h"

/* A fifth of full scale: clearly heard, far from clipping. */
#define RB_AUDIO_TONE_AMPLITUDE 0.2f

typedef struct rb_audio_tone {
    /*
     * Where the wave is within its cycle, in [0, 1). Carried from one block to
     * the next: restarting each block at 0 would break the wave, a click every
     * 10 ms. f64: a f32 phase stepped 48 000 times a second drifts audibly.
     */
    f64 phase;
    f32 hz;   /* the last frequency heard: kept while fading out */
    f32 gain; /* 0..1, moved toward 1 or 0 by 1 / RB_AUDIO_FADE_FRAMES a frame */
} rb_audio_tone;

/*
 * Writes `count` interleaved frames of `channels` samples: the tone at `hz`
 * (0: off, fading out), the same value on every channel.
 */
void rb_audio_tone_fill(rb_audio_tone *tone, f32 hz, u32 sample_rate, u32 channels, f32 *samples,
                        u32 count);

#endif /* RB_AUDIO_AUDIO_TONE_H */
