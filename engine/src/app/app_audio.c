/*
 * The engine's audio commands (ADR 0036): what plays and how well, for agents
 * that cannot hear; the master volume; the test tone and a stall to provoke an
 * underrun.
 */
#include <reborn/assert.h>
#include <reborn/audio.h>
#include <reborn/log.h>

#include <string.h>

#include "app/app_state.h"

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

static const rb_command_desc APP_AUDIO_COMMANDS[] = {
    {"audio.state", NULL, "backend, device, buffer, underruns, peak, sounds, voices, clipping", 0,
     0, cmd_audio_state},
    {"audio.volume", "<db>", "the master volume, -80 (silent) to +12 dB, 0 as recorded", 1, 1,
     cmd_audio_volume},
    {"audio.tone", "<hz|off>", "play the test tone (a sine, 20..20000 Hz) or stop it", 1, 1,
     cmd_audio_tone},
    {"audio.stall", "<ms>", "the audio thread sleeps once (at most 1000 ms): an underrun", 1, 1,
     cmd_audio_stall},
};

void rb_app_audio_commands_add(rb_app *app) {
    bool added = rb_commands_add_all(app->commands, APP_AUDIO_COMMANDS,
                                     (u32)RB_ARRAY_COUNT(APP_AUDIO_COMMANDS), false);
    RB_ASSERT(added);
    (void)added;
}
