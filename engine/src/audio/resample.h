/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sample rate conversion: a sound recorded at one rate made to play at another,
 * at the same pitch and length.
 *
 *   u64 frames = rb_resample_frames(44100, 44100, RB_AUDIO_SAMPLE_RATE);   // 48000
 *   rb_resample(&(rb_resample_desc){.in = samples, .frames = 44100, .channels = 1,
 *                                   .in_rate = 44100, .out_rate = 48000},
 *               out, heap);
 *
 * Done once, when a sound is loaded: a few milliseconds for each second of mono
 * sound from 44.1 kHz, in a release build.
 */
#ifndef RB_AUDIO_RESAMPLE_H
#define RB_AUDIO_RESAMPLE_H

#include <reborn/core/memory.h>

/* Zero crossings of the sinc kept on each side of a sample: more cut sharper, and cost more. */
#define RB_RESAMPLE_ZEROS 32u

typedef struct rb_resample_desc {
    const f32 *in; /* frames * channels samples, interleaved */
    u32        frames;
    u32        channels; /* 1 or 2 */
    u32        in_rate;
    u32        out_rate;
} rb_resample_desc;

/*
 * The frames `frames` at `in_rate` become at `out_rate`: rounded up, so the
 * last input frame is covered. A u64: 8 kHz to 48 kHz multiplies by 6.
 */
u64 rb_resample_frames(u32 frames, u32 in_rate, u32 out_rate);

/*
 * The samples converted into `out`, which holds rb_resample_frames() frames of
 * `channels`. Equal rates copy. The weights come from `scratch` and go back
 * before the return. False (logged) when that memory runs out.
 */
bool rb_resample(const rb_resample_desc *desc, f32 *out, rb_allocator scratch);

#endif /* RB_AUDIO_RESAMPLE_H */
