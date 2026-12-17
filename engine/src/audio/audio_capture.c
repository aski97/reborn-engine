/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the device was given, for audio.capture (ADR 0036, S1, T1). The audio
 * thread copies every block it writes into a ring of the last 10 s. A capture
 * is a request on the command ring: the audio thread copies the last frames
 * into `capture_out` before its next block and publishes the request's number;
 * the main thread waits for it. The main thread waits, never the audio thread.
 *
 * A request the main thread gave up on is still answered later, before any
 * newer one (the ring keeps their order), into the same buffer: so the buffer
 * is allocated once and freed only after the thread has stopped, and the main
 * thread reads it only once its own number is published.
 */
#include <reborn/core/assert.h>
#include <reborn/core/clock.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>

#include <math.h>
#include <stdatomic.h>
#include <string.h>

#include "audio/audio_state.h"
#include "audio/wav.h"

/* A second beyond the longest stall (rb_audio_stall): the thread is not answering. */
#define AUDIO_CAPTURE_TIMEOUT_NS (RB_AUDIO_STALL_MS_MAX * RB_NS_PER_MS + RB_NS_PER_S)

static usize audio_capture_bytes(u32 frames) {
    return (usize)frames * RB_AUDIO_CHANNELS * sizeof(f32);
}

/* How many of `count` frames from ring frame `at` come before the ring's end. */
static u32 audio_capture_before_end(u32 at, u32 count) {
    return count < RB_AUDIO_CAPTURE_FRAMES - at ? count : RB_AUDIO_CAPTURE_FRAMES - at;
}

void rb_audio_capture_record(rb_audio *audio, const f32 *samples, u32 count) {
    /* A write is at most a chunk: far less than the ring. */
    RB_ASSERT(count <= RB_AUDIO_CAPTURE_FRAMES);
    u32  at = (u32)(audio->capture_written % RB_AUDIO_CAPTURE_FRAMES);
    u32  first = audio_capture_before_end(at, count);
    f32 *ring = audio->capture_ring;
    memcpy(ring + (usize)at * RB_AUDIO_CHANNELS, samples, audio_capture_bytes(first));
    memcpy(ring, samples + (usize)first * RB_AUDIO_CHANNELS, audio_capture_bytes(count - first));
    audio->capture_written += count;
}

void rb_audio_capture_answer(rb_audio *audio, const rb_audio_capture_request *request) {
    u64        written = audio->capture_written;
    u32        frames = request->frames < written ? request->frames : (u32)written;
    u32        at = (u32)((written - frames) % RB_AUDIO_CAPTURE_FRAMES);
    u32        first = audio_capture_before_end(at, frames);
    const f32 *ring = audio->capture_ring;
    memcpy(audio->capture_out, ring + (usize)at * RB_AUDIO_CHANNELS, audio_capture_bytes(first));
    memcpy(audio->capture_out + (usize)first * RB_AUDIO_CHANNELS, ring,
           audio_capture_bytes(frames - first));
    audio->capture_copied = frames;
    /* Release: the frames and the count above are visible to whoever sees the number. */
    atomic_store_explicit(&audio->capture_answered, request->number, memory_order_release);
}

const f32 *rb_audio_capture(rb_audio *audio, u32 frames, u32 *copied) {
    RB_ASSERT(audio != NULL && copied != NULL && frames <= RB_AUDIO_CAPTURE_FRAMES);
    *copied = 0;
    if (audio->capture_out == NULL) {
        /* The heap: freed apart from the allocator the app gave, after the thread stops. */
        audio->capture_out =
            RB_ALLOC_ARRAY(rb_heap_allocator(), f32,
                           (usize)RB_AUDIO_CAPTURE_FRAMES * RB_AUDIO_CHANNELS, RB_MEMORY_TAG_AUDIO);
        if (audio->capture_out == NULL) {
            RB_LOG_ERROR("Audio: out of memory for a capture (%u s)", RB_AUDIO_CAPTURE_SECONDS);
            return NULL;
        }
    }
    u32 number = ++audio->capture_requests;
    if (number == 0) {
        number = ++audio->capture_requests; /* 0 is "none answered yet" */
    }
    rb_audio_command command = {.kind = RB_AUDIO_COMMAND_CAPTURE,
                                .capture = {.frames = frames, .number = number}};
    if (!rb_audio_queue_push(audio, &command)) {
        RB_LOG_ERROR("Audio: the command queue is full (%u), no capture",
                     RB_AUDIO_COMMAND_CAPACITY);
        return NULL;
    }
    u64 start = rb_time_now();
    while (atomic_load_explicit(&audio->capture_answered, memory_order_acquire) != number) {
        if (rb_time_now() - start > AUDIO_CAPTURE_TIMEOUT_NS) {
            RB_LOG_ERROR("Audio: the audio thread did not answer a capture in %.0f s",
                         rb_time_to_seconds(AUDIO_CAPTURE_TIMEOUT_NS));
            return NULL;
        }
        rb_time_sleep(RB_NS_PER_MS);
    }
    *copied = audio->capture_copied;
    return audio->capture_out;
}

bool rb_audio_capture_save(rb_audio *audio, const char *path, u32 frames,
                           rb_audio_capture_file *out) {
    RB_ASSERT(audio != NULL && path != NULL && out != NULL);
    *out = (rb_audio_capture_file){0};
    u32        copied = 0;
    const f32 *samples = rb_audio_capture(audio, frames, &copied);
    if (samples == NULL) {
        return false;
    }
    if (copied == 0) {
        RB_LOG_ERROR("Audio: nothing to capture, the device has not been written yet");
        return false;
    }
    usize size = rb_wav_float_size(copied, RB_AUDIO_CHANNELS);
    u8   *bytes = RB_ALLOC_ARRAY(rb_heap_allocator(), u8, size, RB_MEMORY_TAG_AUDIO);
    if (bytes == NULL) {
        RB_LOG_ERROR("Audio: out of memory for a capture's file (%zu bytes)", size);
        return false;
    }
    rb_wav_write_float(samples, copied, RB_AUDIO_CHANNELS, RB_AUDIO_SAMPLE_RATE, bytes);
    bool written = rb_file_write(path, bytes, size, NULL);
    RB_FREE_ARRAY(rb_heap_allocator(), bytes, u8, size, RB_MEMORY_TAG_AUDIO);
    if (!written) {
        return false;
    }
    f32 peak = 0.0f;
    for (usize i = 0; i < (usize)copied * RB_AUDIO_CHANNELS; ++i) {
        peak = fmaxf(peak, fabsf(samples[i]));
    }
    *out = (rb_audio_capture_file){.frames = copied, .peak = peak, .bytes = size};
    return true;
}
