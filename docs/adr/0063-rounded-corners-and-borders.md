# 0063 — Rounded corners and borders, and when a draw gets a struct of its own

- **Status:** Accepted
- **Changed by:** [0072](0072-batched-2d-renderer.md) (a quad's data are a record in a buffer; only
  the view is still pushed); [0084](0084-an-image-cut-in-nine.md) (the rule on fields has an
  exception: an image cut in nine, beside which the corners and the border do nothing)
- **Date:** 2026-12-15

## Context
The games draw two shapes the renderer does not have, each its own way around
([ADR 0061](0061-what-goes-into-the-engine.md)):

- **Round ends:** Orbit's buttons and the sandbox's are two discs and a quad, their rim a smaller one
  on top. Right only while opaque: at 50% the discs and the quad overlap at 75%.
- **Frames:** four quads. In Blink's buttons they cross at the corners, where a white of 45% comes
  out at 70%.

The shape has one right way to be filled; radius, width and colors are the game's. Both are drawn in
window pixels (buttons) and in the world (Blink's outlines, the gallery's frames): the renderer
knows shapes, not what they stand for.

Other engines give the radius and the border to the rectangle that has them, not to a draw of its
own (Unity's and Godot's interface styles, Unreal's rounded box brush, Bevy's `BorderRadius`), and
have nine-slice images beside them, for shapes someone has painted.

The quad's push constants take 120 of the 128 bytes every device guarantees, 64 of them the view's
matrix, which in 2D only holds a scale and an offset.

## Options
**A. Where the shape lives**
1. A struct and a draw of their own (`rb_box`) — small, nothing else changes; a picture with rounded
   corners, or a turned one, needs the sprite's texture, region and rotation again in the second
   struct.
2. Fields of `rb_sprite` — everything combines in one call, no new function; the struct grows from
   56 to 80 bytes for who does not use them, and more combinations to get right.
3. Nine-slice images — no new shader; a fixed radius, blurred when enlarged, an image for every look.
   Another feature, not an alternative: for painted frames.

**B. The border**
1. One color and a thickness, as `rb_circle`: fill and border are two draws — at the outer edge each
   fades by itself, and the fill shows around the border.
2. Two colors in one draw — the right outline; three fields instead of two.

**C. A translucent border**
1. Over the fill, which goes on under it, as in CSS and as Blink looks.
2. In place of the fill — what is behind the sprite shows through.

## Decision
**A2, B2, C1.**
```c
f32      corner_radius; /* 0: square; at most half the shorter side: round ends */
f32      border_width;  /* 0: none; inward from the edge */
rb_color border_color;  /* over `color` */
```
- **A field or a new struct:** a property joins a struct when all the fields already there keep their
  meaning beside it, and its zero can mean "as before". A struct of its own when the shape is told by
  other data (an arc, a line), when many fields would be ignored, or when there are so many, or they
  live so long, that they are stored another way (particles, a tile map). So `rb_circle` stays: a
  sector has no texture region, and a game thinks of a ball by its center.
- **The shape:** from a signed distance, as circles ([ADR 0029](0029-circles-and-arcs.md)): a rounded
  rectangle is a smaller one grown by the radius. The border is the band within `border_width` of
  the edge. One blend for both, edges fading over one pixel.
- **Only where asked:** a sprite with neither goes through the quad's shader as before. Text and
  plain sprites do not pay, and keep their edges on whole pixels.
- **The texture** is cut by the corners. The pixels half outside the quad read the last one inside:
  never the next glyph of an atlas.
- **The view** is pushed as scale and offset, 16 bytes: the larger block is 108 of 128.
- **Nine-slice** goes to the backlog, with Seedling's sprite sheets: another field of `rb_sprite`.

## Consequences
- The games and the sandbox drop their pills and four-quad frames. Blink's corners are even; its
  outlines, off the pixel grid, end in a softer pixel where they were cut at a whole one.
- A disc can also be a sprite with the radius at half its side: the way to a round picture.
- An array of `rb_sprite` is 40% larger. If a crowd (Swarm) feels it, it gets a compact struct of its
  own.
- A camera that turns will need more than a scale and an offset: two more numbers, for which there is
  room.
