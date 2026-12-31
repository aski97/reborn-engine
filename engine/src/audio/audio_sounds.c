/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sounds and the requests the game makes, on the main thread: the sounds'
 * samples, the voices' numbers, the volumes. Nothing here waits for the audio
 * thread: requests are queued, and a full queue drops what concerns a voice.
 * audio_state.h describes the protocol between the two threads.
 */
#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <math.h>
#include <string.h>

#include "audio/audio_state.h"
#include "core/utf8.h"

/* Of the samples' blocks: a whole SIMD register. */
#define AUDIO_SAMPLES_ALIGN 16u

void rb_audio_sounds_init(rb_audio *audio) {
    bool pool = rb_handle_pool_init(&audio->sound_pool, audio->sound_generations, audio->sound_free,
                                    RB_AUDIO_MAX_SOUNDS);
    RB_ASSERT(pool);
    (void)pool;
    audio->next_voice = 1;
}

static usize audio_samples_bytes(u32 frames, u32 channels) {
    return (usize)frames * channels * sizeof(f32);
}

/* Sounds come and go: the heap, as the app's arena takes back only its last block. */
f32 *rb_audio_samples_alloc(u32 frames, u32 channels) {
    return rb_alloc_uninit(rb_heap_allocator(), audio_samples_bytes(frames, channels),
                           AUDIO_SAMPLES_ALIGN, RB_MEMORY_TAG_AUDIO);
}

void rb_audio_samples_free(f32 *samples, u32 frames, u32 channels) {
    rb_free(rb_heap_allocator(), samples, audio_samples_bytes(frames, channels),
            AUDIO_SAMPLES_ALIGN, RB_MEMORY_TAG_AUDIO);
}

u8 *rb_audio_qoa_copy(const u8 *bytes, usize size) {
    u8 *copy = rb_alloc_uninit(rb_heap_allocator(), size, 1, RB_MEMORY_TAG_AUDIO);
    if (copy != NULL) {
        memcpy(copy, bytes, size);
    }
    return copy;
}

static void audio_free_data(const rb_audio_sound_data *data) {
    if (data->samples != NULL) {
        rb_audio_samples_free(data->samples, data->frames, data->channels);
    }
    if (data->qoa != NULL) {
        rb_free(rb_heap_allocator(), data->qoa, data->qoa_size, 1, RB_MEMORY_TAG_AUDIO);
    }
}

static void audio_free_sound(rb_audio_sound *sound) {
    audio_free_data(&sound->data);
    *sound = (rb_audio_sound){0};
}

/* ============================================================================
 * The queue to the audio thread
 * ========================================================================== */

bool rb_audio_queue_push(rb_audio *audio, const rb_audio_command *command) {
    u32 slot;
    if (!rb_spsc_ring_reserve(&audio->commands, &slot)) {
        return false;
    }
    audio->command_slots[slot] = *command;
    rb_spsc_ring_commit(&audio->commands);
    return true;
}

/*
 * What concerns a voice: lost to a full queue, counted, logged once until the
 * queue takes one again.
 */
static bool audio_request(rb_audio *audio, const rb_audio_command *command) {
    if (!rb_audio_queue_push(audio, command)) {
        ++audio->commands_dropped;
        if (!audio->queue_full) {
            RB_LOG_WARN("Audio: the command queue is full (%u), plays, stops and volumes are lost",
                        RB_AUDIO_COMMAND_CAPACITY);
            audio->queue_full = true;
        }
        return false;
    }
    audio->queue_full = false;
    return true;
}

/* A release is never lost, only delayed: without it the samples would stay. */
static void audio_queue_release(rb_audio *audio, rb_audio_sound *sound) {
    sound->release_queued = rb_audio_queue_push(
        audio, &(rb_audio_command){.kind = RB_AUDIO_COMMAND_RELEASE, .sound = sound->id});
}

/* Never lost either: the slider that set it does not move again, and nothing would repair it. */
static void audio_queue_group(rb_audio *audio, u32 index) {
    rb_audio_group *group = &audio->groups[index];
    group->waiting = !rb_audio_queue_push(
        audio, &(rb_audio_command){.kind = RB_AUDIO_COMMAND_GROUP_GAIN,
                                   .gain = {.target = index,
                                            .gain = rb_audio_db_to_gain(group->volume_db),
                                            .frames = group->frames}});
}

void rb_audio_sounds_update(rb_audio *audio) {
    u32 slot;
    while (rb_spsc_ring_peek(&audio->release_answers, &slot)) {
        u32 id = audio->release_answer_slots[slot];
        audio_free_sound(&audio->sounds[rb_handle_index(id)]);
        bool freed = rb_handle_pool_free(&audio->sound_pool, id);
        RB_ASSERT(freed);
        (void)freed;
        rb_spsc_ring_pop(&audio->release_answers);
    }
    for (u32 i = 0; i < RB_AUDIO_MAX_SOUNDS; ++i) {
        rb_audio_sound *sound = &audio->sounds[i];
        if (sound->destroyed && !sound->release_queued) {
            audio_queue_release(audio, sound);
        }
    }
    for (u32 i = 0; i < RB_AUDIO_MAX_GROUPS; ++i) {
        if (audio->groups[i].waiting) {
            audio_queue_group(audio, i);
        }
    }
}

void rb_audio_sounds_free_all(rb_audio *audio) {
    u32 alive = 0;
    for (u32 i = 0; i < RB_AUDIO_MAX_SOUNDS; ++i) {
        if (audio->sounds[i].id != 0) {
            alive += audio->sounds[i].destroyed ? 0u : 1u;
            audio_free_sound(&audio->sounds[i]);
        }
    }
    if (alive > 0) {
        RB_LOG_DEBUG("Audio: %u sounds still alive, freed", alive);
    }
}

/* ============================================================================
 * Volumes
 * ========================================================================== */

/* NaN gives silence, so it never reaches the mix. */
static f32 audio_clamp_db(f32 db) {
    return db > RB_AUDIO_VOLUME_DB_MIN ? fminf(db, RB_AUDIO_VOLUME_DB_MAX) : RB_AUDIO_VOLUME_DB_MIN;
}

f32 rb_audio_db_to_gain(f32 db) {
    db = audio_clamp_db(db);
    return db > RB_AUDIO_VOLUME_DB_MIN ? powf(10.0f, db / 20.0f) : 0.0f;
}

f32 rb_audio_gain_to_db(f32 gain) {
    return gain > 0.0f ? fmaxf(20.0f * log10f(gain), RB_AUDIO_VOLUME_DB_MIN)
                       : RB_AUDIO_VOLUME_DB_MIN;
}

/* 0, less and NaN give 0, which the mixer takes as its shortest fade. */
static u32 audio_fade_frames(f32 seconds) {
    if (!(seconds > 0.0f)) {
        return 0;
    }
    return (u32)(fminf(seconds, RB_AUDIO_FADE_SECONDS_MAX) * (f32)RB_AUDIO_SAMPLE_RATE);
}

void rb_audio_set_group_volume(rb_audio *audio, u32 group, f32 volume_db, f32 seconds) {
    RB_ASSERT(audio != NULL);
    if (group >= RB_AUDIO_MAX_GROUPS) {
        RB_LOG_ERROR("Audio: no group %u, they are %u", group, RB_AUDIO_MAX_GROUPS);
        return;
    }
    audio->groups[group].volume_db = audio_clamp_db(volume_db);
    audio->groups[group].frames = audio_fade_frames(seconds);
    audio_queue_group(audio, group);
}

void rb_audio_set_volume(rb_audio *audio, f32 volume_db) {
    RB_ASSERT(audio != NULL);
    audio->volume_db = audio_clamp_db(volume_db);
    atomic_store_explicit(&audio->master_gain, rb_audio_db_to_gain(audio->volume_db),
                          memory_order_relaxed);
}

/* ============================================================================
 * Sounds
 * ========================================================================== */

bool rb_sound_is_valid(const rb_audio *audio, rb_sound sound) {
    RB_ASSERT(audio != NULL);
    return rb_handle_pool_is_valid(&audio->sound_pool, sound.id) &&
           !audio->sounds[rb_handle_index(sound.id)].destroyed;
}

/* The sound behind a live handle, or NULL: stale, zero, or destroyed. */
static rb_audio_sound *audio_sound_of(rb_audio *audio, rb_sound sound) {
    return rb_sound_is_valid(audio, sound) ? &audio->sounds[rb_handle_index(sound.id)] : NULL;
}

/* Input from a file or a generator: logged and refused, never asserted. */
static bool audio_sound_desc_is_valid(const rb_sound_desc *desc, rb_string name) {
    if (desc->samples == NULL || desc->frames == 0) {
        RB_LOG_ERROR("Audio: sound \"" RB_STRING_FMT "\" has no samples", RB_STRING_ARG(name));
        return false;
    }
    if (desc->channels != 1 && desc->channels != 2) {
        RB_LOG_ERROR("Audio: sound \"" RB_STRING_FMT "\" has %u channels, 1 or 2 allowed",
                     RB_STRING_ARG(name), desc->channels);
        return false;
    }
    usize count = (usize)desc->frames * desc->channels;
    for (usize i = 0; i < count; ++i) {
        if (!isfinite(desc->samples[i])) {
            RB_LOG_ERROR("Audio: sound \"" RB_STRING_FMT "\": sample %zu is not a number",
                         RB_STRING_ARG(name), i);
            return false;
        }
    }
    return true;
}

rb_sound rb_audio_sound_adopt(rb_audio *audio, const rb_audio_sound_data *data, rb_string name,
                              rb_audio_sound_source source) {
    RB_ASSERT(audio != NULL && data != NULL && name.data != NULL);
    RB_ASSERT((data->samples != NULL) != (data->qoa != NULL));
    u32 id = rb_handle_pool_alloc(&audio->sound_pool);
    if (id == RB_HANDLE_INVALID) {
        RB_LOG_ERROR("Audio: sound \"" RB_STRING_FMT "\" refused, %u sounds alive already",
                     RB_STRING_ARG(name), RB_AUDIO_MAX_SOUNDS);
        audio_free_data(data);
        return (rb_sound){0};
    }
    rb_audio_sound *sound = &audio->sounds[rb_handle_index(id)];
    *sound = (rb_audio_sound){.id = id,
                              .data = *data,
                              .source_rate = source.rate,
                              .source_bits = source.bits,
                              .source_float = source.is_float};
    sound->name = rb_utf8_copy(sound->name_data, sizeof(sound->name_data), name);
    ++audio->sounds_alive;
    RB_LOG_DEBUG("Audio: sound \"" RB_STRING_FMT "\", %u frames (%.2f s), %u channels%s",
                 RB_STRING_ARG(sound->name), data->frames, (f64)data->frames / RB_AUDIO_SAMPLE_RATE,
                 data->channels, data->qoa != NULL ? ", QOA" : "");
    return (rb_sound){id};
}

rb_sound rb_sound_create(rb_audio *audio, const rb_sound_desc *desc) {
    RB_ASSERT(audio != NULL && desc != NULL);
    rb_string name = desc->name.data != NULL ? desc->name : RB_STRING("");
    if (!audio_sound_desc_is_valid(desc, name)) {
        return (rb_sound){0};
    }
    f32 *samples = rb_audio_samples_alloc(desc->frames, desc->channels);
    if (samples == NULL) {
        RB_LOG_ERROR("Audio: out of memory for sound \"" RB_STRING_FMT "\" (%zu bytes)",
                     RB_STRING_ARG(name), audio_samples_bytes(desc->frames, desc->channels));
        return (rb_sound){0};
    }
    memcpy(samples, desc->samples, audio_samples_bytes(desc->frames, desc->channels));
    return rb_audio_sound_adopt(audio,
                                &(rb_audio_sound_data){.samples = samples,
                                                       .frames = desc->frames,
                                                       .channels = desc->channels},
                                name, (rb_audio_sound_source){0});
}

u32 rb_audio_get_sounds(const rb_audio *audio, rb_sound *out, u32 capacity) {
    RB_ASSERT(audio != NULL && (out != NULL || capacity == 0));
    u32 count = 0;
    for (u32 i = 0; i < RB_AUDIO_MAX_SOUNDS && count < capacity; ++i) {
        const rb_audio_sound *sound = &audio->sounds[i];
        if (sound->id != 0 && !sound->destroyed) {
            out[count++] = (rb_sound){sound->id};
        }
    }
    return count;
}

bool rb_sound_get_info(const rb_audio *audio, rb_sound handle, rb_sound_info *out) {
    RB_ASSERT(audio != NULL && out != NULL);
    *out = (rb_sound_info){0};
    if (!rb_sound_is_valid(audio, handle)) {
        return false;
    }
    const rb_audio_sound *sound = &audio->sounds[rb_handle_index(handle.id)];
    out->name = sound->name;
    out->frames = sound->data.frames;
    out->channels = sound->data.channels;
    out->bytes = sound->data.qoa != NULL
                     ? sound->data.qoa_size
                     : audio_samples_bytes(sound->data.frames, sound->data.channels);
    out->source_qoa = sound->data.qoa != NULL;
    out->source_rate = sound->source_rate;
    out->source_bits = sound->source_bits;
    out->source_float = sound->source_float;
    return true;
}

void rb_sound_destroy(rb_audio *audio, rb_sound handle) {
    RB_ASSERT(audio != NULL);
    rb_audio_sound *sound = audio_sound_of(audio, handle);
    if (sound == NULL) {
        return;
    }
    sound->destroyed = true;
    --audio->sounds_alive;
    audio_queue_release(audio, sound);
}

/* ============================================================================
 * Voices
 * ========================================================================== */

static rb_audio_clip audio_clip_of(const rb_audio_sound *sound) {
    const rb_audio_sound_data *data = &sound->data;
    return (rb_audio_clip){.samples = data->samples,
                           .qoa_blocks = data->qoa != NULL ? data->qoa + RB_QOA_HEADER_SIZE : NULL,
                           .frames = data->frames,
                           .channels = data->channels};
}

rb_voice rb_sound_play(rb_audio *audio, rb_sound handle, const rb_sound_play_desc *desc) {
    RB_ASSERT(audio != NULL);
    rb_sound_play_desc defaults = {0};
    if (desc == NULL) {
        desc = &defaults;
    }
    const rb_audio_sound *sound = audio_sound_of(audio, handle);
    if (sound == NULL) {
        return (rb_voice){0};
    }
    if (desc->group >= RB_AUDIO_MAX_GROUPS) {
        RB_LOG_ERROR("Audio: sound \"" RB_STRING_FMT "\" not played, no group %u, they are %u",
                     RB_STRING_ARG(sound->name), desc->group, RB_AUDIO_MAX_GROUPS);
        return (rb_voice){0};
    }
    /* Numbered here, so the handle is returned at once; 0 is never a voice. */
    u32 voice = audio->next_voice++;
    if (audio->next_voice == 0) {
        audio->next_voice = 1;
    }
    rb_audio_command command = {.kind = RB_AUDIO_COMMAND_PLAY,
                                .play = {.voice = voice,
                                         .sound = handle.id,
                                         .clip = audio_clip_of(sound),
                                         .group = desc->group,
                                         .gain = rb_audio_db_to_gain(desc->volume_db),
                                         .loop = desc->loop}};
    return audio_request(audio, &command) ? (rb_voice){voice} : (rb_voice){0};
}

void rb_voice_set_volume(rb_audio *audio, rb_voice voice, f32 volume_db, f32 seconds) {
    RB_ASSERT(audio != NULL);
    if (voice.id != 0) {
        audio_request(audio, &(rb_audio_command){.kind = RB_AUDIO_COMMAND_VOICE_GAIN,
                                                 .gain = {.target = voice.id,
                                                          .gain = rb_audio_db_to_gain(volume_db),
                                                          .frames = audio_fade_frames(seconds)}});
    }
}

void rb_voice_stop(rb_audio *audio, rb_voice voice, f32 seconds) {
    RB_ASSERT(audio != NULL);
    if (voice.id != 0) {
        audio_request(audio, &(rb_audio_command){.kind = RB_AUDIO_COMMAND_STOP,
                                                 .gain = {.target = voice.id,
                                                          .frames = audio_fade_frames(seconds)}});
    }
}

u32 rb_audio_get_voices(const rb_audio *audio, rb_voice_info *out, u32 capacity) {
    RB_ASSERT(audio != NULL && (out != NULL || capacity == 0));
    u32 count = 0;
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES && count < capacity; ++i) {
        u32 sound = atomic_load_explicit(&audio->voice_sound[i], memory_order_relaxed);
        if (sound == 0) {
            continue;
        }
        /* The slot may hold a newer sound by now: the length is a display's, not a promise. */
        out[count++] = (rb_voice_info){
            .sound = {sound},
            .position = atomic_load_explicit(&audio->voice_position[i], memory_order_relaxed),
            .frames = audio->sounds[rb_handle_index(sound)].data.frames,
            .loop = atomic_load_explicit(&audio->voice_loop[i], memory_order_relaxed),
            .group = atomic_load_explicit(&audio->voice_group[i], memory_order_relaxed),
            .volume_db = rb_audio_gain_to_db(
                atomic_load_explicit(&audio->voice_gain[i], memory_order_relaxed)),
        };
    }
    return count;
}
