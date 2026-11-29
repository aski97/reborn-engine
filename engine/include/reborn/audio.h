/*
 * Audio output (ADR 0036).
 *
 *   rb_audio *audio = rb_app_audio(app);
 *   rb_audio_set_test_tone(audio, 440.0f);   // an A, until set to 0
 *   rb_audio_stats stats = rb_audio_get_stats(audio);
 *   // stats.backend "wasapi", stats.underruns 0...
 *
 * The app starts audio from rb_app_config.audio and stops it after the game's
 * shutdown. A thread of its own, "audio", keeps the device's buffer full: it
 * waits until the device has room, computes the next block and writes it.
 * Without a device (none found, or lost while playing) a null backend takes the
 * blocks at the device's pace and drops them: the game never needs to check.
 * Samples are 32-bit floats, stereo, at 48 000 frames a second; the OS converts
 * them to the device's format.
 *
 * Every function is for the main thread.
 */
#ifndef RB_AUDIO_H
#define RB_AUDIO_H

#include <reborn/defines.h>

typedef struct rb_audio rb_audio;

/* The engine's format, whatever the device's (D1). */
#define RB_AUDIO_SAMPLE_RATE 48000u
#define RB_AUDIO_CHANNELS    2u

/* The device's buffer when the config says 0 (E1), and the range a config may ask for. */
#define RB_AUDIO_LATENCY_MS_DEFAULT 30u
#define RB_AUDIO_LATENCY_MS_MIN     10u
#define RB_AUDIO_LATENCY_MS_MAX     500u

/* Longest device name kept, the '\0' included; longer ones are cut. */
#define RB_AUDIO_DEVICE_NAME_MAX 64u

/* Fields added later default to zero. */
typedef struct rb_audio_config {
    /*
     * NULL: the platform's backends in order ("wasapi" on Windows, "pulse" on
     * Linux), then "null". A name: that backend, then "null". "null": silent.
     */
    const char *backend;
    /* The device's buffer in milliseconds: 0 is RB_AUDIO_LATENCY_MS_DEFAULT; MIN..MAX. */
    u32 latency_ms;
} rb_audio_config;

typedef struct rb_audio_stats {
    /* "wasapi", "pulse" or "null"; "" until the audio thread has opened one. */
    const char *backend;
    /* As the OS names it; "" for the null backend. */
    char device[RB_AUDIO_DEVICE_NAME_MAX];
    u32  sample_rate;
    u32  channels;
    u32  buffer_frames;  /* the device's buffer, as granted: the latency the engine adds */
    u64  frames;         /* written since the start, by every backend together */
    u64  writes;         /* blocks written: about 100 a second with 10 ms periods */
    u32  underruns;      /* writes that found the device's buffer empty */
    f64  longest_gap_ms; /* the longest time between two writes */
    u32  devices_lost;
    bool retrying; /* a device was lost: the null backend plays, the real ones are retried */
    f32  peak;     /* the loudest sample of the last block, 0..1 */
    f32  tone_hz;  /* the test tone asked for; 0: off */
} rb_audio_stats;

/*
 * A snapshot: the audio thread keeps counting while it is read. The backend
 * and device are the ones the app last heard of, at most a frame late.
 */
RB_API rb_audio_stats rb_audio_get_stats(const rb_audio *audio);

/* What the ear hears: rb_audio_set_test_tone clamps to it. */
#define RB_AUDIO_TONE_HZ_MIN 20.0f
#define RB_AUDIO_TONE_HZ_MAX 20000.0f

/*
 * A sine wave at `hz`, at a fifth of full scale, until 0 turns it off. Faded in
 * and out over 5 ms: a sound that starts or stops at full amplitude clicks.
 * What plays until the mixer exists; `hz` is clamped to TONE_HZ_MIN..MAX.
 */
RB_API void rb_audio_set_test_tone(rb_audio *audio, f32 hz);

#define RB_AUDIO_STALL_MS_MAX 1000u

/*
 * The audio thread sleeps `ms` milliseconds (at most STALL_MS_MAX) before its next
 * write, once: longer than the buffer, the device runs dry, the click is heard
 * and the underrun counted. For the sandbox and tests.
 */
RB_API void rb_audio_stall(rb_audio *audio, u32 ms);

#endif /* RB_AUDIO_H */
