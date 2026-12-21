/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// What the quads' two vertex shaders share: a quad's record and its corners. The attributes advance
// once a quad, not once a vertex: the six vertices read the same ones. Their locations are those of
// QUAD_ATTRIBUTES in vulkan_pipeline.c.
layout(location = 0) in vec2 origin; // the top-left corner, already turned by the CPU, in the space
layout(location = 1) in vec2 axis_x; // the top edge, left to right, turned
layout(location = 2) in vec2 axis_y; // the left edge, top to bottom, turned
// The texture's region, in its pixels: where it begins in xy, how far it goes from there in zw;
// negative: backward, mirrored.
layout(location = 3) in vec4 source;
layout(location = 4) in vec4 color; // linear, straight alpha (rb_color); multiplies the texture

// Two triangles sharing the diagonal from the top-left to the bottom-right corner, as fractions of
// the quad's size: gl_VertexIndex picks the corner.
const vec2 corners[6] = vec2[](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0),
                               vec2(1.0, 1.0), vec2(0.0, 1.0), vec2(0.0, 0.0));

// Where a corner lands in the space. Upright, the edges are (width, 0) and (0, height).
vec2 quad_place(vec2 corner) {
    return origin + corner.x * axis_x + corner.y * axis_y;
}

// Which pixel of the texture a corner reads: the same fractions, scaled into the region, its first
// row at the top.
vec2 quad_point(vec2 corner) {
    return source.xy + corner * source.zw;
}

// The first point of the texture a quad may read, in xy, and the last, in zw: it never shows what is
// beside its region, another glyph of the atlas or cell of the sheet. A point can be out of the
// region, or right on an edge it shares with the next cell: the center of a pixel may fall there, and
// which of two quads side by side then gets the pixel is up to the GPU. The limits are the centers of
// the first and last pixels the region touches: a filter that blends the nearest ones finds no others
// from there.
vec4 quad_limits() {
    vec2 end = source.xy + source.zw;
    vec2 first = floor(min(source.xy, end)) + 0.5;
    vec2 last = max(ceil(max(source.xy, end)) - 0.5, first); // a region without a size: one pixel
    return vec4(first, last);
}

// Colors are multiplied by their alpha: those of the textures already are, and the blending adds the
// result as it is.
vec4 premultiplied(vec4 straight) {
    return vec4(straight.rgb * straight.a, straight.a);
}
