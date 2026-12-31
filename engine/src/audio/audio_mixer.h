/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The mixer: the voices, owned by the audio thread, summed into a block. Pure:
 * requests and frames in, frames out, so tests check it sample by sample
 * without a thread or a device.
 */
#ifndef RB_AUDIO_AUDIO_MIXER_H
#define RB_AUDIO_AUDIO_MIXER_H

#include <reborn/audio/audio.h>
#include <reborn/core/defines.h>

#include "audio/qoa.h"

/*
 * The shortest fade: 5 ms, as a jump in the wave is heard as a click. The pace
 * of the master and of the test tone, from 1 to 0, too.
 */
#define RB_AUDIO_FADE_FRAMES (RB_AUDIO_SAMPLE_RATE / 200u)

/*
 * A gain on its way to another, in a straight line. Kept as the distance left,
 * not as a value a step is added to: over minutes the roundings would add up,
 * and here the last frame is the target exactly.
 */
typedef struct rb_audio_ramp {
    f32 target;
    f32 per_frame; /* how far from the target, for each frame left */
    u32 left;      /* frames; 0: there */
} rb_audio_ramp;

/* The gain `frame` frames from now. */
static inline f32 rb_audio_ramp_at(const rb_audio_ramp *ramp, u32 frame) {
    return frame < ramp->left ? ramp->target + ramp->per_frame * (f32)(ramp->left - frame)
                              : ramp->target;
}

/* What a voice plays: samples ready to be mixed, or a QOA file decoded on the way. */
typedef struct rb_audio_clip {
    const f32 *samples;    /* frames * channels; NULL: `qoa_blocks` */
    const u8  *qoa_blocks; /* of a file checked by rb_qoa_parse */
    u32        frames;     /* above 0 */
    u32        channels;   /* 1 or 2 */
} rb_audio_clip;

typedef struct rb_audio_voice {
    u32           id;    /* the main thread's number; 0: the slot is free */
    u32           sound; /* the sound's handle id: a release finds its voices by it */
    rb_audio_clip clip;
    u32           position; /* the next frame */
    /* Of a QOA clip: the last slice decoded, and how much of it was mixed. */
    rb_qoa_decoder decoder;
    u32            slice_frames;
    u32            slice_at;
    u32            group;
    rb_audio_ramp  gain;     /* linear */
    bool           stopping; /* the gain goes to 0, then the slot is free */
    bool           loop;
    u64            age; /* when it started, in plays: the smallest is the oldest */
} rb_audio_voice;

typedef struct rb_audio_mixer {
    rb_audio_voice voices[RB_AUDIO_MAX_VOICES];
    rb_audio_ramp  groups[RB_AUDIO_MAX_GROUPS]; /* linear */
    u64            plays;
    f32            master; /* linear, where the glide has reached */
    /* Since the start; the audio thread publishes them after each block. */
    u32 taken;
    u32 dropped;
    u64 clipped;
} rb_audio_mixer;

/* What a play asks for. The clip's memory stays the sound's: freed once its release is answered. */
typedef struct rb_audio_mixer_play_desc {
    u32           voice; /* never 0 */
    u32           sound;
    rb_audio_clip clip;
    u32           group; /* below RB_AUDIO_MAX_GROUPS */
    f32           gain;
    bool          loop;
} rb_audio_mixer_play_desc;

/* Silent, the groups and the master at 1 (0 dB). */
void rb_audio_mixer_init(rb_audio_mixer *mixer);

/*
 * Takes a free slot, else that of the stopped voice nearest to its end, else of
 * the oldest that does not loop, else drops it.
 */
void rb_audio_mixer_play(rb_audio_mixer *mixer, const rb_audio_mixer_play_desc *desc);

/*
 * Changes over `frames` frames, RB_AUDIO_FADE_FRAMES at least, from where the
 * gain is. An id no voice has (ended) does nothing. A group with no voice playing
 * changes at once when no more frames than those are asked for.
 */
void rb_audio_mixer_stop(rb_audio_mixer *mixer, u32 voice, u32 frames);
void rb_audio_mixer_set_voice_gain(rb_audio_mixer *mixer, u32 voice, f32 gain, u32 frames);
void rb_audio_mixer_set_group_gain(rb_audio_mixer *mixer, u32 group, f32 gain, u32 frames);

/* Fades out the voices of a sound, at once; they read its samples while
 * rb_audio_mixer_is_sound_used. */
void rb_audio_mixer_release(rb_audio_mixer *mixer, u32 sound);

/* Whether a voice still reads the sound's memory, fading ones included. */
bool rb_audio_mixer_is_sound_used(const rb_audio_mixer *mixer, u32 sound);

u32 rb_audio_mixer_get_voice_count(const rb_audio_mixer *mixer);

/*
 * Adds the voices to the `count` stereo frames already in `out` (the tone, or
 * silence), multiplies by the master as it glides toward `master_gain`, and
 * clamps to -1..1. Returns the block's peak, after the clamp.
 */
f32 rb_audio_mixer_mix(rb_audio_mixer *mixer, f32 master_gain, f32 *out, u32 count);

#endif /* RB_AUDIO_AUDIO_MIXER_H */
