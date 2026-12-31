/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The audio system's state, shared by its two halves: audio.c, the audio thread
 * and its device, and audio_sounds.c, the sounds and the requests the main
 * thread makes. Each field says which thread writes it; what both threads touch
 * is an atomic or a ring.
 *
 * The requests' protocol: the main thread queues plays, stops, volumes, releases
 * and captures on `commands`; the audio thread takes them before each block. A
 * release is answered on `release_answers` once no voice reads the sound's
 * memory any more, and only then does the main thread free it. A capture is
 * answered by its number in `capture_answered` (audio_capture.c).
 */
#ifndef RB_AUDIO_AUDIO_STATE_H
#define RB_AUDIO_AUDIO_STATE_H

#include <reborn/audio/audio.h>
#include <reborn/core/memory.h>
#include <reborn/core/thread.h>

#include <stdatomic.h>

#include "audio/audio_backend.h"
#include "audio/audio_internal.h"
#include "audio/audio_mixer.h"
#include "audio/audio_tone.h"
#include "core/containers/handle_pool.h"
#include "core/containers/spsc_ring.h"

/* The platform's backends, or the forced one, then the null one. */
#define RB_AUDIO_MAX_BACKENDS 8u
/* Frames computed at once: a write larger than this goes in pieces. 8 KiB in stereo float. */
#define RB_AUDIO_CHUNK_FRAMES 1024u
/* Openings and losses waiting for the main thread, which takes them every frame. */
#define RB_AUDIO_EVENT_CAPACITY 8u
/* Requests waiting for the audio thread, which takes them about every 10 ms. */
#define RB_AUDIO_COMMAND_CAPACITY 256u

/* What the audio thread tells the main thread: the device that plays now. */
typedef struct rb_audio_event {
    u32  backend; /* index in rb_audio.backends */
    u32  buffer_frames;
    bool retrying;
    char device[RB_AUDIO_DEVICE_NAME_MAX];
} rb_audio_event;

typedef enum rb_audio_command_kind {
    RB_AUDIO_COMMAND_PLAY,
    RB_AUDIO_COMMAND_STOP,
    RB_AUDIO_COMMAND_VOICE_GAIN,
    RB_AUDIO_COMMAND_GROUP_GAIN,
    RB_AUDIO_COMMAND_RELEASE, /* answered once no voice reads the sound */
    RB_AUDIO_COMMAND_CAPTURE, /* answered once the frames are copied */
} rb_audio_command_kind;

/* The last `frames` frames into `capture_out`, answered with `number`. */
typedef struct rb_audio_capture_request {
    u32 frames;
    u32 number;
} rb_audio_capture_request;

/* A gain to reach in `frames` frames. */
typedef struct rb_audio_gain_request {
    u32 target; /* a voice's number, or a group */
    f32 gain;   /* unused by a stop: silence */
    u32 frames;
} rb_audio_gain_request;

/* What the main thread asks the mixer for: the field of its kind. */
typedef struct rb_audio_command {
    rb_audio_command_kind kind;
    union {
        rb_audio_mixer_play_desc play;
        rb_audio_gain_request    gain;    /* STOP, VOICE_GAIN, GROUP_GAIN */
        u32                      sound;   /* RELEASE */
        rb_audio_capture_request capture; /* CAPTURE */
    };
} rb_audio_command;

/* A sound's memory, from the heap: `samples`, or a QOA file as it is. */
typedef struct rb_audio_sound_data {
    f32  *samples; /* frames * channels, from rb_audio_samples_alloc */
    u8   *qoa;     /* from rb_audio_qoa_copy */
    usize qoa_size;
    u32   frames;
    u32   channels;
} rb_audio_sound_data;

/* A sound, on the main thread. */
typedef struct rb_audio_sound {
    u32                 id; /* its handle; 0: the slot is free */
    rb_audio_sound_data data;
    bool destroyed;      /* its handle is invalid; the audio thread may still read the data */
    bool release_queued; /* false after a destroy that met a full queue: rb_audio_update retries */
    rb_string name;      /* in name_data */
    char      name_data[RB_SOUND_NAME_MAX];
    /* The file it was loaded from: rate, bits, float. Zero for samples the game made. */
    u32  source_rate;
    u32  source_bits;
    bool source_float;
} rb_audio_sound;

/* A group's volume as the game last asked for it, on the main thread. */
typedef struct rb_audio_group {
    f32  volume_db;
    u32  frames;  /* to get there */
    bool waiting; /* it met a full queue: rb_audio_update sends it again */
} rb_audio_group;

struct rb_audio {
    rb_allocator            allocator;
    const rb_audio_backend *backends[RB_AUDIO_MAX_BACKENDS]; /* best first, the null one last */
    u32                     backend_count;
    u32                     latency_ms;
    u64                     retry_ns;
    void                   *device_state; /* the largest backend's state_size */
    usize                   device_state_size;
    rb_thread              *thread;

    /* Main thread to audio thread. Relaxed: each is one value, nothing else rides on it. */
    atomic_bool  quit;
    _Atomic(f32) tone_hz;
    _Atomic(u32) stall_ms;
    _Atomic(f32) master_gain;
    /* The requests: the ring keeps their order and publishes each one whole. */
    rb_spsc_ring     commands;
    rb_audio_command command_slots[RB_AUDIO_COMMAND_CAPACITY];

    /* Audio thread to main thread: counters (relaxed, for display) and rings. */
    _Atomic(u64) frames;
    _Atomic(u64) writes;
    _Atomic(u32) underruns;
    _Atomic(u32) devices_lost;
    _Atomic(u64) longest_gap_ns;
    _Atomic(f32) peak;
    _Atomic(u32) voices;
    _Atomic(u32) voices_taken;
    _Atomic(u32) voices_dropped;
    _Atomic(u64) clipped;
    /* Each voice's sound (0: free) and how it plays, for rb_audio_get_voices. */
    _Atomic(u32)   voice_sound[RB_AUDIO_MAX_VOICES];
    _Atomic(u32)   voice_position[RB_AUDIO_MAX_VOICES];
    atomic_bool    voice_loop[RB_AUDIO_MAX_VOICES];
    _Atomic(u32)   voice_group[RB_AUDIO_MAX_VOICES];
    _Atomic(f32)   voice_gain[RB_AUDIO_MAX_VOICES]; /* its own, without the group's */
    rb_spsc_ring   events;
    rb_audio_event event_slots[RB_AUDIO_EVENT_CAPACITY];
    /* Sounds whose samples may be freed. Never full: a sound is released once. */
    rb_spsc_ring release_answers;
    u32          release_answer_slots[RB_AUDIO_MAX_SOUNDS];
    /* The last capture done (release): `capture_copied` and `capture_out` are then complete. */
    _Atomic(u32) capture_answered;
    u32          capture_copied; /* written before capture_answered */
    /* Written by the audio thread while a capture is asked for: allocated once, never moved. */
    f32 *capture_out;

    /* The main thread's own: the device it last heard of, the sounds, the requests. */
    rb_string      backend_name;
    rb_string      device; /* in device_data */
    char           device_data[RB_AUDIO_DEVICE_NAME_MAX];
    u32            buffer_frames;
    bool           retrying;
    rb_handle_pool sound_pool;
    u16            sound_generations[RB_AUDIO_MAX_SOUNDS];
    u32            sound_free[RB_AUDIO_MAX_SOUNDS];
    rb_audio_sound sounds[RB_AUDIO_MAX_SOUNDS];
    u32            sounds_alive;
    u32            next_voice;
    u32            commands_dropped;
    bool           queue_full; /* logged once until the queue takes a command again */
    f32            volume_db;
    rb_audio_group groups[RB_AUDIO_MAX_GROUPS];
    u32            capture_requests; /* the last capture's number */

    /* The audio thread's own. */
    rb_audio_tone  tone;
    rb_audio_mixer mixer;
    u32            pending_releases[RB_AUDIO_MAX_SOUNDS]; /* sounds whose voices still fade */
    u32            pending_release_count;
    f32            chunk[RB_AUDIO_CHUNK_FRAMES * RB_AUDIO_CHANNELS];
    f32           *capture_ring;    /* RB_AUDIO_CAPTURE_FRAMES frames, allocated at startup */
    u64            capture_written; /* frames copied into it so far */
};

/* audio_sounds.c, on the main thread: at startup, once a frame, after the thread stopped. */
void rb_audio_sounds_init(rb_audio *audio);
void rb_audio_sounds_update(rb_audio *audio);
void rb_audio_sounds_free_all(rb_audio *audio);

/* False when the queue is full: too many requests within a block, or a stuck audio thread. */
bool rb_audio_queue_push(rb_audio *audio, const rb_audio_command *command);

/* audio_capture.c, on the audio thread: after each write, and for each capture asked for. */
void rb_audio_capture_record(rb_audio *audio, const f32 *samples, u32 count);
void rb_audio_capture_answer(rb_audio *audio, const rb_audio_capture_request *request);

/* A sound's samples: frames * channels floats from the heap, the block a sound owns. */
f32 *rb_audio_samples_alloc(u32 frames, u32 channels);
void rb_audio_samples_free(f32 *samples, u32 frames, u32 channels);

/* The format a loaded sound came from (rb_sound_info's source fields); zero: made from samples. */
typedef struct rb_audio_sound_source {
    u32  rate;
    u32  bits;
    bool is_float;
} rb_audio_sound_source;

/* A QOA file's bytes in a block a sound can own; NULL when out of memory. */
u8 *rb_audio_qoa_copy(const u8 *bytes, usize size);

/*
 * A new sound that takes `data` (finite samples, or a file rb_qoa_parse accepted,
 * at RB_AUDIO_SAMPLE_RATE) as its own, without a copy. On failure (logged) it is
 * freed and the handle is zero.
 */
rb_sound rb_audio_sound_adopt(rb_audio *audio, const rb_audio_sound_data *data, rb_string name,
                              rb_audio_sound_source source);

#endif /* RB_AUDIO_AUDIO_STATE_H */
