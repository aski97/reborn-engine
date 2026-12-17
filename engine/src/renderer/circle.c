/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Circle geometry (ADR 0029): the defaults resolved and the angles turned into
 * cosines and sines on the CPU, so the shader only measures distances. Round
 * caps or an outline, when a game needs them, start here.
 */
#include "renderer/circle_internal.h"

#include <reborn/core/assert.h>

#include <math.h>

bool rb_circle_shape_make(const rb_circle *circle, f32 pixel_size, rb_circle_shape *shape) {
    RB_ASSERT(circle != NULL && shape != NULL);
    /* NaN fails `> 0` too: a shape that would poison every pixel draws nothing. */
    if (!(circle->radius > 0.0f)) {
        return false;
    }
    f32 inner = 0.0f;
    if (circle->thickness > 0.0f && circle->thickness < circle->radius) {
        inner = circle->radius - circle->thickness;
    }
    /*
     * Half a turn either way is the whole circle, sent as (-1, 0) exactly: the
     * shader skips the ends on that value, which cosf(pi) need not give.
     */
    rb_vec2 half_sweep = {-1.0f, 0.0f};
    f32     sweep = fabsf(circle->sweep);
    if (sweep > 0.0f && sweep < 2.0f * RB_PI) {
        half_sweep = rb_vec2_from_angle(sweep * 0.5f);
    }
    *shape = (rb_circle_shape){
        .center = circle->center,
        .outer = circle->radius,
        .inner = inner,
        /* The C library's, accurate at any angle the float holds (ADR 0027). */
        .middle = rb_vec2_from_angle(circle->rotation),
        .half_sweep = half_sweep,
        .extent = circle->radius + pixel_size,
    };
    return true;
}
