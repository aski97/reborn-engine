/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * WAV decoding and writing (ADR 0036), apart from files and the mixer so tests
 * feed it bytes built in code:
 *
 *   rb_wav_info info;
 *   if (rb_wav_parse(bytes, size, "bounce.wav", &info)) {
 *       f32 *samples = ... info.frames * info.channels floats ...;
 *       rb_wav_decode(&info, "bounce.wav", samples);   // -1..1, interleaved, at its rate
 *   }
 */
#ifndef RB_AUDIO_WAV_H
#define RB_AUDIO_WAV_H

#include <reborn/core/defines.h>

/* The rates a file may have; others are refused. */
#define RB_WAV_RATE_MIN 8000u
#define RB_WAV_RATE_MAX 384000u

typedef struct rb_wav_info {
    u32       sample_rate;
    u32       channels; /* 1 or 2 */
    u32       bits;     /* 8, 16, 24 or 32 */
    bool      is_float; /* 32-bit float; else integers */
    u32       frames;
    const u8 *data; /* the first sample, inside the parsed bytes */
} rb_wav_info;

/*
 * Reads the chunks of a WAV file held in `bytes` into *out; `name` is for the
 * log. False (logged), *out zeroed, when it is not a WAV file, its format is
 * not one we read (O1) or it holds no samples. `out->data` points into
 * `bytes`, which must outlive it.
 */
bool rb_wav_parse(const u8 *bytes, usize size, const char *name, rb_wav_info *out);

/*
 * The samples as floats into `out` (frames * channels of them), integers
 * scaled to -1..1. False (logged) when a float sample is NaN or infinite.
 */
bool rb_wav_decode(const rb_wav_info *info, const char *name, f32 *out);

/* The bytes of a 32-bit float WAV holding `frames` frames of `channels` samples. */
usize rb_wav_float_size(u32 frames, u32 channels);

/*
 * `samples` (frames * channels, interleaved) as a 32-bit float WAV at `rate`
 * into `out`, rb_wav_float_size(frames, channels) bytes: the mixer's numbers
 * exactly, which rb_wav_decode reads back unchanged.
 */
void rb_wav_write_float(const f32 *samples, u32 frames, u32 channels, u32 rate, u8 *out);

#endif /* RB_AUDIO_WAV_H */
