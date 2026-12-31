/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sounds loaded from files: WAV converted to 48 kHz, QOA kept as it is, both
 * described by rb_sound_get_info with the file's format; failures logged and
 * returned. On the null backend: no device needed. The files' shapes and
 * formats are test_wav.c's and test_qoa.c's.
 */
#include "rb_test.h"

#include <math.h>

#include <reborn/core/file.h>

#include <string.h>

#include "audio/audio_internal.h"
#include "audio/qoa.h"
#include "core/os/os_file.h"
#include "wav_bytes.h"

/* A second of 16-bit mono at `rate`, written to `path`: silence, the samples do not matter here. */
static bool audio_load_test_write(const char *path, u32 rate) {
    usize data_size = (usize)rate * 2;
    usize capacity = data_size + 64;
    u8   *data = RB_ALLOC_ARRAY(rb_heap_allocator(), u8, data_size, RB_MEMORY_TAG_GENERAL);
    u8   *file = RB_ALLOC_ARRAY(rb_heap_allocator(), u8, capacity, RB_MEMORY_TAG_GENERAL);
    memset(data, 0, data_size);
    usize size = rb_test_wav_build(file, capacity,
                                   &(rb_test_wav_desc){.format = 1,
                                                       .channels = 1,
                                                       .rate = rate,
                                                       .bits = 16,
                                                       .data = data,
                                                       .data_size = (u32)data_size});
    bool  written = size > 0 && rb_file_write(rb_string_from_cstr(path), file, size, NULL);
    RB_FREE_ARRAY(rb_heap_allocator(), data, u8, data_size, RB_MEMORY_TAG_GENERAL);
    RB_FREE_ARRAY(rb_heap_allocator(), file, u8, capacity, RB_MEMORY_TAG_GENERAL);
    return written;
}

static rb_audio *audio_load_test_start(void) {
    return rb_audio_startup(rb_heap_allocator(), &(rb_audio_config){.backend = RB_STRING("null")},
                            NULL);
}

RB_TEST(audio_load, a_wav_file_becomes_a_sound_at_48_khz) {
    const char *path = "test_audio_load_44k.wav";
    RB_REQUIRE(audio_load_test_write(path, 44100));
    rb_audio *audio = audio_load_test_start();
    RB_REQUIRE(audio != NULL);

    rb_sound sound = rb_sound_load(audio, rb_string_from_cstr(path), NULL);
    RB_EXPECT(rb_sound_is_valid(audio, sound));
    rb_sound_info info;
    RB_REQUIRE(rb_sound_get_info(audio, sound, &info));
    RB_EXPECT_EQ_STR(info.name, path); /* no name given: the path */
    RB_EXPECT_EQ_UINT(info.frames, 48000);
    RB_EXPECT_EQ_UINT(info.channels, 1);
    RB_EXPECT_EQ_UINT(info.source_rate, 44100);
    RB_EXPECT_EQ_UINT(info.source_bits, 16);
    RB_EXPECT(!info.source_float);
    RB_EXPECT(!info.source_qoa);
    RB_EXPECT_EQ_UINT(info.bytes, 48000 * sizeof(f32));

    rb_sound named = rb_sound_load(audio, rb_string_from_cstr(path),
                                   &(rb_sound_load_desc){.name = RB_STRING("bounce")});
    RB_REQUIRE(rb_sound_get_info(audio, named, &info));
    RB_EXPECT_EQ_STR(info.name, "bounce");

    /* 30 bytes, then a character of two where one is left: the name stays valid UTF-8. */
    rb_sound cut = rb_sound_load(
        audio, rb_string_from_cstr(path),
        &(rb_sound_load_desc){.name = RB_STRING("sounds/a_name_thirty_bytes_lon\xC3\xA0")});
    RB_REQUIRE(rb_sound_get_info(audio, cut, &info));
    RB_EXPECT_EQ_STR(info.name, "sounds/a_name_thirty_bytes_lon");

    rb_audio_shutdown(audio);
    rb_os_file_remove(path);
}

RB_TEST(audio_load, a_file_at_48_khz_keeps_its_frames) {
    const char *path = "test_audio_load_48k.wav";
    RB_REQUIRE(audio_load_test_write(path, 48000));
    rb_audio *audio = audio_load_test_start();
    RB_REQUIRE(audio != NULL);
    rb_sound_info info;
    RB_REQUIRE(
        rb_sound_get_info(audio, rb_sound_load(audio, rb_string_from_cstr(path), NULL), &info));
    RB_EXPECT_EQ_UINT(info.frames, 48000);
    RB_EXPECT_EQ_UINT(info.source_rate, 48000);
    rb_audio_shutdown(audio);
    rb_os_file_remove(path);
}

/* A tenth of a second of a 440 Hz sine in stereo at `rate`, its peak 8000, written to `path`; its
 * size, 0 on failure. */
static usize audio_load_test_write_qoa(const char *path, u32 rate) {
    static i16 samples[4800 * 2];
    static u8  bytes[8192];
    for (u32 i = 0; i < RB_ARRAY_COUNT(samples); ++i) {
        samples[i] = (i16)(8000.0f * sinf(6.2831853f * 440.0f * (f32)(i / 2) / 48000.0f));
    }
    usize size = rb_qoa_size(4800, 2);
    if (size > sizeof(bytes)) {
        return 0;
    }
    rb_qoa_write(samples, 4800, 2, rate, bytes);
    return rb_file_write(rb_string_from_cstr(path), bytes, size, NULL) ? size : 0;
}

RB_TEST(audio_load, a_qoa_file_stays_as_it_is_and_is_heard) {
    /* The file's name does not say what it is. */
    const char *path = "test_audio_load_qoa.sound";
    usize       size = audio_load_test_write_qoa(path, 48000);
    RB_REQUIRE(size > 0);
    u64       before = rb_memory_get_stats(RB_MEMORY_TAG_AUDIO).live_blocks;
    rb_audio *audio = audio_load_test_start();
    RB_REQUIRE(audio != NULL);
    rb_sound      sound = rb_sound_load(audio, rb_string_from_cstr(path), NULL);
    rb_sound_info info;
    RB_REQUIRE(rb_sound_get_info(audio, sound, &info));
    RB_EXPECT_EQ_UINT(info.frames, 4800);
    RB_EXPECT_EQ_UINT(info.channels, 2);
    RB_EXPECT_EQ_UINT(info.bytes, size);
    RB_EXPECT_EQ_UINT(info.source_rate, 48000);
    RB_EXPECT_EQ_UINT(info.source_bits, 16);
    RB_EXPECT(info.source_qoa);

    rb_sound_play(audio, sound, &(rb_sound_play_desc){.loop = true});
    f32 peak = 0.0f;
    for (u64 start = rb_time_now(); peak < 0.23f && rb_time_now() - start < 5u * RB_NS_PER_S;) {
        rb_audio_update(audio);
        peak = rb_audio_get_stats(audio).peak;
        rb_time_sleep(RB_NS_PER_MS);
    }
    RB_EXPECT_NEAR(peak, 8000.0 / 32768.0, 0.02);
    /* Destroyed while it plays: the voice lets go of the file, then its memory goes back. */
    rb_sound_destroy(audio, sound);
    rb_audio_shutdown(audio);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_AUDIO).live_blocks, before);
    rb_os_file_remove(path);
}

RB_TEST(audio_load, a_qoa_file_at_another_rate_is_refused) {
    const char *path = "test_audio_load_qoa_44k.qoa";
    RB_REQUIRE(audio_load_test_write_qoa(path, 44100) > 0);
    rb_audio *audio = audio_load_test_start();
    RB_REQUIRE(audio != NULL);
    RB_EXPECT_EQ_UINT(rb_sound_load(audio, rb_string_from_cstr(path), NULL).id, 0);
    rb_audio_shutdown(audio);
    rb_os_file_remove(path);
}

RB_TEST(audio_load, missing_and_broken_files_give_a_zero_handle) {
    const char *path = "test_audio_load_broken.wav";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "RIFF\0\0\0\0WAVEjunk", 16, NULL));
    rb_audio *audio = audio_load_test_start();
    RB_REQUIRE(audio != NULL);
    RB_EXPECT_EQ_UINT(rb_sound_load(audio, RB_STRING("test_audio_load_missing.wav"), NULL).id, 0);
    RB_EXPECT_EQ_UINT(rb_sound_load(audio, rb_string_from_cstr(path), NULL).id, 0);
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(audio).sounds, 0);
    rb_audio_shutdown(audio);
    rb_os_file_remove(path);
}
