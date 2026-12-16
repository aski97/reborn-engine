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
 * them to the device's format. What plays: the sounds' voices, mixed (below),
 * and a test tone.
 *
 * Every function is for the main thread.
 */
#ifndef RB_AUDIO_AUDIO_H
#define RB_AUDIO_AUDIO_H

#include <reborn/core/defines.h>
#include <reborn/core/file.h>

typedef struct rb_audio rb_audio;

/* The engine's format, whatever the device's (D1). */
#define RB_AUDIO_SAMPLE_RATE 48000u
#define RB_AUDIO_CHANNELS    2u

/* The device's buffer when the config says 0 (E1), and the range a config may ask for. */
#define RB_AUDIO_LATENCY_MS_DEFAULT 30u
#define RB_AUDIO_LATENCY_MS_MIN     10u
#define RB_AUDIO_LATENCY_MS_MAX     500u

/* Longest device name kept, the '\0' included; longer ones are cut, at a UTF-8 character. */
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
    /* The mixer. */
    u32 sounds;           /* alive: created and not destroyed */
    u32 voices;           /* playing, as of the last block */
    u32 voices_taken;     /* voices cut to make room for a new one */
    u32 voices_dropped;   /* new voices with no room: every voice looped */
    u32 commands_dropped; /* plays and stops lost to a full queue (the audio thread stalled) */
    u64 clipped;          /* samples beyond -1..1 after the master, clamped: heard as distortion */
    f32 volume_db;        /* the master volume asked for */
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
 * Summed with the voices, under the master volume: it checks that sound comes
 * out in any game, without assets. `hz` is clamped to TONE_HZ_MIN..MAX.
 */
RB_API void rb_audio_set_test_tone(rb_audio *audio, f32 hz);

#define RB_AUDIO_STALL_MS_MAX 1000u

/*
 * The audio thread sleeps `ms` milliseconds (at most STALL_MS_MAX) before its next
 * write, once: longer than the buffer, the device runs dry, the click is heard
 * and the underrun counted. For the sandbox and tests.
 */
RB_API void rb_audio_stall(rb_audio *audio, u32 ms);

/* ============================================================================
 * The mixer: sounds and voices
 *
 * A sound is samples in memory; a voice is a sound playing. The voices are
 * summed, each times its volume, the sum times the master volume:
 *
 *   rb_sound bounce = rb_audio_create_sound(
 *       audio, &(rb_sound_desc){.samples = samples, .frames = 4800, .channels = 1,
 *                               .name = "bounce"});
 *   rb_audio_play_sound(audio, bounce, NULL);                              // as recorded, once
 *   rb_voice hum = rb_audio_play_sound(audio, engine_hum,
 *                                &(rb_sound_play_desc){.volume_db = -12.0f, .loop = true});
 *   rb_audio_stop_voice(audio, hum);                                       // fades out over 5 ms
 *   rb_audio_destroy_sound(audio, bounce);
 *
 * Nothing here waits for the audio thread: requests are queued and play from
 * its next block, 10 ms at most, plus the device's buffer.
 * ========================================================================== */

/* Sounds alive at once, and voices playing at once. */
#define RB_AUDIO_MAX_SOUNDS 256u
#define RB_AUDIO_MAX_VOICES 32u

/* Longest sound name kept, the '\0' included; longer ones are cut, at a UTF-8 character. */
#define RB_AUDIO_SOUND_NAME_MAX 32u

/*
 * Volumes in decibels: 0 is as recorded, -6 about half the amplitude, -20 a
 * tenth. At or below MIN, silence; above MAX, MAX.
 */
#define RB_AUDIO_VOLUME_DB_MIN (-80.0f)
#define RB_AUDIO_VOLUME_DB_MAX 12.0f

/* Generational handles (ADR 0007): zero-initialized ones are never valid. */
typedef struct rb_sound {
    u32 id;
} rb_sound;

/* A voice playing; once it has ended, its handle does nothing. */
typedef struct rb_voice {
    u32 id;
} rb_voice;

/* Fields added later default to zero. */
typedef struct rb_sound_desc {
    /*
     * frames * channels samples, interleaved (left, right, left...), in -1..1,
     * at RB_AUDIO_SAMPLE_RATE. Copied: the caller may free them once the call
     * returns.
     */
    const f32  *samples;
    u32         frames;
    u32         channels; /* 1 (the same on both speakers) or 2 */
    const char *name;     /* for logs and agents; NULL: "" */
} rb_sound_desc;

/*
 * Copies the samples. Zero handle on failure (logged): no samples, 0 frames, 1
 * or 2 channels, a sample that is NaN or infinite, RB_AUDIO_MAX_SOUNDS alive,
 * out of memory.
 */
RB_API rb_sound rb_audio_create_sound(rb_audio *audio, const rb_sound_desc *desc);

/*
 * Its voices fade out; the handle is invalid at once, the samples are freed
 * when the audio thread has let go of them. Stale or zero handles are ignored.
 * Sounds alive when audio stops are freed then.
 */
RB_API void rb_audio_destroy_sound(rb_audio *audio, rb_sound sound);

RB_API bool rb_audio_sound_is_valid(const rb_audio *audio, rb_sound sound);

/* Every field defaults to zero. */
typedef struct rb_sound_load_desc {
    rb_file_root root; /* RB_FILE_ROOT_ASSETS for a game's own sounds */
    const char  *name; /* for logs and agents; NULL: the path */
} rb_sound_load_desc;

/*
 * A sound from a WAV file (ADR 0036): PCM at 8, 16, 24 or 32 bits or 32-bit
 * float, mono or stereo, at any rate from 8 to 384 kHz, converted to the
 * engine's format (float, RB_AUDIO_SAMPLE_RATE). Converting the rate takes
 * about 10 ms a second of sound in a release build, more in debug: load at
 * startup or between levels, not during a step. `desc` may be NULL: every default. Zero handle on
 * failure (logged): the file cannot be read, is not a WAV file we read, or the sound cannot be
 * created (rb_audio_create_sound).
 */
RB_API rb_sound rb_audio_load_sound(rb_audio *audio, const char *path,
                                    const rb_sound_load_desc *desc);

typedef struct rb_sound_info {
    char name[RB_AUDIO_SOUND_NAME_MAX];
    u32  frames; /* at RB_AUDIO_SAMPLE_RATE */
    u32  channels;
    /* The file it was loaded from; all zero for a sound made from samples. */
    u32  source_rate;
    u32  source_bits;
    bool source_float;
} rb_sound_info;

/* The sound's description into *out; false, *out zeroed, for a stale or zero handle. */
RB_API bool rb_audio_get_sound_info(const rb_audio *audio, rb_sound sound, rb_sound_info *out);

/* The sounds alive, up to `capacity` of them, into `out`; returns how many. */
RB_API u32 rb_audio_get_sounds(const rb_audio *audio, rb_sound *out, u32 capacity);

/* Fields added later default to zero: NULL plays the sound once, as recorded. */
typedef struct rb_sound_play_desc {
    f32  volume_db; /* 0: as recorded; clamped to VOLUME_DB_MIN..MAX, NaN silent */
    bool loop;      /* from the start again at the end, until stopped */
} rb_sound_play_desc;

/*
 * Starts a voice. With RB_AUDIO_MAX_VOICES playing, it takes the place of a
 * voice fading out, else of the oldest that does not loop; if every voice
 * loops it is dropped (counted). Zero handle for a stale or zero sound, or a
 * full queue (counted, logged).
 */
RB_API rb_voice rb_audio_play_sound(rb_audio *audio, rb_sound sound,
                                    const rb_sound_play_desc *desc);

/* Fades the voice out over 5 ms. Ended, stale or zero voices are ignored. */
RB_API void rb_audio_stop_voice(rb_audio *audio, rb_voice voice);

/*
 * The master volume over every voice and the tone, 0 dB at start; clamped
 * like a voice's. Changes glide over a few milliseconds: a jump would click.
 */
RB_API void rb_audio_set_volume(rb_audio *audio, f32 volume_db);

/* 10^(dB / 20): 0 dB is 1, -6 dB about 0.5. VOLUME_DB_MIN and below (and NaN) give 0. */
RB_API f32 rb_audio_db_to_gain(f32 db);
/* 20 log10(gain), at least VOLUME_DB_MIN: 0 and below (and NaN) give it. */
RB_API f32 rb_audio_gain_to_db(f32 gain);

typedef struct rb_audio_voice_info {
    rb_sound sound;
    u32      position; /* the next frame it plays */
    u32      frames;   /* the sound's length */
    bool     loop;
} rb_audio_voice_info;

/*
 * The voices playing, up to `capacity` of them, into `out`; returns how many.
 * As the audio thread last reported them: a voice may be a block older than
 * another. For displays and agents.
 */
RB_API u32 rb_audio_get_voices(const rb_audio *audio, rb_audio_voice_info *out, u32 capacity);

#endif /* RB_AUDIO_AUDIO_H */
