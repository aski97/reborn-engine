# 2D camera

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.2.0 (2026-11-23) |
| **Updated** | v0.3.0 (2026-11-28) |
| **Code** | `engine/include/reborn/camera2d.h`, `engine/src/renderer/camera2d.c`, `engine/src/renderer/camera2d_internal.h` |
| **ADRs** | [0016](../adr/0016-math-and-2d-camera.md), [0029](../adr/0029-circles-and-arcs.md) |

## Summary
Games lay out their world in units of their own choice, independent of the window's resolution.
A 2D camera says which area of the world to show; the renderer fits it into the window with bars
where the aspect differs, and the game converts mouse positions back into world units.

## Spec
- **Math:** vectors and `rb_mat4_ortho` come from `reborn/math.h`, on a page of its own
  ([math.md](math.md)).
- **Camera** (`reborn/camera2d.h`): `rb_camera2d {center, size, zoom}`, made with
  `rb_camera2d_make(center, size)` (zoom 1). `size` is the design area, always shown whole and as
  large as the window allows; `zoom` shows `size / zoom` around `center`. Size or zoom not positive:
  `RB_ASSERT`. World y points down, like window pixels.
- **Field:** the largest rectangle with the aspect of `size` that fits the window, centered, in
  whole pixels; the rest are bars. 1280x1024 with a 16x9 size: 1280x720 at y 152.
- **Renderer:** `rb_renderer_set_camera(renderer, &camera)` inside `render`: the draws that follow
  are in world units, clipped to the field (viewport and scissor); the bars keep whatever is there,
  the clear color unless the game drew on them. `NULL`: window pixels again (the HUD). Each frame
  begins in pixels. The camera is copied: changes need another call.
- **Mouse:** `rb_camera2d_screen_to_world(&camera, target, point)` with the window's pixel size
  (`rb_window_get_size`) and a point in window pixels (`rb_mouse_position`); the same field as the
  renderer, so a click lands where it looks. Points on the bars map outside the area shown; a
  target with no pixels returns `center`. `rb_camera2d_world_to_screen` is the inverse (where a
  world point is drawn, e.g. for an agent that must click it); no pixels give (0, 0).
- Not yet: camera rotation, a bars color of their own.

## Design
```mermaid
flowchart LR
    G["game: rb_camera2d"] --> SC["rb_renderer_set_camera"]
    G --> STW["rb_camera2d_screen_to_world<br/>(mouse)"]
    SC --> F["camera2d.c<br/>field rect, projection,<br/>pixel size"]
    STW --> F
    F --> M["math.h<br/>rb_mat4_ortho"]
    SC --> VK["vulkan_renderer.c<br/>viewport + scissor = field,<br/>push the view matrix"]
```

- `camera2d.c` is pure CPU math outside `vulkan/`: any backend uses it, and the mouse conversion
  shares the field computation with the renderer.
- The view matrix is the first 64 bytes of the push constants, pushed when the space changes; each
  quad pushes only its part after it (push constants persist across draws). In pixels the view
  is `rb_mat4_ortho(0, width, 0, height)`.
- A field squeezed to no pixels (extreme aspect) keeps a 1-pixel viewport, since a viewport must
  not be empty, and an empty scissor: nothing is drawn.
- `rb_camera2d_pixel_size` (internal) gives the world size of one pixel of the field, the larger
  of its two sides: circles reach that far past their radius, so their fading edge fits
  (ADR 0029). Set with each change of space; 1 in window pixels, 0 for a field with no pixels.

## API
```c
rb_camera2d camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});

static void game_render(void *state, rb_app *app, f64 alpha) {
    rb_renderer *renderer = rb_app_renderer(app);
    rb_renderer_set_camera(renderer, &camera);               /* world units */
    rb_renderer_draw_quad(renderer, 0, 0, 16, 9, field_color); /* the field's background */
    rb_renderer_draw_quad(renderer, 7.5f, 4.0f, 1, 1, red);    /* a square in the middle */
    rb_renderer_set_camera(renderer, NULL);                  /* window pixels: the HUD */
    rb_renderer_draw_quad(renderer, 16, 16, 200, 24, white);
}

/* A click, in world units. */
rb_window_size size = rb_window_get_size(platform, window);
rb_vec2 world = rb_camera2d_screen_to_world(&camera,
                                            (rb_vec2){(f32)size.pixel_width, (f32)size.pixel_height},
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

## Future work
- Camera rotation, when a game needs it.
- A bars color of their own, if the clear color is not enough.

## History
| Version | Date | Change |
|---|---|---|
| v0.2.0 | 2026-11-23 | First version: `rb_vec2`, `rb_mat4`, ortho; `rb_camera2d` with letterbox, zoom, screen-to-world; `rb_renderer_set_camera` |
| v0.2.0 | 2026-11-24 | `rb_rect`, for texture regions (ADR 0018) |
| v0.2.0 | 2026-11-24 | `rb_camera2d_world_to_screen`, for Blink's state command (ADR 0022) |
| v0.3.0 | 2026-11-27 | The math moves to a page of its own, [math.md](math.md) |
| v0.3.0 | 2026-11-28 | `rb_camera2d_pixel_size` (internal), for the edges of circles (ADR 0029) |
