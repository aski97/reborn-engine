/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A circle: the square around it, where circle.frag measures each pixel.
#version 450

#include "view.glsl"

// A circle's record, read once a circle: CIRCLE_ATTRIBUTES in vulkan_pipeline.c.
layout(location = 0) in vec2 center;     // in the current space
layout(location = 1) in vec2 radii;      // the outer edge; the ring's inner one, 0: none, filled
layout(location = 2) in vec2 middle;     // cosine and sine of the arc's middle
layout(location = 3) in vec2 half_sweep; // of half the sweep; (-1, 0): the whole circle, no ends
layout(location = 4) in float extent;    // half the side of the square: the radius plus a pixel
layout(location = 5) in vec4 color;      // linear, straight alpha (rb_color)

// Two triangles covering the square around the center, as fractions of its half side.
const vec2 corners[6] = vec2[](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
                               vec2(1.0, 1.0), vec2(-1.0, 1.0), vec2(-1.0, -1.0));

// The corner's offset from the center, in the current space. The rasterizer interpolates it, so
// the fragment shader gets each pixel's offset: measured from the center, it stays precise far
// from the origin of the world, where the coordinates themselves are large.
layout(location = 0) out vec2 out_offset;
layout(location = 1) flat out vec2 out_radii;
layout(location = 2) flat out vec2 out_middle;
layout(location = 3) flat out vec2 out_half_sweep;
layout(location = 4) flat out vec4 out_color;

void main() {
    vec2 offset = corners[gl_VertexIndex] * extent;
    gl_Position = to_image(center + offset);
    out_offset = offset;
    out_radii = radii;
    out_middle = middle;
    out_half_sweep = half_sweep;
    out_color = color;
}
