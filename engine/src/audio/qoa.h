/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * QOA, the Quite OK Audio format (qoaformat.org): 16-bit sound in a fifth of the
 * bytes, so cheap to decode that a voice does it while it plays.
 *
 *   rb_qoa_info info;
 *   if (rb_qoa_parse(bytes, size, RB_STRING("song.qoa"), &info)) {
 *       rb_qoa_decoder decoder;
 *       rb_qoa_decoder_init(&decoder, &info);
 *       for (u32 frames; (frames = rb_qoa_decoder_read(&decoder)) > 0;) {
 *           ... decoder.samples: frames * info.channels, -1..1, interleaved ...
 *       }
 *   }
 *
 * Each sample is guessed from the four before it, and only the error of the
 * guess is kept, in 3 bits. Twenty of them and the scale they share are a slice,
 * 8 bytes; 256 slices a channel are a block, which begins with the state of the
 * guess. The format calls a block a frame: here a frame is a sample for each
 * channel, as everywhere else.
 */
#ifndef RB_AUDIO_QOA_H
#define RB_AUDIO_QOA_H

#include <reborn/core/string.h>

#define RB_QOA_SLICE_FRAMES 20u
#define RB_QOA_BLOCK_FRAMES (256u * RB_QOA_SLICE_FRAMES)
#define RB_QOA_MAX_CHANNELS 2u

typedef struct rb_qoa_info {
    u32       sample_rate;
    u32       channels; /* 1 or 2 */
    u32       frames;
    const u8 *blocks; /* the first one, inside the parsed bytes */
} rb_qoa_info;

/* Whether the bytes begin as a QOA file does. */
bool rb_qoa_is_file(const u8 *bytes, usize size);

/*
 * Checks a whole file, every block's header, so that decoding it later cannot
 * fail; `name` is for the log. False (logged), *out zeroed, when it is not one,
 * is cut short, does not say its length, has headers that do not agree, or
 * channels other than 1 or 2. `out->blocks` points into `bytes`, which must
 * outlive it.
 */
bool rb_qoa_parse(const u8 *bytes, usize size, rb_string name, rb_qoa_info *out);

/* What guesses a channel's next sample. */
typedef struct rb_qoa_predictor {
    i32 history[4]; /* the last samples, the newest last */
    i32 weights[4];
} rb_qoa_predictor;

typedef struct rb_qoa_decoder {
    const u8        *next; /* the slice or the block to read */
    u32              channels;
    u32              frames_left; /* in the file */
    u32              block_left;  /* frames in the block */
    rb_qoa_predictor predictors[RB_QOA_MAX_CHANNELS];
    f32              samples[RB_QOA_SLICE_FRAMES * RB_QOA_MAX_CHANNELS]; /* the last read */
} rb_qoa_decoder;

/* At the first frame of a file that rb_qoa_parse accepted. */
void rb_qoa_decoder_init(rb_qoa_decoder *decoder, const rb_qoa_info *info);

/*
 * The next frames into `samples`: RB_QOA_SLICE_FRAMES, fewer at the end of the
 * file, then 0. From any thread; no memory, no log.
 */
u32 rb_qoa_decoder_read(rb_qoa_decoder *decoder);

/* The bytes of a file with `frames` frames, more than 0. */
usize rb_qoa_size(u32 frames, u32 channels);

/*
 * `samples` (frames * channels, interleaved) as a file into `out`,
 * rb_qoa_size() bytes. Slow, each slice tried at 16 scales: for the tool that
 * prepares a game's files, not for a game.
 */
void rb_qoa_write(const i16 *samples, u32 frames, u32 channels, u32 sample_rate, u8 *out);

/* ============================================================================
 * What reading and writing share
 * ========================================================================== */

/* "qoaf", then the frames of the file. */
#define RB_QOA_HEADER_SIZE 8u

static inline u32 rb_qoa_slices(u32 frames) {
    return frames / RB_QOA_SLICE_FRAMES + (frames % RB_QOA_SLICE_FRAMES != 0 ? 1u : 0u);
}

/* Its header, each channel's predictor, its slices; at most 4136 bytes, a u16 in the header. */
static inline u32 rb_qoa_block_size(u32 frames, u32 channels) {
    return 8u + channels * (16u + 8u * rb_qoa_slices(frames));
}

/* The error of a guess, by its slice's scale and its 3 bits. */
extern const i16 RB_QOA_ERRORS[16][8];

/*
 * The guess for the next sample. The sum is in 64 bits: with the weights of a
 * file made to break us it goes past what 32 hold.
 */
static inline i32 rb_qoa_predict(const rb_qoa_predictor *predictor) {
    i64 sum = 0;
    for (u32 i = 0; i < 4; ++i) {
        sum += (i64)predictor->weights[i] * predictor->history[i];
    }
    return (i32)(sum >> 13);
}

static inline i32 rb_qoa_clamp_sample(i32 value) {
    return value < INT16_MIN ? INT16_MIN : value > INT16_MAX ? INT16_MAX : value;
}

/* Learns from what the sample was and by how much the guess was wrong. */
static inline void rb_qoa_learn(rb_qoa_predictor *predictor, i32 sample, i32 error) {
    i32 step = error >> 4;
    for (u32 i = 0; i < 4; ++i) {
        predictor->weights[i] += predictor->history[i] < 0 ? -step : step;
    }
    predictor->history[0] = predictor->history[1];
    predictor->history[1] = predictor->history[2];
    predictor->history[2] = predictor->history[3];
    predictor->history[3] = sample;
}

#endif /* RB_AUDIO_QOA_H */
