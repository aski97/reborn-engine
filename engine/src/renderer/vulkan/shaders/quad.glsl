/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// The push constants. Must match rb_vk_quad_push in vulkan_pipeline.h byte for byte: push constant
// blocks use the std430 layout, where a vec4 starts on a 16-byte boundary and a vec2 on an 8-byte
// one. `view` is pushed when the space changes, the rest with each draw, down to `source_size` for
// a plain quad. The circle pipeline shares this layout: circle.glsl keeps `view` and `color` at
// these offsets.
layout(push_constant) uniform Quad {
    vec4 view;        // the current space to normalized coordinates: scale in xy, offset in zw
    vec4 color;       // linear, straight alpha (rb_color); multiplies the texture
    vec2 origin;      // the quad's top-left corner, already turned by the CPU, in the current space
    vec2 axis_x;      // its top edge, left to right, turned
    vec2 axis_y;      // its left edge, top to bottom, turned
    vec2 source;      // where the texture's region begins, in the texture's pixels
    vec2 source_size; // how far it goes from there; negative: backward, mirrored
    // Only for a quad with rounded corners or a border (quad_edges.vert, quad_edges.frag).
    vec2  size;          // its sides' lengths, in the current space
    vec4  border_color;  // linear, straight alpha; transparent without a border
    float corner_radius; // 0: square; at most half the shorter side
    float border_width;  // inward from the edge
    float pixel;         // how much of the current space one pixel measures
} quad;

// Where to read the texture, as fractions of its size, for a point of the region in its pixels: a
// quad never shows what is beside its region, another glyph of the atlas or cell of the sheet.
// A point can be out of it, or right on an edge it shares with the next cell: the center of a pixel
// may fall there, and which of two quads side by side then gets the pixel is up to the GPU. The
// limits are the centers of the first and last pixels the region touches: a filter that blends the
// nearest ones finds no others from there.
vec2 quad_uv(vec2 point, vec2 texture_size) {
    vec2 end = quad.source + quad.source_size;
    vec2 first = floor(min(quad.source, end)) + 0.5;
    vec2 last = max(ceil(max(quad.source, end)) - 0.5, first); // a region without a size: one pixel
    return clamp(point, first, last) / texture_size;
}
