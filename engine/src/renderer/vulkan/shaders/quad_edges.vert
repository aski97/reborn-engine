/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A quad with rounded corners or a border: as quad.vert, a pixel larger on every side.
#version 450

#include "quad.glsl"

const vec2 corners[6] = vec2[](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0),
                               vec2(1.0, 1.0), vec2(0.0, 1.0), vec2(0.0, 0.0));

// Where the pixel is in the quad, 0 to 1 along each edge; a little beyond in the pixel added.
layout(location = 0) out vec2 out_corner;

void main() {
    // The GPU shades a pixel only when its center is inside the triangles. An edge between two pixel
    // centers covers part of a pixel whose center is outside it: without the margin that pixel would
    // stay empty.
    vec2 corner = corners[gl_VertexIndex];
    corner += (corner * 2.0 - 1.0) * quad.pixel / quad.size;
    vec2 point = quad.origin + corner.x * quad.axis_x + corner.y * quad.axis_y;
    gl_Position = vec4(point * quad.view.xy + quad.view.zw, 0.0, 1.0);
    out_corner = corner;
}
