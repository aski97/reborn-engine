/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sounds from files, on the main thread, each read whole. A WAV file's samples
 * are decoded to floats, their rate converted to the engine's, the result adopted
 * by a new sound without a copy. A QOA file is checked and kept as it is: the
 * voices decode it.
 */
#include <reborn/core/assert.h>
#include <reborn/audio/audio.h>
#include <reborn/core/log.h>

#include "audio/audio_state.h"
#include "audio/qoa.h"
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

static rb_sound audio_load_wav(rb_audio *audio, const rb_file_data *file, rb_string name) {
    rb_wav_info wav;
    if (!rb_wav_parse(file->bytes, file->size, name, &wav)) {
        return (rb_sound){0};
    }
    rb_audio_sound_data data = {.channels = wav.channels};
    data.samples = audio_load_samples(&wav, name, &data.frames);
    if (data.samples == NULL) {
        return (rb_sound){0};
    }
    return rb_audio_sound_adopt(audio, &data, name,
                                (rb_audio_sound_source){.rate = wav.sample_rate,
                                                        .bits = wav.bits,
                                                        .is_float = wav.is_float});
}

static rb_sound audio_load_qoa(rb_audio *audio, const rb_file_data *file, rb_string name) {
    rb_qoa_info qoa;
    if (!rb_qoa_parse(file->bytes, file->size, name, &qoa)) {
        return (rb_sound){0};
    }
    /* Decoded as it plays, its rate is what the mixer gets. */
    if (qoa.sample_rate != RB_AUDIO_SAMPLE_RATE) {
        RB_LOG_ERROR("QOA \"" RB_STRING_FMT "\": %u Hz, only %u is read: reborn-qoa makes it so",
                     RB_STRING_ARG(name), qoa.sample_rate, RB_AUDIO_SAMPLE_RATE);
        return (rb_sound){0};
    }
    rb_audio_sound_data data = {.qoa = rb_audio_qoa_copy(file->bytes, file->size),
                                .qoa_size = file->size,
                                .frames = qoa.frames,
                                .channels = qoa.channels};
    if (data.qoa == NULL) {
        RB_LOG_ERROR("Audio: out of memory for sound \"" RB_STRING_FMT "\"", RB_STRING_ARG(name));
        return (rb_sound){0};
    }
    return rb_audio_sound_adopt(audio, &data, name,
                                (rb_audio_sound_source){.rate = qoa.sample_rate, .bits = 16});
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
    /* By what is in the file, not by its name. */
    rb_sound sound = rb_qoa_is_file(file.bytes, file.size) ? audio_load_qoa(audio, &file, name)
                                                           : audio_load_wav(audio, &file, name);
    rb_file_data_free(&file);
    return sound;
}
