/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The PulseAudio backend, through its asynchronous API: the connection and the
 * stream live in a main loop that the audio thread runs while it waits, so every
 * wait for the server has a limit, even when it is alive but no longer answers.
 * PipeWire servers speak the same protocol (pipewire-pulse), and so does WSLg.
 * The library is opened at run time: without it, or without a server, the engine
 * runs silent instead of refusing to start.
 */
#include "audio/audio_backend.h"
#include "core/os/os_library.h"

#include <reborn/core/clock.h>
#include <reborn/core/log.h>

#include <stdio.h>

#include <pulse/context.h>
#include <pulse/error.h>
#include <pulse/mainloop.h>
#include <pulse/stream.h>

#define PULSE_LIBRARY "libpulse.so.0"

/* What one wait may take: the audio thread looks for a quit in between. */
#define PULSE_WAIT_NS (100u * RB_NS_PER_MS)

/*
 * Without an answer, or without room for a frame, for this long: the server no
 * longer plays. Far beyond what a loaded machine or a sink being changed takes.
 */
#define PULSE_SILENCE_NS (2u * RB_NS_PER_S)

/* The functions taken from the library: what they return, their names after "pa_", what they take.
 */
#define PULSE_FUNCTIONS(X)                                                                         \
    X(const char *, strerror, (int))                                                               \
    X(pa_mainloop *, mainloop_new, (void))                                                         \
    X(void, mainloop_free, (pa_mainloop *))                                                        \
    X(pa_mainloop_api *, mainloop_get_api, (pa_mainloop *))                                        \
    X(int, mainloop_prepare, (pa_mainloop *, int))                                                 \
    X(int, mainloop_poll, (pa_mainloop *))                                                         \
    X(int, mainloop_dispatch, (pa_mainloop *))                                                     \
    X(pa_context *, context_new, (pa_mainloop_api *, const char *))                                \
    X(int, context_connect,                                                                        \
      (pa_context *, const char *, pa_context_flags_t, const pa_spawn_api *))                      \
    X(pa_context_state_t, context_get_state, (const pa_context *))                                 \
    X(int, context_errno, (const pa_context *))                                                    \
    X(void, context_disconnect, (pa_context *))                                                    \
    X(void, context_unref, (pa_context *))                                                         \
    X(pa_stream *, stream_new,                                                                     \
      (pa_context *, const char *, const pa_sample_spec *, const pa_channel_map *))                \
    X(int, stream_connect_playback,                                                                \
      (pa_stream *, const char *, const pa_buffer_attr *, pa_stream_flags_t, const pa_cvolume *,   \
       pa_stream *))                                                                               \
    X(pa_stream_state_t, stream_get_state, (const pa_stream *))                                    \
    X(const pa_buffer_attr *, stream_get_buffer_attr, (pa_stream *))                               \
    X(const char *, stream_get_device_name, (const pa_stream *))                                   \
    X(size_t, stream_writable_size, (const pa_stream *))                                           \
    X(int, stream_write,                                                                           \
      (pa_stream *, const void *, size_t, pa_free_cb_t, int64_t, pa_seek_mode_t))                  \
    X(int, stream_disconnect, (pa_stream *))                                                       \
    X(void, stream_unref, (pa_stream *))

/* A type written wrong above would be undefined behavior at the first call: the headers check. */
#define PULSE_CHECK(result, name, parameters)                                                      \
    _Static_assert(_Generic(&pa_##name, result(*) parameters: 1, default: 0),                      \
                   "pa_" #name " is declared otherwise");
PULSE_FUNCTIONS(PULSE_CHECK)
#undef PULSE_CHECK

typedef struct pulse_functions {
#define PULSE_MEMBER(result, name, parameters) result(*name) parameters;
    PULSE_FUNCTIONS(PULSE_MEMBER)
#undef PULSE_MEMBER
} pulse_functions;

typedef struct pulse_state {
    rb_os_library  *library;
    pulse_functions pa;
    pa_mainloop    *loop;
    pa_context     *context; /* the connection to the server */
    pa_stream      *stream;
    u32             frame_bytes;
    u64             silent_since; /* when a wait first found no room; 0: there was some */
} pulse_state;

/* False when the library lacks one of the functions. */
static bool pulse_load(pulse_state *s) {
#define PULSE_LOAD(result, name, parameters)                                                       \
    s->pa.name = (result(*) parameters)rb_os_library_symbol(s->library, "pa_" #name);              \
    if (s->pa.name == NULL) {                                                                      \
        RB_LOG_ERROR("PulseAudio: %s lacks pa_%s", PULSE_LIBRARY, #name);                          \
        return false;                                                                              \
    }
    PULSE_FUNCTIONS(PULSE_LOAD)
#undef PULSE_LOAD
    return true;
}

/* ============================================================================
 * Waiting
 * ========================================================================== */

/*
 * Sends what is queued and takes in what the server sent, sleeping at most
 * `ns` until something comes. False when the loop itself fails.
 */
static bool pulse_run(pulse_state *s, u64 ns) {
    return s->pa.mainloop_prepare(s->loop, (int)(ns / RB_NS_PER_US)) >= 0 &&
           s->pa.mainloop_poll(s->loop) >= 0 && s->pa.mainloop_dispatch(s->loop) >= 0;
}

/* Frames the server has room for. Not for a stream that failed: its size is an error's. */
static u32 pulse_room(const pulse_state *s) {
    return (u32)(s->pa.stream_writable_size(s->stream) / s->frame_bytes);
}

/* False once the server refused, left, or ended the stream. */
static bool pulse_is_alive(const pulse_state *s) {
    return PA_CONTEXT_IS_GOOD(s->pa.context_get_state(s->context)) &&
           (s->stream == NULL || PA_STREAM_IS_GOOD(s->pa.stream_get_state(s->stream)));
}

static bool pulse_is_connected(const pulse_state *s) {
    return s->pa.context_get_state(s->context) == PA_CONTEXT_READY;
}

static bool pulse_is_stream_ready(const pulse_state *s) {
    return s->pa.stream_get_state(s->stream) == PA_STREAM_READY;
}

static bool pulse_has_room(const pulse_state *s) {
    return pulse_room(s) > 0;
}

/* One step of the open: until `done`, a failure, the limit, or a quit. */
static bool pulse_wait_until(pulse_state       *s, bool (*done)(const pulse_state *),
                             const atomic_bool *quit) {
    u64 start = rb_time_now();
    while (pulse_is_alive(s)) {
        if (done(s)) {
            return true;
        }
        if (rb_time_now() - start >= PULSE_SILENCE_NS ||
            atomic_load_explicit(quit, memory_order_relaxed) || !pulse_run(s, PULSE_WAIT_NS)) {
            return false;
        }
    }
    return false;
}

/* ============================================================================
 * The backend
 * ========================================================================== */

/* Also what an open left halfway. Nothing here waits for the server. */
static void pulse_close(void *state) {
    pulse_state *s = state;
    if (s->stream != NULL) {
        s->pa.stream_disconnect(s->stream);
        s->pa.stream_unref(s->stream);
    }
    if (s->context != NULL) {
        s->pa.context_disconnect(s->context);
        s->pa.context_unref(s->context);
    }
    if (s->loop != NULL) {
        s->pa.mainloop_free(s->loop);
    }
    rb_os_library_close(s->library);
}

static bool pulse_write(void *state, const f32 *samples, u32 count) {
    pulse_state *s = state;
    /* Copied by the library, sent by the next wait. */
    if (s->pa.stream_write(s->stream, samples, (usize)count * s->frame_bytes, NULL, 0,
                           PA_SEEK_RELATIVE) < 0) {
        RB_LOG_ERROR("PulseAudio: write failed: %s",
                     s->pa.strerror(s->pa.context_errno(s->context)));
        return false;
    }
    return true;
}

/*
 * Where the system lets clients start a server that is not running, the library
 * does it here, and blocks until that program ends: the one wait without a limit
 * of ours. Forbidding it would leave such a system without sound.
 */
static bool pulse_connect(pulse_state *s, const atomic_bool *quit) {
    s->loop = s->pa.mainloop_new();
    if (s->loop == NULL) {
        return false;
    }
    s->context = s->pa.context_new(s->pa.mainloop_get_api(s->loop), "Reborn Engine");
    return s->context != NULL &&
           s->pa.context_connect(s->context, NULL, PA_CONTEXT_NOFLAGS, NULL) >= 0 &&
           pulse_wait_until(s, pulse_is_connected, quit);
}

static bool pulse_open_stream(pulse_state *s, const rb_audio_open_desc *desc) {
    pa_sample_spec spec = {
        .format = PA_SAMPLE_FLOAT32LE, .rate = desc->sample_rate, .channels = (u8)desc->channels};
    /*
     * tlength is the buffer the server keeps filled for us: the latency.
     * (uint32_t)-1 leaves a field to the server.
     */
    pa_buffer_attr attr = {.maxlength = (uint32_t)-1,
                           .tlength = desc->buffer_frames * s->frame_bytes,
                           .prebuf = (uint32_t)-1,
                           .minreq = desc->period_frames * s->frame_bytes,
                           .fragsize = (uint32_t)-1};
    s->stream = s->pa.stream_new(s->context, "game", &spec, NULL);
    /* ADJUST_LATENCY: tlength is the whole way to the speakers, the sink's own buffer included. */
    return s->stream != NULL &&
           s->pa.stream_connect_playback(s->stream, NULL, &attr, PA_STREAM_ADJUST_LATENCY, NULL,
                                         NULL) >= 0 &&
           pulse_wait_until(s, pulse_is_stream_ready, desc->quit);
}

/* A buffer of silence: playback starts once the server holds most of it. */
static bool pulse_prime(pulse_state *s) {
    static const f32 silence[1024] = {0};
    u32              chunk = (u32)sizeof(silence) / s->frame_bytes;
    for (u32 left = pulse_room(s); left > 0;) {
        u32 count = left < chunk ? left : chunk;
        if (!pulse_write(s, silence, count)) {
            return false;
        }
        left -= count;
    }
    return true;
}

/*
 * Until the server has played some of the silence. A suspended sink takes the
 * stream and the silence, then nothing: on a retry it would be back, and lost
 * again, every few seconds. The first open goes on with it, as it is never tried
 * again: the device may only be slow to wake.
 */
static bool pulse_wait_playing(pulse_state *s, const rb_audio_open_desc *desc) {
    return pulse_wait_until(s, pulse_has_room, desc->quit) || (!desc->retry && pulse_is_alive(s));
}

static bool pulse_open(void *state, const rb_audio_open_desc *desc, rb_audio_device_info *info) {
    pulse_state *s = state;
    s->frame_bytes = desc->channels * (u32)sizeof(f32);
    /* Logs a missing library, a retry or not: a retry follows an open that found it. */
    s->library = rb_os_library_open(PULSE_LIBRARY);
    if (s->library == NULL) {
        return false;
    }
    if (!pulse_load(s)) {
        rb_os_library_close(s->library);
        return false;
    }
    if (!pulse_connect(s, desc->quit) || !pulse_open_stream(s, desc) || !pulse_prime(s) ||
        !pulse_wait_playing(s, desc)) {
        /* Given up for a quit: not the server's failure. */
        bool quit = atomic_load_explicit(desc->quit, memory_order_relaxed);
        if (!desc->retry && !quit) {
            int error = s->context != NULL ? s->pa.context_errno(s->context) : PA_OK;
            RB_LOG_ERROR("PulseAudio: cannot open a stream: %s",
                         error != PA_OK ? s->pa.strerror(error) : "the server does not answer");
        }
        pulse_close(s);
        return false;
    }
    info->buffer_frames = s->pa.stream_get_buffer_attr(s->stream)->tlength / s->frame_bytes;
    snprintf(info->name, sizeof(info->name), "%s", s->pa.stream_get_device_name(s->stream));
    return true;
}

static bool pulse_wait(void *state, u32 *frames) {
    pulse_state *s = state;
    u64          start = rb_time_now();
    u64          now = start;
    while (pulse_is_alive(s)) {
        *frames = pulse_room(s);
        if (*frames > 0) {
            s->silent_since = 0;
            return true;
        }
        if (now - start >= PULSE_WAIT_NS) {
            /* Since a wait without room, not since the last write: a stall of ours is no loss. */
            if (s->silent_since == 0) {
                s->silent_since = start;
            }
            if (now - s->silent_since < PULSE_SILENCE_NS) {
                return true;
            }
            RB_LOG_ERROR("PulseAudio: the server has not played for %.0f s",
                         rb_time_to_seconds(now - s->silent_since));
            return false;
        }
        if (!pulse_run(s, PULSE_WAIT_NS - (now - start))) {
            break;
        }
        now = rb_time_now();
    }
    RB_LOG_ERROR("PulseAudio: the stream ended: %s",
                 s->pa.strerror(s->pa.context_errno(s->context)));
    return false;
}

const rb_audio_backend RB_AUDIO_BACKEND_PULSE = {
    .name = RB_STRING("pulse"),
    .state_size = sizeof(pulse_state),
    .open = pulse_open,
    .wait = pulse_wait,
    .write = pulse_write,
    .close = pulse_close,
};
