/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The mixer (ADR 0036): a sum, sample by sample, each voice times its gain,
 * the sum times the master, then the clamp.
 */
#include "audio/audio_mixer.h"

#include <reborn/core/assert.h>

#include <math.h>

/* The block is interleaved stereo: left, right, left... */
_Static_assert(RB_AUDIO_CHANNELS == 2, "the mixer writes stereo frames");

/* A frame's part of a fade: the master crosses its whole range, 0 to 1, in one. */
#define AUDIO_MIXER_FADE_STEP (1.0f / (f32)RB_AUDIO_FADE_FRAMES)

void rb_audio_mixer_init(rb_audio_mixer *mixer) {
    RB_ASSERT(mixer != NULL);
    *mixer = (rb_audio_mixer){.master = 1.0f};
}

/* ============================================================================
 * Requests
 * ========================================================================== */

/* The slot a new voice goes to, or NULL: free, else fading out, else the oldest not looping. */
static rb_audio_voice *mixer_find_slot(rb_audio_mixer *mixer, bool *taken) {
    rb_audio_voice *fading = NULL;
    rb_audio_voice *oldest = NULL;
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        rb_audio_voice *voice = &mixer->voices[i];
        if (voice->id == 0) {
            *taken = false;
            return voice;
        }
        if (voice->stopping) {
            fading = fading != NULL ? fading : voice;
        } else if (!voice->loop && (oldest == NULL || voice->age < oldest->age)) {
            oldest = voice;
        }
    }
    *taken = true;
    return fading != NULL ? fading : oldest;
}

void rb_audio_mixer_play(rb_audio_mixer *mixer, const rb_audio_mixer_play_desc *desc) {
    RB_ASSERT(mixer != NULL && desc != NULL);
    RB_ASSERT(desc->voice != 0 && desc->samples != NULL && desc->frames > 0);
    RB_ASSERT(desc->channels == 1 || desc->channels == 2);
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
                              .samples = desc->samples,
                              .frames = desc->frames,
                              .channels = desc->channels,
                              .gain = desc->gain,
                              .fade = 1.0f,
                              .loop = desc->loop,
                              .age = mixer->plays++};
}

void rb_audio_mixer_stop(rb_audio_mixer *mixer, u32 voice) {
    RB_ASSERT(mixer != NULL);
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        if (voice != 0 && mixer->voices[i].id == voice) {
            mixer->voices[i].stopping = true;
            return;
        }
    }
}

void rb_audio_mixer_release(rb_audio_mixer *mixer, u32 sound) {
    RB_ASSERT(mixer != NULL);
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        if (mixer->voices[i].id != 0 && mixer->voices[i].sound == sound) {
            mixer->voices[i].stopping = true;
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

/* Adds one voice to the block; it frees its slot when it ends or has faded out. */
static void mixer_add_voice(rb_audio_voice *voice, f32 *out, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        if (voice->stopping) {
            voice->fade -= AUDIO_MIXER_FADE_STEP;
            if (voice->fade <= 0.0f) {
                *voice = (rb_audio_voice){0};
                return;
            }
        }
        if (voice->position >= voice->frames) {
            break;
        }
        const f32 *frame = voice->samples + (usize)voice->position * voice->channels;
        f32        gain = voice->gain * voice->fade;
        out[2 * i] += frame[0] * gain;
        out[2 * i + 1] += frame[voice->channels - 1] * gain;
        /* A loop wraps at once: its position is always a frame it has, for whoever reads it. */
        if (++voice->position == voice->frames && voice->loop) {
            voice->position = 0;
        }
    }
    /* Freed here, not at the next block's first frame: the voice count is right in between. */
    if (!voice->loop && voice->position >= voice->frames) {
        *voice = (rb_audio_voice){0};
    }
}

f32 rb_audio_mixer_mix(rb_audio_mixer *mixer, f32 master_gain, f32 *out, u32 count) {
    RB_ASSERT(mixer != NULL && (out != NULL || count == 0));
    for (u32 v = 0; v < RB_AUDIO_MAX_VOICES; ++v) {
        if (mixer->voices[v].id != 0) {
            mixer_add_voice(&mixer->voices[v], out, count);
        }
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
