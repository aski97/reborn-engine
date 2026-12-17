/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * WAV files built in memory, for the decoder's and the loader's tests: every
 * format the decoder reads, and the odd shapes real files take, without files
 * in the repository.
 *
 *   u8 bytes[256];
 *   usize size = rb_test_wav_build(bytes, sizeof(bytes),
 *                               &(rb_test_wav_desc){.format = 1, .channels = 1, .rate = 44100,
 *                                                .bits = 16, .data = data, .data_size = 8});
 */
#ifndef RB_TEST_WAV_BYTES_H
#define RB_TEST_WAV_BYTES_H

#include <reborn/core/defines.h>

typedef struct rb_test_wav_desc {
    u32       format; /* 1 PCM, 3 float, or anything else to test refusals */
    u32       channels;
    u32       rate;
    u32       bits;
    const u8 *data;
    u32       data_size;
    /* Fields that bend the file; zero: a plain file. */
    bool extensible;   /* WAVE_FORMAT_EXTENSIBLE, `format` in its GUID */
    bool bad_guid;     /* with `extensible`: a GUID tail that is not the standard one */
    u32  block;        /* the frame size written; 0: channels * bits / 8 */
    bool extra_chunks; /* a "LIST" before "fmt " and an odd-sized "junk" before "data" */
    bool data_first;   /* "data" before "fmt " */
    bool no_format;
    bool no_data;
    u32  data_size_field; /* the size the data chunk claims; 0: data_size */
    u32  riff_size_field; /* the size the RIFF header claims; 0: the real one */
} rb_test_wav_desc;

/* The file into `out` (`capacity` bytes); its size, or 0 if it does not fit. */
usize rb_test_wav_build(u8 *out, usize capacity, const rb_test_wav_desc *desc);

/* Little-endian stores, to fill `data`. */
void rb_test_wav_put_u16(u8 *p, u32 v);
void rb_test_wav_put_u24(u8 *p, u32 v);
void rb_test_wav_put_u32(u8 *p, u32 v);
void rb_test_wav_put_f32(u8 *p, f32 v);

#endif /* RB_TEST_WAV_BYTES_H */
