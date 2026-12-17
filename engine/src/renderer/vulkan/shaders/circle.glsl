/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// The circle's push constants. Must match rb_vk_circle_push in vulkan_pipeline.h byte for byte
// (std430, see quad.glsl). The circle pipeline shares the quad's layout: `view` and `color` sit
// where quad.glsl has them, so the view pushed at a change of space serves every pipeline, and only
// the rest changes meaning between them.
layout(push_constant) uniform Circle {
    vec4  view;       // the current space to normalized coordinates: scale in xy, offset in zw
    vec4  color;      // linear, straight alpha (rb_color); the coverage multiplies its alpha
    vec2  center;     // in the current space
    float outer;      // the radius
    float inner;      // the ring's inner edge; 0: none, filled
    vec2  middle;     // cosine and sine of the arc's middle
    vec2  half_sweep; // cosine and sine of half the sweep; (-1, 0): the whole circle, no ends
    float extent;     // half the side of the square drawn: the radius plus a pixel
} circle;
