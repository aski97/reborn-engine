# 0073 — The renderer's textures and buffers in its info

- **Status:** Accepted
- **Date:** 2026-12-21

## Context
`memory.stats` counts the memory of the CPU. What the renderer has on the GPU shows only in the debug
log: each texture as it comes and goes, and at shutdown how many are left. While the program runs
nothing tells how many there are, nor their bytes. [ADR 0025](0025-frame-statistics.md) (M3) left it
for a game with real textures: Seedling is one, and the asset manager that comes next has to show
that an image asked for twice is loaded once, and freed with its last user.

## Options
**A. Which numbers**
1. How many textures and buffers, and one total of allocations and bytes — when memory grows, it
   does not say because of which.
2. How many and how many bytes, for each of the two — the total is their sum.
3. As 2, with the peaks — no one reads them yet.

**B. What counts as a texture**
1. All of them, the renderer's white pixel included — a game that creates 3 reads 4.
2. Those created with `rb_texture_create`, the fonts' included — the number a game expects, the same
   on any backend.

## Decision
**A2, B2.**

- **`rb_renderer_info`** has `texture_count`, `texture_bytes`, `buffer_count` and `buffer_bytes`;
  `renderer.info` replies them as `textures` and `buffers`, each with `count` and `bytes`. The
  sandbox's overlay shows them.
- **The bytes** are those asked of the driver, padding included. The white pixel is in the bytes, not
  in the count. The window's images are not there: the driver allocates them.
- **`renderer.c` counts the textures,** so the "null" backend tells them too, and a test needs no
  GPU; its bytes are 0.
- **Added up when asked,** from the textures and buffers that exist: no counter to keep in step.
- **No number of allocations:** each resource has one, and with 256 textures at most they stay under
  300, of the 4096 Vulkan guarantees. It comes with the block allocator, when the two differ.

## Consequences
- The buffers are those of the frames' shapes. An upload's and a capture's live only inside the call
  that makes them, and are never seen here.
- A new kind of buffer that stays must be added to the sum (`renderer_add_memory`).
- What the GPU has left (`VK_EXT_memory_budget`) stays in the backlog.
