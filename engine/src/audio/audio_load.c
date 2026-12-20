/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sounds from WAV files, on the main thread: the file read whole, its samples
 * decoded to floats, their rate converted to the engine's, the result adopted
 * by a new sound without a copy.
 */
#include <reborn/core/assert.h>
#include <reborn/audio/audio.h>
#include <reborn/core/log.h>

#include "audio/audio_state.h"
#include "audio/resample.h"
#include "audio/wav.h"

/* `decoded` brought to the engine's rate, in a new block; NULL (logged) on failure. */
static f32 *audio_load_convert(const f32 *decoded, const rb_wav_info *wav, rb_string name,
                               u32 *frames) {
    u64 converted_frames = rb_resample_frames(wav->frames, wav->sample_rate, RB_AUDIO_SAMPLE_RATE);
    if (converted_frames > UINT32_MAX) {
        RB_LOG_ERROR("Audio: sound \"" RB_STRING_FMT "\" is too long: %llu frames at %u Hz",
                     RB_STRING_ARG(name), (unsigned long long)converted_frames,
                     RB_AUDIO_SAMPLE_RATE);
        return NULL;
    }
    f32 *converted = rb_audio_samples_alloc((u32)converted_frames, wav->channels);
    if (converted == NULL) {
        RB_LOG_ERROR("Audio: out of memory for sound \"" RB_STRING_FMT "\" at %u Hz",
                     RB_STRING_ARG(name), RB_AUDIO_SAMPLE_RATE);
        return NULL;
    }
    rb_resample_desc desc = {.in = decoded,
                             .frames = wav->frames,
                             .channels = wav->channels,
                             .in_rate = wav->sample_rate,
                             .out_rate = RB_AUDIO_SAMPLE_RATE};
    if (!rb_resample(&desc, converted, rb_heap_allocator())) {
        rb_audio_samples_free(converted, (u32)converted_frames, wav->channels);
        return NULL;
    }
    *frames = (u32)converted_frames;
    return converted;
}

/* The file's samples at the engine's rate, for a sound to adopt; NULL (logged) on failure. */
static f32 *audio_load_samples(const rb_wav_info *wav, rb_string name, u32 *frames) {
    f32 *decoded = rb_audio_samples_alloc(wav->frames, wav->channels);
    if (decoded == NULL) {
        RB_LOG_ERROR("Audio: out of memory for sound \"" RB_STRING_FMT "\"", RB_STRING_ARG(name));
        return NULL;
    }
    if (!rb_wav_decode(wav, name, decoded)) {
        rb_audio_samples_free(decoded, wav->frames, wav->channels);
        return NULL;
    }
    if (wav->sample_rate == RB_AUDIO_SAMPLE_RATE) {
        *frames = wav->frames;
        return decoded;
    }
    f32 *converted = audio_load_convert(decoded, wav, name, frames);
    rb_audio_samples_free(decoded, wav->frames, wav->channels);
    return converted;
}

rb_sound rb_sound_load(rb_audio *audio, rb_string path, const rb_sound_load_desc *desc) {
    RB_ASSERT(audio != NULL && path.data != NULL);
    rb_sound_load_desc defaults = {0};
    if (desc == NULL) {
        desc = &defaults;
    }
    rb_string    name = desc->name.data != NULL ? desc->name : path;
    rb_file_data file;
    if (!rb_file_read(path, &(rb_file_read_desc){.root = desc->root}, &file)) {
        return (rb_sound){0};
    }
    rb_sound    sound = {0};
    rb_wav_info wav;
    u32         frames = 0;
    f32        *samples = rb_wav_parse(file.bytes, file.size, name, &wav)
                              ? audio_load_samples(&wav, name, &frames)
                              : NULL;
    if (samples != NULL) {
        sound = rb_audio_sound_adopt(audio, samples, frames, wav.channels, name,
                                     (rb_audio_sound_source){.rate = wav.sample_rate,
                                                             .bits = wav.bits,
                                                             .is_float = wav.is_float});
    }
    rb_file_data_free(&file);
    return sound;
}
