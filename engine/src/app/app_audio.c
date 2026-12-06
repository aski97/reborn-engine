/*
 * The engine's audio commands (ADR 0036): what plays and how well, and what
 * was heard as a file, for agents that cannot hear; the master volume; the
 * test tone and a stall to provoke an underrun.
 */
#include <reborn/assert.h>
#include <reborn/audio.h>
#include <reborn/log.h>

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "app/app_state.h"
#include "audio/audio_internal.h"

/* What audio.capture saves when no length is given. */
#define APP_CAPTURE_SECONDS_DEFAULT 5.0f

static void cmd_audio_state(void *state, rb_app *app, const rb_command_args *args,
                            rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_audio_stats stats = rb_audio_get_stats(app->audio);
    rb_command_reply_str(reply, "backend", stats.backend);
    rb_command_reply_str(reply, "device", stats.device);
    rb_command_reply_u64(reply, "sample_rate", stats.sample_rate);
    rb_command_reply_u64(reply, "channels", stats.channels);
    rb_command_reply_u64(reply, "buffer_frames", stats.buffer_frames);
    rb_command_reply_f64(reply, "buffer_ms",
                         (f64)stats.buffer_frames * 1000.0 / (f64)stats.sample_rate);
    rb_command_reply_u64(reply, "frames", stats.frames);
    rb_command_reply_u64(reply, "writes", stats.writes);
    rb_command_reply_u64(reply, "underruns", stats.underruns);
    rb_command_reply_f64(reply, "longest_gap_ms", stats.longest_gap_ms);
    rb_command_reply_u64(reply, "devices_lost", stats.devices_lost);
    rb_command_reply_bool(reply, "retrying", stats.retrying);
    rb_command_reply_f32(reply, "peak", stats.peak);
    rb_command_reply_f32(reply, "tone_hz", stats.tone_hz);
    rb_command_reply_u64(reply, "sounds", stats.sounds);
    rb_command_reply_u64(reply, "voices", stats.voices);
    rb_command_reply_u64(reply, "voices_taken", stats.voices_taken);
    rb_command_reply_u64(reply, "voices_dropped", stats.voices_dropped);
    rb_command_reply_u64(reply, "commands_dropped", stats.commands_dropped);
    rb_command_reply_u64(reply, "clipped", stats.clipped);
    rb_command_reply_f32(reply, "volume_db", stats.volume_db);
}

/* Keyed by handle: names need not be unique. */
static void cmd_audio_sounds(void *state, rb_app *app, const rb_command_args *args,
                             rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_sound sounds[RB_AUDIO_MAX_SOUNDS];
    u32      count = rb_audio_get_sounds(app->audio, sounds, RB_AUDIO_MAX_SOUNDS);
    rb_command_reply_u64(reply, "count", count);
    rb_command_reply_begin_object(reply, "sounds");
    for (u32 i = 0; i < count; ++i) {
        rb_sound_info info;
        if (!rb_audio_get_sound_info(app->audio, sounds[i], &info)) {
            continue;
        }
        char key[16];
        snprintf(key, sizeof(key), "%u", sounds[i].id);
        rb_command_reply_begin_object(reply, key);
        rb_command_reply_str(reply, "name", info.name);
        rb_command_reply_u64(reply, "frames", info.frames);
        rb_command_reply_f64(reply, "seconds", (f64)info.frames / RB_AUDIO_SAMPLE_RATE);
        rb_command_reply_u64(reply, "channels", info.channels);
        if (info.source_rate != 0) {
            rb_command_reply_u64(reply, "source_rate", info.source_rate);
            rb_command_reply_u64(reply, "source_bits", info.source_bits);
            rb_command_reply_bool(reply, "source_float", info.source_float);
        }
        rb_command_reply_end_object(reply);
    }
    rb_command_reply_end_object(reply);
}

static void cmd_audio_volume(void *state, rb_app *app, const rb_command_args *args,
                             rb_command_reply *reply) {
    (void)state;
    f32 db = 0.0f;
    if (!rb_command_arg_f32(args, 0, &db, reply)) {
        return;
    }
    rb_audio_set_volume(app->audio, db);
    f32 set = rb_audio_get_stats(app->audio).volume_db;
    RB_LOG_INFO("Audio: master volume %.1f dB", (f64)set);
    rb_command_reply_f32(reply, "volume_db", set);
}

static void cmd_audio_tone(void *state, rb_app *app, const rb_command_args *args,
                           rb_command_reply *reply) {
    (void)state;
    f32 hz = 0.0f;
    if (strcmp(args->values[0], "off") != 0 && !rb_command_arg_f32(args, 0, &hz, reply)) {
        return;
    }
    rb_audio_set_test_tone(app->audio, hz);
    f32 set = rb_audio_get_stats(app->audio).tone_hz;
    if (set > 0.0f) {
        RB_LOG_INFO("Audio: test tone %.0f Hz", (f64)set);
    } else {
        RB_LOG_INFO("Audio: test tone off");
    }
    rb_command_reply_f32(reply, "tone_hz", set);
}

static void cmd_audio_stall(void *state, rb_app *app, const rb_command_args *args,
                            rb_command_reply *reply) {
    (void)state;
    u32 ms = 0;
    if (!rb_command_arg_u32(args, 0, &ms, reply)) {
        return;
    }
    rb_audio_stall(app->audio, ms);
    rb_command_reply_u64(reply, "stall_ms",
                         ms < RB_AUDIO_STALL_MS_MAX ? ms : RB_AUDIO_STALL_MS_MAX);
}

/* The past, not the future (S1): the agent acts, then asks what was heard. */
static void cmd_audio_capture(void *state, rb_app *app, const rb_command_args *args,
                              rb_command_reply *reply) {
    (void)state;
    char        default_path[48];
    const char *path = default_path;
    if (args->count >= 1) {
        path = args->values[0];
    } else {
        snprintf(default_path, sizeof(default_path), "capture-%" PRIu64 ".wav", app->frame_count);
    }
    f32 seconds = APP_CAPTURE_SECONDS_DEFAULT;
    if (args->count == 2 && !rb_command_arg_f32(args, 1, &seconds, reply)) {
        return;
    }
    if (!(seconds > 0.0f) || seconds > (f32)AUDIO_CAPTURE_SECONDS) {
        rb_command_reply_error(reply, "seconds: more than 0, at most %u", AUDIO_CAPTURE_SECONDS);
        return;
    }
    u32 frames = (u32)lroundf(seconds * (f32)RB_AUDIO_SAMPLE_RATE);
    frames = frames > 0 ? frames : 1u;
    audio_capture_file file;
    if (!rb_audio_capture_save(app->audio, path, frames, &file)) {
        rb_command_reply_error(reply, "no capture saved to \"%s\" (see the log)", path);
        return;
    }
    f64 captured = (f64)file.frames / RB_AUDIO_SAMPLE_RATE;
    RB_LOG_INFO("Audio captured to %s (%.2f s, peak %.3f, %zu bytes) at step %" PRIu64, path,
                captured, (f64)file.peak, file.bytes, app->step_count);
    rb_command_reply_str(reply, "path", path);
    rb_command_reply_u64(reply, "frames", file.frames);
    rb_command_reply_f64(reply, "seconds", captured);
    rb_command_reply_f32(reply, "peak", file.peak);
    rb_command_reply_u64(reply, "bytes", file.bytes);
    rb_command_reply_u64(reply, "frame", app->frame_count);
    rb_command_reply_u64(reply, "step", app->step_count);
}

static const rb_command_desc APP_AUDIO_COMMANDS[] = {
    {"audio.state", NULL, "backend, device, buffer, underruns, peak, sounds, voices, clipping", 0,
     0, cmd_audio_state},
    {"audio.sounds", NULL, "the sounds alive: name, length, channels, the file's format", 0, 0,
     cmd_audio_sounds},
    {"audio.volume", "<db>", "the master volume, -80 (silent) to +12 dB, 0 as recorded", 1, 1,
     cmd_audio_volume},
    {"audio.tone", "<hz|off>", "play the test tone (a sine, 20..20000 Hz) or stop it", 1, 1,
     cmd_audio_tone},
    {"audio.capture", "[path] [seconds]",
     "save the last seconds played (5, at most 10) as WAV (capture-<frame>.wav)", 0, 2,
     cmd_audio_capture},
    {"audio.stall", "<ms>", "the audio thread sleeps once (at most 1000 ms): an underrun", 1, 1,
     cmd_audio_stall},
};

void rb_app_audio_commands_add(rb_app *app) {
    bool added = rb_commands_add_all(app->commands, APP_AUDIO_COMMANDS,
                                     (u32)RB_ARRAY_COUNT(APP_AUDIO_COMMANDS), false);
    RB_ASSERT(added);
    (void)added;
}
