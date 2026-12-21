/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// The batch's texture and sampler, for the quads' two fragment shaders. Plain quads have a 1x1 white
// one, which leaves the color as it is.
layout(set = 0, binding = 0) uniform sampler2D tex;

// The texture at `point`, in its pixels, kept inside the quad's region (quad_limits).
vec4 quad_texel(vec2 point, vec4 limits) {
    return texture(tex, clamp(point, limits.xy, limits.zw) / vec2(textureSize(tex, 0)));
}
