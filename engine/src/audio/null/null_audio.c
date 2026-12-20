/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The null backend: a device simulated on the clock. It plays `sample_rate`
 * frames a second from a buffer as long as the config asks, so the audio thread
 * waits, writes and counts underruns exactly as with a real device; the frames
 * are dropped. Clock and sleep only: the same on every OS.
 */
#include "audio/audio_backend.h"

#include <reborn/core/clock.h>

typedef struct audio_null_state {
    u32 sample_rate;
    u32 buffer_frames;
    u32 period_frames;
    u64 start;   /* the clock's time of frame 0 */
    u64 written; /* frames handed over since `start`, the priming silence included */
} audio_null_state;

/* Split in whole seconds and the rest: ns * rate alone would overflow after 106 hours. */
static u64 null_frames_at(const audio_null_state *s, u64 ns) {
    return ns / RB_NS_PER_S * s->sample_rate + ns % RB_NS_PER_S * s->sample_rate / RB_NS_PER_S;
}

static u64 null_ns_of(const audio_null_state *s, u64 frames) {
    return frames / s->sample_rate * RB_NS_PER_S +
           frames % s->sample_rate * RB_NS_PER_S / s->sample_rate;
}

static bool null_open(void *state, const rb_audio_open_desc *desc, rb_audio_device_info *info) {
    audio_null_state *s = state;
    s->sample_rate = desc->sample_rate;
    s->buffer_frames = desc->buffer_frames;
    /*
     * At most half the buffer: at the shortest latency a period is as long as the
     * whole buffer, and waiting for all of it to be free means running dry.
     */
    u32 half = s->buffer_frames / 2;
    s->period_frames = desc->period_frames < half ? desc->period_frames : half;
    s->start = rb_time_now();
    s->written = s->buffer_frames; /* primed with silence, as the real devices are */
    info->buffer_frames = s->buffer_frames;
    info->name[0] = '\0';
    return true;
}

static bool null_wait(void *state, u32 *frames) {
    audio_null_state *s = state;
    for (u32 attempt = 0; attempt < 2; ++attempt) {
        u64 now = rb_time_now();
        u64 played = null_frames_at(s, now - s->start);
        /* Ran dry: a real device plays silence meanwhile, and what it missed is gone. */
        if (played > s->written) {
            s->written = played;
        }
        u64 room = s->buffer_frames - (s->written - played);
        if (room >= s->period_frames || attempt == 1) {
            *frames = (u32)room;
            return true;
        }
        /* Asleep until a period is free: the moment frame `written - buffer + period` plays. */
        u64 wake = s->start + null_ns_of(s, s->written - s->buffer_frames + s->period_frames);
        rb_time_sleep(wake > now ? wake - now : 0);
    }
    return true;
}

static bool null_write(void *state, const f32 *samples, u32 count) {
    (void)samples;
    audio_null_state *s = state;
    s->written += count;
    return true;
}

static void null_close(void *state) {
    (void)state;
}

const rb_audio_backend RB_AUDIO_BACKEND_NULL = {
    .name = RB_STRING("null"),
    .state_size = sizeof(audio_null_state),
    .open = null_open,
    .wait = null_wait,
    .write = null_write,
    .close = null_close,
};
