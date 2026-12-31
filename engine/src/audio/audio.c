/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The audio system: the audio thread and the backend it drives.
 * The sounds, and the requests the game makes, are in audio_sounds.c.
 *
 * The thread's loop is the same for every backend: wait until the device has
 * room, take the game's requests, compute that many frames, write them.
 * Underruns are measured here, on the clock, so every backend counts them the
 * same way. A lost device hands over to the null backend, and the real ones
 * are tried again every few seconds.
 */
#include "audio/audio_internal.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>
#include <reborn/core/math.h>
#include <reborn/core/thread.h>

#include <math.h>
#include <stdatomic.h>
#include <stddef.h>
#include <string.h>

#include "audio/audio_state.h"
#include "core/utf8.h"

/* How often the backends are asked to take a block, where they let us choose: 10 ms. */
#define AUDIO_PERIODS_PER_SECOND 100u

/* ============================================================================
 * Configuration
 * ========================================================================== */

/* The backend named `name` in `list`, or NULL. */
static const rb_audio_backend *audio_find(const rb_audio_backend *const *list, u32 count,
                                          rb_string name) {
    for (u32 i = 0; i < count; ++i) {
        if (rb_string_equals(list[i]->name, name)) {
            return list[i];
        }
    }
    return rb_string_equals(name, RB_AUDIO_BACKEND_NULL.name) ? &RB_AUDIO_BACKEND_NULL : NULL;
}

bool rb_audio_config_validate(const rb_audio_config *config) {
    RB_ASSERT(config != NULL);
    bool ok = true;
    if (config->latency_ms != 0 && (config->latency_ms < RB_AUDIO_LATENCY_MS_MIN ||
                                    config->latency_ms > RB_AUDIO_LATENCY_MS_MAX)) {
        RB_LOG_ERROR("Audio config: latency_ms %u is outside %u..%u", config->latency_ms,
                     RB_AUDIO_LATENCY_MS_MIN, RB_AUDIO_LATENCY_MS_MAX);
        ok = false;
    }
    if (config->backend.data != NULL) {
        const rb_audio_backend *const *list = NULL;
        u32                            count = rb_audio_platform_backends(&list);
        if (audio_find(list, count, config->backend) == NULL) {
            RB_LOG_ERROR("Audio config: no backend \"" RB_STRING_FMT "\" on this platform",
                         RB_STRING_ARG(config->backend));
            ok = false;
        }
    }
    return ok;
}

/* ============================================================================
 * The audio thread
 * ========================================================================== */

/* What the audio thread knows of the device it feeds. */
typedef struct audio_playing {
    u32  backend;        /* index in rb_audio.backends */
    u64  buffer_ns;      /* how long its buffer lasts: the underrun threshold */
    u64  last_write_end; /* when its buffer was last full: after each write, and at open */
    bool retrying;       /* on the null backend after a loss, trying the real ones again */
    u64  next_retry;
} audio_playing;

static void audio_publish(rb_audio *audio, const audio_playing *playing,
                          const rb_audio_device_info *info) {
    u32 slot;
    /* Full only after seconds without rb_audio_update: the stats then name an older device. */
    if (!rb_spsc_ring_reserve(&audio->events, &slot)) {
        return;
    }
    rb_audio_event *event = &audio->event_slots[slot];
    event->backend = playing->backend;
    event->buffer_frames = info->buffer_frames;
    event->retrying = playing->retrying;
    memcpy(event->device, info->name, sizeof(event->device));
    rb_spsc_ring_commit(&audio->events);
}

static void audio_log_device(const rb_audio *audio, const audio_playing *playing,
                             const rb_audio_device_info *info, const char *what) {
    RB_LOG_INFO("Audio %s: " RB_STRING_FMT "%s%s%s, %u Hz, %u channels, buffer %u frames (%.1f ms)",
                what, RB_STRING_ARG(audio->backends[playing->backend]->name),
                info->name[0] != '\0' ? " \"" : "", info->name, info->name[0] != '\0' ? "\"" : "",
                RB_AUDIO_SAMPLE_RATE, RB_AUDIO_CHANNELS, info->buffer_frames,
                (f64)playing->buffer_ns / (f64)RB_NS_PER_MS);
}

/* Opens backends[index] into the state block; on success it is the one playing. */
static bool audio_play(rb_audio *audio, audio_playing *playing, u32 index, bool retry,
                       rb_audio_device_info *info) {
    memset(audio->device_state, 0, audio->device_state_size);
    *info = (rb_audio_device_info){0};
    rb_audio_open_desc desc = {.sample_rate = RB_AUDIO_SAMPLE_RATE,
                               .channels = RB_AUDIO_CHANNELS,
                               .buffer_frames = audio->latency_ms * RB_AUDIO_SAMPLE_RATE / 1000u,
                               .period_frames = RB_AUDIO_SAMPLE_RATE / AUDIO_PERIODS_PER_SECOND,
                               .retry = retry,
                               .quit = &audio->quit};
    if (!audio->backends[index]->open(audio->device_state, &desc, info)) {
        return false;
    }
    info->name[RB_AUDIO_DEVICE_NAME_MAX - 1] = '\0';
    playing->backend = index;
    playing->buffer_ns = (u64)info->buffer_frames * RB_NS_PER_S / RB_AUDIO_SAMPLE_RATE;
    playing->last_write_end = rb_time_now(); /* primed with silence: full */
    return true;
}

/* The first backend that opens, in order: the null one, last, always does. */
static void audio_play_first(rb_audio *audio, audio_playing *playing, bool retry,
                             rb_audio_device_info *info) {
    u32 null_index = audio->backend_count - 1;
    for (u32 i = 0; i < null_index; ++i) {
        if (audio_play(audio, playing, i, retry, info)) {
            return;
        }
    }
    bool opened = audio_play(audio, playing, null_index, retry, info);
    RB_ASSERT(opened);
    (void)opened;
}

static bool audio_is_silent(const rb_audio *audio, const audio_playing *playing) {
    return playing->backend == audio->backend_count - 1;
}

/* The game's requests since the last block, in the order they were made. */
static void audio_take_commands(rb_audio *audio) {
    u32 slot;
    while (rb_spsc_ring_peek(&audio->commands, &slot)) {
        const rb_audio_command *command = &audio->command_slots[slot];
        switch (command->kind) {
        case RB_AUDIO_COMMAND_PLAY:
            rb_audio_mixer_play(&audio->mixer, &command->play);
            break;
        case RB_AUDIO_COMMAND_STOP:
            rb_audio_mixer_stop(&audio->mixer, command->gain.target, command->gain.frames);
            break;
        case RB_AUDIO_COMMAND_VOICE_GAIN:
            rb_audio_mixer_set_voice_gain(&audio->mixer, command->gain.target, command->gain.gain,
                                          command->gain.frames);
            break;
        case RB_AUDIO_COMMAND_GROUP_GAIN:
            rb_audio_mixer_set_group_gain(&audio->mixer, command->gain.target, command->gain.gain,
                                          command->gain.frames);
            break;
        case RB_AUDIO_COMMAND_RELEASE:
            rb_audio_mixer_release(&audio->mixer, command->sound);
            /* A sound is released once, and its slot is not reused before the answer. */
            RB_ASSERT(audio->pending_release_count < RB_AUDIO_MAX_SOUNDS);
            audio->pending_releases[audio->pending_release_count++] = command->sound;
            break;
        case RB_AUDIO_COMMAND_CAPTURE:
            rb_audio_capture_answer(audio, &command->capture);
            break;
        }
        rb_spsc_ring_pop(&audio->commands);
    }
}

/* Answers the releases whose voices have faded out: the main thread may free the samples. */
static void audio_answer_releases(rb_audio *audio) {
    u32 i = 0;
    while (i < audio->pending_release_count) {
        u32 sound = audio->pending_releases[i];
        u32 slot;
        if (rb_audio_mixer_is_sound_used(&audio->mixer, sound) ||
            !rb_spsc_ring_reserve(&audio->release_answers, &slot)) {
            ++i;
            continue;
        }
        audio->release_answer_slots[slot] = sound;
        rb_spsc_ring_commit(&audio->release_answers);
        audio->pending_releases[i] = audio->pending_releases[--audio->pending_release_count];
    }
}

/* What the mixer did, for the main thread's display. */
static void audio_publish_mixer(rb_audio *audio) {
    const rb_audio_mixer *mixer = &audio->mixer;
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        const rb_audio_voice *voice = &mixer->voices[i];
        atomic_store_explicit(&audio->voice_sound[i], voice->id != 0 ? voice->sound : 0u,
                              memory_order_relaxed);
        atomic_store_explicit(&audio->voice_position[i], voice->position, memory_order_relaxed);
        atomic_store_explicit(&audio->voice_loop[i], voice->loop, memory_order_relaxed);
        atomic_store_explicit(&audio->voice_group[i], voice->group, memory_order_relaxed);
        atomic_store_explicit(&audio->voice_gain[i], rb_audio_ramp_at(&voice->gain, 0),
                              memory_order_relaxed);
    }
    atomic_store_explicit(&audio->voices, rb_audio_mixer_get_voice_count(mixer),
                          memory_order_relaxed);
    atomic_store_explicit(&audio->voices_taken, mixer->taken, memory_order_relaxed);
    atomic_store_explicit(&audio->voices_dropped, mixer->dropped, memory_order_relaxed);
    atomic_store_explicit(&audio->clipped, mixer->clipped, memory_order_relaxed);
}

/* The next `count` frames into the chunk: the test tone, the voices added, the master. */
static f32 audio_render(rb_audio *audio, u32 count) {
    f32 hz = atomic_load_explicit(&audio->tone_hz, memory_order_relaxed);
    rb_audio_tone_fill(&audio->tone, hz, RB_AUDIO_SAMPLE_RATE, RB_AUDIO_CHANNELS, audio->chunk,
                       count);
    f32 master = atomic_load_explicit(&audio->master_gain, memory_order_relaxed);
    return rb_audio_mixer_mix(&audio->mixer, master, audio->chunk, count);
}

/* Only this thread writes the maximum: a load and a store are enough. */
static void audio_note_gap(rb_audio *audio, u64 gap, u64 buffer_ns) {
    if (gap > atomic_load_explicit(&audio->longest_gap_ns, memory_order_relaxed)) {
        atomic_store_explicit(&audio->longest_gap_ns, gap, memory_order_relaxed);
    }
    if (gap > buffer_ns) {
        u32 count = atomic_fetch_add_explicit(&audio->underruns, 1u, memory_order_relaxed) + 1u;
        RB_LOG_WARN("Audio underrun %u: %.1f ms without a write, the buffer lasts %.1f ms", count,
                    (f64)gap / (f64)RB_NS_PER_MS, (f64)buffer_ns / (f64)RB_NS_PER_MS);
    }
}

/*
 * One round of the loop: wait for room, then fill all of it, in chunks. Every
 * write leaves the device's buffer full, so a write starting more than its
 * length after the previous one ended found it empty. False when the device is
 * lost.
 */
static bool audio_feed(rb_audio *audio, audio_playing *playing) {
    const rb_audio_backend *backend = audio->backends[playing->backend];
    u32                     frames = 0;
    if (!backend->wait(audio->device_state, &frames)) {
        return false;
    }
    if (frames == 0) {
        return true;
    }
    audio_note_gap(audio, rb_time_now() - playing->last_write_end, playing->buffer_ns);
    audio_take_commands(audio);
    f32 peak = 0.0f;
    while (frames > 0) {
        u32 count = frames < RB_AUDIO_CHUNK_FRAMES ? frames : RB_AUDIO_CHUNK_FRAMES;
        peak = fmaxf(peak, audio_render(audio, count));
        if (!backend->write(audio->device_state, audio->chunk, count)) {
            return false;
        }
        rb_audio_capture_record(audio, audio->chunk, count);
        atomic_fetch_add_explicit(&audio->frames, count, memory_order_relaxed);
        frames -= count;
    }
    playing->last_write_end = rb_time_now();
    atomic_fetch_add_explicit(&audio->writes, 1u, memory_order_relaxed);
    atomic_store_explicit(&audio->peak, peak, memory_order_relaxed);
    audio_answer_releases(audio);
    audio_publish_mixer(audio);
    return true;
}

/*
 * Every retry interval: the null backend is closed to free the state block
 * for a real one, and opened again if none opens.
 */
static void audio_retry(rb_audio *audio, audio_playing *playing) {
    audio->backends[playing->backend]->close(audio->device_state);
    rb_audio_device_info info;
    audio_play_first(audio, playing, true, &info);
    if (audio_is_silent(audio, playing)) {
        playing->next_retry = rb_time_now() + audio->retry_ns;
        return;
    }
    playing->retrying = false;
    audio_log_device(audio, playing, &info, "device back");
    audio_publish(audio, playing, &info);
}

/* The device stopped answering: closed, and the null backend plays until a retry succeeds. */
static void audio_lose(rb_audio *audio, audio_playing *playing) {
    const rb_audio_backend *backend = audio->backends[playing->backend];
    backend->close(audio->device_state);
    u32 lost = atomic_fetch_add_explicit(&audio->devices_lost, 1u, memory_order_relaxed) + 1u;
    RB_LOG_WARN("Audio: device lost (" RB_STRING_FMT ", %u so far): silent, retrying every %.0f s",
                RB_STRING_ARG(backend->name), lost, rb_time_to_seconds(audio->retry_ns));
    rb_audio_device_info info;
    bool                 opened = audio_play(audio, playing, audio->backend_count - 1, true, &info);
    RB_ASSERT(opened);
    (void)opened;
    playing->retrying = true;
    playing->next_retry = rb_time_now() + audio->retry_ns;
    audio_publish(audio, playing, &info);
}

static void audio_thread_run(void *user) {
    rb_audio            *audio = user;
    audio_playing        playing = {0};
    rb_audio_device_info info;
    audio_play_first(audio, &playing, false, &info);
    /*
     * Each backend that failed said why. No failure: a forced "null", and a quit
     * that cut the open short.
     */
    if (audio_is_silent(audio, &playing) && audio->backend_count > 1 &&
        !atomic_load_explicit(&audio->quit, memory_order_relaxed)) {
        RB_LOG_WARN("Audio: no device opened, running silent");
    }
    audio_log_device(audio, &playing, &info, "opened");
    audio_publish(audio, &playing, &info);

    while (!atomic_load_explicit(&audio->quit, memory_order_relaxed)) {
        u32 stall = atomic_exchange_explicit(&audio->stall_ms, 0u, memory_order_relaxed);
        if (stall > 0) {
            RB_LOG_INFO("Audio: stalling %u ms", stall);
            rb_time_sleep(stall * RB_NS_PER_MS);
        }
        if (playing.retrying && rb_time_now() >= playing.next_retry) {
            audio_retry(audio, &playing);
        }
        if (!audio_feed(audio, &playing)) {
            audio_lose(audio, &playing);
        }
    }
    audio->backends[playing.backend]->close(audio->device_state);
    RB_LOG_DEBUG("Audio: closed " RB_STRING_FMT,
                 RB_STRING_ARG(audio->backends[playing.backend]->name));
}

/* ============================================================================
 * Startup and shutdown
 * ========================================================================== */

/* The backends to try, in order: the forced one or all of the list, then the null one. */
static bool audio_choose_backends(rb_audio *audio, const rb_audio_config *config,
                                  const rb_audio_backend *const *list, u32 count) {
    u32 n = 0;
    if (config->backend.data != NULL) {
        const rb_audio_backend *forced = audio_find(list, count, config->backend);
        if (forced == NULL) {
            RB_LOG_ERROR("Audio: no backend \"" RB_STRING_FMT "\"", RB_STRING_ARG(config->backend));
            return false;
        }
        if (forced != &RB_AUDIO_BACKEND_NULL) {
            audio->backends[n++] = forced;
        }
    } else {
        for (u32 i = 0; i < count && n < RB_AUDIO_MAX_BACKENDS - 1; ++i) {
            audio->backends[n++] = list[i];
        }
    }
    audio->backends[n++] = &RB_AUDIO_BACKEND_NULL;
    audio->backend_count = n;
    return true;
}

/* What startup allocated, and the capture buffer; the thread must not be running. */
static void audio_free(rb_audio *audio) {
    rb_allocator allocator = audio->allocator;
    if (audio->capture_out != NULL) {
        RB_FREE_ARRAY(rb_heap_allocator(), audio->capture_out, f32,
                      (usize)RB_AUDIO_CAPTURE_FRAMES * RB_AUDIO_CHANNELS, RB_MEMORY_TAG_AUDIO);
    }
    if (audio->capture_ring != NULL) {
        RB_FREE_ARRAY(allocator, audio->capture_ring, f32,
                      (usize)RB_AUDIO_CAPTURE_FRAMES * RB_AUDIO_CHANNELS, RB_MEMORY_TAG_AUDIO);
    }
    if (audio->device_state != NULL) {
        rb_free(allocator, audio->device_state, audio->device_state_size, _Alignof(max_align_t),
                RB_MEMORY_TAG_AUDIO);
    }
    RB_FREE_TYPE(allocator, audio, rb_audio, RB_MEMORY_TAG_AUDIO);
}

rb_audio *rb_audio_startup(rb_allocator allocator, const rb_audio_config *config,
                           const rb_audio_startup_desc *desc) {
    RB_ASSERT(config != NULL);
    rb_audio_startup_desc defaults = {0};
    if (desc == NULL) {
        desc = &defaults;
    }
    const rb_audio_backend *const *list = desc->backends;
    u32                            count = desc->backend_count;
    if (list == NULL) {
        count = rb_audio_platform_backends(&list);
    }

    rb_audio *audio = RB_ALLOC_TYPE(allocator, rb_audio, RB_MEMORY_TAG_AUDIO);
    if (audio == NULL) {
        return NULL;
    }
    audio->allocator = allocator;
    audio->latency_ms = config->latency_ms != 0 ? config->latency_ms : RB_AUDIO_LATENCY_MS_DEFAULT;
    audio->retry_ns = desc->retry_ns != 0 ? desc->retry_ns : RB_AUDIO_RETRY_NS_DEFAULT;
    if (!audio_choose_backends(audio, config, list, count)) {
        RB_FREE_TYPE(allocator, audio, rb_audio, RB_MEMORY_TAG_AUDIO);
        return NULL;
    }
    for (u32 i = 0; i < audio->backend_count; ++i) {
        usize size = audio->backends[i]->state_size;
        audio->device_state_size =
            size > audio->device_state_size ? size : audio->device_state_size;
    }
    audio->device_state =
        rb_alloc(allocator, audio->device_state_size, _Alignof(max_align_t), RB_MEMORY_TAG_AUDIO);
    audio->capture_ring = RB_ALLOC_ARRAY(
        allocator, f32, (usize)RB_AUDIO_CAPTURE_FRAMES * RB_AUDIO_CHANNELS, RB_MEMORY_TAG_AUDIO);
    if (audio->device_state == NULL || audio->capture_ring == NULL) {
        audio_free(audio);
        return NULL;
    }

    /* The struct is zeroed, but atomics get their first value through atomic_init. */
    atomic_init(&audio->quit, false);
    atomic_init(&audio->tone_hz, 0.0f);
    atomic_init(&audio->stall_ms, 0u);
    atomic_init(&audio->frames, 0u);
    atomic_init(&audio->writes, 0u);
    atomic_init(&audio->underruns, 0u);
    atomic_init(&audio->devices_lost, 0u);
    atomic_init(&audio->longest_gap_ns, 0u);
    atomic_init(&audio->peak, 0.0f);
    atomic_init(&audio->master_gain, 1.0f);
    atomic_init(&audio->voices, 0u);
    atomic_init(&audio->voices_taken, 0u);
    atomic_init(&audio->voices_dropped, 0u);
    atomic_init(&audio->clipped, 0u);
    atomic_init(&audio->capture_answered, 0u);
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        atomic_init(&audio->voice_sound[i], 0u);
        atomic_init(&audio->voice_position[i], 0u);
        atomic_init(&audio->voice_loop[i], false);
        atomic_init(&audio->voice_group[i], 0u);
        atomic_init(&audio->voice_gain[i], 0.0f);
    }
    rb_spsc_ring_init(&audio->events, RB_AUDIO_EVENT_CAPACITY);
    rb_spsc_ring_init(&audio->commands, RB_AUDIO_COMMAND_CAPACITY);
    rb_spsc_ring_init(&audio->release_answers, RB_AUDIO_MAX_SOUNDS);
    rb_audio_mixer_init(&audio->mixer);
    rb_audio_sounds_init(audio);
    audio->backend_name = RB_STRING("");
    audio->device = RB_STRING("");

    audio->thread = rb_thread_start(&(rb_thread_desc){
        .name = RB_STRING("audio"), .fn = audio_thread_run, .user = audio, .allocator = allocator});
    if (audio->thread == NULL) {
        audio_free(audio);
        return NULL;
    }
    RB_LOG_DEBUG("Audio: started, %u backends to try, latency %u ms", audio->backend_count,
                 audio->latency_ms);
    return audio;
}

void rb_audio_update(rb_audio *audio) {
    RB_ASSERT(audio != NULL);
    u32 slot;
    while (rb_spsc_ring_peek(&audio->events, &slot)) {
        const rb_audio_event *event = &audio->event_slots[slot];
        audio->backend_name = audio->backends[event->backend]->name;
        audio->device = rb_utf8_copy(audio->device_data, sizeof(audio->device_data),
                                     rb_string_from_cstr(event->device));
        audio->buffer_frames = event->buffer_frames;
        audio->retrying = event->retrying;
        rb_spsc_ring_pop(&audio->events);
    }
    rb_audio_sounds_update(audio);
}

void rb_audio_shutdown(rb_audio *audio) {
    if (audio == NULL) {
        return;
    }
    atomic_store_explicit(&audio->quit, true, memory_order_relaxed);
    rb_thread_join(audio->thread);
    RB_LOG_INFO("Audio stopped: %llu frames in %llu writes, %u underruns, %u devices lost",
                (unsigned long long)atomic_load(&audio->frames),
                (unsigned long long)atomic_load(&audio->writes), atomic_load(&audio->underruns),
                atomic_load(&audio->devices_lost));
    rb_audio_sounds_free_all(audio); /* the thread has stopped: nothing reads them */
    audio_free(audio);
}

/* ============================================================================
 * Public API
 * ========================================================================== */

rb_audio_stats rb_audio_get_stats(const rb_audio *audio) {
    RB_ASSERT(audio != NULL);
    rb_audio_stats stats = {
        .backend = audio->backend_name,
        .sample_rate = RB_AUDIO_SAMPLE_RATE,
        .channels = RB_AUDIO_CHANNELS,
        .device = audio->device,
        .buffer_frames = audio->buffer_frames,
        .frames = atomic_load_explicit(&audio->frames, memory_order_relaxed),
        .writes = atomic_load_explicit(&audio->writes, memory_order_relaxed),
        .underruns = atomic_load_explicit(&audio->underruns, memory_order_relaxed),
        .longest_gap_ms = (f64)atomic_load_explicit(&audio->longest_gap_ns, memory_order_relaxed) /
                          (f64)RB_NS_PER_MS,
        .devices_lost = atomic_load_explicit(&audio->devices_lost, memory_order_relaxed),
        .retrying = audio->retrying,
        .peak = atomic_load_explicit(&audio->peak, memory_order_relaxed),
        .tone_hz = atomic_load_explicit(&audio->tone_hz, memory_order_relaxed),
        .sounds = audio->sounds_alive,
        .voices = atomic_load_explicit(&audio->voices, memory_order_relaxed),
        .voices_taken = atomic_load_explicit(&audio->voices_taken, memory_order_relaxed),
        .voices_dropped = atomic_load_explicit(&audio->voices_dropped, memory_order_relaxed),
        .commands_dropped = audio->commands_dropped,
        .clipped = atomic_load_explicit(&audio->clipped, memory_order_relaxed),
        .volume_db = audio->volume_db,
    };
    for (u32 i = 0; i < RB_AUDIO_MAX_GROUPS; ++i) {
        stats.group_volume_db[i] = audio->groups[i].volume_db;
    }
    return stats;
}

void rb_audio_set_test_tone(rb_audio *audio, f32 hz) {
    RB_ASSERT(audio != NULL);
    /* !(hz > 0) also turns NaN off. */
    f32 value = hz > 0.0f ? rb_clamp(hz, RB_AUDIO_TONE_HZ_MIN, RB_AUDIO_TONE_HZ_MAX) : 0.0f;
    atomic_store_explicit(&audio->tone_hz, value, memory_order_relaxed);
}

void rb_audio_stall(rb_audio *audio, u32 ms) {
    RB_ASSERT(audio != NULL);
    atomic_store_explicit(&audio->stall_ms, ms < RB_AUDIO_STALL_MS_MAX ? ms : RB_AUDIO_STALL_MS_MAX,
                          memory_order_relaxed);
}
