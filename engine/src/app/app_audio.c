/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The engine's audio commands: what plays and how well, each voice, and what was
 * heard as a file, for agents that cannot hear; the master volume; the test tone and a
 * stall to provoke an underrun.
 */
#include <reborn/core/assert.h>
#include <reborn/audio/audio.h>
#include <reborn/core/log.h>

#include <inttypes.h>
#include <math.h>

#include "app/app_state.h"
#include "audio/audio_internal.h"

/* What audio.capture saves when no length is given. */
#define APP_CAPTURE_SECONDS_DEFAULT 5.0f

static void cmd_audio_state(void *state, rb_app *app, const rb_command_args *args,
                            rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_audio_stats  stats = rb_audio_get_stats(app->audio);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, RB_STRING("backend"), stats.backend);
    rb_json_write_string(json, RB_STRING("device"), stats.device);
    rb_json_write_u64(json, RB_STRING("sample_rate"), stats.sample_rate);
    rb_json_write_u64(json, RB_STRING("channels"), stats.channels);
    rb_json_write_u64(json, RB_STRING("buffer_frames"), stats.buffer_frames);
    rb_json_write_f64(json, RB_STRING("buffer_ms"),
                      (f64)stats.buffer_frames * 1000.0 / (f64)stats.sample_rate);
    rb_json_write_u64(json, RB_STRING("frames"), stats.frames);
    rb_json_write_u64(json, RB_STRING("writes"), stats.writes);
    rb_json_write_u64(json, RB_STRING("underruns"), stats.underruns);
    rb_json_write_f64(json, RB_STRING("longest_gap_ms"), stats.longest_gap_ms);
    rb_json_write_u64(json, RB_STRING("devices_lost"), stats.devices_lost);
    rb_json_write_bool(json, RB_STRING("retrying"), stats.retrying);
    rb_json_write_f32(json, RB_STRING("peak"), stats.peak);
    rb_json_write_f32(json, RB_STRING("tone_hz"), stats.tone_hz);
    rb_json_write_u64(json, RB_STRING("sounds"), stats.sounds);
    rb_json_write_u64(json, RB_STRING("voices"), stats.voices);
    rb_json_write_u64(json, RB_STRING("voices_taken"), stats.voices_taken);
    rb_json_write_u64(json, RB_STRING("voices_dropped"), stats.voices_dropped);
    rb_json_write_u64(json, RB_STRING("commands_dropped"), stats.commands_dropped);
    rb_json_write_u64(json, RB_STRING("clipped"), stats.clipped);
    rb_json_write_f32(json, RB_STRING("volume_db"), stats.volume_db);
    /* By the group's number. */
    rb_json_write_array_begin(json, RB_STRING("group_volumes_db"));
    for (u32 i = 0; i < RB_AUDIO_MAX_GROUPS; ++i) {
        rb_json_write_f32(json, RB_STRING_NONE, stats.group_volume_db[i]);
    }
    rb_json_write_array_end(json);
}

static void cmd_audio_voices(void *state, rb_app *app, const rb_command_args *args,
                             rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_voice_info   voices[RB_AUDIO_MAX_VOICES];
    u32             count = rb_audio_get_voices(app->audio, voices, RB_AUDIO_MAX_VOICES);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, RB_STRING("count"), count);
    rb_json_write_array_begin(json, RB_STRING("voices"));
    for (u32 i = 0; i < count; ++i) {
        const rb_voice_info *voice = &voices[i];
        rb_json_write_object_begin(json, RB_STRING_NONE);
        rb_json_write_u64(json, RB_STRING("sound"), voice->sound.id);
        rb_sound_info info;
        /* A sound destroyed while its voice still fades has no name any more. */
        if (rb_sound_get_info(app->audio, voice->sound, &info)) {
            rb_json_write_string(json, RB_STRING("name"), info.name);
        }
        rb_json_write_f64(json, RB_STRING("at_seconds"),
                          (f64)voice->position / RB_AUDIO_SAMPLE_RATE);
        rb_json_write_f64(json, RB_STRING("seconds"), (f64)voice->frames / RB_AUDIO_SAMPLE_RATE);
        rb_json_write_bool(json, RB_STRING("loop"), voice->loop);
        rb_json_write_u64(json, RB_STRING("group"), voice->group);
        rb_json_write_f32(json, RB_STRING("volume_db"), voice->volume_db);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
}

/* Each with its id: names need not be unique. */
static void cmd_audio_sounds(void *state, rb_app *app, const rb_command_args *args,
                             rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_sound        sounds[RB_AUDIO_MAX_SOUNDS];
    u32             count = rb_audio_get_sounds(app->audio, sounds, RB_AUDIO_MAX_SOUNDS);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, RB_STRING("count"), count);
    rb_json_write_array_begin(json, RB_STRING("sounds"));
    for (u32 i = 0; i < count; ++i) {
        rb_sound_info info;
        if (!rb_sound_get_info(app->audio, sounds[i], &info)) {
            continue;
        }
        rb_json_write_object_begin(json, RB_STRING_NONE);
        rb_json_write_u64(json, RB_STRING("id"), sounds[i].id);
        rb_json_write_string(json, RB_STRING("name"), info.name);
        rb_json_write_u64(json, RB_STRING("frames"), info.frames);
        rb_json_write_f64(json, RB_STRING("seconds"), (f64)info.frames / RB_AUDIO_SAMPLE_RATE);
        rb_json_write_u64(json, RB_STRING("channels"), info.channels);
        rb_json_write_u64(json, RB_STRING("bytes"), info.bytes);
        if (info.source_rate != 0) {
            rb_json_write_u64(json, RB_STRING("source_rate"), info.source_rate);
            rb_json_write_u64(json, RB_STRING("source_bits"), info.source_bits);
            rb_json_write_bool(json, RB_STRING("source_float"), info.source_float);
            rb_json_write_bool(json, RB_STRING("source_qoa"), info.source_qoa);
        }
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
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
    rb_json_write_f32(rb_command_reply_get_json(reply), RB_STRING("volume_db"), set);
}

static void cmd_audio_tone(void *state, rb_app *app, const rb_command_args *args,
                           rb_command_reply *reply) {
    (void)state;
    f32 hz = 0.0f;
    if (!rb_string_equals(args->values[0], RB_STRING("off")) &&
        !rb_command_arg_f32(args, 0, &hz, reply)) {
        return;
    }
    rb_audio_set_test_tone(app->audio, hz);
    f32 set = rb_audio_get_stats(app->audio).tone_hz;
    if (set > 0.0f) {
        RB_LOG_INFO("Audio: test tone %.0f Hz", (f64)set);
    } else {
        RB_LOG_INFO("Audio: test tone off");
    }
    rb_json_write_f32(rb_command_reply_get_json(reply), RB_STRING("tone_hz"), set);
}

static void cmd_audio_stall(void *state, rb_app *app, const rb_command_args *args,
                            rb_command_reply *reply) {
    (void)state;
    u32 ms = 0;
    if (!rb_command_arg_u32(args, 0, &ms, reply)) {
        return;
    }
    rb_audio_stall(app->audio, ms);
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("stall_ms"),
                      ms < RB_AUDIO_STALL_MS_MAX ? ms : RB_AUDIO_STALL_MS_MAX);
}

/* The past, not the future: the agent acts, then asks what was heard. */
static void cmd_audio_capture(void *state, rb_app *app, const rb_command_args *args,
                              rb_command_reply *reply) {
    (void)state;
    rb_string path = args->count >= 1 ? args->values[0]
                                      : rb_string_format(&app->frame, "capture-%" PRIu64 ".wav",
                                                         app->frame_count);
    f32       seconds = APP_CAPTURE_SECONDS_DEFAULT;
    if (args->count == 2 && !rb_command_arg_f32(args, 1, &seconds, reply)) {
        return;
    }
    if (!(seconds > 0.0f) || seconds > (f32)RB_AUDIO_CAPTURE_SECONDS) {
        rb_command_reply_error(reply, "seconds: more than 0, at most %u", RB_AUDIO_CAPTURE_SECONDS);
        return;
    }
    u32 frames = (u32)lroundf(seconds * (f32)RB_AUDIO_SAMPLE_RATE);
    frames = frames > 0 ? frames : 1u;
    rb_audio_capture_file file;
    if (!rb_audio_capture_save(app->audio, path, frames, &file)) {
        rb_command_reply_error(reply, "no capture saved to \"" RB_STRING_FMT "\" (see the log)",
                               RB_STRING_ARG(path));
        return;
    }
    f64 captured = (f64)file.frames / RB_AUDIO_SAMPLE_RATE;
    RB_LOG_INFO("Audio captured to " RB_STRING_FMT
                " (%.2f s, peak %.3f, %zu bytes) at step %" PRIu64,
                RB_STRING_ARG(path), captured, (f64)file.peak, file.bytes, app->step_count);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, RB_STRING("path"), path);
    rb_json_write_u64(json, RB_STRING("frames"), file.frames);
    rb_json_write_f64(json, RB_STRING("seconds"), captured);
    rb_json_write_f32(json, RB_STRING("peak"), file.peak);
    rb_json_write_u64(json, RB_STRING("bytes"), file.bytes);
    rb_json_write_u64(json, RB_STRING("frame"), app->frame_count);
    rb_json_write_u64(json, RB_STRING("step"), app->step_count);
}

static const rb_command_desc APP_AUDIO_COMMANDS[] = {
    {RB_STRING("audio.state"), RB_STRING_NONE,
     RB_STRING("backend, device, buffer, underruns, peak, sounds, voices, clipping, volumes"), 0, 0,
     cmd_audio_state},
    {RB_STRING("audio.voices"), RB_STRING_NONE,
     RB_STRING("the sounds playing: which, how far, their group, their volume now"), 0, 0,
     cmd_audio_voices},
    {RB_STRING("audio.sounds"), RB_STRING_NONE,
     RB_STRING("the sounds alive: name, length, channels, bytes, the file's format"), 0, 0,
     cmd_audio_sounds},
    {RB_STRING("audio.volume"), RB_STRING("<db>"),
     RB_STRING("the master volume, -80 (silent) to +12 dB, 0 as recorded"), 1, 1, cmd_audio_volume},
    {RB_STRING("audio.tone"), RB_STRING("<hz|off>"),
     RB_STRING("play the test tone (a sine, 20..20000 Hz) or stop it"), 1, 1, cmd_audio_tone},
    {RB_STRING("audio.capture"), RB_STRING("[path] [seconds]"),
     RB_STRING("save the last seconds played (5, at most 10) as WAV (capture-<frame>.wav)"), 0, 2,
     cmd_audio_capture},
    {RB_STRING("audio.stall"), RB_STRING("<ms>"),
     RB_STRING("the audio thread sleeps once (at most 1000 ms): an underrun"), 1, 1,
     cmd_audio_stall},
};

void rb_app_audio_commands_add(rb_app *app) {
    rb_app_commands_add(app, APP_AUDIO_COMMANDS, RB_ARRAY_COUNT(APP_AUDIO_COMMANDS));
}
