/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// The push constants. Must match rb_vk_quad_push in vulkan_pipeline.h byte for byte: push constant
// blocks use the std430 layout, where a vec4 starts on a 16-byte boundary and a vec2 on an 8-byte
// one. `view` is pushed when the space changes, the rest with each draw, down to `uv_size` for a
// plain quad. The circle pipeline shares this layout: circle.glsl keeps `view` and `color` at these
// offsets.
layout(push_constant) uniform Quad {
    vec4 view;      // the current space to normalized coordinates: scale in xy, offset in zw
    vec4 color;     // linear, straight alpha (rb_color); multiplies the texture (ADR 0017)
    vec2 origin;    // the quad's top-left corner, already turned by the CPU, in the current space
    vec2 axis_x;    // its top edge, left to right, turned
    vec2 axis_y;    // its left edge, top to bottom, turned
    vec2 uv_offset; // the texture region's top-left corner, as fractions of the texture (ADR 0018)
    vec2 uv_size;   // the region's size, as fractions of the texture
    // Only for a quad with rounded corners or a border (quad_edges.vert, quad_edges.frag).
    vec2  size;          // its sides' lengths, in the current space
    vec4  border_color;  // linear, straight alpha; transparent without a border
    float corner_radius; // 0: square; at most half the shorter side
    float border_width;  // inward from the edge
    float pixel;         // how much of the current space one pixel measures
} quad;
