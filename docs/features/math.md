# Math

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.2.0 (2026-11-23) |
| **Code** | `engine/include/reborn/core/math.h` |
| **ADRs** | [0016](../adr/0016-math-and-2d-camera.md), [0026](../adr/0026-vectors-for-angles-and-bounces.md), [orbit-0001](../../games/orbit/adr/orbit-0001-held-controls-and-bounces.md), [0031](../adr/0031-hud-scale-and-clamp.md), [0035](../adr/0035-camera-motion.md), [0052](../adr/0052-user-interface.md), [0078](../adr/0078-a-camera-that-follows.md) |

## Summary
Vectors and matrices for games and the engine: positions and sizes, the camera's projection, the
geometry of moving things (distances, directions, bounces, angles), and blending between two
states to draw motion between steps.

## API
```c
/* A ball inside a ring: bounce when it reaches the wall going outward. */
rb_vec2 offset = rb_vec2_sub(ball, center);
rb_vec2 normal = rb_vec2_normalize(offset);
if (rb_vec2_length(offset) >= radius && rb_vec2_dot(velocity, normal) > 0.0f) {
    velocity = rb_vec2_reflect(velocity, normal); /* same speed, new direction */
}

/* A point on the ring at an angle; a direction turned by a quarter turn. */
rb_vec2 at = rb_vec2_add(center, rb_vec2_scale(rb_vec2_from_angle(angle), radius));
rb_vec2 turned = rb_vec2_rotate(direction, RB_PI * 0.5f);

/* Drawing between two steps: positions straight, angles the shorter way. */
rb_vec2 ball = rb_vec2_lerp(previous.ball, current.ball, alpha);
f32     arc = rb_angle_lerp(previous.arc, current.arc, alpha);
f32     toward_mouse = rb_vec2_angle(rb_vec2_sub(mouse, center));

/* A 0.4 s motion, eased: slow out of the start, slow into the end. */
f32 eased = rb_smoothstep(0.0f, 0.4f, seconds_since_start);

/* Running after something: fast while far, slower as it gets there. */
camera.center = rb_vec2_damp(camera.center, farmer, 8.0f, dt);
```

## Spec
- Header-only, `static inline`, structs by value; stateless, callable from any thread.
- `rb_clamp(value, lo, hi)`: lo below the range, hi above it; NaN comes back NaN. `lo > hi` is a
  bug in the caller (`RB_ASSERT`).
- `rb_vec2 {x, y}`: add, sub, scale, component-wise mul; dot, length, normalize, reflect;
  from an angle, rotated by an angle, its angle (`rb_vec2_angle`, atan2, in [-pi, pi]); lerp.
- `rb_lerp(a, b, t)`: `a + (b - a) t`, 0 gives a, 1 gives b, beyond extends the line.
- `rb_smoothstep(edge0, edge1, x)`, GLSL's: 0 at or below `edge0`, 1 at or above `edge1`,
  `3t² − 2t³` between (0.1 gives 0.028, 0.5 gives 0.5): an eased `t` for a motion that starts
  and stops gently. `edge0 >= edge1` is a bug (`RB_ASSERT`); NaN passes.
- `rb_damp(a, b, rate, dt)`, `rb_vec2_damp`: `a` brought toward `b`, 37% of the way left after
  `1 / rate` seconds, the same at any frame rate, which `rb_lerp` by a fixed part at each step is not.
- `rb_angle_wrap`: the same direction in (-pi, pi]; an angle already there comes back unchanged.
  The shorter turn from a to b is `rb_angle_wrap(b - a)`.
- `rb_angle_lerp(a, b, t)`: from direction a to direction b the shorter way, in (-pi, pi]; between
  opposite ones, either way. For where something points; how far it has turned (a door opening by
  270 degrees) blends with `rb_lerp`.
- `rb_rect {x, y, width, height}`: top-left corner and size. `rb_rect_contains(rect, point)`: the
  edges are inside, an empty rectangle contains nothing. `rb_rect_overlaps(a, b)`: whether they have a
  part in common, not only an edge. `rb_rect_center(rect)`: its middle.
- `rb_mat4` column-major (row r, column c at `m[c * 4 + r]`, as GLSL reads it);
  `rb_mat4_ortho(left, right, top, bottom)` maps that rectangle to Vulkan's -1..1, y down, z 0.
- Angles in radians (`RB_PI`); with y down, a positive angle turns clockwise on screen.
- `rb_vec2_normalize` of the zero vector is the zero vector, never NaN; its `rb_vec2_angle` is 0.
- `rb_vec2_reflect` needs a unit normal: `RB_ASSERT` in debug builds, within 1e-3 on the squared
  length.
- Not yet: matrix multiplication, rotation matrices, 3D types.

## Design
- Inline functions are compiled into the code that includes the header, with that code's flags:
  the reflect assert follows the includer's Debug or Release build.
- They call `sqrtf`, `sinf`, `expf`... from the C library's `<math.h>`; on Linux those live in libm,
  which the engine links `PUBLIC` so every executable using the engine gets it.
- Names follow GLSL (`clamp`, `dot`, `length`, `normalize`, `reflect`): C and shader code read
  alike; `lerp` is the name games use for GLSL's `mix` (ADR orbit-0001).
- `rb_lerp` between two angles sweeps the long way across +-pi (3.10 to -3.10 passes through 0):
  `rb_angle_lerp` blends by the wrapped difference, and wraps the result: at 1 it gives b, not b
  plus a turn.

## History
| Version | What it brought |
|---|---|
| v0.2.0 | Vectors, matrices, rectangles |
| v0.3.0 | Dot, length, normalize, reflect, rotate, angles, `rb_lerp`, `rb_clamp`, `rb_smoothstep` |
| v0.3.3 | `rb_rect_contains` |
| v0.4.0 | `rb_rect_center`, `rb_angle_lerp` |
| v0.5.0 | `rb_damp`, `rb_vec2_damp`, `rb_rect_overlaps` |
