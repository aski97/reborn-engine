/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A quad with rounded corners or a border: how much of each pixel the shape covers, and how much of
// it is border, from one signed distance.
#version 450

#include "quad_texel.glsl"

layout(location = 0) in vec2 corner;
layout(location = 1) in vec2 point; // in the texture's pixels
layout(location = 2) flat in vec4 limits;
layout(location = 3) flat in vec4 tint;
layout(location = 4) flat in vec2 size;
layout(location = 5) flat in vec3 edges; // the corners' radius, the border's width, a pixel's size
layout(location = 6) flat in vec4 border_color;

layout(location = 0) out vec4 out_color;

void main() {
    float corner_radius = edges.x;
    float border_width = edges.y;
    float pixel = edges.z;

    // The distance from the edge, negative inside. A rounded rectangle is a smaller one, its sides
    // `corner_radius` further in, grown by that radius: the distance from the smaller one, less the
    // radius. The four quarters are alike, so `abs` folds them into one. `beyond` is how far the
    // pixel is past the smaller one's sides: both positive near a corner, where the distance is the
    // diagonal; elsewhere the nearest side alone counts.
    vec2  from_center = abs(corner - 0.5) * size;
    vec2  beyond = from_center - (size * 0.5 - corner_radius);
    float dist = length(max(beyond, 0.0)) + min(max(beyond.x, beyond.y), 0.0) - corner_radius;

    // Full half a pixel inside an edge, none half a pixel outside, a straight fade in between. The
    // border's inner edge is where the distance is `border_width` further in.
    float coverage = clamp(0.5 - dist / pixel, 0.0, 1.0);
    float border = clamp(0.5 + (dist + border_width) / pixel, 0.0, 1.0);
    // That sees one inner edge, the nearest. Where less than a pixel is left between two opposite
    // ones, the fill covers no more than that: none, when the borders meet.
    float remaining = min(size.x, size.y) - 2.0 * border_width;
    border = max(border, 1.0 - clamp(remaining / pixel, 0.0, 1.0));

    // The pixels at the edge, centered up to half a pixel outside the quad, read its last ones.
    vec4 fill = quad_texel(point, limits) * tint;

    // The border over the fill, then both over the image, in one blend: two draws would each fade at
    // the outer edge, and the fill would show through the border there. Colors multiplied by their
    // alpha, so one covers the other by a sum, and the coverage fades both together.
    float over = border_color.a * border;
    out_color = (vec4(border_color.rgb * over, over) + fill * (1.0 - over)) * coverage;
}
