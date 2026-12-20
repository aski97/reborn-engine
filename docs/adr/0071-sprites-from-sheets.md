# 0071 — Sprites from sheets: placed by the center, flipped, animated

- **Status:** Accepted
- **Date:** 2026-12-20

## Context
Seedling draws from sheets: one texture, its images in a grid of 16x16 cells. Its farmer has three
cells for each direction, standing and two steps, and none for the left: it is the right, mirrored.
A walk shows the cells 6, 7, 6, 8.

What `rb_sprite` ([ADR 0027](0027-sprites-and-rotation.md)) lacks for it, and the workarounds that
show it:
- A texture does not tell its size: the sandbox worked out the font atlas's from its last glyph.
- A sprite turns about its center but is placed by its corner: Blink, Orbit and four halls of the
  sandbox each subtracted half the size.
- Mirroring takes a negative `source` size and a corner moved by hand, and cannot be asked of a
  whole texture.

The sheets have no space between their cells, and a sprite could show a line of the cell beside its
own: mirrored or turned by quarters, when a pixel's center falls right on its edge; with the linear
filter, all along its edges.

## Options
**A. A texture's size**
1. `rb_vec2`, as `rb_app_get_window_pixels`: ready for a rectangle.
2. Two `u32`: the exact type; a cast at every use.

**B. Placed by the center**
1. A field, `centered`: `rect.x` and `rect.y` are the center — the meaning of `rect` depends on
   another field.
2. An anchor, as fractions of the size — the feet of a character too; nobody asks for it, and the
   sprite would still turn about its center.
3. A function making the rectangle around a center: a workaround
   ([ADR 0061](0061-what-goes-into-the-engine.md)).

**C. Mirrored**
1. Two fields, `flip_x` and `flip_y`.
2. Negative sizes only, as today.

**D. Animation**
1. Two pure functions, a cell's region and the cell at a time; the game keeps the time.
2. A player in the engine: the animation playing, its time, its end, events — what a game with many
   states needs; Seedling's farmer has two, its plants change with growth and not with time, and
   what a change of animation does to the time has several good answers.
3. All in the game: a few lines, the same in each. The region of a cell serves Tiled's maps too.

**E. The cell beside**
1. A limit in the shader, which reads no pixel outside the region, as Godot can be asked to — one
   rule for every turn and filter; the shader must know each quad's region.
2. A margin between the cells, their edges repeated in it, as most tools that pack atlases — works
   with mipmaps too; the sheets must be made again.
3. The region shrunk by a hair on the CPU — nothing in the shader; a guess at which side the GPU
   gives an edge to, which Vulkan leaves open, and no help with the linear filter.
4. A layer of a texture array for each cell — no neighbors at all; cells of one size only.

## Decision
**A1, B1, C1, D1, E1.**

- **Every new field's zero** leaves a sprite as it was.
- **A flip** mirrors the texture in its place, before the rotation. Negative sizes work as before.
- **A quad reads only its region:** between the centers of the first and last pixels the region
  touches, always, in both of the quads' shaders. The region reaches them in the texture's pixels:
  as a fraction of the size, 16 of 192 could come back as 15.99, a pixel of the cell before. 400
  quads as large as the window took 10.3 to 10.8 ms instead of 9.4 to 10.2, on an integrated GPU.
- **An animation** is the list of its cells, since they are not consecutive and repeat, and the time
  of each; it starts over at the end. One description serves every character.
- **Files of their own,** `renderer/sprite_sheet` and `renderer/animation`: neither needs a
  renderer. A player, when one comes, goes over `rb_animation`, in the same file.

## Consequences
- A game writes its animations as constants and adds `dt` to a time.
- An animation that plays once, or cells with space between them, are new fields, with their first
  user. The player waits for Hollow, whose jumps and blows end and cut each other short.
- A sprite turned about another point (a clock's hand) is still placed by hand: the pivot waits.
- `rb_sprite` grows from 80 to 88 bytes.
- The batched renderer has to bring each quad's region to the fragment shader: four numbers more.
- Mipmaps, when they come, need the margin (E2): a smaller copy of the sheet blends its cells.
