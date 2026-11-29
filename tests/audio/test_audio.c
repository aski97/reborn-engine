/*
 * The audio system (ADR 0036) on the null backend and on fake ones, so the
 * results do not depend on the machine having a device: the thread's loop,
 * underruns, the test tone, and a lost device handed to the null backend and
 * back.
 */
#include "rb_test.h"

#include <reborn/clock.h>

#include <math.h>
#include <stdatomic.h>
#include <string.h>

#include "audio/audio_internal.h"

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
    return strcmp(stats->backend, arg) == 0;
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
    return rb_audio_startup(rb_heap_allocator(),
                            &(rb_audio_config){.backend = "null", .latency_ms = latency_ms}, NULL);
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

RB_TEST(audio, test_tone_reaches_the_written_blocks) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_audio_set_test_tone(audio, 440.0f);
    RB_EXPECT_NEAR((f64)rb_audio_get_stats(audio).tone_hz, 440.0, 1e-3);
    RB_EXPECT(audio_test_wait(audio, audio_test_is_loud, NULL));
    rb_audio_shutdown(audio);
}

RB_TEST(audio, test_tone_is_clamped_to_what_can_be_heard) {
    rb_audio *audio = audio_test_start_null(0);
    RB_REQUIRE(audio != NULL);
    rb_audio_set_test_tone(audio, 5.0f);
    RB_EXPECT_NEAR((f64)rb_audio_get_stats(audio).tone_hz, 20.0, 1e-3);
    rb_audio_set_test_tone(audio, 1e6f);
    RB_EXPECT_NEAR((f64)rb_audio_get_stats(audio).tone_hz, 20000.0, 1e-3);
    rb_audio_set_test_tone(audio, NAN);
    RB_EXPECT_NEAR((f64)rb_audio_get_stats(audio).tone_hz, 0.0, 1e-6);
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
    rb_audio *audio = rb_audio_startup(rb_heap_allocator(),
                                       &(rb_audio_config){.backend = "no-such-backend"}, NULL);
    RB_EXPECT(audio == NULL);
    rb_audio_shutdown(NULL);
}

/* ============================================================================
 * Fake backends: a device that refuses, a device that gets lost
 * ========================================================================== */

/* Read and written from the audio thread and the test: atomics. */
static atomic_bool  fake_refuse; /* open fails */
static atomic_bool  fake_lose;   /* write fails: the device is lost */
static _Atomic(u32) fake_opens;
static _Atomic(u32) fake_quiet_opens;

typedef struct fake_state {
    u32 opened; /* the state is zeroed before each open: this proves it */
} fake_state;

static bool fake_open(void *state, const audio_open_desc *desc, audio_device_info *info) {
    fake_state *s = state;
    if (s->opened != 0) {
        return false;
    }
    atomic_fetch_add(&fake_opens, 1u);
    if (desc->quiet) {
        atomic_fetch_add(&fake_quiet_opens, 1u);
    }
    if (atomic_load(&fake_refuse)) {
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
    return !atomic_load(&fake_lose);
}

static void fake_close(void *state) {
    (void)state;
}

static const audio_backend fake_backend = {
    .name = "fake",
    .state_size = sizeof(fake_state),
    .open = fake_open,
    .wait = fake_wait,
    .write = fake_write,
    .close = fake_close,
};

static const audio_backend *const fake_backends[] = {&fake_backend};

static rb_audio *fake_start(void) {
    return rb_audio_startup(rb_heap_allocator(), &(rb_audio_config){0},
                            &(audio_startup_desc){.backends = fake_backends,
                                                  .backend_count = 1,
                                                  .retry_ns = 20 * RB_NS_PER_MS});
}

static void fake_reset(bool refuse) {
    atomic_store(&fake_refuse, refuse);
    atomic_store(&fake_lose, false);
    atomic_store(&fake_opens, 0u);
    atomic_store(&fake_quiet_opens, 0u);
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
    RB_EXPECT_EQ_UINT(atomic_load(&fake_opens), 1);
    RB_EXPECT_EQ_UINT(atomic_load(&fake_quiet_opens), 0);
    rb_audio_shutdown(audio);
}

static bool audio_test_lost_and_retrying(const rb_audio_stats *stats, const void *arg) {
    (void)arg;
    return strcmp(stats->backend, "null") == 0 && stats->retrying && stats->devices_lost == 1;
}

static bool audio_test_back_on_fake(const rb_audio_stats *stats, const void *arg) {
    (void)arg;
    return strcmp(stats->backend, "fake") == 0 && !stats->retrying;
}

RB_TEST(audio, a_lost_device_hands_over_to_null_and_comes_back) {
    fake_reset(false);
    rb_audio *audio = fake_start();
    RB_REQUIRE(audio != NULL);
    RB_REQUIRE(audio_test_wait(audio, audio_test_backend_is, "fake"));

    /* Lost, and every retry refused: silent, retrying quietly. */
    atomic_store(&fake_refuse, true);
    atomic_store(&fake_lose, true);
    RB_EXPECT(audio_test_wait(audio, audio_test_lost_and_retrying, NULL));
    u32 quiet = 0;
    for (u64 start = rb_time_now(); quiet < 2 && rb_time_now() - start < AUDIO_TEST_TIMEOUT_NS;) {
        rb_time_sleep(RB_NS_PER_MS);
        quiet = atomic_load(&fake_quiet_opens);
    }
    RB_EXPECT(quiet >= 2);

    /* The device is back: the next retry takes it. */
    atomic_store(&fake_lose, false);
    atomic_store(&fake_refuse, false);
    RB_EXPECT(audio_test_wait(audio, audio_test_back_on_fake, NULL));
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(audio).devices_lost, 1);
    rb_audio_shutdown(audio);
}
