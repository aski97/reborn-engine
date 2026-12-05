/*
 * The mixer (ADR 0036) without a thread: voices summed sample by sample, their
 * ends, loops and fades, the master's glide, the clamp, and where a new voice
 * goes when all 32 play.
 */
#include "rb_test.h"

#include <math.h>
#include <string.h>

#include "audio/audio_mixer.h"

/* A constant mono sound, long enough for any block here. */
#define MIXER_LONG 4096u
static f32 mixer_half[MIXER_LONG];

static void mixer_fill(f32 *samples, u32 count, f32 value) {
    for (u32 i = 0; i < count; ++i) {
        samples[i] = value;
    }
}

static audio_mixer_play_desc mixer_play(u32 voice, u32 sound, const f32 *samples, u32 frames,
                                        u32 channels) {
    return (audio_mixer_play_desc){.voice = voice,
                                   .sound = sound,
                                   .samples = samples,
                                   .frames = frames,
                                   .channels = channels,
                                   .gain = 1.0f};
}

/* Mixes `count` frames onto silence. */
static f32 mixer_run(audio_mixer *mixer, f32 master, f32 *out, u32 count) {
    memset(out, 0, (usize)count * 2 * sizeof(f32));
    return audio_mixer_mix(mixer, master, out, count);
}

RB_TEST(audio_mixer, no_voices_leave_the_block_as_it_was) {
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    f32 out[64 * 2];
    mixer_fill(out, 128, 0.25f); /* the tone, say */
    f32 peak = audio_mixer_mix(&mixer, 1.0f, out, 64);
    RB_EXPECT_NEAR((f64)out[0], 0.25, 1e-6);
    RB_EXPECT_NEAR((f64)out[127], 0.25, 1e-6);
    RB_EXPECT_NEAR((f64)peak, 0.25, 1e-6);
    RB_EXPECT_EQ_UINT(audio_mixer_voice_count(&mixer), 0);
}

RB_TEST(audio_mixer, voices_add_up_each_times_its_gain) {
    mixer_fill(mixer_half, MIXER_LONG, 0.5f);
    f32         stereo[8] = {0.1f, -0.2f, 0.1f, -0.2f, 0.1f, -0.2f, 0.1f, -0.2f};
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    audio_mixer_play_desc a = mixer_play(1, 10, mixer_half, MIXER_LONG, 1);
    a.gain = 0.5f;
    audio_mixer_play(&mixer, &a);
    audio_mixer_play_desc b = mixer_play(2, 11, stereo, 4, 2);
    audio_mixer_play(&mixer, &b);
    f32 out[4 * 2];
    mixer_run(&mixer, 1.0f, out, 4);
    /* Mono on both sides: 0.5 * 0.5; stereo keeps its sides. */
    RB_EXPECT_NEAR((f64)out[0], 0.25 + 0.1, 1e-6);
    RB_EXPECT_NEAR((f64)out[1], 0.25 - 0.2, 1e-6);
    RB_EXPECT_NEAR((f64)out[6], 0.25 + 0.1, 1e-6);
    /* The stereo sound ended with the block: its slot is free already. */
    RB_EXPECT_EQ_UINT(audio_mixer_voice_count(&mixer), 1);
}

RB_TEST(audio_mixer, a_sound_ends_on_its_last_frame) {
    f32         three[3] = {0.3f, 0.3f, 0.3f};
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    audio_mixer_play_desc play = mixer_play(1, 10, three, 3, 1);
    audio_mixer_play(&mixer, &play);
    f32 out[5 * 2];
    mixer_run(&mixer, 1.0f, out, 5);
    RB_EXPECT_NEAR((f64)out[2 * 2], 0.3, 1e-6);
    RB_EXPECT_NEAR((f64)out[3 * 2], 0.0, 1e-6);
    RB_EXPECT_NEAR((f64)out[4 * 2 + 1], 0.0, 1e-6);
    RB_EXPECT_EQ_UINT(audio_mixer_voice_count(&mixer), 0);
}

RB_TEST(audio_mixer, a_loop_starts_over_until_stopped) {
    f32         ramp[3] = {0.1f, 0.2f, 0.3f};
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    audio_mixer_play_desc play = mixer_play(7, 10, ramp, 3, 1);
    play.loop = true;
    audio_mixer_play(&mixer, &play);
    f32 out[7 * 2];
    mixer_run(&mixer, 1.0f, out, 7);
    RB_EXPECT_NEAR((f64)out[3 * 2], 0.1, 1e-6);
    RB_EXPECT_NEAR((f64)out[6 * 2], 0.1, 1e-6);
    RB_EXPECT_EQ_UINT(mixer.voices[0].position, 1);
    /* A block ending on the last frame leaves the position at the start, not past the end. */
    mixer_run(&mixer, 1.0f, out, 2);
    RB_EXPECT_EQ_UINT(mixer.voices[0].position, 0);

    audio_mixer_stop(&mixer, 7);
    /* Two frames more than the fade: 240 steps of 1/240 may leave a rounding above zero. */
    f32 fade[(AUDIO_MIXER_FADE_FRAMES + 2) * 2];
    mixer_run(&mixer, 1.0f, fade, AUDIO_MIXER_FADE_FRAMES + 2);
    RB_EXPECT_EQ_UINT(audio_mixer_voice_count(&mixer), 0);
}

RB_TEST(audio_mixer, a_stop_fades_out_over_five_milliseconds) {
    mixer_fill(mixer_half, MIXER_LONG, 0.5f);
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    audio_mixer_play_desc play = mixer_play(3, 10, mixer_half, MIXER_LONG, 1);
    audio_mixer_play(&mixer, &play);
    audio_mixer_stop(&mixer, 99); /* no such voice: nothing */
    audio_mixer_stop(&mixer, 3);
    f32 out[(AUDIO_MIXER_FADE_FRAMES + 10) * 2];
    mixer_run(&mixer, 1.0f, out, AUDIO_MIXER_FADE_FRAMES + 10);
    /* Falling a step a frame, no jump: never more than 1/240 of the gain between two frames. */
    for (u32 i = 1; i < AUDIO_MIXER_FADE_FRAMES; ++i) {
        RB_EXPECT(out[i * 2] <= out[(i - 1) * 2]);
        RB_EXPECT(out[(i - 1) * 2] - out[i * 2] <= 0.5f / AUDIO_MIXER_FADE_FRAMES + 1e-6f);
    }
    RB_EXPECT_NEAR((f64)out[AUDIO_MIXER_FADE_FRAMES / 2 * 2], 0.25, 0.01);
    RB_EXPECT_NEAR((f64)out[(AUDIO_MIXER_FADE_FRAMES + 5) * 2], 0.0, 1e-6);
    RB_EXPECT_EQ_UINT(audio_mixer_voice_count(&mixer), 0);
}

RB_TEST(audio_mixer, a_release_fades_every_voice_of_the_sound) {
    mixer_fill(mixer_half, MIXER_LONG, 0.5f);
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    for (u32 v = 1; v <= 3; ++v) {
        audio_mixer_play_desc play = mixer_play(v, v < 3 ? 10 : 11, mixer_half, MIXER_LONG, 1);
        audio_mixer_play(&mixer, &play);
    }
    audio_mixer_release(&mixer, 10);
    RB_EXPECT(audio_mixer_uses(&mixer, 10)); /* still fading: the samples are read */
    f32 out[(AUDIO_MIXER_FADE_FRAMES + 2) * 2];
    mixer_run(&mixer, 1.0f, out, AUDIO_MIXER_FADE_FRAMES + 2);
    RB_EXPECT(!audio_mixer_uses(&mixer, 10));
    RB_EXPECT(audio_mixer_uses(&mixer, 11));
    RB_EXPECT_EQ_UINT(audio_mixer_voice_count(&mixer), 1);
}

RB_TEST(audio_mixer, the_master_glides_to_a_new_volume) {
    mixer_fill(mixer_half, MIXER_LONG, 0.5f);
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    audio_mixer_play_desc play = mixer_play(1, 10, mixer_half, MIXER_LONG, 1);
    audio_mixer_play(&mixer, &play);
    f32 out[(AUDIO_MIXER_FADE_FRAMES + 10) * 2];
    mixer_run(&mixer, 0.0f, out, AUDIO_MIXER_FADE_FRAMES + 10);
    RB_EXPECT(out[0] > 0.49f);
    RB_EXPECT_NEAR((f64)out[(AUDIO_MIXER_FADE_FRAMES / 2) * 2], 0.25, 0.01);
    RB_EXPECT_NEAR((f64)out[(AUDIO_MIXER_FADE_FRAMES + 5) * 2], 0.0, 1e-6);
    RB_EXPECT_NEAR((f64)mixer.master, 0.0, 1e-6);
}

RB_TEST(audio_mixer, a_sum_beyond_one_is_clamped_and_counted) {
    f32         loud[4] = {0.5f, 0.5f, -0.5f, -0.5f};
    f32         louder[4] = {0.7f, 0.7f, -0.7f, -0.7f};
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    audio_mixer_play_desc a = mixer_play(1, 10, loud, 4, 1);
    audio_mixer_play_desc b = mixer_play(2, 11, louder, 4, 1);
    audio_mixer_play(&mixer, &a);
    audio_mixer_play(&mixer, &b);
    f32 out[4 * 2];
    f32 peak = mixer_run(&mixer, 1.0f, out, 4);
    RB_EXPECT_NEAR((f64)out[0], 1.0, 1e-6);
    RB_EXPECT_NEAR((f64)out[7], -1.0, 1e-6);
    RB_EXPECT_NEAR((f64)peak, 1.0, 1e-6);
    RB_EXPECT_EQ_UINT(mixer.clipped, 8);
}

/* Fills every slot; voice i + 1 is the i-th started. */
static void mixer_fill_voices(audio_mixer *mixer, bool loop) {
    for (u32 i = 0; i < RB_AUDIO_MAX_VOICES; ++i) {
        audio_mixer_play_desc play = mixer_play(i + 1, 10, mixer_half, MIXER_LONG, 1);
        play.loop = loop;
        audio_mixer_play(mixer, &play);
    }
}

RB_TEST(audio_mixer, full_the_oldest_voice_that_does_not_loop_makes_room) {
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    audio_mixer_play_desc music = mixer_play(100, 20, mixer_half, MIXER_LONG, 1);
    music.loop = true;
    audio_mixer_play(&mixer, &music); /* the oldest, but it loops */
    for (u32 i = 1; i < RB_AUDIO_MAX_VOICES; ++i) {
        audio_mixer_play_desc play = mixer_play(i, 10, mixer_half, MIXER_LONG, 1);
        audio_mixer_play(&mixer, &play);
    }
    audio_mixer_play_desc late = mixer_play(200, 10, mixer_half, MIXER_LONG, 1);
    audio_mixer_play(&mixer, &late);
    RB_EXPECT_EQ_UINT(mixer.taken, 1);
    RB_EXPECT_EQ_UINT(mixer.voices[1].id, 200); /* voice 1, the oldest effect, was in slot 1 */
    RB_EXPECT_EQ_UINT(mixer.voices[0].id, 100);
}

RB_TEST(audio_mixer, full_a_voice_fading_out_makes_room_first) {
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    mixer_fill_voices(&mixer, false);
    audio_mixer_stop(&mixer, 20);
    audio_mixer_play_desc late = mixer_play(200, 10, mixer_half, MIXER_LONG, 1);
    audio_mixer_play(&mixer, &late);
    RB_EXPECT_EQ_UINT(mixer.voices[19].id, 200);
    RB_EXPECT_EQ_UINT(mixer.taken, 1);
}

RB_TEST(audio_mixer, full_of_loops_the_new_voice_is_dropped) {
    audio_mixer mixer;
    audio_mixer_init(&mixer);
    mixer_fill_voices(&mixer, true);
    audio_mixer_play_desc late = mixer_play(200, 10, mixer_half, MIXER_LONG, 1);
    audio_mixer_play(&mixer, &late);
    RB_EXPECT_EQ_UINT(mixer.dropped, 1);
    RB_EXPECT_EQ_UINT(mixer.taken, 0);
    RB_EXPECT_EQ_UINT(audio_mixer_voice_count(&mixer), RB_AUDIO_MAX_VOICES);
}
