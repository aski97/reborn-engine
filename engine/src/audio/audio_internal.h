/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The audio system's engine-side entry points, main thread only: the app starts
 * it, updates it once a frame and stops it; tests start it with backends of
 * their own.
 */
#ifndef RB_AUDIO_AUDIO_INTERNAL_H
#define RB_AUDIO_AUDIO_INTERNAL_H

#include <reborn/audio/audio.h>
#include <reborn/core/clock.h>
#include <reborn/core/memory.h>

#include "audio/audio_backend.h"

/* What the device was given, kept for audio.capture: the last 10 s, 3.8 MB. */
#define RB_AUDIO_CAPTURE_SECONDS 10u
#define RB_AUDIO_CAPTURE_FRAMES  (RB_AUDIO_CAPTURE_SECONDS * RB_AUDIO_SAMPLE_RATE)

/* After a lost device, how long until the real ones are tried again, each time. */
#define RB_AUDIO_RETRY_NS_DEFAULT (2u * RB_NS_PER_S)

/* What the app never changes and tests do. Fields added later default to zero. */
typedef struct rb_audio_startup_desc {
    /* NULL: the platform's (rb_audio_platform_backends). The null backend is always added last. */
    const rb_audio_backend *const *backends;
    u32                            backend_count;
    u64                            retry_ns; /* 0: RB_AUDIO_RETRY_NS_DEFAULT */
} rb_audio_startup_desc;

/*
 * False (logged) for a latency out of range or a backend's name that is neither
 * in the platform's list nor "null". Not asserted: the values may come from a
 * settings file.
 */
bool rb_audio_config_validate(const rb_audio_config *config);

/*
 * Starts the audio thread, which opens the first backend that works (the
 * null one at worst): returns before the device is open. NULL on failure
 * (logged): out of memory, the thread refused, a backend name not in the list.
 * `desc` may be NULL.
 */
rb_audio *rb_audio_startup(rb_allocator allocator, const rb_audio_config *config,
                           const rb_audio_startup_desc *desc);

/* Once a frame: what the audio thread reported (a device opened, a device lost). */
void rb_audio_update(rb_audio *audio);

/*
 * The last `frames` frames the device was given (at most
 * RB_AUDIO_CAPTURE_FRAMES, stereo), copied by the audio thread at its next block
 * while this waits: a block or two. *copied is fewer when audio has not run
 * that long. The samples stay valid until the next capture. NULL (logged) when
 * out of memory, the queue is full or the audio thread does not answer.
 */
const f32 *rb_audio_capture(rb_audio *audio, u32 frames, u32 *copied);

/* What rb_audio_capture_save wrote. */
typedef struct rb_audio_capture_file {
    u32   frames;
    f32   peak; /* the largest magnitude, either channel */
    usize bytes;
} rb_audio_capture_file;

/*
 * rb_audio_capture's frames saved at `path` as a WAV of 32-bit float, written
 * whole or not at all. False (logged) when the capture fails, nothing has
 * played yet or the file cannot be written.
 */
bool rb_audio_capture_save(rb_audio *audio, const char *path, u32 frames,
                           rb_audio_capture_file *out);

/* Stops the thread, which closes its device, and frees everything. NULL does nothing. */
void rb_audio_shutdown(rb_audio *audio);

#endif /* RB_AUDIO_AUDIO_INTERNAL_H */
