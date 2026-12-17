/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The PulseAudio backend (ADR 0036, B1 and C2), through its simple API:
 * connect, write (blocking while the server's buffer is full), free. PipeWire
 * servers speak the same protocol (pipewire-pulse), and so does WSLg. The
 * library is opened at run time: without it, or without a server, the engine
 * runs silent instead of refusing to start.
 */
#include "audio/audio_backend.h"
#include "core/os/os_library.h"

#include <reborn/core/log.h>

#include <stdio.h>
#include <string.h>

#include <pulse/error.h>
#include <pulse/simple.h>

#define PULSE_LIBRARY "libpulse-simple.so.0"

/* The functions we take from the library, typed as the headers declare them. */
typedef pa_simple *(*pulse_new_fn)(const char *, const char *, pa_stream_direction_t, const char *,
                                   const char *, const pa_sample_spec *, const pa_channel_map *,
                                   const pa_buffer_attr *, int *);
typedef int (*pulse_write_fn)(pa_simple *, const void *, size_t, int *);
typedef void (*pulse_free_fn)(pa_simple *);
typedef const char *(*pulse_strerror_fn)(int);

typedef struct pulse_state {
    rb_os_library    *library;
    pulse_new_fn      new_stream;
    pulse_write_fn    write;
    pulse_free_fn     free_stream;
    pulse_strerror_fn strerror; /* in libpulse, which libpulse-simple loads */
    pa_simple        *stream;
    u32               channels;
    u32               period_frames;
} pulse_state;

/* Through a rb_os_proc: ISO C converts between function pointer types only by a cast. */
static bool pulse_load(pulse_state *s) {
    rb_os_proc procs[4] = {
        rb_os_library_symbol(s->library, "pa_simple_new"),
        rb_os_library_symbol(s->library, "pa_simple_write"),
        rb_os_library_symbol(s->library, "pa_simple_free"),
        rb_os_library_symbol(s->library, "pa_strerror"),
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(procs); ++i) {
        if (procs[i] == NULL) {
            return false;
        }
    }
    s->new_stream = (pulse_new_fn)procs[0];
    s->write = (pulse_write_fn)procs[1];
    s->free_stream = (pulse_free_fn)procs[2];
    s->strerror = (pulse_strerror_fn)procs[3];
    return true;
}

static bool pulse_open(void *state, const rb_audio_open_desc *desc, rb_audio_device_info *info) {
    pulse_state *s = state;
    /* A missing library is logged by the platform. Retries only follow an open that worked. */
    s->library = rb_os_library_open(PULSE_LIBRARY);
    if (s->library == NULL) {
        return false;
    }
    if (!pulse_load(s)) {
        RB_LOG_ERROR("PulseAudio: %s lacks a function of the simple API", PULSE_LIBRARY);
        rb_os_library_close(s->library);
        return false;
    }
    s->channels = desc->channels;
    s->period_frames = desc->period_frames;
    u32 frame_bytes = desc->channels * (u32)sizeof(f32);
    u32 buffer_frames = desc->buffer_frames;

    pa_sample_spec spec = {
        .format = PA_SAMPLE_FLOAT32LE, .rate = desc->sample_rate, .channels = (u8)desc->channels};
    /*
     * tlength is the buffer the server keeps filled for us: the latency.
     * (uint32_t)-1 leaves a field to the server.
     */
    pa_buffer_attr attr = {.maxlength = (uint32_t)-1,
                           .tlength = buffer_frames * frame_bytes,
                           .prebuf = (uint32_t)-1,
                           .minreq = s->period_frames * frame_bytes,
                           .fragsize = (uint32_t)-1};
    int            error = 0;
    s->stream = s->new_stream(NULL, "Reborn Engine", PA_STREAM_PLAYBACK, NULL, "game", &spec, NULL,
                              &attr, &error);
    if (s->stream == NULL) {
        if (!desc->quiet) {
            RB_LOG_ERROR("PulseAudio: cannot connect: %s", s->strerror(error));
        }
        rb_os_library_close(s->library);
        return false;
    }
    /*
     * Primed with a buffer of silence, as the other backends: playback starts
     * once the server holds prebuf (by default the whole tlength).
     */
    static const f32 silence[1024] = {0};
    usize            left = (usize)buffer_frames * frame_bytes;
    while (left > 0) {
        usize bytes = left < sizeof(silence) ? left : sizeof(silence);
        if (s->write(s->stream, silence, bytes, &error) < 0) {
            if (!desc->quiet) {
                RB_LOG_ERROR("PulseAudio: cannot write: %s", s->strerror(error));
            }
            s->free_stream(s->stream);
            rb_os_library_close(s->library);
            return false;
        }
        left -= bytes;
    }
    /* The simple API does not name the sink: whatever the server's default is. */
    info->buffer_frames = buffer_frames;
    snprintf(info->name, sizeof(info->name), "default sink");
    return true;
}

static void pulse_close(void *state) {
    pulse_state *s = state;
    s->free_stream(s->stream);
    rb_os_library_close(s->library);
}

/* The write itself blocks until the server has room: a period is always on offer. */
static bool pulse_wait(void *state, u32 *frames) {
    pulse_state *s = state;
    *frames = s->period_frames;
    return true;
}

static bool pulse_write(void *state, const f32 *samples, u32 count) {
    pulse_state *s = state;
    int          error = 0;
    if (s->write(s->stream, samples, (usize)count * s->channels * sizeof(f32), &error) < 0) {
        RB_LOG_ERROR("PulseAudio: write failed: %s", s->strerror(error));
        return false;
    }
    return true;
}

const rb_audio_backend RB_AUDIO_BACKEND_PULSE = {
    .name = "pulse",
    .state_size = sizeof(pulse_state),
    .open = pulse_open,
    .wait = pulse_wait,
    .write = pulse_write,
    .close = pulse_close,
};
