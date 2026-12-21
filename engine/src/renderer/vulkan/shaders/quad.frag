/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// A quad: its texture times its color.
#version 450

#include "quad_texel.glsl"

layout(location = 0) in vec2 point; // in the texture's pixels
layout(location = 1) flat in vec4 limits;
layout(location = 2) flat in vec4 tint;

layout(location = 0) out vec4 out_color;

void main() {
    // The sRGB texture is decoded to linear when sampled; the tint is linear. The sRGB image encodes
    // the result on write.
    out_color = quad_texel(point, limits) * tint;
}
