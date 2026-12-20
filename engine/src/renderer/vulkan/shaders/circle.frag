/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A circle: how much of each pixel the shape covers, from its distance from the edge.
#version 450

#include "circle.glsl"

// This pixel's offset from the circle's center, in the current space.
layout(location = 0) in vec2 offset;

layout(location = 0) out vec4 out_color;

void main() {
    // How much of the space one pixel measures: how far the offset moves from this pixel to the
    // next. The GPU shades pixels in 2x2 blocks, so it knows the neighbors' values (dFdx across,
    // dFdy down). Exact here, since the offset is linear across the square; outside any branch,
    // where every pixel of the block computes it.
    float pixel = length(vec2(dFdx(offset.x), dFdy(offset.x)));
    float dist = length(offset);

    // Signed distance from the shape's edge: negative inside, positive outside. Each edge gives
    // one; `max` keeps the one the pixel is furthest past, which is the intersection.
    float d = dist - circle.outer;
    if (circle.inner > 0.0) {
        // A ring: also outside where it is closer to the center than the inner edge.
        d = max(d, circle.inner - dist);
    }
    if (circle.half_sweep.x > -1.0) {
        // An arc. Turned into its frame, with the middle along +x, and mirrored across that axis:
        // both ends become the one at the angle of half the sweep, above.
        vec2 p = vec2(dot(offset, circle.middle),
                      abs(circle.middle.x * offset.y - circle.middle.y * offset.x));
        vec2 end = circle.half_sweep;
        // Signed distance from the end's line, positive past it (cross product).
        float past = end.x * p.y - end.y * p.x;
        // Behind the center the end's nearest point is the center itself, not the line, which goes
        // on past it: measured from the line, an arc thinner than a pixel would show again on the
        // opposite side.
        float wedge = dot(p, end) > 0.0 ? past : sign(past) * length(p);
        d = max(d, wedge);
    }

    // Covered where the edge is half a pixel away or more inside, empty half a pixel outside, a
    // straight fade in between: the antialiasing. The color is multiplied by its alpha, as in every
    // draw.
    float coverage = clamp(0.5 - d / pixel, 0.0, 1.0);
    float alpha = circle.color.a * coverage;
    out_color = vec4(circle.color.rgb * alpha, alpha);
}
