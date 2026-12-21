/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A quad: its corners, along the two edges the CPU has turned.
#version 450

#include "quad.glsl"
#include "view.glsl"

// The rasterizer interpolates the point for every pixel; `flat` values are the same all over.
layout(location = 0) out vec2 out_point;
layout(location = 1) flat out vec4 out_limits;
layout(location = 2) flat out vec4 out_tint;

void main() {
    vec2 corner = corners[gl_VertexIndex];
    gl_Position = to_image(quad_place(corner));
    out_point = quad_point(corner);
    out_limits = quad_limits();
    out_tint = premultiplied(color);
}
