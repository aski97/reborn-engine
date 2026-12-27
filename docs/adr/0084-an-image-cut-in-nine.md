# 0084 — An image cut in nine: painted frames of any size

- **Status:** Accepted
- **Date:** 2026-12-27

## Context
Panels and buttons are rectangles with a computed border
([ADR 0063](0063-rounded-corners-and-borders.md)). A painted frame is an image of one size, and
panels have many: stretched whole, a border of 1 pixel in a 16x16 image becomes 15 wide and 3 high on
a button of 240x48. The known way is to cut the image in nine: the corners keep their shape, the
sides stretch only along their edge, the middle both ways. Seedling's shop and Reborn's own look
will ask for it.

There is one right way to do it, so it goes into the engine; which image, and where it is cut, is
the game's.

## Options
**A. The interface**
1. Fields of `rb_sprite`, as ADR 0063 expected: place, region, tint, rotation and flips as in every
   sprite; 88 bytes become 108, and `corner_radius` and `border_width` have no meaning beside them.
2. A struct and a draw of their own (`rb_panel`) — nothing to ignore; half of `rb_sprite` again.

**B. Sides and middle**
1. Stretched — right for a frame whose sides are the same all along.
2. Repeated too — for planks or a rope; no image of ours has them yet.

**C. A rectangle smaller than its corners**
1. The corners shrink, all alike, as in CSS: a panel that opens growing stays whole.
2. They overlap — nothing to work out; looks broken.

**D. How it is drawn**
1. Nine quads made by the CPU — the shader and the batches as they are.
2. One quad, the shader finding the piece of each pixel — repeating would cost nothing more; a record
   and a pipeline of its own.

## Decision
**A1, B1, C1, D1.**
```c
rb_sprite_slice slice;       /* left, top, right, bottom: from each side, in the image's pixels */
f32             slice_scale; /* how large one of them is in the space; 0: 1 */
```
- **Four cuts,** not one for all: a painted button is often thicker at the bottom.
- **The scale** is not worked out from the size, which says nothing of it. In an interface it is the
  layout's unit.
- **The exception to ADR 0063's rule** (a field joins a struct when the others keep their meaning):
  the two that lose it are the computed border, which the painted one replaces. They are ignored.
- **The cuts belong to the image:** a flip takes them along.

## Consequences
- A panel is up to nine shapes, one batch with the others of the same image.
- Repeating is one more field; whether with more quads or with D2 is decided then, and no game sees
  it.
- With the linear filter each piece blends only its own pixels: an enlarged smooth frame may show
  where it is cut. Pixel art does not.
