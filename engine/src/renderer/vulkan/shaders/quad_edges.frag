/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A quad with rounded corners or a border: how much of each pixel the shape covers, and how much of
// it is border, from one signed distance.
#version 450

#include "quad.glsl"

layout(set = 0, binding = 0) uniform sampler2D tex;

layout(location = 0) in vec2 corner;

layout(location = 0) out vec4 out_color;

void main() {
    // The distance from the edge, negative inside. A rounded rectangle is a smaller one, its sides
    // `corner_radius` further in, grown by that radius: the distance from the smaller one, less the
    // radius. The four quarters are alike, so `abs` folds them into one. `beyond` is how far the
    // pixel is past the smaller one's sides: both positive near a corner, where the distance is the
    // diagonal; elsewhere the nearest side alone counts.
    vec2  from_center = abs(corner - 0.5) * quad.size;
    vec2  beyond = from_center - (quad.size * 0.5 - quad.corner_radius);
    float dist = length(max(beyond, 0.0)) + min(max(beyond.x, beyond.y), 0.0) - quad.corner_radius;

    // Full half a pixel inside an edge, none half a pixel outside, a straight fade in between. The
    // border's inner edge is where the distance is `border_width` further in.
    float coverage = clamp(0.5 - dist / quad.pixel, 0.0, 1.0);
    float border = clamp(0.5 + (dist + quad.border_width) / quad.pixel, 0.0, 1.0);
    // That sees one inner edge, the nearest. Where less than a pixel is left between two opposite
    // ones, the fill covers no more than that: none, when the borders meet.
    float remaining = min(quad.size.x, quad.size.y) - 2.0 * quad.border_width;
    border = max(border, 1.0 - clamp(remaining / quad.pixel, 0.0, 1.0));

    // The pixels at the edge, centered up to half a pixel outside the quad, read the last pixel
    // inside it: further out is another glyph of the atlas, another frame of the sheet.
    vec2 half_pixel = min(0.5 * quad.pixel / quad.size, 0.5);
    vec2 inside = clamp(corner, half_pixel, 1.0 - half_pixel);
    vec4 fill = texture(tex, quad.uv_offset + inside * quad.uv_size) * quad.color;

    // The border over the fill, then both over the image, in one blend: two draws would each fade at
    // the outer edge, and the fill would show through the border there. Straight alpha, so the sum
    // is divided by its alpha.
    float over = quad.border_color.a * border;
    float under = fill.a * (1.0 - over);
    float alpha = over + under;
    vec3  mixed = quad.border_color.rgb * over + fill.rgb * under;
    out_color = vec4(alpha > 0.0 ? mixed / alpha : vec3(0.0), alpha * coverage);
}
