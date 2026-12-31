/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The mixer: a sum, sample by sample, each voice times its gain and its
 * group's, the sum times the master, then the clamp.
 */
#include "audio/audio_mixer.h"

#include <reborn/core/assert.h>

#include <math.h>

/* The block is interleaved stereo: left, right, left... */
_Static_assert(RB_AUDIO_CHANNELS == 2, "the mixer writes stereo frames");

/* What a gain changes by in a frame: the master, up to about 4 (+12 dB), glides in 20 ms. */
#define AUDIO_MIXER_FADE_STEP (1.0f / (f32)RB_AUDIO_FADE_FRAMES)

void rb_audio_mixer_init(rb_audio_mixer *mixer) {
    RB_ASSERT(mixer != NULL);
    *mixer = (rb_audio_mixer){.master = 1.0f};
    for (u32 i = 0; i < RB_AUDIO_MAX_GROUPS; ++i) {
        mixer->groups[i].target = 1.0f;
    }
}

/* From where the gain is now, wherever it was going. */
static void mixer_ramp_to(rb_audio_ramp *ramp, f32 target, u32 frames) {
    frames = frames > RB_AUDIO_FADE_FRAMES ? frames : RB_AUDIO_FADE_FRAMES;
    f32 now = rb_audio_ramp_at(ramp, 0);
    *ramp = (rb_audio_ramp){
        .target = target, .per_frame = (now - target) / (f32)frames, .left = frames};
}

static void mixer_ramp_advance(rb_audio_ramp *ramp, u32 frames) {
    ramp->left -= frames < ramp->left ? frames : ramp->left;
}

/* ============================================================================
 * Requests
 * ========================================================================== */

/*
 * The slot a new voice goes to, or NULL: free, else of the stopped voice nearest
 * to its end, else of the oldest that does not loop.
 */
static rb_audio_voice *mixer_find_slot(rb_audio_mixer *mixer, bool *taken) {
    rb_audio_voice *stopping = NULL;
    rb_audio_voice *oldest = NULL;
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        rb_audio_voice *voice = &mixer->voices[i];
        if (voice->id == 0) {
            *taken = false;
            return voice;
        }
        if (voice->stopping) {
            if (stopping == NULL || voice->gain.left < stopping->gain.left) {
                stopping = voice;
            }
        } else if (!voice->loop && (oldest == NULL || voice->age < oldest->age)) {
            oldest = voice;
        }
    }
    *taken = true;
    return stopping != NULL ? stopping : oldest;
}

/* To the first frame: at the start, and each time a loop begins again. */
static void mixer_rewind(rb_audio_voice *voice) {
    voice->position = 0;
    if (voice->clip.samples == NULL) {
        rb_qoa_decoder_init(&voice->decoder, &(rb_qoa_info){.channels = voice->clip.channels,
                                                            .frames = voice->clip.frames,
                                                            .blocks = voice->clip.qoa_blocks});
        voice->slice_frames = 0;
        voice->slice_at = 0;
    }
}

void rb_audio_mixer_play(rb_audio_mixer *mixer, const rb_audio_mixer_play_desc *desc) {
    RB_ASSERT(mixer != NULL && desc != NULL);
    RB_ASSERT(desc->voice != 0 && desc->clip.frames > 0);
    RB_ASSERT(desc->clip.samples != NULL || desc->clip.qoa_blocks != NULL);
    RB_ASSERT(desc->clip.channels == 1 || desc->clip.channels == 2);
    RB_ASSERT(desc->group < RB_AUDIO_MAX_GROUPS);
    bool            taken = false;
    rb_audio_voice *voice = mixer_find_slot(mixer, &taken);
    if (voice == NULL) {
        ++mixer->dropped;
        return;
    }
    if (taken) {
        ++mixer->taken;
    }
    *voice = (rb_audio_voice){.id = desc->voice,
                              .sound = desc->sound,
                              .clip = desc->clip,
                              .group = desc->group,
                              .gain = {.target = desc->gain},
                              .loop = desc->loop,
                              .age = mixer->plays++};
    mixer_rewind(voice);
}

/* NULL: it has ended, or it never found a place. */
static rb_audio_voice *mixer_find_voice(rb_audio_mixer *mixer, u32 id) {
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        if (id != 0 && mixer->voices[i].id == id) {
            return &mixer->voices[i];
        }
    }
    return NULL;
}

/* One stopping already keeps the earlier of the two ends. */
static void mixer_stop_voice(rb_audio_voice *voice, u32 frames) {
    frames = frames > RB_AUDIO_FADE_FRAMES ? frames : RB_AUDIO_FADE_FRAMES;
    if (voice->stopping && voice->gain.left <= frames) {
        return;
    }
    voice->stopping = true;
    mixer_ramp_to(&voice->gain, 0.0f, frames);
}

void rb_audio_mixer_stop(rb_audio_mixer *mixer, u32 voice, u32 frames) {
    RB_ASSERT(mixer != NULL);
    rb_audio_voice *found = mixer_find_voice(mixer, voice);
    if (found != NULL) {
        mixer_stop_voice(found, frames);
    }
}

void rb_audio_mixer_set_voice_gain(rb_audio_mixer *mixer, u32 voice, f32 gain, u32 frames) {
    RB_ASSERT(mixer != NULL);
    rb_audio_voice *found = mixer_find_voice(mixer, voice);
    if (found != NULL && !found->stopping) {
        mixer_ramp_to(&found->gain, gain, frames);
    }
}

void rb_audio_mixer_set_group_gain(rb_audio_mixer *mixer, u32 group, f32 gain, u32 frames) {
    RB_ASSERT(mixer != NULL && group < RB_AUDIO_MAX_GROUPS);
    bool sounding = false;
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        sounding = sounding || (mixer->voices[i].id != 0 && mixer->voices[i].group == group);
    }
    /* With nothing to click, at once: a sound started next begins at the volume just set. */
    if (!sounding && frames <= RB_AUDIO_FADE_FRAMES) {
        mixer->groups[group] = (rb_audio_ramp){.target = gain};
        return;
    }
    mixer_ramp_to(&mixer->groups[group], gain, frames);
}

void rb_audio_mixer_release(rb_audio_mixer *mixer, u32 sound) {
    RB_ASSERT(mixer != NULL);
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        if (mixer->voices[i].id != 0 && mixer->voices[i].sound == sound) {
            mixer_stop_voice(&mixer->voices[i], 0);
        }
    }
}

bool rb_audio_mixer_is_sound_used(const rb_audio_mixer *mixer, u32 sound) {
    RB_ASSERT(mixer != NULL);
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        if (mixer->voices[i].id != 0 && mixer->voices[i].sound == sound) {
            return true;
        }
    }
    return false;
}

u32 rb_audio_mixer_get_voice_count(const rb_audio_mixer *mixer) {
    RB_ASSERT(mixer != NULL);
    u32 count = 0;
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        count += mixer->voices[i].id != 0 ? 1u : 0u;
    }
    return count;
}

/* ============================================================================
 * The block
 * ========================================================================== */

/* The samples of the frame at `position`, which the clip has. */
static const f32 *mixer_next_frame(rb_audio_voice *voice) {
    if (voice->clip.samples != NULL) {
        return voice->clip.samples + (usize)voice->position * voice->clip.channels;
    }
    if (voice->slice_at == voice->slice_frames) {
        voice->slice_frames = rb_qoa_decoder_read(&voice->decoder);
        voice->slice_at = 0;
    }
    return voice->decoder.samples + (usize)voice->slice_at++ * voice->clip.channels;
}

/* Adds one voice to the block; it frees its slot when it ends or has faded out. */
static void mixer_add_voice(rb_audio_voice *voice, const rb_audio_ramp *group, f32 *out,
                            u32 count) {
    for (u32 i = 0; i < count; ++i) {
        if (voice->stopping && i >= voice->gain.left) {
            *voice = (rb_audio_voice){0};
            return;
        }
        if (voice->position >= voice->clip.frames) {
            break;
        }
        const f32 *frame = mixer_next_frame(voice);
        f32        gain = rb_audio_ramp_at(&voice->gain, i) * rb_audio_ramp_at(group, i);
        out[2 * i] += frame[0] * gain;
        out[2 * i + 1] += frame[voice->clip.channels - 1] * gain;
        /* A loop wraps at once: its position is always a frame it has, for whoever reads it. */
        if (++voice->position == voice->clip.frames && voice->loop) {
            mixer_rewind(voice);
        }
    }
    mixer_ramp_advance(&voice->gain, count);
    /* Freed here, not at the next block's first frame: the voice count is right in between. */
    bool ended = !voice->loop && voice->position >= voice->clip.frames;
    if (ended || (voice->stopping && voice->gain.left == 0)) {
        *voice = (rb_audio_voice){0};
    }
}

f32 rb_audio_mixer_mix(rb_audio_mixer *mixer, f32 master_gain, f32 *out, u32 count) {
    RB_ASSERT(mixer != NULL && (out != NULL || count == 0));
    for (u32 v = 0; v < RB_AUDIO_MAX_VOICES; ++v) {
        if (mixer->voices[v].id != 0) {
            mixer_add_voice(&mixer->voices[v], &mixer->groups[mixer->voices[v].group], out, count);
        }
    }
    for (u32 g = 0; g < RB_AUDIO_MAX_GROUPS; ++g) {
        mixer_ramp_advance(&mixer->groups[g], count);
    }
    f32 peak = 0.0f;
    for (u32 i = 0; i < count; ++i) {
        /* The glide: a jump from one gain to another would click, as a sound cut off does. */
        if (mixer->master < master_gain) {
            mixer->master = fminf(mixer->master + AUDIO_MIXER_FADE_STEP, master_gain);
        } else if (mixer->master > master_gain) {
            mixer->master = fmaxf(mixer->master - AUDIO_MIXER_FADE_STEP, master_gain);
        }
        for (u32 c = 0; c < RB_AUDIO_CHANNELS; ++c) {
            f32 value = out[i * RB_AUDIO_CHANNELS + c] * mixer->master;
            if (value > 1.0f) {
                value = 1.0f;
                ++mixer->clipped;
            } else if (value < -1.0f) {
                value = -1.0f;
                ++mixer->clipped;
            }
            out[i * RB_AUDIO_CHANNELS + c] = value;
            peak = fmaxf(peak, fabsf(value));
        }
    }
    return peak;
}
