/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A quad with rounded corners or a border: as quad.vert, a pixel larger on every side.
#version 450

#include "quad.glsl"
#include "view.glsl"

// After the quad's: EDGED_QUAD_ATTRIBUTES in vulkan_pipeline.c.
layout(location = 5) in vec2 size;  // the sides' lengths, in the current space
layout(location = 6) in vec2 edges; // the corners' radius (0: square) and the border's width
layout(location = 7) in vec4 border_color; // linear, straight alpha; transparent without a border
layout(location = 8) in float pixel;       // how much of the current space one pixel measures

// Where the pixel is in the quad, 0 to 1 along each edge; a little beyond in the pixel added.
layout(location = 0) out vec2 out_corner;
layout(location = 1) out vec2 out_point;
layout(location = 2) flat out vec4 out_limits;
layout(location = 3) flat out vec4 out_tint;
layout(location = 4) flat out vec2 out_size;
layout(location = 5) flat out vec3 out_edges;
layout(location = 6) flat out vec4 out_border_color;

void main() {
    // The GPU shades a pixel only when its center is inside the triangles. An edge between two pixel
    // centers covers part of a pixel whose center is outside it: without the margin that pixel would
    // stay empty.
    vec2 corner = corners[gl_VertexIndex];
    corner += (corner * 2.0 - 1.0) * pixel / size;
    gl_Position = to_image(quad_place(corner));
    out_corner = corner;
    out_point = quad_point(corner);
    out_limits = quad_limits();
    out_tint = premultiplied(color);
    out_size = size;
    out_edges = vec3(edges, pixel);
    out_border_color = border_color;
}
