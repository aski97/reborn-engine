/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * reborn-qoa: makes a QOA file from a WAV one, for a game's music: about a fifth
 * of 16-bit samples, at the engine's rate, whatever the WAV's.
 *
 *   reborn-qoa song.wav games/my_game/assets/music/song.qoa
 *
 * It says how far the result is from the original. The second path must end in
 * .qoa: the same one given twice would replace the original. Exit code: 0 when
 * the file is written, 1 when it is not, 2 when the arguments are wrong.
 */
#include <reborn/audio/audio.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>
#include <reborn/core/memory.h>

#include <math.h>
#include <stdio.h>

#include "audio/qoa.h"
#include "audio/resample.h"
#include "audio/wav.h"
#include "core/os/os_file.h"

#define QOA_EXIT_OK     0
#define QOA_EXIT_FAILED 1
#define QOA_EXIT_USAGE  2

/* A sound in 16 bits, at the engine's rate. */
typedef struct qoa_sound {
    const i16 *samples; /* frames * channels, in the arena */
    u32        frames;
    u32        channels;
} qoa_sound;

/* To 16 bits; what is louder than they hold is cut, and told. */
static void qoa_round(const f32 *from, usize count, i16 *to, rb_string path) {
    u32 cut = 0;
    for (usize i = 0; i < count; ++i) {
        f32 value = roundf(from[i] * 32768.0f);
        cut += value < (f32)INT16_MIN || value > (f32)INT16_MAX ? 1u : 0u;
        to[i] = (i16)fminf(fmaxf(value, (f32)INT16_MIN), (f32)INT16_MAX);
    }
    if (cut > 0) {
        RB_LOG_WARN("\"" RB_STRING_FMT "\": %u samples louder than 16 bits hold, cut",
                    RB_STRING_ARG(path), cut);
    }
}

/* The WAV file, its bytes in `file`, at the engine's rate. False (logged) on failure. */
static bool qoa_read_wav(rb_arena *arena, const rb_file_data *file, rb_string path,
                         qoa_sound *out) {
    rb_wav_info wav;
    if (!rb_wav_parse(file->bytes, file->size, path, &wav)) {
        return false;
    }
    u64 frames = rb_resample_frames(wav.frames, wav.sample_rate, RB_AUDIO_SAMPLE_RATE);
    if (frames > UINT32_MAX) {
        RB_LOG_ERROR("\"" RB_STRING_FMT "\" is too long", RB_STRING_ARG(path));
        return false;
    }
    usize count = (usize)frames * wav.channels;
    f32  *decoded = RB_ARENA_PUSH_ARRAY(arena, f32, (usize)wav.frames * wav.channels);
    f32  *converted = RB_ARENA_PUSH_ARRAY(arena, f32, count);
    i16  *samples = RB_ARENA_PUSH_ARRAY(arena, i16, count);
    if (decoded == NULL || converted == NULL || samples == NULL ||
        !rb_wav_decode(&wav, path, decoded)) {
        return false;
    }
    rb_resample_desc desc = {.in = decoded,
                             .frames = wav.frames,
                             .channels = wav.channels,
                             .in_rate = wav.sample_rate,
                             .out_rate = RB_AUDIO_SAMPLE_RATE};
    if (!rb_resample(&desc, converted, rb_heap_allocator())) {
        return false;
    }
    qoa_round(converted, count, samples, path);
    *out = (qoa_sound){.samples = samples, .frames = (u32)frames, .channels = wav.channels};
    return true;
}

/* How much stronger the sound is than what was lost, in dB; -INFINITY for silence. */
static f64 qoa_measure(const qoa_sound *sound, const rb_qoa_info *info) {
    rb_qoa_decoder decoder;
    rb_qoa_decoder_init(&decoder, info);
    const i16 *original = sound->samples;
    f64        kept = 0.0;
    f64        lost = 0.0;
    for (u32 frames; (frames = rb_qoa_decoder_read(&decoder)) > 0;) {
        for (u32 i = 0; i < frames * sound->channels; ++i) {
            f64 sample = (f64)*original++ / 32768.0;
            f64 off = sample - (f64)decoder.samples[i];
            kept += sample * sample;
            lost += off * off;
        }
    }
    return lost > 0.0 ? 10.0 * log10(kept / lost) : (f64)INFINITY;
}

static bool qoa_write_file(rb_arena *arena, const qoa_sound *sound, rb_string path) {
    usize size = rb_qoa_size(sound->frames, sound->channels);
    u8   *bytes = RB_ARENA_PUSH_ARRAY(arena, u8, size);
    if (bytes == NULL) {
        return false;
    }
    rb_qoa_write(sound->samples, sound->frames, sound->channels, RB_AUDIO_SAMPLE_RATE, bytes);
    /* Read as a game will: never a file that it would refuse. */
    rb_qoa_info info;
    if (!rb_qoa_parse(bytes, size, path, &info) || !rb_file_write(path, bytes, size, NULL)) {
        return false;
    }
    printf(RB_STRING_FMT ": %.1f s, %s, %zu bytes, ", RB_STRING_ARG(path),
           (f64)sound->frames / RB_AUDIO_SAMPLE_RATE, sound->channels == 2 ? "stereo" : "mono",
           size);
    f64 over = qoa_measure(sound, &info);
    if (over == -(f64)INFINITY) {
        puts("silent");
    } else {
        printf("%.1f dB over what is lost\n", over);
    }
    return true;
}

static bool qoa_convert(rb_string from, rb_string to) {
    rb_arena     arena;
    rb_file_data file;
    /* Addresses only: a page takes memory when it is written. Hours of music fit. */
    if (!rb_arena_init(&arena, RB_GIB(16))) {
        return false;
    }
    bool ok = false;
    if (rb_file_read(from, NULL, &file)) {
        qoa_sound sound;
        ok = qoa_read_wav(&arena, &file, from, &sound) && qoa_write_file(&arena, &sound, to);
        rb_file_data_free(&file);
    }
    rb_arena_deinit(&arena);
    return ok;
}

static bool qoa_is_named_so(rb_string path) {
    const rb_string ending = RB_STRING(".qoa");
    return path.length > ending.length &&
           rb_string_equals_ignore_case(
               rb_string_slice(path, path.length - ending.length, ending.length), ending);
}

int main(int argc, char **argv) {
    /* Paths are UTF-8, main's arguments on Windows are not. */
    int    utf8_argc = 0;
    char **utf8_argv = rb_os_args_utf8(argc, argv, &utf8_argc);
    int    code = QOA_EXIT_USAGE;
    if (utf8_argc == 3 && qoa_is_named_so(rb_string_from_cstr(utf8_argv[2]))) {
        code = qoa_convert(rb_string_from_cstr(utf8_argv[1]), rb_string_from_cstr(utf8_argv[2]))
                   ? QOA_EXIT_OK
                   : QOA_EXIT_FAILED;
    } else {
        fputs("Usage: reborn-qoa <in.wav> <out.qoa>\n"
              "Makes a QOA file, for a game's music, from a WAV one of any rate.\n",
              stderr);
    }
    rb_os_args_free(argv, utf8_argv);
    return code;
}
