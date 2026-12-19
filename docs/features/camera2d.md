# 2D camera

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.2.0 (2026-11-23) |
| **Updated** | v0.4.0 (2026-12-19) |
| **Code** | `engine/include/reborn/renderer/camera2d.h`, `engine/src/renderer/camera2d.c`, `engine/src/renderer/camera2d_internal.h` |
| **ADRs** | [0016](../adr/0016-math-and-2d-camera.md), [0029](../adr/0029-circles-and-arcs.md), [0034](../adr/0034-sandbox-gallery.md), [0035](../adr/0035-camera-motion.md), [0043](../adr/0043-camera-shake.md), [0062](../adr/0062-public-functions-read-again.md), [0063](../adr/0063-rounded-corners-and-borders.md) |

## Summary
Games lay out their world in units of their own choice, independent of the window's resolution.
A 2D camera says which area of the world to show; the renderer fits it into the window (or into a
viewport, part of it) with bars where the aspect differs, and the game converts mouse positions
back into world units.

## Spec
- **Math:** vectors and `rb_mat4_ortho` come from `reborn/core/math.h`, on a page of its own
  ([math.md](math.md)).
- **Camera** (`reborn/renderer/camera2d.h`): `rb_camera2d {center, size, zoom}`, made with
  `rb_camera2d_make(center, size)` (zoom 1). `size` is the design area, always shown whole and as
  large as the window allows; `zoom` shows `size / zoom` around `center`. Size or zoom not positive:
  `RB_ASSERT`. World y points down, like window pixels.
- **Field:** the largest rectangle with the aspect of `size` that fits the window, centered, in
  whole pixels; the rest are bars. 1280x1024 with a 16x9 size: 1280x720 at y 152. The rounding
  moves only the field's edges: a world unit covers as many pixels across as down.
- **Viewport** (ADR 0034): `camera.viewport`, an `rb_rect` in window pixels, origin top left like
  `rb_mouse_position`. The field fits inside it instead of the whole window, bars inside it too.
  No area (zero, the default; not positive or not finite): the whole window. Each edge rounds to a
  whole pixel on its own, so viewports side by side share their border. It may lie partly or
  wholly off the window, or be larger than it: what falls outside is not drawn. A 16x9 camera in a 640x360 viewport at (100, 50): 40 pixels per unit, the field
  exactly there; in 400x360, 400x225 at y 117.
- **Renderer:** `rb_renderer_set_camera(renderer, &camera)` inside `render`: the draws that follow
  are in world units, clipped to the field (the scissor, itself clipped to the window); the bars
  keep whatever is there, the clear color unless the game drew on them. `NULL`: window pixels again (the HUD). Each frame
  begins in pixels. The camera is copied: changes need another call.
- **Mouse:** `rb_camera2d_screen_to_world(&camera, target, point)` with the window's pixel size
  (`rb_window_get_size`) and a point in window pixels (`rb_mouse_position`); the same field as the
  renderer, so a click lands where it looks, viewport included. Points on the bars or outside
  the viewport map outside the area shown; a target with no pixels returns `center`. `rb_camera2d_world_to_screen` is the inverse (where a
  world point is drawn, e.g. for an agent that must click it); no pixels give (0, 0).
- **Moving** (ADR 0035): pure functions, a camera in and a camera out; the game keeps the state
  and the clock.
  - `rb_camera2d_fit(camera, target, &(rb_camera2d_fit_desc){rect, margin, whole_pixels})`: the
    camera centered on `rect`, its zoom the largest that shows it whole in its field (viewport
    included), `margin` window pixels free on each side. `whole_pixels` rounds the pixels a world
    unit covers down to a whole number (below 1 it rounds nothing): a 640x360 rectangle in 1600x900,
    through a camera as large as the window, fits at 2.5, whole at 2. No area, no pixels, or a
    margin that leaves none: only the center moves.
  - `rb_camera2d_zoom_at(camera, target, point, zoom)`: zoom positive (`RB_ASSERT`; the caller
    clamps), the world point under `point` stays there.
  - `rb_camera2d_blend(a, b, t)`: center, size and viewport in a line, the zoom geometric (0.5 to
    2 is 1 halfway). Not clamped: beyond 0..1 the lines go on. A viewport with no area is
    blended as it is, not as the whole window: both cameras need one, or neither.
- **Shaking** is the game's (ADR 0062): there are many good ways. It moves the center of a copy of
  the camera, by `rb_noise_1d` ([random.md](random.md)) for a smooth motion, draws through the copy
  and turns the clicks into world units through it too.
- Not yet: camera rotation, a bars color of their own, a camera that follows a target.

## Design
```mermaid
flowchart LR
    G["game: rb_camera2d"] --> SC["rb_renderer_set_camera"]
    G --> STW["rb_camera2d_screen_to_world<br/>(mouse)"]
    SC --> F["camera2d.c<br/>field rect, projection,<br/>pixel size"]
    STW --> F
    F --> M["math.h<br/>rb_mat4_ortho"]
    SC --> R["renderer.c<br/>clip = field ∩ image,<br/>the view's scale and offset"]
    R --> VK["vulkan_renderer.c<br/>viewport = whole image,<br/>scissor = clip,<br/>push scale and offset"]
```

- `camera2d.c` is pure CPU math outside `vulkan/`: any backend uses it, and the mouse conversion
  shares the field computation with the renderer.
- The view, of the projection's matrix only the scale and the offset of x and y, is the first 16
  bytes of the push constants, pushed when the space changes; each draw pushes only its part after
  it (push constants persist across draws). In pixels the view
  is `rb_mat4_ortho(0, width, 0, height)`.
- **The Vulkan viewport is always the whole image** (ADR 0034). `rb_camera2d_projection(camera,
  width, height)` maps the world onto the whole image so that the area shown lands on the
  field: the image's left edge is `field.x` pixels left of the area shown, at the field's pixels
  per unit. So a field partly off the image (negative coordinates, which a scissor may not have)
  or larger than `maxViewportDimensions` (Vulkan only guarantees 4096 pixels; a viewport around
  a zoomed-in part of the window easily exceeds it) needs no case of its own. The scissor is the field clipped to the image; it
  may be empty, a viewport may not.
- The field is `rb_camera2d_field`, signed (`i32 x, y`): a viewport off the image puts it there.
  Viewport edges are clamped to ±2^24 pixels before they are rounded: beyond the integer's range
  the result could be any value.
- A field squeezed to no pixels (extreme aspect, a viewport thinner than half a pixel) has an
  empty scissor: nothing is drawn, the projection stays finite.
- **Whole fits** divide in pixels per world unit, which is what must be whole, and convert back:
  zoom = pixels per unit / what zoom 1 gives (the field does not depend on the zoom). A hair is
  added before rounding down: 13 pixels over 26 tiles of 0.1 units give 4.9999995 in floats, not 5.
- **Zoom at a point:** the point's distance from the center scales by z / z' as the zoom goes from
  z to z', so in pixels it stays: `center' = p - (p - center) * z / z'`.
- **Blend:** the zoom through `exp(lerp(log a, log b, t))`. The eye reads zoom by ratios; a
  straight line in logarithms is a steady ratio per unit of time.
- `rb_camera2d_pixel_size` (internal) gives the world size of one pixel: what fades at its edges
  (circles, sprites with rounded corners or a border) is drawn that far past them, so the fade fits
  (ADR 0029, ADR 0063). Set with each change of space; 1 in window pixels, 0 for a field with no
  pixels.

## API
```c
rb_camera2d camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});

static void game_render(void *state, rb_app *app, f64 alpha) {
    rb_renderer *renderer = rb_app_get_renderer(app);
    rb_renderer_set_camera(renderer, &camera);               /* world units */
    rb_renderer_draw_quad(renderer, 0, 0, 16, 9, field_color); /* the field's background */
    rb_renderer_draw_quad(renderer, 7.5f, 4.0f, 1, 1, red);    /* a square in the middle */
    rb_renderer_set_camera(renderer, NULL);                  /* window pixels: the HUD */
    rb_renderer_draw_quad(renderer, 16, 16, 200, 24, white);
}

/* A minimap in the top-left corner: the same world in 320x180 pixels, bars if needed. */
rb_camera2d map = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
map.viewport = (rb_rect){16.0f, 16.0f, 320.0f, 180.0f};
rb_renderer_set_camera(renderer, &map);

/* A flight of 0.4 s from `from` to the whole-pixel fit of a room; the game owns the clock. */
rb_camera2d to = rb_camera2d_fit(&from, target,
                                 &(rb_camera2d_fit_desc){.rect = room, .whole_pixels = true});
rb_camera2d now = rb_camera2d_blend(&from, &to, rb_smoothstep(0.0f, 0.4f, seconds));

/* The wheel: zoom by factors about the cursor. */
camera = rb_camera2d_zoom_at(&camera, target, cursor, rb_clamp(camera.zoom * 1.1f, 0.1f, 16.0f));

/* A shake, the game's own: the center of a copy wanders, less and less as the blow fades. */
rb_camera2d shaken = camera;
shaken.center.x += 0.25f * strength * rb_noise_1d(0, seconds * 15.0f);
shaken.center.y += 0.25f * strength * rb_noise_1d(1, seconds * 15.0f);
rb_renderer_set_camera(renderer, &shaken); /* and screen_to_world through it */

/* A click, in world units. */
rb_vec2 world = rb_camera2d_screen_to_world(&camera, rb_app_get_window_pixels(app),
                                            (rb_vec2){(f32)ev->button.x, (f32)ev->button.y});
```

## Decisions
- The camera hands the shader a `rb_mat4` (ADR 0016, A1); the math's own choices are on
  [math.md](math.md).
- The whole design area always visible, with bars (E2); world y down (F1).
- A current camera, `NULL` for pixels (G1); camera in its own header, code next to the renderer
  but outside the backend (H1).
- `center` + `size` + `zoom`, built by `rb_camera2d_make` (I2); the renderer only clips, the bars
  keep the clear color (J1).
- A viewport in the camera, zero by default, instead of a parameter of `rb_renderer_set_camera`:
  the mouse conversions follow it too; the Vulkan viewport stays the whole image (ADR 0034, C1).
- The shake is each game's (ADR 0062, A1); the engine keeps the smooth noise it reads (ADR 0043).

## Future work
- Camera rotation, when a game needs it.
- A camera that follows a target (damping, dead zone, look-ahead, world bounds) with Seedling, its
  first user (ADR 0035).
- A bars color of their own, if the clear color is not enough.

## History
| Version | Date | Change |
|---|---|---|
| v0.2.0 | 2026-11-23 | First version: `rb_vec2`, `rb_mat4`, ortho; `rb_camera2d` with letterbox, zoom, screen-to-world; `rb_renderer_set_camera` |
| v0.2.0 | 2026-11-24 | `rb_rect`, for texture regions (ADR 0018) |
| v0.2.0 | 2026-11-24 | `rb_camera2d_world_to_screen`, for Blink's state command (ADR 0022) |
| v0.3.0 | 2026-11-27 | The math moves to a page of its own, [math.md](math.md) |
| v0.3.0 | 2026-11-28 | `rb_camera2d_pixel_size` (internal), for the edges of circles (ADR 0029) |
| v0.3.0 | 2026-11-29 | `rb_camera2d.viewport`: a camera in part of the window, for the sandbox's camera hall (ADR 0034) |
| v0.3.0 | 2026-11-29 | `rb_camera2d_fit`, `rb_camera2d_zoom_at`, `rb_camera2d_blend`, out of the sandbox's gallery (ADR 0035) |
| v0.3.1 | 2026-12-06 | `rb_camera2d_shake`: a trauma's shake from smooth noise, for Blink's blows (ADR 0043) |
| v0.4.0 | 2026-12-14 | `rb_camera2d_shake` removed: the shake is each game's (ADR 0062) |
| v0.4.0 | 2026-12-15 | The view pushed as scale and offset (internal, ADR 0063) |
| v0.4.0 | 2026-12-19 | One scale for both axes, not from the rounded field: `whole_pixels` exact on both, squares stay square |
