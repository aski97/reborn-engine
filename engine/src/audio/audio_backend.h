/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What an audio backend is: a table of functions the audio thread calls, the
 * same for every OS API. The thread does not know which backend runs: a new one
 * is a file with its table and a line in the list (rb_audio_platform_backends).
 *
 * Every function runs on the audio thread. A backend may not allocate from the
 * engine's allocators (main thread only): its state lives in `state_size` bytes
 * the main thread set aside at startup, zeroed before each open. The OS libraries
 * allocate for themselves.
 */
#ifndef RB_AUDIO_AUDIO_BACKEND_H
#define RB_AUDIO_AUDIO_BACKEND_H

#include <reborn/audio/audio.h>

#include <stdatomic.h>

typedef struct rb_audio_open_desc {
    u32 sample_rate; /* the engine's: RB_AUDIO_SAMPLE_RATE */
    u32 channels;
    u32 buffer_frames; /* to ask for: the latency */
    u32 period_frames; /* how much a write takes, where the API lets us choose */
    /*
     * After a lost device: failures are expected, not logged, and one is a device
     * that opens but does not play yet.
     */
    bool retry;
    /* Set when the thread must end: an open that waits for an answer gives up. */
    const atomic_bool *quit;
} rb_audio_open_desc;

/* What open reports back. */
typedef struct rb_audio_device_info {
    u32  buffer_frames;                  /* granted, as of the open; every write fills it */
    char name[RB_AUDIO_DEVICE_NAME_MAX]; /* a C string: it crosses threads by copy */
} rb_audio_device_info;

typedef struct rb_audio_backend {
    rb_string name; /* in the config, the stats and the log */
    usize     state_size;
    /*
     * Opens the default device into `state` (zeroed, state_size bytes) and
     * starts it, primed with silence. False when there is no device or it
     * refused the format: logged unless `desc->retry`; `state` is then unused.
     * Each answer it needs is waited for a couple of seconds at most.
     */
    bool (*open)(void *state, const rb_audio_open_desc *desc, rb_audio_device_info *info);
    /*
     * Blocks until frames can be written, at most about 100 ms (the thread must
     * notice a quit), and stores how many in *frames (0 after a timeout). False:
     * the device is lost (logged); close follows.
     */
    bool (*wait)(void *state, u32 *frames);
    /* `count` interleaved frames, at most what wait offered, without blocking. False: as wait's. */
    bool (*write)(void *state, const f32 *samples, u32 count);
    /* Stops and releases the device, after a successful open only. */
    void (*close)(void *state);
} rb_audio_backend;

/* Always there, on every platform: the device simulated on the clock (null/null_audio.c). */
extern const rb_audio_backend RB_AUDIO_BACKEND_NULL;

/* The OS's backends, best first, without the null one: each in its folder here. */
u32 rb_audio_platform_backends(const rb_audio_backend *const **out);

#endif /* RB_AUDIO_AUDIO_BACKEND_H */
