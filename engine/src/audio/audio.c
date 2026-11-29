/*
 * The audio system (ADR 0036): the audio thread and the backend it drives.
 *
 * The thread's loop is the same for every backend: wait until the device has
 * room, compute that many frames, write them. Underruns are measured here, on
 * the clock, so every backend counts them the same way. A lost device hands
 * over to the null backend, and the real ones are tried again every few
 * seconds.
 */
#include "audio/audio_internal.h"

#include <reborn/assert.h>
#include <reborn/log.h>
#include <reborn/math.h>
#include <reborn/thread.h>

#include <math.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "audio/audio_tone.h"
#include "containers/spsc_ring.h"

/* The platform's backends, the forced one, and the null one last. */
#define AUDIO_MAX_BACKENDS 8u
/* Frames computed at once: a write larger than this goes in pieces. 8 KiB in stereo float. */
#define AUDIO_CHUNK_FRAMES 1024u
/* Openings and losses waiting for the main thread: a few a minute at most. */
#define AUDIO_EVENT_CAPACITY 8u

/* How often the backends are asked to take a block, where they let us choose: 10 ms. */
#define AUDIO_PERIODS_PER_SECOND 100u

/* What the audio thread tells the main thread: the device that plays now. */
typedef struct audio_event {
    u32  backend; /* index in rb_audio.backends */
    u32  buffer_frames;
    bool retrying;
    char device[RB_AUDIO_DEVICE_NAME_MAX];
} audio_event;

struct rb_audio {
    rb_allocator         allocator;
    const audio_backend *backends[AUDIO_MAX_BACKENDS]; /* best first, the null one last */
    u32                  backend_count;
    u32                  latency_ms;
    u64                  retry_ns;
    void                *device_state; /* the largest backend's state_size */
    usize                device_state_size;
    rb_thread           *thread;

    /* Main thread to audio thread. Relaxed: each is one value, nothing else rides on it. */
    atomic_bool  quit;
    _Atomic(f32) tone_hz;
    _Atomic(u32) stall_ms;

    /* Audio thread to main thread: counters (relaxed, for display) and events (the ring). */
    _Atomic(u64) frames;
    _Atomic(u64) writes;
    _Atomic(u32) underruns;
    _Atomic(u32) devices_lost;
    _Atomic(u64) longest_gap_ns;
    _Atomic(f32) peak;
    rb_spsc_ring events;
    audio_event  event_slots[AUDIO_EVENT_CAPACITY];

    /* The main thread's view, from the last event. */
    const char *backend_name;
    char        device[RB_AUDIO_DEVICE_NAME_MAX];
    u32         buffer_frames;
    bool        retrying;

    /* The audio thread's own. */
    audio_tone tone;
    f32        chunk[AUDIO_CHUNK_FRAMES * RB_AUDIO_CHANNELS];
};

/* ============================================================================
 * Configuration
 * ========================================================================== */

/* The backend named `name` in `list`, or NULL. */
static const audio_backend *audio_find(const audio_backend *const *list, u32 count,
                                       const char *name) {
    for (u32 i = 0; i < count; ++i) {
        if (strcmp(list[i]->name, name) == 0) {
            return list[i];
        }
    }
    return strcmp(name, audio_null_backend.name) == 0 ? &audio_null_backend : NULL;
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
    if (config->backend != NULL) {
        const audio_backend *const *list = NULL;
        u32                         count = audio_platform_backends(&list);
        if (audio_find(list, count, config->backend) == NULL) {
            RB_LOG_ERROR("Audio config: no backend \"%s\" on this platform", config->backend);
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
                          const audio_device_info *info) {
    u32 slot;
    /* Full only if the main thread has not drained for many seconds: the view stays stale. */
    if (!rb_spsc_ring_reserve(&audio->events, &slot)) {
        return;
    }
    audio_event *event = &audio->event_slots[slot];
    event->backend = playing->backend;
    event->buffer_frames = info->buffer_frames;
    event->retrying = playing->retrying;
    memcpy(event->device, info->name, sizeof(event->device));
    rb_spsc_ring_commit(&audio->events);
}

static void audio_log_device(const rb_audio *audio, const audio_playing *playing,
                             const audio_device_info *info, const char *what) {
    RB_LOG_INFO("Audio %s: %s%s%s%s, %u Hz, %u channels, buffer %u frames (%.1f ms)", what,
                audio->backends[playing->backend]->name, info->name[0] != '\0' ? " \"" : "",
                info->name, info->name[0] != '\0' ? "\"" : "", RB_AUDIO_SAMPLE_RATE,
                RB_AUDIO_CHANNELS, info->buffer_frames,
                (f64)playing->buffer_ns / (f64)RB_NS_PER_MS);
}

/* Opens backends[index] into the state block; on success it is the one playing. */
static bool audio_play(rb_audio *audio, audio_playing *playing, u32 index, bool quiet,
                       audio_device_info *info) {
    memset(audio->device_state, 0, audio->device_state_size);
    *info = (audio_device_info){0};
    audio_open_desc desc = {.sample_rate = RB_AUDIO_SAMPLE_RATE,
                            .channels = RB_AUDIO_CHANNELS,
                            .buffer_frames = audio->latency_ms * RB_AUDIO_SAMPLE_RATE / 1000u,
                            .period_frames = RB_AUDIO_SAMPLE_RATE / AUDIO_PERIODS_PER_SECOND,
                            .quiet = quiet};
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
static void audio_play_first(rb_audio *audio, audio_playing *playing, bool quiet,
                             audio_device_info *info) {
    u32 null_index = audio->backend_count - 1;
    for (u32 i = 0; i < null_index; ++i) {
        if (audio_play(audio, playing, i, quiet, info)) {
            return;
        }
    }
    bool opened = audio_play(audio, playing, null_index, quiet, info);
    RB_ASSERT(opened);
    (void)opened;
}

static bool audio_is_silent(const rb_audio *audio, const audio_playing *playing) {
    return playing->backend == audio->backend_count - 1;
}

/* The next `count` frames into the chunk: the test tone, until the mixer exists. */
static f32 audio_render(rb_audio *audio, u32 count) {
    f32 hz = atomic_load_explicit(&audio->tone_hz, memory_order_relaxed);
    audio_tone_fill(&audio->tone, hz, RB_AUDIO_SAMPLE_RATE, RB_AUDIO_CHANNELS, audio->chunk, count);
    f32 peak = 0.0f;
    for (u32 i = 0; i < count * RB_AUDIO_CHANNELS; ++i) {
        peak = fmaxf(peak, fabsf(audio->chunk[i]));
    }
    return peak;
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
    const audio_backend *backend = audio->backends[playing->backend];
    u32                  frames = 0;
    if (!backend->wait(audio->device_state, &frames)) {
        return false;
    }
    if (frames == 0) {
        return true;
    }
    audio_note_gap(audio, rb_time_now() - playing->last_write_end, playing->buffer_ns);
    f32 peak = 0.0f;
    while (frames > 0) {
        u32 count = frames < AUDIO_CHUNK_FRAMES ? frames : AUDIO_CHUNK_FRAMES;
        peak = fmaxf(peak, audio_render(audio, count));
        if (!backend->write(audio->device_state, audio->chunk, count)) {
            return false;
        }
        atomic_fetch_add_explicit(&audio->frames, count, memory_order_relaxed);
        frames -= count;
    }
    playing->last_write_end = rb_time_now();
    atomic_fetch_add_explicit(&audio->writes, 1u, memory_order_relaxed);
    atomic_store_explicit(&audio->peak, peak, memory_order_relaxed);
    return true;
}

/*
 * G2, every retry interval: the null backend is closed to free the state block
 * for a real one, and opened again if none opens.
 */
static void audio_retry(rb_audio *audio, audio_playing *playing) {
    audio->backends[playing->backend]->close(audio->device_state);
    audio_device_info info;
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
    const audio_backend *backend = audio->backends[playing->backend];
    backend->close(audio->device_state);
    u32 lost = atomic_fetch_add_explicit(&audio->devices_lost, 1u, memory_order_relaxed) + 1u;
    RB_LOG_WARN("Audio: device lost (%s, %u so far): silent, retrying every %.0f s", backend->name,
                lost, rb_time_to_seconds(audio->retry_ns));
    audio_device_info info;
    bool              opened = audio_play(audio, playing, audio->backend_count - 1, true, &info);
    RB_ASSERT(opened);
    (void)opened;
    playing->retrying = true;
    playing->next_retry = rb_time_now() + audio->retry_ns;
    audio_publish(audio, playing, &info);
}

static void audio_thread_run(void *user) {
    rb_audio         *audio = user;
    audio_playing     playing = {0};
    audio_device_info info;
    audio_play_first(audio, &playing, false, &info);
    /* Each backend that failed said why; a forced "null" is no failure. */
    if (audio_is_silent(audio, &playing) && audio->backend_count > 1) {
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
    RB_LOG_DEBUG("Audio: closed %s", audio->backends[playing.backend]->name);
}

/* ============================================================================
 * Startup and shutdown
 * ========================================================================== */

/* The backends to try, in order: the forced one or all of the list, then the null one. */
static bool audio_choose_backends(rb_audio *audio, const rb_audio_config *config,
                                  const audio_backend *const *list, u32 count) {
    u32 n = 0;
    if (config->backend != NULL) {
        const audio_backend *forced = audio_find(list, count, config->backend);
        if (forced == NULL) {
            RB_LOG_ERROR("Audio: no backend \"%s\"", config->backend);
            return false;
        }
        if (forced != &audio_null_backend) {
            audio->backends[n++] = forced;
        }
    } else {
        for (u32 i = 0; i < count && n < AUDIO_MAX_BACKENDS - 1; ++i) {
            audio->backends[n++] = list[i];
        }
    }
    audio->backends[n++] = &audio_null_backend;
    audio->backend_count = n;
    return true;
}

rb_audio *rb_audio_startup(rb_allocator allocator, const rb_audio_config *config,
                           const audio_startup_desc *desc) {
    RB_ASSERT(config != NULL);
    audio_startup_desc defaults = {0};
    if (desc == NULL) {
        desc = &defaults;
    }
    const audio_backend *const *list = desc->backends;
    u32                         count = desc->backend_count;
    if (list == NULL) {
        count = audio_platform_backends(&list);
    }

    rb_audio *audio = RB_ALLOC_TYPE(allocator, rb_audio, RB_MEMORY_TAG_AUDIO);
    if (audio == NULL) {
        return NULL;
    }
    audio->allocator = allocator;
    audio->latency_ms = config->latency_ms != 0 ? config->latency_ms : RB_AUDIO_LATENCY_MS_DEFAULT;
    audio->retry_ns = desc->retry_ns != 0 ? desc->retry_ns : AUDIO_RETRY_NS_DEFAULT;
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
    if (audio->device_state == NULL) {
        RB_FREE_TYPE(allocator, audio, rb_audio, RB_MEMORY_TAG_AUDIO);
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
    rb_spsc_ring_init(&audio->events, AUDIO_EVENT_CAPACITY);
    audio->backend_name = "";

    audio->thread = rb_thread_start(&(rb_thread_desc){
        .name = "audio", .fn = audio_thread_run, .user = audio, .allocator = allocator});
    if (audio->thread == NULL) {
        rb_free(allocator, audio->device_state, audio->device_state_size, _Alignof(max_align_t),
                RB_MEMORY_TAG_AUDIO);
        RB_FREE_TYPE(allocator, audio, rb_audio, RB_MEMORY_TAG_AUDIO);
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
        const audio_event *event = &audio->event_slots[slot];
        audio->backend_name = audio->backends[event->backend]->name;
        memcpy(audio->device, event->device, sizeof(audio->device));
        audio->buffer_frames = event->buffer_frames;
        audio->retrying = event->retrying;
        rb_spsc_ring_pop(&audio->events);
    }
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
    rb_allocator allocator = audio->allocator;
    rb_free(allocator, audio->device_state, audio->device_state_size, _Alignof(max_align_t),
            RB_MEMORY_TAG_AUDIO);
    RB_FREE_TYPE(allocator, audio, rb_audio, RB_MEMORY_TAG_AUDIO);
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
    };
    memcpy(stats.device, audio->device, sizeof(stats.device));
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
