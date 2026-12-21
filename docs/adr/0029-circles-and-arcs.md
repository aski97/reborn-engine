# 0029 — Circles and arcs

- **Status:** Accepted
- **Changed by:** [0063](0063-rounded-corners-and-borders.md) (the push constants hold other fields);
  [0072](0072-batched-2d-renderer.md) (a circle's data are a record in a buffer, not push constants)
- **Date:** 2026-11-28

## Context
Orbit is made of round things: a ball (a disc), a ring that shrinks every step, and an arc along
the ring that the player turns. The GPU rasterizes triangles only, and the renderer draws quads
(ADR 0015): a pixel is covered when its center is inside a triangle, so every edge that is not
along the pixel grid comes out as steps (aliasing). The pipeline has one sample per pixel, no
antialiasing. The sandbox's bounce demo draws its ring as 32 turned sprites (ADR 0027): enlarged,
every segment shows its steps, and a shrinking ring would move them every frame.
The quad's push constants use 120 of the 128 bytes every device guarantees. Shapes
generalize now when later changes would be costly (ADR 0027).

## Options
**A. How round shapes are drawn**
1. In the game, with today's sprites: a disc texture drawn in code, the ring and the arc as turned
   segments — no engine change; edges in steps that move as the ring shrinks, seams where
   translucent segments overlap, a segment count to pick per radius, a texture blurred when drawn
   larger than its pixels.
2. In the engine, computed per pixel: one quad covering the shape, its fragment shader measures
   each pixel's signed distance from the shape's edge (negative inside) and covers the pixel by
   that much — round and smooth at any size, no steps without multisampling, one draw per shape;
   a second pipeline and push constant block, shape math in GLSL (checked through captures).
3. In the engine, as triangles from the CPU (a fan for a disc, strips for rings and arcs) in a
   vertex buffer — the most general (any polygon, lines, later meshes); brings the batched
   renderer's per-frame vertex buffer forward, and edges stay in steps without multisampling.

**B. How a game asks for one** (A2)
1. A function per shape: `rb_renderer_draw_circle`, `_draw_ring`, `_draw_arc` — explicit; every
   later property multiplies them.
2. One struct, like `rb_sprite`: a disc, a ring, an arc and a filled sector are the same shape
   with a thickness and a sweep whose zero is the default — later properties are fields.

**C. The ends of an arc**
1. Flat, cut along the radius — the test "is this angle within the arc" is all a game's
   collision needs.
2. Round caps — softer look; a collision needs the caps as circles too.

## Decision
**A2, B2, C1.** A3 goes to the backlog for polygons and lines (with the batched renderer), not
for circles, which A2 draws smoother.
```c
typedef struct rb_circle {
    rb_vec2  center;    /* in the current space */
    f32      radius;    /* the outer edge: the shape never reaches beyond it */
    f32      thickness; /* 0: filled; else a ring this thick, inward from `radius` */
    f32      rotation;  /* the arc's middle, radians, clockwise on screen (ADR 0026) */
    f32      sweep;     /* the arc's angle, radians; 0: the whole turn */
    rb_color color;     /* always given: zero is transparent */
} rb_circle;

RB_API void rb_renderer_draw_circle(rb_renderer *renderer, const rb_circle *circle);
```
- **Defaults:** every field's zero is its default except `color`, as in `rb_sprite`: a disc.
  `thickness` 0 or less, or the radius or more: filled. `sweep` 0, a whole turn or more (or not a
  number): the whole circle; its sign does not matter, since an arc is symmetric about its middle.
  A `radius` that is not above 0 draws nothing. A filled shape with a sweep is a sector (a pie).
  Round caps, a texture or an outline later are fields whose zero keeps today's shape.
- **Geometry** (`engine/src/renderer/circle.c`, internal and pure, like `sprite.c`): the shape as
  the shader takes it: center, outer and inner radius (0: none), the arc's middle and half its
  sweep as cosine and sine from the C library (no GPU sine, ADR 0027), `(-1, 0)` for the whole
  turn; and the half side of the square drawn, the radius plus one pixel of the current space, so
  the soft edge fits. The renderer keeps that pixel size per space: 1 in window pixels, the
  camera's world size of a pixel otherwise (`rb_camera2d_pixel_size`).
- **Shader** (`circle.vert`, `circle.frag`, the block in `circle.glsl`): the vertex shader
  places the square's corners from `gl_VertexIndex` and passes each corner's offset from the
  center; the fragment shader gets the pixel's offset, interpolated. Signed distance: the disc
  `|p| - outer`; a ring adds `inner - |p|` with `max`; an arc turns `p` into the arc's frame
  (middle along +x), mirrors it across that axis and adds the distance past the end's line, or
  from the center behind it, with `max`. Coverage `clamp(0.5 - d / pixel, 0, 1)` multiplies the
  color's alpha: the edge fades over one pixel. `pixel` is the length of the offset's change from
  one pixel to the next (`dFdx`, `dFdy`), exact since the offset is linear across the square.
- **Pipeline:** a second one, `circle`, next to `quad`, sharing its layout: the same push
  constant range and texture set (unused by the circle), so the view pushed at a change of space
  and the bound set survive switching between them. The circle block keeps `view` at 0 and
  `color` at 64, then `center` (80), `outer` (88), `inner` (92), `middle` (96), `half_sweep`
  (104), `extent` (112): 116 bytes, 52 pushed with each draw. `rb_vk_circle_push` mirrors it
  with `_Static_assert`s. The renderer binds a pipeline only when the draw needs the other one;
  draws stay in call order, circles and quads mixed.
- **Tests:** `tests/renderer/test_circle.c` (the shape's parameters and defaults) and the
  camera's pixel size, pure; in `tests/renderer/vulkan/`, every kind of circle mixed with
  sprites in both spaces without validation messages, and a capture showing a disc, a ring and
  arcs where expected, with an edge pixel partly covered.
- **Sandbox:** the bounce demo's ring, ball and trail become circles; a panel shows a disc, a
  ring, a sector filling like a timer, an arc turning along a faint ring, a ring shrinking and
  growing, thin concentric rings. The sprite demos stay (the orbiting bar, the checkerboard, the
  rolling square).

## Consequences
- Discs, rings, arcs and sectors at any size, with smooth edges, one draw each.
- A pipeline switch between a quad and a circle: cheap for tens of draws; the batched renderer
  will want circles in batches of their own, or per-vertex shape data.
- Turned sprites keep their stepped edges: antialiasing for them (multisampling or the same
  coverage at a quad's edges) is in the backlog.
- A sweep of 0 is the whole circle, so an arc animated down to nothing becomes a full ring at 0:
  the game stops drawing it there (the sandbox's timer does).
- Coverage is blended in linear light, like every draw: a bright edge on a dark background looks
  a little bolder than in tools that blend in sRGB.
- The shape math lives in two places with different jobs: the shader draws it, a game's rules
  collide with their own. A game that wants pixel-exact agreement uses the same formulas.
