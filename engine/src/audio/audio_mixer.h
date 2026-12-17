/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The mixer (ADR 0036): the voices, owned by the audio thread, summed into a
 * block. Pure: requests and frames in, frames out, so tests check it sample by
 * sample without a thread or a device.
 */
#ifndef RB_AUDIO_AUDIO_MIXER_H
#define RB_AUDIO_AUDIO_MIXER_H

#include <reborn/audio/audio.h>
#include <reborn/core/defines.h>

/*
 * Frames over which what starts or stops fades, the voices, the master and the
 * test tone: 5 ms, as a jump in the wave is heard as a click.
 */
#define RB_AUDIO_FADE_FRAMES (RB_AUDIO_SAMPLE_RATE / 200u)

typedef struct rb_audio_voice {
    u32        id;    /* the main thread's number; 0: the slot is free */
    u32        sound; /* the sound's handle id: a release finds its voices by it */
    const f32 *samples;
    u32        frames;
    u32        channels;
    u32        position; /* the next frame */
    f32        gain;     /* linear, from the play's volume */
    f32        fade;     /* 1 while playing; toward 0 once stopped, then free */
    bool       stopping;
    bool       loop;
    u64        age; /* when it started, in plays: the smallest is the oldest */
} rb_audio_voice;

typedef struct rb_audio_mixer {
    rb_audio_voice voices[RB_AUDIO_MAX_VOICES];
    u64            plays;
    f32            master; /* linear, where the glide has reached */
    /* Since the start; the audio thread publishes them after each block. */
    u32 taken;
    u32 dropped;
    u64 clipped;
} rb_audio_mixer;

/* What a play asks for; the samples belong to the main thread's sound, alive until released. */
typedef struct rb_audio_mixer_play_desc {
    u32        voice; /* never 0 */
    u32        sound;
    const f32 *samples;
    u32        frames;   /* above 0 */
    u32        channels; /* 1 or 2 */
    f32        gain;
    bool       loop;
} rb_audio_mixer_play_desc;

/* Silent, the master at 1 (0 dB). */
void rb_audio_mixer_init(rb_audio_mixer *mixer);

/* Takes a free slot, else one fading out, else the oldest that does not loop, else drops it. */
void rb_audio_mixer_play(rb_audio_mixer *mixer, const rb_audio_mixer_play_desc *desc);

/* Fades the voice out. An id no voice has (ended) does nothing. */
void rb_audio_mixer_stop(rb_audio_mixer *mixer, u32 voice);

/* Fades out the voices of a sound; they read its samples while rb_audio_mixer_is_sound_used. */
void rb_audio_mixer_release(rb_audio_mixer *mixer, u32 sound);

/* Whether a voice still reads the sound's samples, fading ones included. */
bool rb_audio_mixer_is_sound_used(const rb_audio_mixer *mixer, u32 sound);

u32 rb_audio_mixer_get_voice_count(const rb_audio_mixer *mixer);

/*
 * Adds the voices to the `count` stereo frames already in `out` (the tone, or
 * silence), multiplies by the master as it glides toward `master_gain`, and
 * clamps to -1..1. Returns the block's peak, after the clamp.
 */
f32 rb_audio_mixer_mix(rb_audio_mixer *mixer, f32 master_gain, f32 *out, u32 count);

#endif /* RB_AUDIO_AUDIO_MIXER_H */
