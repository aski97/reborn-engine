/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A circle: the square around it, where circle.frag measures each pixel.
#version 450

#include "circle.glsl"

// Two triangles covering the square around the center, as fractions of its half side: no vertex
// buffer, gl_VertexIndex picks the corner.
const vec2 corners[6] = vec2[](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
                               vec2(1.0, 1.0), vec2(-1.0, 1.0), vec2(-1.0, -1.0));

// The corner's offset from the center, in the current space. The rasterizer interpolates it, so
// the fragment shader gets each pixel's offset: measured from the center, it stays precise far
// from the origin of the world, where the coordinates themselves are large.
layout(location = 0) out vec2 out_offset;

void main() {
    vec2 offset = corners[gl_VertexIndex] * circle.extent;
    out_offset = offset;
    gl_Position = vec4((circle.center + offset) * circle.view.xy + circle.view.zw, 0.0, 1.0);
}
