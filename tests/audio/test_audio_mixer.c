/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The mixer without a thread: voices summed sample by sample, their
 * ends, loops and fades, the groups, the master's glide, the clamp, and where a
 * new voice goes when all 32 play.
 */
#include "rb_test.h"

#include <string.h>

#include "audio/audio_mixer.h"

/* A constant mono sound, long enough for any block here. */
#define MIXER_LONG 4096u
static f32 g_mixer_half[MIXER_LONG];

static void mixer_fill(f32 *samples, u32 count, f32 value) {
    for (u32 i = 0; i < count; ++i) {
        samples[i] = value;
    }
}

static rb_audio_mixer_play_desc mixer_play(u32 voice, u32 sound, const f32 *samples, u32 frames,
                                           u32 channels) {
    return (rb_audio_mixer_play_desc){
        .voice = voice,
        .sound = sound,
        .clip = {.samples = samples, .frames = frames, .channels = channels},
        .gain = 1.0f};
}

/* Mixes `count` frames onto silence. */
static f32 mixer_run(rb_audio_mixer *mixer, f32 master, f32 *out, u32 count) {
    memset(out, 0, (usize)count * 2 * sizeof(f32));
    return rb_audio_mixer_mix(mixer, master, out, count);
}

RB_TEST(audio_mixer, no_voices_leave_the_block_as_it_was) {
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    f32 out[64 * 2];
    mixer_fill(out, 128, 0.25f); /* the tone, say */
    f32 peak = rb_audio_mixer_mix(&mixer, 1.0f, out, 64);
    RB_EXPECT_NEAR(out[0], 0.25, 1e-6);
    RB_EXPECT_NEAR(out[127], 0.25, 1e-6);
    RB_EXPECT_NEAR(peak, 0.25, 1e-6);
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), 0);
}

RB_TEST(audio_mixer, voices_add_up_each_times_its_gain) {
    mixer_fill(g_mixer_half, MIXER_LONG, 0.5f);
    f32            stereo[8] = {0.1f, -0.2f, 0.1f, -0.2f, 0.1f, -0.2f, 0.1f, -0.2f};
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    rb_audio_mixer_play_desc a = mixer_play(1, 10, g_mixer_half, MIXER_LONG, 1);
    a.gain = 0.5f;
    rb_audio_mixer_play(&mixer, &a);
    rb_audio_mixer_play_desc b = mixer_play(2, 11, stereo, 4, 2);
    rb_audio_mixer_play(&mixer, &b);
    f32 out[4 * 2];
    mixer_run(&mixer, 1.0f, out, 4);
    /* Mono on both sides: 0.5 * 0.5; stereo keeps its sides. */
    RB_EXPECT_NEAR(out[0], 0.25 + 0.1, 1e-6);
    RB_EXPECT_NEAR(out[1], 0.25 - 0.2, 1e-6);
    RB_EXPECT_NEAR(out[6], 0.25 + 0.1, 1e-6);
    /* The stereo sound ended with the block: its slot is free already. */
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), 1);
}

RB_TEST(audio_mixer, a_sound_ends_on_its_last_frame) {
    f32            three[3] = {0.3f, 0.3f, 0.3f};
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    rb_audio_mixer_play_desc play = mixer_play(1, 10, three, 3, 1);
    rb_audio_mixer_play(&mixer, &play);
    f32 out[5 * 2];
    mixer_run(&mixer, 1.0f, out, 5);
    RB_EXPECT_NEAR(out[2 * 2], 0.3, 1e-6);
    RB_EXPECT_NEAR(out[3 * 2], 0.0, 1e-6);
    RB_EXPECT_NEAR(out[4 * 2 + 1], 0.0, 1e-6);
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), 0);
}

RB_TEST(audio_mixer, a_loop_starts_over_until_stopped) {
    f32            ramp[3] = {0.1f, 0.2f, 0.3f};
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    rb_audio_mixer_play_desc play = mixer_play(7, 10, ramp, 3, 1);
    play.loop = true;
    rb_audio_mixer_play(&mixer, &play);
    f32 out[7 * 2];
    mixer_run(&mixer, 1.0f, out, 7);
    RB_EXPECT_NEAR(out[3 * 2], 0.1, 1e-6);
    RB_EXPECT_NEAR(out[6 * 2], 0.1, 1e-6);
    RB_EXPECT_EQ_UINT(mixer.voices[0].position, 1);
    /* A block ending on the last frame leaves the position at the start, not past the end. */
    mixer_run(&mixer, 1.0f, out, 2);
    RB_EXPECT_EQ_UINT(mixer.voices[0].position, 0);

    rb_audio_mixer_stop(&mixer, 7, 0);
    f32 fade[RB_AUDIO_FADE_FRAMES * 2];
    mixer_run(&mixer, 1.0f, fade, RB_AUDIO_FADE_FRAMES);
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), 0);
}

RB_TEST(audio_mixer, a_stop_fades_out_over_five_milliseconds) {
    mixer_fill(g_mixer_half, MIXER_LONG, 0.5f);
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    rb_audio_mixer_play_desc play = mixer_play(3, 10, g_mixer_half, MIXER_LONG, 1);
    rb_audio_mixer_play(&mixer, &play);
    rb_audio_mixer_stop(&mixer, 99, 0); /* no such voice: nothing */
    rb_audio_mixer_stop(&mixer, 3, 0);
    f32 out[(RB_AUDIO_FADE_FRAMES + 10) * 2];
    mixer_run(&mixer, 1.0f, out, RB_AUDIO_FADE_FRAMES + 10);
    /* Falling a step a frame, no jump: never more than 1/240 of the gain between two frames. */
    for (u32 i = 1; i < RB_AUDIO_FADE_FRAMES; ++i) {
        RB_EXPECT(out[i * 2] <= out[(i - 1) * 2]);
        RB_EXPECT(out[(i - 1) * 2] - out[i * 2] <= 0.5f / RB_AUDIO_FADE_FRAMES + 1e-6f);
    }
    RB_EXPECT_NEAR(out[RB_AUDIO_FADE_FRAMES / 2 * 2], 0.25, 0.01);
    RB_EXPECT_NEAR(out[(RB_AUDIO_FADE_FRAMES + 5) * 2], 0.0, 1e-6);
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), 0);
}

/* One voice at 0.5 that never ends, in a mixer just made. */
static void mixer_start_loop(rb_audio_mixer *mixer, u32 group, f32 gain) {
    mixer_fill(g_mixer_half, MIXER_LONG, 0.5f);
    rb_audio_mixer_init(mixer);
    rb_audio_mixer_play_desc play = mixer_play(1, 10, g_mixer_half, MIXER_LONG, 1);
    play.loop = true;
    play.group = group;
    play.gain = gain;
    rb_audio_mixer_play(mixer, &play);
}

RB_TEST(audio_mixer, a_volume_goes_straight_to_another_across_blocks) {
    rb_audio_mixer mixer;
    mixer_start_loop(&mixer, 0, 0.0f);
    rb_audio_mixer_set_voice_gain(&mixer, 1, 1.0f, 1000);
    f32 out[500 * 2];
    mixer_run(&mixer, 1.0f, out, 500);
    RB_EXPECT_NEAR(out[0], 0.0, 1e-6);
    RB_EXPECT_NEAR(out[250 * 2], 0.125, 1e-5);
    mixer_run(&mixer, 1.0f, out, 500);
    RB_EXPECT_NEAR(out[0], 0.25, 1e-5); /* where the first block left it */
    RB_EXPECT_NEAR(out[499 * 2], 0.4995, 1e-5);
    mixer_run(&mixer, 1.0f, out, 1);
    RB_EXPECT(out[0] == 0.5f); /* there exactly, however many the steps */
}

RB_TEST(audio_mixer, a_volume_changed_on_its_way_starts_from_where_it_is) {
    rb_audio_mixer mixer;
    mixer_start_loop(&mixer, 0, 1.0f);
    rb_audio_mixer_set_voice_gain(&mixer, 1, 0.0f, 1000);
    f32 out[500 * 2];
    mixer_run(&mixer, 1.0f, out, 500);
    rb_audio_mixer_set_voice_gain(&mixer, 1, 1.0f, 500);
    mixer_run(&mixer, 1.0f, out, 500);
    RB_EXPECT_NEAR(out[0], 0.25, 1e-5);
    RB_EXPECT_NEAR(out[250 * 2], 0.375, 1e-5);
}

RB_TEST(audio_mixer, a_volume_changed_at_once_takes_the_shortest_fade) {
    f32 out[(RB_AUDIO_FADE_FRAMES + 1) * 2];
    for (u32 of_group = 0; of_group <= 1; ++of_group) {
        rb_audio_mixer mixer;
        mixer_start_loop(&mixer, 1, 1.0f);
        if (of_group) {
            rb_audio_mixer_set_group_gain(&mixer, 1, 0.0f, 0);
        } else {
            rb_audio_mixer_set_voice_gain(&mixer, 1, 0.0f, 0);
        }
        mixer_run(&mixer, 1.0f, out, RB_AUDIO_FADE_FRAMES + 1);
        RB_EXPECT_NEAR(out[0], 0.5, 1e-5); /* no jump: it would click */
        RB_EXPECT_NEAR(out[RB_AUDIO_FADE_FRAMES / 2 * 2], 0.25, 1e-5);
        RB_EXPECT(out[RB_AUDIO_FADE_FRAMES * 2] == 0.0f);
    }
}

RB_TEST(audio_mixer, a_silent_voice_plays_on) {
    rb_audio_mixer mixer;
    mixer_start_loop(&mixer, 0, 1.0f);
    rb_audio_mixer_set_voice_gain(&mixer, 1, 0.0f, 0);
    f32 out[1000 * 2];
    mixer_run(&mixer, 1.0f, out, 1000);
    RB_EXPECT(out[999 * 2] == 0.0f);
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), 1);
    rb_audio_mixer_set_voice_gain(&mixer, 1, 1.0f, 0);
    mixer_run(&mixer, 1.0f, out, 1000);
    RB_EXPECT(out[999 * 2] == 0.5f);
}

RB_TEST(audio_mixer, a_stopped_voice_ends_at_the_earlier_of_two_stops) {
    rb_audio_mixer mixer;
    mixer_start_loop(&mixer, 0, 1.0f);
    rb_audio_mixer_stop(&mixer, 1, 3000);
    f32 out[1000 * 2];
    mixer_run(&mixer, 1.0f, out, 1000);
    rb_audio_mixer_set_voice_gain(&mixer, 1, 1.0f, 0); /* it is leaving: nothing */
    rb_audio_mixer_stop(&mixer, 1, 5000);              /* later: nothing */
    mixer_run(&mixer, 1.0f, out, 500);
    RB_EXPECT_NEAR(out[0], 0.5 * 2.0 / 3.0, 1e-5);
    rb_audio_mixer_release(&mixer, 10); /* its sound destroyed: in 5 ms, not in 1500 frames */
    mixer_run(&mixer, 1.0f, out, RB_AUDIO_FADE_FRAMES);
    RB_EXPECT_NEAR(out[0], 0.25, 1e-5); /* no jump */
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), 0);
}

RB_TEST(audio_mixer, a_group_scales_its_voices_and_multiplies_with_their_fades) {
    rb_audio_mixer mixer;
    mixer_start_loop(&mixer, 1, 1.0f);
    rb_audio_mixer_play_desc other = mixer_play(2, 11, g_mixer_half, MIXER_LONG, 1);
    other.gain = 0.2f;
    rb_audio_mixer_play(&mixer, &other); /* group 0 */
    rb_audio_mixer_set_group_gain(&mixer, 1, 0.5f, 1000);
    rb_audio_mixer_set_voice_gain(&mixer, 1, 0.0f, 1000);
    f32 out[1000 * 2];
    mixer_run(&mixer, 1.0f, out, 1000);
    RB_EXPECT_NEAR(out[0], 0.5 + 0.1, 1e-5);
    RB_EXPECT_NEAR(out[500 * 2], 0.5 * 0.75 * 0.5 + 0.1, 1e-5);
    /* The voice back up: the group stayed where it was put. */
    rb_audio_mixer_set_voice_gain(&mixer, 1, 1.0f, 0);
    mixer_run(&mixer, 1.0f, out, 1000);
    RB_EXPECT_NEAR(out[999 * 2], 0.5 * 0.5 + 0.1, 1e-5);
}

RB_TEST(audio_mixer, a_group_nobody_plays_in_changes_at_once) {
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    mixer_fill(g_mixer_half, MIXER_LONG, 0.5f);
    rb_audio_mixer_set_group_gain(&mixer, 3, 0.0f, 0);
    rb_audio_mixer_set_group_gain(&mixer, 4, 0.0f, 1000); /* asked for a time: it takes it */
    f32 out[10 * 2];
    for (u32 group = 3; group <= 4; ++group) {
        rb_audio_mixer_play_desc play = mixer_play(group, 10, g_mixer_half, 10, 1);
        play.group = group;
        rb_audio_mixer_play(&mixer, &play);
        mixer_run(&mixer, 1.0f, out, 10);
        if (group == 3) {
            RB_EXPECT(out[0] == 0.0f); /* not even the 5 ms of a glide */
        } else {
            RB_EXPECT(out[0] > 0.49f);
        }
    }
}

RB_TEST(audio_mixer, a_group_fades_with_no_voice_playing) {
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    mixer_fill(g_mixer_half, MIXER_LONG, 0.5f);
    rb_audio_mixer_set_group_gain(&mixer, 1, 0.0f, 1000);
    f32 out[500 * 2];
    mixer_run(&mixer, 1.0f, out, 500);
    rb_audio_mixer_play_desc play = mixer_play(1, 10, g_mixer_half, MIXER_LONG, 1);
    play.group = 1;
    rb_audio_mixer_play(&mixer, &play);
    mixer_run(&mixer, 1.0f, out, 1);
    RB_EXPECT_NEAR(out[0], 0.25, 1e-5);
}

/* A ramp of `frames` mono frames as a QOA file in `bytes`, and what it decodes to in `out`. */
static rb_audio_clip mixer_make_qoa(u32 frames, u8 *bytes, f32 *out) {
    i16 samples[64];
    for (u32 i = 0; i < frames; ++i) {
        samples[i] = (i16)(1000 + 400 * (i32)i);
    }
    rb_qoa_write(samples, frames, 1, RB_AUDIO_SAMPLE_RATE, bytes);
    rb_qoa_info info;
    if (!rb_qoa_parse(bytes, rb_qoa_size(frames, 1), RB_STRING("ramp"), &info)) {
        return (rb_audio_clip){0}; /* the mixer asserts on it */
    }
    rb_qoa_decoder decoder;
    rb_qoa_decoder_init(&decoder, &info);
    for (u32 read; (read = rb_qoa_decoder_read(&decoder)) > 0; out += read) {
        memcpy(out, decoder.samples, read * sizeof(f32));
    }
    return (rb_audio_clip){.qoa_blocks = info.blocks, .frames = frames, .channels = 1};
}

RB_TEST(audio_mixer, a_qoa_voice_plays_as_its_samples_across_blocks_and_loops) {
    u8             bytes[256];
    f32            expected[50];
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    /* 50 frames: two slices and a half, blocks that end inside them. */
    rb_audio_mixer_play_desc play = {
        .voice = 1, .sound = 10, .clip = mixer_make_qoa(50, bytes, expected), .gain = 1.0f};
    play.loop = true;
    rb_audio_mixer_play(&mixer, &play);
    f32 out[37 * 2];
    for (u32 at = 0; at < 4 * 37; at += 37) {
        mixer_run(&mixer, 1.0f, out, 37);
        for (u32 i = 0; i < 37; ++i) {
            RB_EXPECT(out[2 * i] == expected[(at + i) % 50]);
            RB_EXPECT(out[2 * i + 1] == out[2 * i]);
        }
    }
    RB_EXPECT_EQ_UINT(mixer.voices[0].position, 4 * 37 % 50);
}

RB_TEST(audio_mixer, a_qoa_voice_ends_on_its_last_frame) {
    u8             bytes[256];
    f32            expected[50];
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    rb_audio_mixer_play_desc play = {
        .voice = 1, .sound = 10, .clip = mixer_make_qoa(50, bytes, expected), .gain = 1.0f};
    rb_audio_mixer_play(&mixer, &play);
    f32 out[60 * 2];
    mixer_run(&mixer, 1.0f, out, 60);
    RB_EXPECT(out[49 * 2] == expected[49]);
    RB_EXPECT(out[50 * 2] == 0.0f);
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), 0);
}

RB_TEST(audio_mixer, a_release_fades_every_voice_of_the_sound) {
    mixer_fill(g_mixer_half, MIXER_LONG, 0.5f);
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    for (u32 v = 1; v <= 3; ++v) {
        rb_audio_mixer_play_desc play = mixer_play(v, v < 3 ? 10 : 11, g_mixer_half, MIXER_LONG, 1);
        rb_audio_mixer_play(&mixer, &play);
    }
    rb_audio_mixer_release(&mixer, 10);
    RB_EXPECT(rb_audio_mixer_is_sound_used(&mixer, 10)); /* still fading: the samples are read */
    f32 out[(RB_AUDIO_FADE_FRAMES + 2) * 2];
    mixer_run(&mixer, 1.0f, out, RB_AUDIO_FADE_FRAMES + 2);
    RB_EXPECT(!rb_audio_mixer_is_sound_used(&mixer, 10));
    RB_EXPECT(rb_audio_mixer_is_sound_used(&mixer, 11));
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), 1);
}

RB_TEST(audio_mixer, the_master_glides_to_a_new_volume) {
    mixer_fill(g_mixer_half, MIXER_LONG, 0.5f);
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    rb_audio_mixer_play_desc play = mixer_play(1, 10, g_mixer_half, MIXER_LONG, 1);
    rb_audio_mixer_play(&mixer, &play);
    f32 out[(RB_AUDIO_FADE_FRAMES + 10) * 2];
    mixer_run(&mixer, 0.0f, out, RB_AUDIO_FADE_FRAMES + 10);
    RB_EXPECT(out[0] > 0.49f);
    RB_EXPECT_NEAR(out[(RB_AUDIO_FADE_FRAMES / 2) * 2], 0.25, 0.01);
    RB_EXPECT_NEAR(out[(RB_AUDIO_FADE_FRAMES + 5) * 2], 0.0, 1e-6);
    RB_EXPECT_NEAR(mixer.master, 0.0, 1e-6);
}

RB_TEST(audio_mixer, a_sum_beyond_one_is_clamped_and_counted) {
    f32            loud[4] = {0.5f, 0.5f, -0.5f, -0.5f};
    f32            louder[4] = {0.7f, 0.7f, -0.7f, -0.7f};
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    rb_audio_mixer_play_desc a = mixer_play(1, 10, loud, 4, 1);
    rb_audio_mixer_play_desc b = mixer_play(2, 11, louder, 4, 1);
    rb_audio_mixer_play(&mixer, &a);
    rb_audio_mixer_play(&mixer, &b);
    f32 out[4 * 2];
    f32 peak = mixer_run(&mixer, 1.0f, out, 4);
    RB_EXPECT_NEAR(out[0], 1.0, 1e-6);
    RB_EXPECT_NEAR(out[7], -1.0, 1e-6);
    RB_EXPECT_NEAR(peak, 1.0, 1e-6);
    RB_EXPECT_EQ_UINT(mixer.clipped, 8);
}

/* Fills every slot; voice i + 1 is the i-th started. */
static void mixer_fill_voices(rb_audio_mixer *mixer, bool loop) {
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        rb_audio_mixer_play_desc play = mixer_play(i + 1, 10, g_mixer_half, MIXER_LONG, 1);
        play.loop = loop;
        rb_audio_mixer_play(mixer, &play);
    }
}

RB_TEST(audio_mixer, full_the_oldest_voice_that_does_not_loop_makes_room) {
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    rb_audio_mixer_play_desc music = mixer_play(100, 20, g_mixer_half, MIXER_LONG, 1);
    music.loop = true;
    rb_audio_mixer_play(&mixer, &music); /* the oldest, but it loops */
    for (u32 i = 1; i < RB_AUDIO_MAX_VOICES; ++i) {
        rb_audio_mixer_play_desc play = mixer_play(i, 10, g_mixer_half, MIXER_LONG, 1);
        rb_audio_mixer_play(&mixer, &play);
    }
    rb_audio_mixer_play_desc late = mixer_play(200, 10, g_mixer_half, MIXER_LONG, 1);
    rb_audio_mixer_play(&mixer, &late);
    RB_EXPECT_EQ_UINT(mixer.taken, 1);
    RB_EXPECT_EQ_UINT(mixer.voices[1].id, 200); /* voice 1, the oldest effect, was in slot 1 */
    RB_EXPECT_EQ_UINT(mixer.voices[0].id, 100);
}

RB_TEST(audio_mixer, full_a_voice_fading_out_makes_room_first) {
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    mixer_fill_voices(&mixer, false);
    rb_audio_mixer_stop(&mixer, 10, 96000); /* two seconds left, still loud: not this one */
    rb_audio_mixer_stop(&mixer, 20, 0);
    rb_audio_mixer_play_desc late = mixer_play(200, 10, g_mixer_half, MIXER_LONG, 1);
    rb_audio_mixer_play(&mixer, &late);
    RB_EXPECT_EQ_UINT(mixer.voices[19].id, 200);
    RB_EXPECT_EQ_UINT(mixer.taken, 1);
}

RB_TEST(audio_mixer, full_of_loops_the_new_voice_is_dropped) {
    rb_audio_mixer mixer;
    rb_audio_mixer_init(&mixer);
    mixer_fill_voices(&mixer, true);
    rb_audio_mixer_play_desc late = mixer_play(200, 10, g_mixer_half, MIXER_LONG, 1);
    rb_audio_mixer_play(&mixer, &late);
    RB_EXPECT_EQ_UINT(mixer.dropped, 1);
    RB_EXPECT_EQ_UINT(mixer.taken, 0);
    RB_EXPECT_EQ_UINT(rb_audio_mixer_get_voice_count(&mixer), RB_AUDIO_MAX_VOICES);
}
