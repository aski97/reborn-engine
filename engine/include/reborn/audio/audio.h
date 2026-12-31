/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Audio: sounds kept in memory and played, mixed into the system's output
 * device.
 *
 *   rb_audio *audio = rb_app_get_audio(app);
 *   rb_sound  click = rb_assets_load_sound(rb_app_get_assets(app),
 *                                          RB_STRING("sounds/click.wav"), NULL);
 *   rb_sound_play(audio, click, NULL);   // as recorded, once
 *
 * A game's own files come from its assets (reborn/asset/assets.h), loaded once
 * each; rb_sound_load is for the others, rb_sound_create for those made in code.
 *
 * The app starts audio from rb_app_config.audio and stops it after the game's
 * shutdown. A thread of the engine's own mixes what plays, stereo at
 * RB_AUDIO_SAMPLE_RATE, and keeps the device's buffer full; the system converts
 * it to the device's format.
 *
 * A game never needs to check for a device: without one everything works the
 * same, in silence. A device lost while playing (unplugged) is looked for again
 * until one opens; when there is none at startup, the whole run is silent.
 */
#ifndef RB_AUDIO_AUDIO_H
#define RB_AUDIO_AUDIO_H

#include <reborn/core/defines.h>
#include <reborn/core/file.h>

typedef struct rb_audio rb_audio;

/* The engine's format, whatever the device's. */
#define RB_AUDIO_SAMPLE_RATE 48000u
#define RB_AUDIO_CHANNELS    2u

/* The device's buffer when the config says 0, and the range a config may ask for. */
#define RB_AUDIO_LATENCY_MS_DEFAULT 30u
#define RB_AUDIO_LATENCY_MS_MIN     10u
#define RB_AUDIO_LATENCY_MS_MAX     500u

/* The groups a sound can be played in, from 0 (rb_sound_play_desc). */
#define RB_AUDIO_MAX_GROUPS 8u

/* A device's name is shorter than this, in bytes: longer ones are cut, at a UTF-8 character. */
#define RB_AUDIO_DEVICE_NAME_MAX 64u

/**
 * How the app starts audio. Every field defaults to zero. A backend that is not
 * of this system, or a latency out of range, keeps the app from starting
 * (logged).
 */
typedef struct rb_audio_config {
    /*
     * "wasapi" (Windows), "pulse" (Linux: PulseAudio, PipeWire) or "null", which
     * is silent. None: the system's one. When it cannot open, "null" plays.
     */
    rb_string backend;
    /*
     * The device's buffer in milliseconds, RB_AUDIO_LATENCY_MS_MIN..MAX; 0: the
     * default. Shorter, sounds are heard sooner, but a late audio thread leaves a
     * gap. The device may grant more (rb_audio_stats.buffer_frames).
     */
    u32 latency_ms;
} rb_audio_config;

/**
 * The state of audio, for displays and diagnostics. Counters go from startup.
 * The names are good until the next frame.
 */
typedef struct rb_audio_stats {
    /* "wasapi", "pulse" or "null"; "" until one has opened, shortly after startup. */
    rb_string backend;
    /*
     * As the system names it, "" for "null". The one opened: with "pulse" the
     * user may have moved the sound to another since.
     */
    rb_string device;
    u32       sample_rate; /* the engine's, as `channels`, whatever the device's */
    u32       channels;
    u32  buffer_frames;  /* the device's buffer, as granted at the opening: the latency it adds */
    u64  frames;         /* written to the device, or dropped by "null" */
    u64  writes;         /* blocks written: up to 100 a second, as the device asks */
    u32  underruns;      /* writes that came too late, the buffer empty: heard as gaps */
    f64  longest_gap_ms; /* the longest time from the end of a write to the next one */
    u32  devices_lost;
    bool retrying; /* a device was lost and is looked for: silent meanwhile */
    f32  peak;     /* the loudest sample of the last block, 0..1 */
    f32  tone_hz;  /* the test tone, clamped; 0: off */
    /* The mixer. */
    u32 sounds;           /* created and not destroyed */
    u32 voices;           /* playing or fading out, as of the last block */
    u32 voices_taken;     /* voices cut to make room for a new one */
    u32 voices_dropped;   /* new voices with no room: every voice looped */
    u32 commands_dropped; /* of plays, stops, voices' volumes: the queue was full */
    u64 clipped;          /* samples of the mix beyond -1..1, clamped: heard as distortion */
    f32 volume_db;        /* the master volume, clamped */
    /* The groups' volumes, clamped: as last set, which a fade may not have reached yet. */
    f32 group_volume_db[RB_AUDIO_MAX_GROUPS];
} rb_audio_stats;

/**
 * The state of audio now. The audio thread goes on meanwhile: two counters may
 * be a block apart. What concerns the device is updated once a frame.
 */
RB_API rb_audio_stats rb_audio_get_stats(const rb_audio *audio);

/* What the ear hears, and the range of the test tone. */
#define RB_AUDIO_TONE_HZ_MIN 20.0f
#define RB_AUDIO_TONE_HZ_MAX 20000.0f

/**
 * Plays a sine wave until told otherwise, to check without any file that sound
 * comes out. At a fifth of full scale, under the master volume, together with
 * the sounds playing. It fades in and out over 5 ms, as a sudden start or end
 * clicks.
 *
 * @param hz clamped to RB_AUDIO_TONE_HZ_MIN..MAX; 0 or below, or NaN, turns it
 *     off
 */
RB_API void rb_audio_set_test_tone(rb_audio *audio, f32 hz);

/* The longest stall rb_audio_stall makes. */
#define RB_AUDIO_STALL_MS_MAX 1000u

/**
 * Makes the audio thread sleep once, to test what a late one does: beyond the
 * buffer's length the device runs dry, which is heard as a gap and counted
 * (rb_audio_stats.underruns).
 *
 * @param ms at most RB_AUDIO_STALL_MS_MAX, longer ones are cut to it
 */
RB_API void rb_audio_stall(rb_audio *audio, u32 ms);

/* ============================================================================
 * Sounds and voices
 *
 * A sound is kept in memory, as samples or as a QOA file; a voice is a sound
 * playing. The voices are summed, each at its volume and at that of its group,
 * and the sum brought to the master volume:
 *
 *   rb_sound bounce = rb_sound_create(
 *       audio, &(rb_sound_desc){.samples = samples, .frames = 4800, .channels = 1,
 *                               .name = RB_STRING("bounce")});
 *   rb_sound_play(audio, bounce, NULL);                              // as recorded, once
 *   rb_voice hum = rb_sound_play(audio, engine_hum,
 *                                &(rb_sound_play_desc){.volume_db = -12.0f, .loop = true});
 *   rb_voice_stop(audio, hum, 0.0f);                                 // at once, without a click
 *   rb_sound_destroy(audio, bounce);
 *
 * What a group holds is the game's to say, by a number: its music, its effects.
 * The volume the player chooses is the group's, a fade the voice's: neither
 * undoes the other.
 *
 *   enum { MY_GROUP_EFFECTS, MY_GROUP_MUSIC };
 *   rb_audio_set_group_volume(audio, MY_GROUP_MUSIC, -12.0f, 0.0f);      // a slider
 *   rb_voice song = rb_sound_play(audio, track, &(rb_sound_play_desc){
 *       .volume_db = RB_AUDIO_VOLUME_DB_MIN, .group = MY_GROUP_MUSIC});
 *   rb_voice_set_volume(audio, song, 0.0f, 2.0f);                        // fades in
 *   rb_voice_stop(audio, song, 2.0f);                                    // fades out and ends
 *
 * No call waits for the audio thread: it takes the requests about every 10 ms,
 * and what it mixes is heard once the device's buffer before it has played.
 * Until the device has opened, at startup, requests wait in the queue.
 * ========================================================================== */

/* Sounds in memory at once (rb_sound_create), and voices playing at once (rb_sound_play). */
#define RB_AUDIO_MAX_SOUNDS 256u
#define RB_AUDIO_MAX_VOICES 32u

/* A sound's name is shorter than this, in bytes: longer ones are cut, at a UTF-8 character. */
#define RB_SOUND_NAME_MAX 32u

/*
 * Volumes are in decibels: 0 is as recorded, -6 about half the amplitude, -20 a
 * tenth. MIN, and anything below, is silence; anything above MAX is MAX.
 */
#define RB_AUDIO_VOLUME_DB_MIN (-80.0f)
#define RB_AUDIO_VOLUME_DB_MAX 12.0f

/*
 * The longest a volume can take to change. From one to the other the amplitude
 * goes in a straight line, whatever the frame rate, and while the game waits too.
 */
#define RB_AUDIO_FADE_SECONDS_MAX 3600.0f

/** A sound, by its handle. A zero-initialized one is never valid. */
typedef struct rb_sound {
    u32 id;
} rb_sound;

/**
 * A sound playing, by its handle: what rb_voice_stop and rb_voice_set_volume
 * take. Once the voice has ended the handle does nothing. A zero-initialized one
 * is never valid.
 */
typedef struct rb_voice {
    u32 id;
} rb_voice;

/** The samples of a sound, and its name. */
typedef struct rb_sound_desc {
    /*
     * frames * channels samples, interleaved (left, right, left...), in -1..1,
     * at RB_AUDIO_SAMPLE_RATE. Not needed after rb_sound_create.
     */
    const f32 *samples;
    u32        frames;
    u32        channels; /* 1 (the same on both speakers) or 2 */
    rb_string  name;     /* for logs and displays; none: "" */
} rb_sound_desc;

/**
 * Makes a sound from samples, which are copied.
 *
 * @return to give back with rb_sound_destroy; those left are freed when audio
 *     stops. Zero handle on failure (logged): no samples, channels other than 1
 *     or 2, a sample that is NaN or infinite, RB_AUDIO_MAX_SOUNDS in memory
 *     already, out of memory
 */
RB_API rb_sound rb_sound_create(rb_audio *audio, const rb_sound_desc *desc);

/**
 * Destroys a sound. Its handle is invalid at once and its voices fade out over
 * 5 ms; only once they have, shortly after, is its memory freed, and its place
 * among RB_AUDIO_MAX_SOUNDS with it. Stale or zero handles are ignored.
 */
RB_API void rb_sound_destroy(rb_audio *audio, rb_sound sound);

/** False for a destroyed sound, and for a zero handle. */
RB_API bool rb_sound_is_valid(const rb_audio *audio, rb_sound sound);

/** How to load a sound. Every field defaults to zero. */
typedef struct rb_sound_load_desc {
    rb_file_root root; /* where the path starts */
    rb_string    name; /* for logs and displays; none: the path */
} rb_sound_load_desc;

/**
 * Makes a sound from a file, mono or stereo:
 *
 * - WAV, for effects: integers of 8, 16, 24 or 32 bits or 32-bit floats, at 8 to
 *   384 kHz, not compressed. In memory it is 32-bit floats, 23 MB a minute of
 *   stereo;
 * - QOA (qoaformat.org), for music: at RB_AUDIO_SAMPLE_RATE, as the reborn-qoa
 *   tool makes them from WAV files. In memory it is as in the file, 2.3 MB a
 *   minute, and each voice decodes it while it plays. A little is lost, rarely
 *   heard.
 *
 * Slow for a WAV at any rate other than RB_AUDIO_SAMPLE_RATE, as the samples are
 * converted to it: about 5 ms for each second of mono sound at 44.1 kHz, more
 * at higher rates, three times as much in a debug build. Load at startup or
 * between levels, not in the middle of play.
 *
 * @param path from the root in `desc`: the current directory by default
 * @param desc NULL: every default
 * @return as rb_sound_create; a zero handle (logged) also when the file cannot
 *     be read or is not one of these
 */
RB_API rb_sound rb_sound_load(rb_audio *audio, rb_string path, const rb_sound_load_desc *desc);

/** What a sound is, from rb_sound_get_info. */
typedef struct rb_sound_info {
    rb_string name;   /* as long as the sound */
    u32       frames; /* at RB_AUDIO_SAMPLE_RATE */
    u32       channels;
    u64       bytes; /* in memory */
    /* The file's format, before the conversion; all zero for a sound made from samples. */
    u32  source_rate;
    u32  source_bits;
    bool source_float;
    bool source_qoa; /* then the bits are 16 */
} rb_sound_info;

/**
 * Describes a sound.
 *
 * @param out zeroed on failure
 * @return false for a stale or zero handle
 */
RB_API bool rb_sound_get_info(const rb_audio *audio, rb_sound sound, rb_sound_info *out);

/**
 * Lists the sounds created and not destroyed.
 *
 * @param out NULL only when `capacity` is 0
 * @param capacity RB_AUDIO_MAX_SOUNDS is enough for all
 * @return how many were written to `out`; rb_audio_stats.sounds is the total
 */
RB_API u32 rb_audio_get_sounds(const rb_audio *audio, rb_sound *out, u32 capacity);

/** How to play a sound. Every field defaults to zero. */
typedef struct rb_sound_play_desc {
    f32  volume_db; /* 0: as recorded; clamped to RB_AUDIO_VOLUME_DB_MIN..MAX, NaN silent */
    bool loop;      /* starts over at the end, until stopped */
    u32  group;     /* whose volume it follows too, below RB_AUDIO_MAX_GROUPS */
} rb_sound_play_desc;

/**
 * Plays a sound, from its start. The same one may play several times at once.
 *
 * With RB_AUDIO_MAX_VOICES playing already, the new voice takes the place of
 * the stopped one nearest to its end, else of the oldest that does not loop, cut
 * short. When they all loop it is the new one that does not play
 * (rb_audio_stats.voices_dropped).
 *
 * @param desc NULL: once, as recorded
 * @return for rb_voice_stop and rb_voice_set_volume; a voice that found no place
 *     has a handle too. Zero for a stale or zero sound, for a group that is not
 *     there (logged), and when the queue to the audio thread is full (logged,
 *     rb_audio_stats.commands_dropped): hundreds of plays within a few
 *     milliseconds, or a thread that is stuck
 */
RB_API rb_voice rb_sound_play(rb_audio *audio, rb_sound sound, const rb_sound_play_desc *desc);

/**
 * Fades a voice out, then ends it. Ended or zero voices are ignored; one stopped
 * already ends at the earlier of the two times.
 *
 * When the queue is full (rb_sound_play) the request is lost and the voice goes
 * on (rb_audio_stats.commands_dropped); a rb_sound_destroy is never lost.
 *
 * @param seconds longer than RB_AUDIO_FADE_SECONDS_MAX is cut to it; less than
 *     5 ms, 0 and below, or NaN: 5 ms, the shortest that does not click
 */
RB_API void rb_voice_stop(rb_audio *audio, rb_voice voice, f32 seconds);

/**
 * Brings a voice to another volume, from the one it has now, wherever it was
 * going. A silent one still plays: rb_voice_stop ends it. Ended, stopped or zero
 * voices are ignored. Lost, as a stop, when the queue is full.
 *
 * @param volume_db in place of the play's, clamped to
 *     RB_AUDIO_VOLUME_DB_MIN..MAX; NaN is silence
 * @param seconds as rb_voice_stop's
 */
RB_API void rb_voice_set_volume(rb_audio *audio, rb_voice voice, f32 volume_db, f32 seconds);

/**
 * Sets the volume of a group, over its voices, those playing and those to come;
 * 0 dB at startup. Never lost to a full queue.
 *
 * @param group below RB_AUDIO_MAX_GROUPS; another does nothing (logged)
 * @param volume_db clamped to RB_AUDIO_VOLUME_DB_MIN..MAX; NaN is silence
 * @param seconds as rb_voice_stop's; 0 with none of its voices playing is at once
 */
RB_API void rb_audio_set_group_volume(rb_audio *audio, u32 group, f32 volume_db, f32 seconds);

/**
 * Sets the master volume, over every voice and the test tone; 0 dB at startup.
 * It glides there in at most 20 ms, as a jump would click.
 *
 * @param volume_db clamped to RB_AUDIO_VOLUME_DB_MIN..MAX; NaN is silence
 */
RB_API void rb_audio_set_volume(rb_audio *audio, f32 volume_db);

/**
 * What a volume multiplies the samples by, 10^(dB / 20): 0 dB gives 1, -6 dB
 * about 0.5.
 *
 * @param db clamped as every volume: RB_AUDIO_VOLUME_DB_MIN and below, and NaN,
 *     give 0; above RB_AUDIO_VOLUME_DB_MAX the gain is MAX's, about 4
 */
RB_API f32 rb_audio_db_to_gain(f32 db);

/**
 * The decibels of a gain, 20 log10(gain): 1 gives 0 dB, 0.5 about -6.
 *
 * @return at least RB_AUDIO_VOLUME_DB_MIN, which 0, negative gains and NaN
 *     give; no upper limit
 */
RB_API f32 rb_audio_gain_to_db(f32 gain);

/** A voice playing, from rb_audio_get_voices. */
typedef struct rb_voice_info {
    rb_sound sound;    /* may be destroyed already, while the voice fades out */
    u32      position; /* the next frame to mix: heard after the device's buffer */
    u32      frames;   /* the sound's length */
    bool     loop;
    u32      group;
    f32      volume_db; /* its own, where a fade has brought it; the group's is not in it */
} rb_voice_info;

/**
 * Lists the voices playing or fading out, as of the last block: one just
 * started is not there yet. For displays: a voice may be a block older than
 * another.
 *
 * @param out NULL only when `capacity` is 0
 * @param capacity RB_AUDIO_MAX_VOICES is enough for all
 * @return how many were written to `out`
 */
RB_API u32 rb_audio_get_voices(const rb_audio *audio, rb_voice_info *out, u32 capacity);

#endif /* RB_AUDIO_AUDIO_H */
