/*
 * The test tone (ADR 0036): a sine wave, what the audio thread plays until the
 * mixer exists. Pure: frames in, frames out, so tests check it sample by sample.
 */
#ifndef RB_AUDIO_TONE_H
#define RB_AUDIO_TONE_H

#include <reborn/defines.h>

/* A fifth of full scale: clearly heard, far from clipping. */
#define AUDIO_TONE_AMPLITUDE 0.2f
/* Frames to fade from silence to the full amplitude and back: 5 ms at 48 kHz. */
#define AUDIO_TONE_FADE_FRAMES 240u

typedef struct audio_tone {
    /*
     * Where the wave is within its cycle, in [0, 1). Carried from one block to
     * the next: restarting each block at 0 would break the wave, a click every
     * 10 ms. f64: a f32 phase stepped 48 000 times a second drifts audibly.
     */
    f64 phase;
    f32 hz;   /* the last frequency heard: kept while fading out */
    f32 gain; /* 0..1, moved toward 1 or 0 by 1 / AUDIO_TONE_FADE_FRAMES a frame */
} audio_tone;

/*
 * Writes `count` interleaved frames of `channels` samples: the tone at `hz`
 * (0: off, fading out), the same value on every channel.
 */
void audio_tone_fill(audio_tone *tone, f32 hz, u32 sample_rate, u32 channels, f32 *samples,
                     u32 count);

#endif /* RB_AUDIO_TONE_H */
