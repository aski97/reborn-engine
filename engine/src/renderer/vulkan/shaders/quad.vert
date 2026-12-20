/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A quad: its corners, along the two edges the CPU has turned.
#version 450

#include "quad.glsl"

// Two triangles sharing the diagonal from the top-left to the bottom-right corner, as fractions
// of the quad's size: no vertex buffer, gl_VertexIndex picks the corner.
const vec2 corners[6] = vec2[](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0),
                               vec2(1.0, 1.0), vec2(0.0, 1.0), vec2(0.0, 0.0));

// Where in the texture this corner reads, in its pixels: the same fractions, scaled into the region
// the draw asked for, its first row at the top. The rasterizer interpolates it for every pixel.
layout(location = 0) out vec2 out_point;

void main() {
    vec2 corner = corners[gl_VertexIndex];
    // Upright, the edges are (width, 0) and (0, height).
    vec2 point = quad.origin + corner.x * quad.axis_x + corner.y * quad.axis_y;
    // The view maps the space onto Vulkan's normalized coordinates, -1 at the viewport's top-left
    // edge and +1 at its bottom-right, y down. A 2D space only stretches and moves.
    gl_Position = vec4(point * quad.view.xy + quad.view.zw, 0.0, 1.0);
    out_point = quad.source + corner * quad.source_size;
}
