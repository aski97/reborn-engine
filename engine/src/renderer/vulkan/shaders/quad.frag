/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A quad: its texture times its color.
#version 450

#include "quad.glsl"

// The quad's texture and sampler, from the descriptor set bound with the draw. Plain quads bind a
// 1x1 white texture, which leaves the color as it is.
layout(set = 0, binding = 0) uniform sampler2D tex;

layout(location = 0) in vec2 uv;

layout(location = 0) out vec4 out_color;

void main() {
    // The sRGB texture is decoded to linear when sampled; the tint is linear (rb_color). The colors of
    // the texture are already multiplied by their alpha, the tint's here: the blending adds the result
    // as it is, and the sRGB image encodes it on write.
    out_color = texture(tex, uv) * vec4(quad.color.rgb * quad.color.a, quad.color.a);
}
