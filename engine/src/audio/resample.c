/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Sample rate conversion by windowed sinc (ADR 0036, P3).
 *
 * Shannon: a signal holding no frequency above half its rate (the Nyquist
 * limit) is, between its samples, exactly the sum of one sinc per sample,
 * sinc(x) = sin(pi x) / (pi x), centred on the sample and scaled by it. That sum
 * is infinite: it is cut at RB_RESAMPLE_ZEROS zero crossings on each side, and
 * a Blackman window brings the sinc to zero there smoothly, since a hard cut
 * would ring. Going down in rate, the sinc is stretched (its cutoff lowered to
 * the new Nyquist limit) so the frequencies the new rate cannot hold are
 * removed instead of folding back as false tones.
 *
 * Polyphase: an output frame's weights depend only on where it falls between
 * two input frames, its phase, and with rates in a ratio of whole numbers there
 * are few phases: out_rate / gcd(in_rate, out_rate), 160 from 44.1 kHz, one
 * from 96 kHz. Each phase's weights are computed once; the loop over the
 * frames is then multiplications and sums.
 */
#include "audio/resample.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <math.h>
#include <string.h>

/*
 * The cutoff as a fraction of the lower Nyquist limit: the window's slope from
 * pass to stop takes the remaining 5%, so it ends near the limit, not past it.
 */
#define RESAMPLE_CUTOFF 0.95

/*
 * Beyond these the weights are computed for each frame instead (a rate like
 * 47 999 Hz has 48 000 phases): correct, about a hundred times slower.
 */
#define RESAMPLE_MAX_PHASES  4096u
#define RESAMPLE_MAX_WEIGHTS (1u << 20)

u64 rb_resample_frames(u32 frames, u32 in_rate, u32 out_rate) {
    RB_ASSERT(in_rate > 0 && out_rate > 0);
    return ((u64)frames * out_rate + in_rate - 1) / in_rate;
}

static u64 resample_gcd(u64 a, u64 b) {
    while (b != 0) {
        u64 r = a % b;
        a = b;
        b = r;
    }
    return a;
}

/* The windowed sinc at `u` zero crossings from its centre. */
static f64 resample_kernel(f64 u) {
    const f64 pi = 3.14159265358979323846;
    u = fabs(u);
    if (u >= RB_RESAMPLE_ZEROS) {
        return 0.0;
    }
    if (u == 0.0) {
        return 1.0;
    }
    f64 t = u / RB_RESAMPLE_ZEROS;
    f64 blackman = 0.42 + 0.5 * cos(pi * t) + 0.08 * cos(2.0 * pi * t);
    return sin(pi * u) / (pi * u) * blackman;
}

/*
 * The `taps` weights of an output frame `frac` (0..1) past input frame
 * `reach`, for input frames 0..taps-1. Divided by their sum, so a constant
 * stays exactly constant; frames beyond the sound's ends count as silence.
 */
static void resample_weights(f64 frac, f64 cutoff, u32 reach, u32 taps, f32 *weights) {
    f64 sum = 0.0;
    for (u32 j = 0; j < taps; ++j) {
        f64 w = resample_kernel(((f64)j - (f64)reach - frac) * cutoff);
        weights[j] = (f32)w;
        sum += w;
    }
    f32 scale = (f32)(1.0 / sum);
    for (u32 j = 0; j < taps; ++j) {
        weights[j] *= scale;
    }
}

bool rb_resample(const rb_resample_desc *desc, f32 *out, rb_allocator scratch) {
    RB_ASSERT(desc != NULL && desc->in != NULL && out != NULL);
    RB_ASSERT(desc->channels == 1 || desc->channels == 2);
    RB_ASSERT(desc->in_rate > 0 && desc->out_rate > 0);
    u32 channels = desc->channels;
    if (desc->in_rate == desc->out_rate) {
        memcpy(out, desc->in, (usize)desc->frames * channels * sizeof(f32));
        return true;
    }
    u64 in_rate = desc->in_rate;
    u64 out_rate = desc->out_rate;
    /* Going down, the cutoff follows the output's Nyquist limit: c < 1 stretches the sinc. */
    f64 cutoff = RESAMPLE_CUTOFF * (out_rate < in_rate ? (f64)out_rate / (f64)in_rate : 1.0);
    /* How far the kernel reaches, in input frames, on each side; taps from -reach to reach + 1. */
    u32   reach = (u32)ceil(RB_RESAMPLE_ZEROS / cutoff);
    u32   taps = 2 * reach + 2;
    u64   spacing = resample_gcd(in_rate, out_rate); /* between two phases, in 1/out_rate frames */
    u64   phases = out_rate / spacing;
    bool  cached = phases <= RESAMPLE_MAX_PHASES && phases * taps <= RESAMPLE_MAX_WEIGHTS;
    usize count = cached ? (usize)(phases * taps) : taps;
    f32  *weights = RB_ALLOC_ARRAY(scratch, f32, count, RB_MEMORY_TAG_AUDIO);
    if (weights == NULL) {
        RB_LOG_ERROR("Resample: out of memory for the weights (%zu bytes)", count * sizeof(f32));
        return false;
    }
    if (cached) {
        for (u64 p = 0; p < phases; ++p) {
            resample_weights((f64)(p * spacing) / (f64)out_rate, cutoff, reach, taps,
                             weights + p * taps);
        }
    }

    i64 in_frames = desc->frames;
    u64 out_frames = rb_resample_frames(desc->frames, desc->in_rate, desc->out_rate);
    for (u64 n = 0; n < out_frames; ++n) {
        /* Output frame n sits at input position n * in / out: in integers, so it never drifts. */
        u64        position = n * in_rate;
        i64        base = (i64)(position / out_rate);
        u64        phase = position % out_rate; /* past `base`, in 1/out_rate frames */
        const f32 *w = weights;
        if (cached) {
            w += (phase / spacing) * taps;
        } else {
            resample_weights((f64)phase / (f64)out_rate, cutoff, reach, taps, weights);
        }
        /* Only the taps over the sound: the rest multiply silence. */
        i64 first = base - (i64)reach;
        i64 begin = first < 0 ? -first : 0;
        i64 end = in_frames - first < (i64)taps ? in_frames - first : (i64)taps;
        for (u32 c = 0; c < channels; ++c) {
            f32 sum = 0.0f;
            if (end > begin) {
                /* Pointers formed inside the sound only: one before its start is undefined. */
                const f32 *in = desc->in + (first + begin) * (i64)channels + c;
                const f32 *wj = w + begin;
                for (i64 j = 0; j < end - begin; ++j) {
                    sum += wj[j] * in[j * (i64)channels];
                }
            }
            out[n * channels + c] = sum;
        }
    }

    RB_FREE_ARRAY(scratch, weights, f32, count, RB_MEMORY_TAG_AUDIO);
    return true;
}
