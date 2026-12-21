/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

// The space the shapes are in, for every vertex shader: the only push constants, set when the space
// changes. Must match RB_VK_VIEW_PUSH_SIZE in vulkan_pipeline.h.
layout(push_constant) uniform View {
    vec4 view; // to normalized coordinates: scale in xy, offset in zw
};

// Vulkan's normalized coordinates are -1 at the viewport's top-left edge and +1 at its bottom-right,
// y down. A 2D space only stretches and moves.
vec4 to_image(vec2 point) {
    return vec4(point * view.xy + view.zw, 0.0, 1.0);
}
