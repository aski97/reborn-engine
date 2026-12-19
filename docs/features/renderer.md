# Renderer

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.1.0 (2026-11-17) |
| **Code** | `engine/include/reborn/renderer/renderer.h`, `engine/include/reborn/core/color.h`, `engine/src/core/color.c`, `engine/src/renderer/` (the Vulkan backend: [vulkan.md](vulkan.md)) |
| **ADRs** | [0013](../adr/0013-vulkan-renderer.md), [0015](../adr/0015-shaders-and-graphics-pipeline.md), [0016](../adr/0016-math-and-2d-camera.md), [0017](../adr/0017-gpu-memory-and-textures.md), [0018](../adr/0018-bitmap-font-and-glyph-atlas.md), [0024](../adr/0024-screen-capture-and-png.md), [0025](../adr/0025-frame-statistics.md), [0027](../adr/0027-sprites-and-rotation.md), [0029](../adr/0029-circles-and-arcs.md), [0039](../adr/0039-vsync-at-run-time.md), [0062](../adr/0062-public-functions-read-again.md), [0063](../adr/0063-rounded-corners-and-borders.md), [0065](../adr/0065-renderer-backends.md) |

## Summary
Draws a game's frame into its window: rectangles, textures and round shapes, in window pixels or in
world units through a 2D camera ([camera2d.md](camera2d.md)). A draw is a call with a struct; the
fields left out are their defaults. The GPU is reached through Vulkan 1.3 ([vulkan.md](vulkan.md));
a null backend, chosen by name, draws nothing: for tests and tools on machines without Vulkan.

## API
```c
/* Under the application layer: configure, then reach it from a callback. */
static bool game_configure(rb_app_config *config) {
    config->renderer.validation = true; /* also in a release build */
    return true;
}
static void game_render(void *state, rb_app *app, f64 alpha) {
    rb_renderer *renderer = rb_app_get_renderer(app);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(1.0f, 0.5f, 0.0f, 1.0f));
    /* 200x100 pixels, top-left corner at (100, 50); then a translucent one on top. */
    rb_renderer_draw_quad(renderer, 100, 50, 200, 100, rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f));
    rb_renderer_draw_quad(renderer, 150, 80, 100, 100, rb_color_srgb(0.0f, 0.0f, 1.0f, 0.5f));
    /* A button: round ends, a rim 2 pixels wide. */
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {100, 200, 120, 24},
                                                   .color = rb_color_srgb(0.1f, 0.1f, 0.2f, 1),
                                                   .corner_radius = 12,
                                                   .border_width = 2,
                                                   .border_color = rb_color_srgb(0.3f, 0.7f, 1, 1)});
    /* A texture made in init, enlarged to 128x128, untinted. */
    game_state *game = state;
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {400, 50, 128, 128},
                                                   .texture = game->checker,
                                                   .color = rb_color_srgb(1, 1, 1, 1)});
}

/* Textures: created when loading, destroyed outside `render`. */
static bool game_init(void *state, rb_app *app) {
    game_state *game = state;
    u8 pixels[2 * 2 * 4] = {255, 0, 0, 255,  0, 255, 0, 255,  0, 0, 255, 255,  255, 255, 255, 255};
    game->checker = rb_texture_create(
        rb_app_get_renderer(app), &(rb_texture_desc){.width = 2, .height = 2, .pixels = pixels,
                                                 .filter = RB_TEXTURE_FILTER_NEAREST});
    return true; /* a zero handle (logged) draws a plain quad */
}
static void game_shutdown(void *state, rb_app *app) {
    game_state *game = state;
    rb_texture_destroy(rb_app_get_renderer(app), game->checker);
}
```

## Spec
**The frame**
- The application layer starts the renderer on the main window and stops it before the window
  ([app.md](app.md)); games reach it with `rb_app_get_renderer`, configure it in
  `rb_app_config.renderer` and draw only in `render`. Outside a frame a draw is an `RB_ASSERT`; one
  in `update` may go unnoticed, as with input read late the frame has already begun.
- Each frame starts filled with the clear color (`rb_renderer_set_clear_color`, dark gray by
  default; inside `render` it is the next frame's). Draws go on top of the ones before them and
  blend by alpha (straight alpha).
- `render` is not called while the window is minimized or has no pixels.
- **Space:** window pixels, origin at the top left, y down, fractions allowed, as the mouse's
  position. `rb_renderer_set_camera(renderer, &camera)` switches the following draws to world units,
  clipped to the camera's field; `NULL` goes back to pixels. Each frame begins in pixels.
- **Colors** (`reborn/core/color.h`): `rb_color` is linear RGB with straight alpha. `rb_color_srgb`
  takes color-picker values and converts them with the exact sRGB curve (clamped to [0, 1], alpha
  untouched); `rb_color_linear` takes linear values as they are (above 1 allowed).

**Sprites:** `rb_renderer_draw_sprite`, the general rectangle; `rb_renderer_draw_quad` is its
plainest case in short, a place and a color.
- `rect` is where it is upright; `rotation` turns it about its center, in radians, clockwise on
  screen for a positive angle, any finite value. The texture turns with it, each pixel multiplied by
  `color`.
- A field left out is zero, its default: upright, no texture (a plain quad, as for a stale handle),
  the whole texture, square corners, no border. `color` has no default: zero is transparent, so it
  is left out only to draw a border alone.
- `source` is a region of the texture, in its pixels, origin at the top left, fractions allowed: a
  glyph of a font's atlas, a frame of a sprite sheet. Outside the texture its edge pixels repeat; a
  negative size mirrors.
- `corner_radius` rounds the four corners, the texture's too; half the shorter side or more gives
  round ends, a disc when the sides are equal.
- `border_width` is a border inward from the edge, so the sprite stays inside `rect`; half the
  shorter side or more is all border. `border_color` lies over `color`, which shows through a
  translucent one.
- With corners or a border, every edge fades over one pixel, at any size or angle, and stays sharp
  on whole pixels; with neither, the edges end at a whole pixel, in steps when turned.

**Circles:** `rb_renderer_draw_circle`, for discs, rings, arcs and sectors, their edges fading over
one pixel at any size or zoom.
- `radius` is the outer edge; not above 0 (or NaN), nothing is drawn. `thickness` makes a ring
  inward from it; 0 or less, or the radius or more: filled.
- `sweep` cuts an arc of that angle, half on each side of `rotation`, its ends along the radius; 0,
  a whole turn or more (or NaN): the whole circle, the sign ignored. Filled with a sweep: a sector.

**Textures**
- `rb_texture_create` copies `width * height * 4` bytes (RGBA, sRGB, straight alpha, rows from the
  top) to the GPU and waits for the copy: for loading, at any time, `render` included. A zero handle
  on failure (logged): a side of 0 or beyond the GPU's limit, `RB_RENDERER_MAX_TEXTURES` (256)
  alive, out of GPU memory.
- `filter`: `RB_TEXTURE_FILTER_NEAREST` (sharp texels) or `_LINEAR` (blended); edges clamp.
- `rb_texture_destroy` waits for the GPU to go idle: for unloading. It ignores stale and zero
  handles, and may be called in `update` but not inside `render` (`RB_ASSERT` once the frame has
  drawn a quad). Textures still alive are freed at shutdown.

**Running**
- **Vsync:** `config.vsync`, `RB_VSYNC_ON` (the zero) or `RB_VSYNC_OFF`; `rb_renderer_set_vsync`
  changes it while running, from the next frame. On, the loop keeps the monitor's pace; Mesa's CPU
  driver (lavapipe) on X11 does not wait, so there only `max_fps` holds the frame rate.
- **Backend:** `config.backend`, NULL or `"vulkan"`, or `"null"`; any other name is refused. The
  null one runs only when asked for: a missing Vulkan fails the startup. On it frames, textures and
  their handles work as usual, the limits are a desktop GPU's (16384 pixels a side), vsync waits for
  a simulated 60 Hz refresh, the window stays empty and captures fail (logged).
- **Validation:** `config.validation`, on by default in debug builds of the engine: every Vulkan
  call is checked, problems are logged and counted (`rb_renderer_get_validation_stats`). Without the
  layers installed: a warning, and the renderer runs unchecked.
- **Info:** `rb_renderer_get_info`: the backend, the GPU, the present mode, the vsync last asked
  for, the size and number of the window's images ([statistics.md](statistics.md)).
- **Captures:** a frame back as pixels ([screen-capture.md](screen-capture.md)).
- **Errors:** a GPU failure while drawing (device lost, out of memory) is logged once; the renderer
  then shows nothing more, and the run goes on.

**Not yet:** many sprites in one GPU draw (today one each); layers, the order is that of the calls;
smooth edges for a turned sprite with neither corners nor border; polygons and lines; a sprite's
pivot and flipping; mipmaps; drawing without a window; 3D.

## Design
```mermaid
flowchart LR
    APP["app.c, games"] --> C["renderer.c<br/>public functions: checks, spaces,<br/>textures by handle, white texture"]
    C --> SP["sprite.c<br/>turned quad, texture region,<br/>corners and border"]
    C --> CI["circle.c<br/>defaults, cosines and sines,<br/>the square's extent"]
    C -- "renderer_backend.h<br/>table of functions" --> R["vulkan/vulkan_renderer.c"]
    C -- "or" --> N["null/null_renderer.c<br/>waits for a simulated refresh"]
```

- **The cut between `renderer.c` and a backend** (`renderer/renderer_backend.h`): above it all that
  does not depend on the GPU, below it shapes ready to draw. `renderer.c` turns a handle into a
  slot, a region into fractions of the texture, a camera into scale, offset and a clip inside the
  frame. A backend never sees a stale handle, a draw outside a frame or a minimized window, so it
  has no check for them. It gets the window's native handles and its size, not the platform. A new
  backend is a file with its table, and a line in `renderer.c`'s list.
- `struct rb_renderer` (`renderer/renderer_state.h`) holds the common part and the backend's state,
  allocated once at the size its table gives, under `RB_MEMORY_TAG_RENDERER`.
- A quad with no texture samples a white one of 1x1 pixels, made at startup: every quad is drawn the
  same way.
- **The CPU turns the quad** (`renderer/sprite.c`, pure): `rb_sprite_quad_make` gives the corner and
  the edges `(w cos, w sin)`, `(-h sin, h cos)`, with the C library's sine and cosine, accurate at
  any angle (Vulkan guarantees the GPU's only within [-π, π]). Written so that 0 gives exactly `(x,
  y)`, `(w, 0)`, `(0, h)`: no rounding moves an upright quad to other pixels. `rb_sprite_edges_make`
  limits the radius and tells whether the sprite has edges to fade.
- **Circles** (`renderer/circle.c`, pure): the defaults resolved, the angles turned into cosines and
  sines with the C library; `(-1, 0)` for half the sweep means the whole circle.
- **Fading edges** need room: such a shape is drawn a pixel larger on each side. The renderer keeps
  the size of a pixel of the current space (`pixel_size`: 1 in pixels, `rb_camera2d_pixel_size`
  through a camera).
- `rb_renderer_startup` / `_shutdown` and `rb_renderer_begin_frame` / `_end_frame`
  (`renderer/renderer_internal.h`) are for the app only: it drives the frame. Startup returns NULL
  (logged) with nothing left allocated or open; the platform and the window must outlive the
  renderer.

```c
/* The app and the tests drive it directly (renderer/renderer_internal.h). */
rb_renderer *renderer = rb_renderer_startup(rb_heap_allocator(),
                                            &(rb_renderer_config){.validation = true}, /* vsync on */
                                            platform, window);
rb_renderer_set_vsync(renderer, RB_VSYNC_OFF); /* the next frame's begin rebuilds the swapchain */
rb_renderer_validation_stats stats = rb_renderer_get_validation_stats(renderer);
rb_renderer_shutdown(renderer); /* "Vulkan validation: no errors or warnings" */
```

## History
| Version | Date | Change |
|---|---|---|
| v0.1.0 | 2026-11-17 | Public `rb_renderer`, Vulkan 1.3 instance, validation with log, counters and debugger stop; started by the app |
| v0.1.0 | 2026-11-17 | Surface from the platform, GPU choice, device, swapchain rebuilt on resize; startup takes the window |
| v0.1.0 | 2026-11-17 | Frames: two in flight, cleared and presented each loop iteration; `rb_renderer_set_clear_color`, `reborn/color.h` |
| v0.1.0 | 2026-11-17 | Shaders compiled at build time and embedded, quad pipeline, `rb_renderer_draw_quad` |
| v0.2.0 | 2026-11-23 | `rb_renderer_set_camera`: world units through a 2D camera, letterboxed; a view matrix in the push constants |
| v0.2.0 | 2026-11-23 | Textures: device memory, staging upload, samplers, descriptor sets; `rb_texture`, `rb_renderer_draw_texture`; plain quads sample a white texture |
| v0.2.0 | 2026-11-24 | `rb_renderer_draw_texture_region`: a source rectangle per draw; UV offset and size in the push constants (112 bytes) |
| v0.2.0 | 2026-11-26 | Frame capture: `rb_renderer_capture_frame`, `rb_renderer_captured_image`; swapchain images copyable where the GPU allows (ADR 0024) |
| v0.2.0 | 2026-11-27 | `rb_renderer_get_info`: GPU, present mode, vsync, swapchain (ADR 0025) |
| v0.3.0 | 2026-11-28 | Sprites: `rb_sprite`, `rb_renderer_draw_sprite`, turned about their center; the CPU builds each quad as a corner and two edges, push constants 120 bytes (ADR 0027) |
| v0.3.0 | 2026-11-28 | Circles: `rb_circle`, `rb_renderer_draw_circle` (discs, rings, arcs, sectors), coverage from a signed distance; a second pipeline sharing the quad's layout (ADR 0029) |
| v0.3.0 | 2026-12-06 | Vsync at run time: `rb_vsync` instead of a `bool`, `rb_renderer_set_vsync`, a new present mode logged (ADR 0039) |
| v0.4.0 | 2026-12-14 | `rb_renderer_draw_texture` and `rb_renderer_draw_texture_region` removed: `rb_renderer_draw_sprite` does both (ADR 0062) |
| v0.4.0 | 2026-12-14 | `rb_texture_destroy` allowed in `update` again, where late sampling has already begun the frame |
| v0.4.0 | 2026-12-15 | Sprites: `corner_radius`, `border_width`, `border_color`; a third pipeline; the view pushed as scale and offset (ADR 0063) |
| v0.4.0 | 2026-12-16 | Backends: `config.backend`, the null one; `renderer.c` over a table of functions, the Vulkan one below it; `renderer.info` says which runs (ADR 0065) |
| v0.4.0 | 2026-12-17 | Names by the rules (ADR 0057): `rb_texture_create`, `_destroy`, `_is_valid`; `rb_renderer_get_captured_image` |
| v0.4.0 | 2026-12-19 | `rb_renderer_startup` and `rb_renderer_shutdown` internal: only the app can begin a frame |
| v0.4.0 | 2026-12-19 | Borders that meet leave no line of `color`; a failed wait for an upload or a capture no longer destroys what the GPU uses |
