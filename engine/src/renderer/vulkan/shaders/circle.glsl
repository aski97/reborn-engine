// The circle's push constants (ADR 0029). Must match rb_vk_circle_push in vulkan_pipeline.h byte
// for byte (std430: offsets 0, 64, 80, 88, 92, 96, 104, 112; 116 bytes). The circle pipeline
// shares the quad's layout: `view` and `color` sit where quad.glsl has them, so the view pushed at
// a change of space serves both pipelines, and only the rest changes meaning between them.
layout(push_constant) uniform Circle {
    mat4  view;       // the current space (world units or pixels) to normalized coordinates
    vec4  color;      // linear, straight alpha (rb_color); the coverage multiplies its alpha
    vec2  center;     // in the current space
    float outer;      // the radius
    float inner;      // the ring's inner edge; 0: none, filled
    vec2  middle;     // cosine and sine of the arc's middle
    vec2  half_sweep; // cosine and sine of half the sweep; (-1, 0): the whole circle, no ends
    float extent;     // half the side of the square drawn: the radius plus a pixel
} circle;
