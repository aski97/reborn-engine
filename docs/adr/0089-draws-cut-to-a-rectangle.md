# 0089 — Draws cut to a rectangle: one clip, set and taken off

- **Status:** Accepted
- **Date:** 2026-12-29

## Context
Seedling's shop has more seeds and tools than its panel has room for: eight rows of 20 units in 100.
Scrolled by 30, the second row is half in and half out: left out it is missing, drawn whole it covers
the title. The same for a long text, or a map in a panel.

Only a camera's field cuts what is drawn today ([ADR 0034](0034-sandbox-gallery.md)), by the GPU's
scissor: a rectangle of whole pixels outside which nothing is written. The sandbox's frame hall cuts
its bars by hand.

## Options
**A. Who cuts**
1. The scissor: every shape, text included, at almost no cost; upright rectangles only.
2. The engine, shape by shape: a part of each image to work out; what is turned or rounded is no
   longer a rectangle.
3. A mask (stencil): any shape, rounded corners too; one more image for the GPU, and nobody asks.

**B. How it is asked for**
1. A state, as the camera: set, then taken off. One at a time.
2. Begun and ended, one inside the other, the engine keeping where they meet: a forgotten end spoils
   all that follows, and nobody has one inside another.
3. A field of every draw: nothing left on by mistake; to add to sprites, text and circles, and to
   repeat at each.
4. A camera with a viewport, which already does it: a camera for a list, and clicks to convert into
   its units.

**C. The camera changes under a clip** — Blink's shop draws its icons with one of their own
1. The clip stays, the same pixels of the window.
2. It goes: harder to forget; the icons would come out of the list.

## Decision
**A1, B1, C1.**
```c
rb_renderer_set_clip(renderer, &panel);
/* the rows, as if there were room for all */
rb_renderer_set_clip(renderer, NULL);
```
- **The rectangle** is in the space of the moment, as every draw, and becomes whole pixels at once,
  each edge rounded: two clips side by side leave no gap.
- **With a camera** the draws show where the clip and its field meet.
- **Without an area** nothing shows: a panel squeezed to nothing has nothing in it.
- **Each frame** begins without one.
- **Inside,** the renderer gives the backend one rectangle, as before: the backends do not change.

## Consequences
- A change of clip ends the batch: one or two more draw calls for each panel.
- A panel that scrolls is this and a behavior: how far it has gone, the wheel, the keys, a bar, and
  presses that must not reach the hidden half of a row. It comes next, in the UI; as every widget, the
  game draws it, and sets the clip.
- One clip inside another is the caller's to work out, until panels inside panels ask for B2, which
  can be built on this.
