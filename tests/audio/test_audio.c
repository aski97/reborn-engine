/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The audio system on the null backend and on fake ones, so the results do not
 * depend on the machine having a device: the thread's loop, underruns, the test
 * tone, a lost device handed to the null backend and back, sounds and voices,
 * and the capture of what was played.
 */
#include "rb_test.h"

#include <reborn/core/clock.h>
#include <reborn/core/file.h>

#include <math.h>
#include <stdatomic.h>
#include <string.h>

#include "audio/audio_internal.h"
#include "audio/audio_state.h"
#include "audio/wav.h"
#include "core/os/os_file.h"

/* Long enough for a loaded machine; the conditions usually hold within milliseconds. */
#define AUDIO_TEST_TIMEOUT_NS (5u * RB_NS_PER_S)

typedef bool (*audio_test_condition)(const rb_audio_stats *stats, const void *arg);

/* Polls like the app's frame does (rb_audio_update) until `condition` holds, or times out. */
static bool audio_test_wait(rb_audio *audio, audio_test_condition condition, const void *arg) {
    u64 start = rb_time_now();
    while (rb_time_now() - start < AUDIO_TEST_TIMEOUT_NS) {
        rb_audio_update(audio);
        rb_audio_stats stats = rb_audio_get_stats(audio);
        if (condition(&stats, arg)) {
            return true;
        }
        rb_time_sleep(RB_NS_PER_MS);
    }
    return false;
}

static bool audio_test_backend_is(const rb_audio_stats *stats, const void *arg) {
    return rb_string_equals(stats->backend, rb_string_from_cstr(arg));
}

static bool audio_test_has_written(const rb_audio_stats *stats, const void *arg) {
    return stats->writes >= *(const u64 *)arg;
}

static bool audio_test_is_loud(const rb_audio_stats *stats, const void *arg) {
    (void)arg;
    return stats->peak > 0.15f;
}

/* The stall itself, not an underrun a loaded machine may cause on its own first. */
static bool audio_test_has_stalled(const rb_audio_stats *stats, const void *arg) {
    return stats->longest_gap_ms >= *(const f64 *)arg;
}

static rb_audio *audio_test_start_null(u32 latency_ms) {
    return rb_audio_startup(
        rb_heap_allocator(),
        &(rb_audio_config){.backend = RB_STRING("null"), .latency_ms = latency_ms}, NULL);
}

/* ============================================================================
 * The null backend
 * ========================================================================== */

RB_TEST(audio, null_backend_opens_with_the_buffer_asked_for) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    RB_EXPECT(audio_test_wait(audio, audio_test_backend_is, "null"));
    rb_audio_stats stats = rb_audio_get_stats(audio);
    RB_EXPECT_EQ_UINT(stats.buffer_frames,
                      RB_AUDIO_SAMPLE_RATE * RB_AUDIO_LATENCY_MS_DEFAULT / 1000);
    RB_EXPECT_EQ_UINT(stats.sample_rate, RB_AUDIO_SAMPLE_RATE);
    RB_EXPECT_EQ_UINT(stats.channels, RB_AUDIO_CHANNELS);
    RB_EXPECT_EQ_STR(stats.device, "");
    RB_EXPECT(!stats.retrying);
    rb_audio_shutdown(audio);

    audio = audio_test_start_null(100);
    RB_REQUIRE(audio != NULL);
    RB_EXPECT(audio_test_wait(audio, audio_test_backend_is, "null"));
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(audio).buffer_frames, 4800);
    rb_audio_shutdown(audio);
}

/* The simulated device never takes more than it has played since it opened, plus its buffer. */
RB_TEST(audio, null_backend_takes_frames_at_the_device_pace) {
    u64       start = rb_time_now();
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    u64 writes = 20;
    RB_EXPECT(audio_test_wait(audio, audio_test_has_written, &writes));
    rb_audio_stats stats = rb_audio_get_stats(audio);
    f64            elapsed = rb_time_to_seconds(rb_time_now() - start);
    RB_EXPECT(stats.frames > 0);
    RB_EXPECT((f64)stats.frames <= elapsed * RB_AUDIO_SAMPLE_RATE + 1.0);
    rb_audio_shutdown(audio);
}

static bool audio_test_was_on_time(const rb_audio_stats *stats, const void *arg) {
    /* No subtraction: an underrun is counted before its write, and would take it below 0. */
    return stats->writes >= stats->underruns + *(const u64 *)arg;
}

/*
 * 10 ms, as long as a period: waiting for a whole one, the device would have run dry at every
 * write. Writes on time are counted, not late ones: a busy machine adds those of its own.
 */
RB_TEST(audio, null_backend_keeps_up_at_the_shortest_latency) {
    rb_audio *audio = audio_test_start_null(RB_AUDIO_LATENCY_MS_MIN);
    RB_REQUIRE(audio != NULL);
    u64 writes = 20;
    RB_EXPECT(audio_test_wait(audio, audio_test_was_on_time, &writes));
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(audio).buffer_frames,
                      RB_AUDIO_SAMPLE_RATE * RB_AUDIO_LATENCY_MS_MIN / 1000);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, test_tone_reaches_the_written_blocks) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_audio_set_test_tone(audio, 440.0f);
    RB_EXPECT_NEAR(rb_audio_get_stats(audio).tone_hz, 440.0, 1e-3);
    RB_EXPECT(audio_test_wait(audio, audio_test_is_loud, NULL));
    rb_audio_shutdown(audio);
}

RB_TEST(audio, test_tone_is_clamped_to_what_can_be_heard) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_audio_set_test_tone(audio, 5.0f);
    RB_EXPECT_NEAR(rb_audio_get_stats(audio).tone_hz, 20.0, 1e-3);
    rb_audio_set_test_tone(audio, 1e6f);
    RB_EXPECT_NEAR(rb_audio_get_stats(audio).tone_hz, 20000.0, 1e-3);
    rb_audio_set_test_tone(audio, NAN);
    RB_EXPECT_NEAR(rb_audio_get_stats(audio).tone_hz, 0.0, 1e-6);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_stall_longer_than_the_buffer_is_an_underrun) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    u64 writes = 3;
    RB_REQUIRE(audio_test_wait(audio, audio_test_has_written, &writes));
    rb_audio_stall(audio, 100);
    f64 gap_ms = 100.0;
    RB_EXPECT(audio_test_wait(audio, audio_test_has_stalled, &gap_ms));
    rb_audio_stats stats = rb_audio_get_stats(audio);
    RB_EXPECT(stats.underruns >= 1);
    /* Playing on afterwards. */
    writes = stats.writes + 3;
    RB_EXPECT(audio_test_wait(audio, audio_test_has_written, &writes));
    rb_audio_shutdown(audio);
}

RB_TEST(audio, an_unknown_backend_is_refused) {
    rb_audio *audio = rb_audio_startup(
        rb_heap_allocator(), &(rb_audio_config){.backend = RB_STRING("no-such-backend")}, NULL);
    RB_EXPECT(audio == NULL);
    rb_audio_shutdown(NULL);
}

/* ============================================================================
 * Fake backends: a device that refuses, a device that gets lost
 * ========================================================================== */

/* Read and written from the audio thread and the test: atomics. */
static atomic_bool  g_fake_refuse; /* open fails */
static atomic_bool  g_fake_lose;   /* write fails: the device is lost */
static _Atomic(u32) g_fake_opens;
static _Atomic(u32) g_fake_quiet_opens;

typedef struct fake_state {
    u32 opened; /* the state is zeroed before each open: this proves it */
} fake_state;

static bool fake_open(void *state, const rb_audio_open_desc *desc, rb_audio_device_info *info) {
    fake_state *s = state;
    if (s->opened != 0) {
        return false;
    }
    atomic_fetch_add(&g_fake_opens, 1u);
    if (desc->retry) {
        atomic_fetch_add(&g_fake_quiet_opens, 1u);
    }
    if (atomic_load(&g_fake_refuse)) {
        return false;
    }
    s->opened = 1;
    info->buffer_frames = 480;
    strcpy(info->name, "Fake speakers");
    return true;
}

/* A period every millisecond: fast, and far inside the 10 ms buffer. */
static bool fake_wait(void *state, u32 *frames) {
    (void)state;
    rb_time_sleep(RB_NS_PER_MS);
    *frames = 48;
    return true;
}

static bool fake_write(void *state, const f32 *samples, u32 count) {
    (void)state;
    (void)samples;
    (void)count;
    return !atomic_load(&g_fake_lose);
}

static void fake_close(void *state) {
    (void)state;
}

static const rb_audio_backend FAKE_BACKEND = {
    .name = RB_STRING("fake"),
    .state_size = sizeof(fake_state),
    .open = fake_open,
    .wait = fake_wait,
    .write = fake_write,
    .close = fake_close,
};

static const rb_audio_backend *const FAKE_BACKENDS[] = {&FAKE_BACKEND};

static rb_audio *fake_start(void) {
    return rb_audio_startup(rb_heap_allocator(), &(rb_audio_config){0},
                            &(rb_audio_startup_desc){.backends = FAKE_BACKENDS,
                                                     .backend_count = 1,
                                                     .retry_ns = 20 * RB_NS_PER_MS});
}

static void fake_reset(bool refuse) {
    atomic_store(&g_fake_refuse, refuse);
    atomic_store(&g_fake_lose, false);
    atomic_store(&g_fake_opens, 0u);
    atomic_store(&g_fake_quiet_opens, 0u);
}

RB_TEST(audio, the_first_backend_that_opens_plays) {
    fake_reset(false);
    rb_audio *audio = fake_start();
    RB_REQUIRE(audio != NULL);
    RB_EXPECT(audio_test_wait(audio, audio_test_backend_is, "fake"));
    rb_audio_stats stats = rb_audio_get_stats(audio);
    RB_EXPECT_EQ_STR(stats.device, "Fake speakers");
    RB_EXPECT_EQ_UINT(stats.buffer_frames, 480);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, no_device_at_startup_plays_silent_without_retrying) {
    fake_reset(true);
    rb_audio *audio = fake_start();
    RB_REQUIRE(audio != NULL);
    RB_EXPECT(audio_test_wait(audio, audio_test_backend_is, "null"));
    /* Several retry intervals later, still the one failed open, and it was not quiet. */
    rb_time_sleep(100 * RB_NS_PER_MS);
    rb_audio_update(audio);
    rb_audio_stats stats = rb_audio_get_stats(audio);
    RB_EXPECT(!stats.retrying);
    RB_EXPECT_EQ_UINT(stats.devices_lost, 0);
    RB_EXPECT_EQ_UINT(atomic_load(&g_fake_opens), 1);
    RB_EXPECT_EQ_UINT(atomic_load(&g_fake_quiet_opens), 0);
    rb_audio_shutdown(audio);
}

static bool audio_test_lost_and_retrying(const rb_audio_stats *stats, const void *arg) {
    (void)arg;
    return rb_string_equals(stats->backend, RB_STRING("null")) && stats->retrying &&
           stats->devices_lost == 1;
}

static bool audio_test_back_on_fake(const rb_audio_stats *stats, const void *arg) {
    (void)arg;
    return rb_string_equals(stats->backend, RB_STRING("fake")) && !stats->retrying;
}

RB_TEST(audio, a_lost_device_hands_over_to_null_and_comes_back) {
    fake_reset(false);
    rb_audio *audio = fake_start();
    RB_REQUIRE(audio != NULL);
    RB_REQUIRE(audio_test_wait(audio, audio_test_backend_is, "fake"));

    /* Lost, and every retry refused: silent, retrying quietly. */
    atomic_store(&g_fake_refuse, true);
    atomic_store(&g_fake_lose, true);
    RB_EXPECT(audio_test_wait(audio, audio_test_lost_and_retrying, NULL));
    u32 quiet = 0;
    for (u64 start = rb_time_now(); quiet < 2 && rb_time_now() - start < AUDIO_TEST_TIMEOUT_NS;) {
        rb_time_sleep(RB_NS_PER_MS);
        quiet = atomic_load(&g_fake_quiet_opens);
    }
    RB_EXPECT(quiet >= 2);

    /* The device is back: the next retry takes it. */
    atomic_store(&g_fake_lose, false);
    atomic_store(&g_fake_refuse, false);
    RB_EXPECT(audio_test_wait(audio, audio_test_back_on_fake, NULL));
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(audio).devices_lost, 1);
    rb_audio_shutdown(audio);
}

/* ============================================================================
 * Sounds and voices, through the audio thread (the null backend)
 * ========================================================================== */

/* A constant mono sound: 0.5 s at 0.5, so a block's peak says what played. */
#define SOUND_TEST_FRAMES (RB_AUDIO_SAMPLE_RATE / 2u)
static f32 g_sound_test_samples[SOUND_TEST_FRAMES];

static rb_sound sound_test_create(rb_audio *audio, u32 frames) {
    for (u32 i = 0; i < frames; ++i) {
        g_sound_test_samples[i] = 0.5f;
    }
    return rb_sound_create(audio, &(rb_sound_desc){.samples = g_sound_test_samples,
                                                   .frames = frames,
                                                   .channels = 1,
                                                   .name = RB_STRING("test")});
}

static bool audio_test_voices_are(const rb_audio_stats *stats, const void *arg) {
    return stats->voices == *(const u32 *)arg;
}

static bool audio_test_peak_near(const rb_audio_stats *stats, const void *arg) {
    return fabsf(stats->peak - *(const f32 *)arg) < 0.01f;
}

static bool audio_test_memory_is(const rb_audio_stats *stats, const void *arg) {
    (void)stats;
    return rb_memory_get_stats(RB_MEMORY_TAG_AUDIO).live_blocks == *(const u64 *)arg;
}

/* What was asked for before it has been mixed for some blocks. */
static bool audio_test_wait_blocks(rb_audio *audio) {
    u64 writes = rb_audio_get_stats(audio).writes + 10;
    return audio_test_wait(audio, audio_test_has_written, &writes);
}

/* Stalls the audio thread long enough to fill its queue, however loaded the machine. */
static bool audio_test_fill_queue(rb_audio *audio) {
    rb_audio_stall(audio, RB_AUDIO_STALL_MS_MAX);
    for (u64 start = rb_time_now(); rb_audio_get_stats(audio).commands_dropped == 0 &&
                                    rb_time_now() - start < AUDIO_TEST_TIMEOUT_NS;) {
        rb_voice_set_volume(audio, (rb_voice){UINT32_MAX}, 0.0f, 0.0f); /* of no voice */
    }
    return rb_audio_get_stats(audio).commands_dropped == 1;
}

RB_TEST(audio, decibels_convert_to_gains_and_back) {
    RB_EXPECT_NEAR(rb_audio_db_to_gain(0.0f), 1.0, 1e-6);
    RB_EXPECT_NEAR(rb_audio_db_to_gain(-6.0f), 0.501, 1e-3);
    RB_EXPECT_NEAR(rb_audio_db_to_gain(-20.0f), 0.1, 1e-6);
    RB_EXPECT_NEAR(rb_audio_db_to_gain(RB_AUDIO_VOLUME_DB_MIN), 0.0, 1e-9);
    RB_EXPECT_NEAR(rb_audio_db_to_gain(NAN), 0.0, 1e-9);
    RB_EXPECT_NEAR(rb_audio_db_to_gain(100.0f), rb_audio_db_to_gain(12.0f), 1e-6);
    RB_EXPECT_NEAR(rb_audio_gain_to_db(0.1f), -20.0, 1e-4);
    RB_EXPECT_NEAR(rb_audio_gain_to_db(0.0f), RB_AUDIO_VOLUME_DB_MIN, 1e-6);
    RB_EXPECT_NEAR(rb_audio_gain_to_db(NAN), RB_AUDIO_VOLUME_DB_MIN, 1e-6);
}

RB_TEST(audio, sounds_with_bad_samples_are_refused) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    f32 nan_inside[3] = {0.0f, NAN, 0.0f};
    f32 fine[4] = {0};
    RB_EXPECT(rb_sound_create(audio, &(rb_sound_desc){.frames = 4, .channels = 1}).id == 0);
    RB_EXPECT(rb_sound_create(audio, &(rb_sound_desc){.samples = fine, .channels = 1}).id == 0);
    RB_EXPECT(
        rb_sound_create(audio, &(rb_sound_desc){.samples = fine, .frames = 1, .channels = 3}).id ==
        0);
    RB_EXPECT(
        rb_sound_create(audio, &(rb_sound_desc){.samples = nan_inside, .frames = 3, .channels = 1})
            .id == 0);
    rb_sound stereo =
        rb_sound_create(audio, &(rb_sound_desc){.samples = fine, .frames = 2, .channels = 2});
    RB_EXPECT(rb_sound_is_valid(audio, stereo));
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(audio).sounds, 1);
    RB_EXPECT(!rb_sound_is_valid(audio, (rb_sound){0}));
    RB_EXPECT(rb_sound_play(audio, (rb_sound){0}, NULL).id == 0);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, sounds_are_described_and_listed_while_alive) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sounds[3];
    for (u32 i = 0; i < 3; ++i) {
        sounds[i] = sound_test_create(audio, 4);
    }
    rb_sound_info info;
    RB_REQUIRE(rb_sound_get_info(audio, sounds[0], &info));
    RB_EXPECT_EQ_STR(info.name, "test");
    RB_EXPECT_EQ_UINT(info.frames, 4);
    RB_EXPECT_EQ_UINT(info.channels, 1);
    RB_EXPECT_EQ_UINT(info.source_rate, 0); /* made from samples: no file */
    RB_EXPECT_EQ_UINT(info.source_bits, 0);

    rb_sound_destroy(audio, sounds[1]);
    RB_EXPECT(!rb_sound_get_info(audio, sounds[1], &info));
    RB_EXPECT(info.name.data == NULL);
    rb_sound listed[RB_AUDIO_MAX_SOUNDS];
    RB_REQUIRE_EQ_UINT(rb_audio_get_sounds(audio, listed, RB_AUDIO_MAX_SOUNDS), 2);
    RB_EXPECT_EQ_UINT(listed[0].id, sounds[0].id);
    RB_EXPECT_EQ_UINT(listed[1].id, sounds[2].id);
    RB_EXPECT_EQ_UINT(rb_audio_get_sounds(audio, listed, 1), 1);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_sound_plays_to_its_end_and_the_voice_is_freed) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, RB_AUDIO_SAMPLE_RATE / 20u); /* 50 ms */
    rb_voice voice = rb_sound_play(audio, sound, NULL);
    RB_EXPECT(voice.id != 0);
    f32 half = 0.5f;
    RB_EXPECT(audio_test_wait(audio, audio_test_peak_near, &half));
    u32 none = 0;
    RB_EXPECT(audio_test_wait(audio, audio_test_voices_are, &none));
    /* Stopping a voice that has ended does nothing. */
    rb_voice_stop(audio, voice, 0.0f);
    rb_voice_stop(audio, (rb_voice){0}, 0.0f);
    rb_voice_set_volume(audio, voice, 0.0f, 0.0f);
    rb_voice_set_volume(audio, (rb_voice){0}, 0.0f, 0.0f);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_loop_plays_until_stopped_and_is_listed) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, 480);
    rb_voice voice = rb_sound_play(audio, sound, &(rb_sound_play_desc){.loop = true});
    u32      one = 1;
    RB_REQUIRE(audio_test_wait(audio, audio_test_voices_are, &one));
    rb_voice_info info[RB_AUDIO_MAX_VOICES];
    RB_EXPECT_EQ_UINT(rb_audio_get_voices(audio, info, RB_AUDIO_MAX_VOICES), 1);
    RB_EXPECT_EQ_UINT(info[0].sound.id, sound.id);
    RB_EXPECT_EQ_UINT(info[0].frames, 480);
    RB_EXPECT(info[0].loop);
    RB_EXPECT(info[0].position < 480);
    RB_EXPECT_EQ_UINT(rb_audio_get_voices(audio, info, 0), 0);
    rb_voice_stop(audio, voice, 0.0f);
    u32 none = 0;
    RB_EXPECT(audio_test_wait(audio, audio_test_voices_are, &none));
    rb_audio_shutdown(audio);
}

RB_TEST(audio, the_master_volume_scales_everything_and_is_clamped) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, 480);
    rb_sound_play(audio, sound, &(rb_sound_play_desc){.loop = true});
    rb_audio_set_volume(audio, -6.0f);
    f32 quarter = 0.5f * rb_audio_db_to_gain(-6.0f);
    RB_EXPECT(audio_test_wait(audio, audio_test_peak_near, &quarter));
    rb_audio_set_volume(audio, NAN);
    RB_EXPECT_NEAR(rb_audio_get_stats(audio).volume_db, RB_AUDIO_VOLUME_DB_MIN, 1e-6);
    f32 silent = 0.0f;
    RB_EXPECT(audio_test_wait(audio, audio_test_peak_near, &silent));
    rb_audio_set_volume(audio, 100.0f);
    RB_EXPECT_NEAR(rb_audio_get_stats(audio).volume_db, RB_AUDIO_VOLUME_DB_MAX, 1e-6);
    /* +12 dB over 0.5: about 2, clamped to 1 and counted. */
    f32 full = 1.0f;
    RB_EXPECT(audio_test_wait(audio, audio_test_peak_near, &full));
    RB_EXPECT(rb_audio_get_stats(audio).clipped > 0);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_group_volume_scales_its_voices_alone) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, 480);
    rb_sound_play(audio, sound, &(rb_sound_play_desc){.loop = true, .group = 1});
    /* The other group's: silent, the first is heard as before. */
    rb_audio_set_group_volume(audio, 0, RB_AUDIO_VOLUME_DB_MIN, 0.0f);
    f32 half = 0.5f;
    RB_EXPECT(audio_test_wait(audio, audio_test_peak_near, &half));
    rb_audio_set_group_volume(audio, 1, -6.0f, 0.0f);
    f32 quarter = 0.5f * rb_audio_db_to_gain(-6.0f);
    RB_EXPECT(audio_test_wait(audio, audio_test_peak_near, &quarter));

    rb_audio_stats stats = rb_audio_get_stats(audio);
    RB_EXPECT_NEAR(stats.group_volume_db[0], RB_AUDIO_VOLUME_DB_MIN, 1e-6);
    RB_EXPECT_NEAR(stats.group_volume_db[1], -6.0, 1e-6);
    RB_EXPECT_NEAR(stats.group_volume_db[2], 0.0, 1e-6);
    rb_voice_info info[RB_AUDIO_MAX_VOICES];
    RB_REQUIRE_EQ_UINT(rb_audio_get_voices(audio, info, RB_AUDIO_MAX_VOICES), 1);
    RB_EXPECT_EQ_UINT(info[0].group, 1);
    RB_EXPECT_NEAR(info[0].volume_db, 0.0, 1e-4); /* its own */

    rb_audio_set_group_volume(audio, 1, NAN, 0.0f);
    RB_EXPECT_NEAR(rb_audio_get_stats(audio).group_volume_db[1], RB_AUDIO_VOLUME_DB_MIN, 1e-6);
    rb_audio_set_group_volume(audio, 1, 100.0f, 0.0f);
    RB_EXPECT_NEAR(rb_audio_get_stats(audio).group_volume_db[1], RB_AUDIO_VOLUME_DB_MAX, 1e-6);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_group_that_is_not_there_is_refused) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, 480);
    RB_EXPECT(rb_sound_play(audio, sound, &(rb_sound_play_desc){.group = RB_AUDIO_MAX_GROUPS}).id ==
              0);
    rb_audio_set_group_volume(audio, RB_AUDIO_MAX_GROUPS, -6.0f, 0.0f);
    rb_audio_stats stats = rb_audio_get_stats(audio);
    for (u32 i = 0; i < RB_AUDIO_MAX_GROUPS; ++i) {
        RB_EXPECT_NEAR(stats.group_volume_db[i], 0.0, 1e-6);
    }
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_voice_fades_in_and_out_in_the_time_asked) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, 480);
    rb_voice voice = rb_sound_play(
        audio, sound, &(rb_sound_play_desc){.volume_db = RB_AUDIO_VOLUME_DB_MIN, .loop = true});
    u64 start = rb_time_now();
    rb_voice_set_volume(audio, voice, 0.0f, 0.2f);
    f32 half = 0.5f;
    RB_EXPECT(audio_test_wait(audio, audio_test_peak_near, &half));
    /* The device's pace, less its buffer: never sooner, later on a busy machine. */
    RB_EXPECT(rb_time_to_seconds(rb_time_now() - start) > 0.1);

    start = rb_time_now();
    rb_voice_stop(audio, voice, 0.2f);
    u32 none = 0;
    RB_EXPECT(audio_test_wait(audio, audio_test_voices_are, &none));
    RB_EXPECT(rb_time_to_seconds(rb_time_now() - start) > 0.1);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_voice_tells_the_volume_a_fade_has_reached) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, 480);
    rb_voice voice = rb_sound_play(audio, sound, &(rb_sound_play_desc){.loop = true});
    /* So long that it has hardly begun, however loaded the machine. */
    rb_voice_set_volume(audio, voice, RB_AUDIO_VOLUME_DB_MIN, RB_AUDIO_FADE_SECONDS_MAX);
    RB_REQUIRE(audio_test_wait_blocks(audio));
    rb_voice_info info;
    RB_REQUIRE_EQ_UINT(rb_audio_get_voices(audio, &info, 1), 1);
    RB_EXPECT(info.volume_db > -6.0f && info.volume_db < 0.0f);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, times_that_cannot_be_are_the_nearest_that_can) {
    const f32 shortest[] = {NAN, -1.0f, -INFINITY};
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound                 sound = sound_test_create(audio, 480);
    const rb_sound_play_desc loop = {.loop = true};
    const u32                one = 1;
    const u32                none = 0;
    for (u32 i = 0; i < RB_ARRAY_COUNT(shortest); ++i) {
        rb_voice voice = rb_sound_play(audio, sound, &loop);
        RB_REQUIRE(audio_test_wait(audio, audio_test_voices_are, &one));
        rb_voice_stop(audio, voice, shortest[i]);
        RB_EXPECT(audio_test_wait(audio, audio_test_voices_are, &none));
    }
    rb_voice voice = rb_sound_play(audio, sound, &loop);
    rb_voice_stop(audio, voice, INFINITY);
    RB_REQUIRE(audio_test_wait_blocks(audio));
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(audio).voices, 1);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_group_volume_that_meets_a_full_queue_arrives_later) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, 480);
    rb_sound_play(audio, sound, &(rb_sound_play_desc){.loop = true});
    f32 half = 0.5f;
    RB_REQUIRE(audio_test_wait(audio, audio_test_peak_near, &half));
    RB_REQUIRE(audio_test_fill_queue(audio));
    rb_audio_set_group_volume(audio, 0, -6.0f, 0.0f);
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(audio).commands_dropped, 1);
    f32 quarter = 0.5f * rb_audio_db_to_gain(-6.0f);
    RB_EXPECT(audio_test_wait(audio, audio_test_peak_near, &quarter));
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_group_volume_that_arrives_later_keeps_its_time) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, 480);
    rb_sound_play(audio, sound, &(rb_sound_play_desc){.loop = true});
    f32 half = 0.5f;
    RB_REQUIRE(audio_test_wait(audio, audio_test_peak_near, &half));
    RB_REQUIRE(audio_test_fill_queue(audio));
    rb_audio_set_group_volume(audio, 0, RB_AUDIO_VOLUME_DB_MIN, RB_AUDIO_FADE_SECONDS_MAX);
    /* Once the stall is over it is sent again, then mixed. */
    RB_REQUIRE(audio_test_wait_blocks(audio));
    RB_EXPECT(!audio->groups[0].waiting);
    RB_EXPECT_NEAR(rb_audio_get_stats(audio).peak, 0.5, 0.01);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_destroyed_sound_is_freed_once_the_audio_thread_lets_go) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    u64      before = rb_memory_get_stats(RB_MEMORY_TAG_AUDIO).live_blocks;
    rb_sound sound = sound_test_create(audio, SOUND_TEST_FRAMES);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_AUDIO).live_blocks, before + 1);
    rb_sound_play(audio, sound, &(rb_sound_play_desc){.loop = true});
    u32 one = 1;
    RB_REQUIRE(audio_test_wait(audio, audio_test_voices_are, &one));

    rb_sound_destroy(audio, sound);
    RB_EXPECT(!rb_sound_is_valid(audio, sound));
    RB_EXPECT(rb_sound_play(audio, sound, NULL).id == 0);
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(audio).sounds, 0);
    rb_sound_destroy(audio, sound); /* twice: ignored */
    RB_EXPECT(audio_test_wait(audio, audio_test_memory_is, &before));
    /* Counted at the end of the same mix that lets the sound go: a moment later. */
    u32 none = 0;
    RB_EXPECT(audio_test_wait(audio, audio_test_voices_are, &none));

    /* The slot is free again, under a new generation. */
    rb_sound again = sound_test_create(audio, 480);
    RB_EXPECT(again.id != sound.id);
    RB_EXPECT(rb_sound_is_valid(audio, again));
    rb_audio_shutdown(audio);
}

RB_TEST(audio, sounds_alive_at_shutdown_are_freed) {
    u64       before = rb_memory_get_stats(RB_MEMORY_TAG_AUDIO).live_blocks;
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, 480);
    rb_sound_play(audio, sound, &(rb_sound_play_desc){.loop = true});
    sound_test_create(audio, 480);
    rb_sound_destroy(audio, sound); /* its answer never drained */
    rb_audio_shutdown(audio);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_AUDIO).live_blocks, before);
}

RB_TEST(audio, a_stalled_audio_thread_drops_plays_but_not_releases) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    u64      before = rb_memory_get_stats(RB_MEMORY_TAG_AUDIO).live_blocks;
    rb_sound sound = sound_test_create(audio, 480);
    /* Long enough to fill the queue many times over, however loaded the machine. */
    rb_audio_stall(audio, RB_AUDIO_STALL_MS_MAX);
    u32 sent = 0;
    u32 tried = 0;
    for (u64 start = rb_time_now(); rb_audio_get_stats(audio).commands_dropped == 0 &&
                                    rb_time_now() - start < AUDIO_TEST_TIMEOUT_NS;
         ++tried) {
        sent += rb_sound_play(audio, sound, NULL).id != 0 ? 1u : 0u;
    }
    RB_REQUIRE_EQ_UINT(rb_audio_get_stats(audio).commands_dropped, 1);
    RB_EXPECT_EQ_UINT(tried - sent, 1);
    /* The queue is full: the release waits for rb_audio_update to send it again. */
    rb_sound_destroy(audio, sound);
    RB_EXPECT(audio_test_wait(audio, audio_test_memory_is, &before));
    rb_audio_shutdown(audio);
}

/* ============================================================================
 * Capture (the null backend)
 * ========================================================================== */

RB_TEST(audio, a_capture_holds_what_was_played_exactly) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    const u32 frames = RB_AUDIO_SAMPLE_RATE / 20u; /* 50 ms at 0.5 */
    rb_sound  sound = sound_test_create(audio, frames);
    rb_sound_play(audio, sound, NULL);
    f32 half = 0.5f;
    RB_REQUIRE(audio_test_wait(audio, audio_test_peak_near, &half));
    /* Silence after it: the whole sound was written. The voices' count may lag behind the peak. */
    f32 silent = 0.0f;
    RB_REQUIRE(audio_test_wait(audio, audio_test_peak_near, &silent));

    u32        copied = 0;
    const f32 *captured = rb_audio_capture(audio, RB_AUDIO_SAMPLE_RATE, &copied);
    RB_REQUIRE(captured != NULL);
    RB_EXPECT(copied > frames);
    /* Every frame of the sound, on both channels, at its exact value; silence around it. */
    u32 sounding = 0;
    u32 other = 0;
    for (u32 i = 0; i < copied * RB_AUDIO_CHANNELS; ++i) {
        if (captured[i] == 0.5f) {
            ++sounding;
        } else if (captured[i] != 0.0f) {
            ++other;
        }
    }
    RB_EXPECT_EQ_UINT(sounding, frames * RB_AUDIO_CHANNELS);
    RB_EXPECT_EQ_UINT(other, 0);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_capture_longer_than_what_played_returns_less) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    u64 one = 1;
    RB_REQUIRE(audio_test_wait(audio, audio_test_has_written, &one));
    u32 copied = 0;
    RB_REQUIRE(rb_audio_capture(audio, RB_AUDIO_CAPTURE_FRAMES, &copied) != NULL);
    RB_EXPECT(copied > 0);
    RB_EXPECT(copied < RB_AUDIO_CAPTURE_FRAMES);
    rb_audio_shutdown(audio);
}

RB_TEST(audio, a_capture_is_saved_as_a_float_wav) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_sound sound = sound_test_create(audio, RB_AUDIO_SAMPLE_RATE / 20u);
    rb_sound_play(audio, sound, NULL);
    f32 half = 0.5f;
    RB_REQUIRE(audio_test_wait(audio, audio_test_peak_near, &half));
    const char           *path = "test_audio_capture.wav";
    rb_audio_capture_file file;
    RB_REQUIRE(
        rb_audio_capture_save(audio, rb_string_from_cstr(path), RB_AUDIO_SAMPLE_RATE, &file));
    RB_EXPECT_NEAR(file.peak, 0.5, 0.0);

    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(path), NULL, &data));
    rb_os_file_remove(path);
    RB_EXPECT_EQ_UINT(data.size, file.bytes);
    rb_wav_info info;
    RB_EXPECT(rb_wav_parse(data.bytes, data.size, rb_string_from_cstr(path), &info));
    RB_EXPECT(info.is_float);
    RB_EXPECT_EQ_UINT(info.channels, RB_AUDIO_CHANNELS);
    RB_EXPECT_EQ_UINT(info.sample_rate, RB_AUDIO_SAMPLE_RATE);
    RB_EXPECT_EQ_UINT(info.frames, file.frames);
    rb_file_data_free(&data);
    rb_audio_shutdown(audio);
}

/* The ring's arithmetic without the thread: a state of our own, written near the ring's end. */
static rb_audio g_ring_test_audio;

RB_TEST(audio, a_capture_reads_across_the_end_of_the_ring) {
    rb_audio *audio = &g_ring_test_audio;
    usize     floats = (usize)RB_AUDIO_CAPTURE_FRAMES * RB_AUDIO_CHANNELS;
    audio->capture_ring = RB_ALLOC_ARRAY(rb_heap_allocator(), f32, floats, RB_MEMORY_TAG_AUDIO);
    audio->capture_out = RB_ALLOC_ARRAY(rb_heap_allocator(), f32, floats, RB_MEMORY_TAG_AUDIO);
    RB_REQUIRE(audio->capture_ring != NULL && audio->capture_out != NULL);
    /* A whole ring and 3 frames short of a second one: 6 frames written then cross its end. */
    audio->capture_written = 2u * (u64)RB_AUDIO_CAPTURE_FRAMES - 3u;
    f32 block[6 * RB_AUDIO_CHANNELS];
    for (u32 i = 0; i < 6 * RB_AUDIO_CHANNELS; ++i) {
        block[i] = (f32)i;
    }
    rb_audio_capture_record(audio, block, 6);
    RB_EXPECT(audio->capture_ring[0] == 6.0f); /* the 4th frame went round to the start */

    rb_audio_capture_answer(audio, &(rb_audio_capture_request){.frames = 5, .number = 7});
    RB_EXPECT_EQ_UINT(atomic_load(&audio->capture_answered), 7);
    RB_REQUIRE_EQ_UINT(audio->capture_copied, 5);
    for (u32 i = 0; i < 5 * RB_AUDIO_CHANNELS; ++i) {
        RB_EXPECT(audio->capture_out[i] == block[RB_AUDIO_CHANNELS + i]); /* the last 5, in order */
    }
    RB_FREE_ARRAY(rb_heap_allocator(), audio->capture_ring, f32, floats, RB_MEMORY_TAG_AUDIO);
    RB_FREE_ARRAY(rb_heap_allocator(), audio->capture_out, f32, floats, RB_MEMORY_TAG_AUDIO);
}
