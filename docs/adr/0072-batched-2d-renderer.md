# 0072 — Batched 2D renderer: many shapes in one draw call

- **Status:** Accepted
- **Date:** 2026-12-21

## Context
Every quad and circle is a draw call of its own, its data in the push constants
([ADR 0015](0015-shaders-and-graphics-pipeline.md), F1). The sandbox's overview with the contents
of every hall makes 5966 and takes 3.6 ms of rendering a frame in release, on an integrated GPU:
almost half of it goes in the calls, about 0.27 µs each. In a debug build 43 ms were measured
([ADR 0034](0034-sandbox-gallery.md)). A map of tiles, as Seedling's, is hundreds of quads a layer.

One draw call can draw many shapes when their data is in memory the GPU reads, and they share the
shaders, the texture bound and the space. Such a run of shapes is a *batch*. How many a frame needs,
counted on the replay sessions, each at its heaviest frame:

| | Shapes | A batch ends when the shape or the texture changes | Any texture in a batch | Any texture and shape |
|---|---|---|---|---|
| Sandbox, the overview | 5998 | 193 | 76 | 15 |
| Blink | 203 | 19 | 19 | 4 |
| Orbit | 175 | 21 | 20 | 2 |

## Options
**A. What is written for a quad**
1. Four vertices, each with its position, its point of the texture, the region and the color — any
   polygon fits; the region and the color four times, about 192 bytes.
2. One record, an *instance*: the same six vertices drawn once a record, the vertex shader working
   out the corners as today — 56 bytes; parallelograms only.

**B. What ends a batch**
1. Another texture, another shape, another space — the descriptor sets and the shaders of today.
2. No texture does: every texture in one array, its index in the record (*bindless*) — optional
   features of Vulkan, limits to work around (common integrated GPUs give a shader 200 textures the
   ordinary way, we allow 257).
3. No shape either: one shader for all — larger records, a shader with branches.

**C. The order**
1. That of the calls, as today.
2. By texture — fewer batches; what overlaps may swap.
3. By a layer that each draw names, the calls' order within — what a game that cannot draw in order
   needs; none yet.

**D. Where the shapes wait**
1. In `renderer.c`, the open batch only, in an array of fixed size: when it is full the batch goes
   and another begins — no limit for a game; tested without a GPU; cannot sort.
2. In `renderer.c`, the whole frame — needed by C3; an array that grows.
3. In each backend.

**E. How it is seen**
1. Draws and batches of the last frame, in the frame statistics — a batch that breaks changes no
   pixel, only the time: nothing else would show it.
2. Nothing.

## Decision
**A2, B1, C1, D1, E1.**

- **The games change nothing:** the draw functions and what they show are the same.
- **The table of a backend** has one draw function, `draw_batch`: a kind of shape, a texture, an
  array of records. `renderer.c` decides what a batch is; the backend draws the records it gets.
- **A record is all `f32`,** so it has no padding, and is what the vertex input reads: the backend
  copies the array as it is, and takes the offsets from the C struct.
- **A batch** holds at most 1024 shapes. A change of space sends the open one, and so does the end of
  the frame.
- **The GPU's memory:** each frame in flight has its own, written once its fence says the GPU is done
  with it, and mapped for good. It starts at 256 KiB, over 4600 quads, and grows by blocks, each
  twice the last, which stay.
- **Push constants** hold only the space.
- **`rb_app_frame_stats`** has `draws` and `batches`, and so do the `stats` command and the sandbox's
  overlay.

**Where it goes from here.** Each step adds to this one, and no game sees it:

| | When |
|---|---|
| B2, bindless: the index in the record, one condition less in `renderer.c` | Gallery, whose objects have textures of their own; earlier if texture changes bring a game near 1000 batches, about 1 ms |
| C3 and D2, layers: the fixed array becomes one that grows, and is sorted | The first game that cannot draw in order |
| Vertices (A1) beside the instances, with a pipeline of their own | Polygons, then meshes |

## Consequences
- The sandbox's overview, all its contents shown: 193 draw calls, 2.0 ms of rendering a frame in
  release instead of 3.6, the two builds run in turns. Of what is left the batches are little, about
  0.8 µs each; laying out the texts is a quarter.
- A map drawn from one sheet costs a batch every 1024 tiles.
- Alternating textures cost a batch each: a row of buttons with their texts is two a button. Drawing
  the buttons first and the texts after makes it two in all, and is the game's choice.
- A new kind of shape is a record, a pipeline and its shaders.
- Memory for draws is never given back while running: it stays as large as the heaviest frame asked.
