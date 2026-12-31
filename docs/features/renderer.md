# Renderer

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.1.0 (2026-11-17) |
| **Code** | `engine/include/reborn/renderer/renderer.h`, `engine/include/reborn/core/color.h`, `engine/src/core/color.c`, `engine/src/renderer/` (the Vulkan backend: [vulkan.md](vulkan.md)) |
| **ADRs** | [0013](../adr/0013-vulkan-renderer.md), [0015](../adr/0015-shaders-and-graphics-pipeline.md), [0016](../adr/0016-math-and-2d-camera.md), [0017](../adr/0017-gpu-memory-and-textures.md), [0018](../adr/0018-bitmap-font-and-glyph-atlas.md), [0024](../adr/0024-screen-capture-and-png.md), [0025](../adr/0025-frame-statistics.md), [0027](../adr/0027-sprites-and-rotation.md), [0029](../adr/0029-circles-and-arcs.md), [0039](../adr/0039-vsync-at-run-time.md), [0062](../adr/0062-public-functions-read-again.md), [0063](../adr/0063-rounded-corners-and-borders.md), [0065](../adr/0065-renderer-backends.md), [0069](../adr/0069-images-from-png-files.md), [0071](../adr/0071-sprites-from-sheets.md), [0072](../adr/0072-batched-2d-renderer.md), [0073](../adr/0073-gpu-memory-in-the-renderer-info.md), [0084](../adr/0084-an-image-cut-in-nine.md), [0089](../adr/0089-draws-cut-to-a-rectangle.md) |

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
    /* A farmer who walks to the left: a cell of a sheet, four times as large, untinted. */
    game_state *game = state;
    u32 cell = rb_animation_cell_at(&WALK, game->walk_time);
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {400, 300, 64, 64},
                                                   .centered = true,
                                                   .texture = game->farmer,
                                                   .source = rb_sprite_sheet_cell_region(&SHEET, cell),
                                                   .flip_x = true,
                                                   .color = rb_color_srgb(1, 1, 1, 1)});
}

/* The sheet and the walk are constants; the texture comes from a file, in init. */
static const rb_sprite_sheet SHEET = {.columns = 12, .cell_width = 16, .cell_height = 16};
static const u32             WALK_CELLS[] = {6, 7, 6, 8};
static const rb_animation    WALK = {
    .cells = WALK_CELLS, .cell_count = RB_ARRAY_COUNT(WALK_CELLS), .cell_time = 0.15f};

static bool game_init(void *state, rb_app *app) {
    game_state *game = state;
    game->farmer = rb_assets_load_texture(rb_app_get_assets(app), RB_STRING("images/farmer.png"), NULL);
    return true; /* a zero handle (logged) draws a plain quad */
}
```

## Spec
**The frame**
- The application layer starts the renderer on the main window and stops it before the window
  ([app.md](app.md)); games reach it with `rb_app_get_renderer`, configure it in
  `rb_app_config.renderer` and draw only in `render`. Anywhere else a draw is an `RB_ASSERT`.
- Each frame starts filled with the clear color (`rb_renderer_set_clear_color`, dark gray by
  default; inside `render` it is the next frame's). Draws go on top of the ones before them and
  blend by alpha.
- `render` is not called while the window is minimized or has no pixels.
- **Space:** window pixels, origin at the top left, y down, fractions allowed, as the mouse's
  position. `rb_renderer_set_camera(renderer, &camera)` switches the following draws to world units,
  clipped to the camera's field; `NULL` goes back to pixels. Each frame begins in pixels.
- **Clip:** `rb_renderer_set_clip(renderer, &rect)` cuts the draws that follow to a rectangle of the
  current space, half a letter too; `NULL` takes it off. One at a time: another takes its place.
- **Colors** (`reborn/core/color.h`): `rb_color` is linear RGB with straight alpha. `rb_color_srgb`
  takes color-picker values and converts them with the exact sRGB curve (clamped to [0, 1], alpha
  untouched); `rb_color_linear` takes linear values as they are (above 1 allowed).

**Sprites:** `rb_renderer_draw_sprite`, the general rectangle; `rb_renderer_draw_quad` is its
plainest case in short, a place and a color.
- `rect` is where it is upright, by its corner or, with `centered`, by its center; `rotation` turns it
  about its center, in radians, clockwise on screen for a positive angle, any finite value. The
  texture turns with it, each pixel multiplied by `color`.
- A field left out is zero, its default: upright, no texture (a plain quad, as for a stale handle),
  the whole texture, square corners, no border. `color` has no default: zero is transparent, so it
  is left out only to draw a border alone.
- `source` is a region of the texture, in its pixels, origin at the top left, fractions allowed: a
  glyph of a font's atlas, a cell of a sheet. Its neighbors never show at its edges, whatever the
  filter. Outside the texture its edge pixels repeat; a negative size mirrors.
- `flip_x` and `flip_y` mirror the texture in its place: a character drawn facing right looks left.
- `slice` cuts the image in nine: the corners keep their shape, the sides stretch one way, the middle
  both. A painted frame then fits a panel of any size; `slice_scale` is how large its pixels are.
- `corner_radius` rounds the four corners, the texture's too; half the shorter side or more gives
  round ends, a disc when the sides are equal.
- `border_width` is a border inward from the edge, so the sprite stays inside `rect`; half the
  shorter side or more is all border. `border_color` lies over `color`, which shows through a
  translucent one.
- With corners or a border, every edge fades over one pixel, at any size or angle, and stays sharp
  on whole pixels; with neither, the edges end at a whole pixel, in steps when turned.

**Sheets and animations**
- `rb_sprite_sheet` says how a texture is cut in cells; `rb_sprite_sheet_cell_region` gives a cell's
  region, for `source`.
- `rb_animation` is the list of the cells to show and how long each stays; it starts over at the end.
  `rb_animation_cell_at` tells which shows at a time. The time is the game's, so one description
  serves every character.

**Circles:** `rb_renderer_draw_circle`, for discs, rings, arcs and sectors, their edges fading over
one pixel at any size or zoom.
- `radius` is the outer edge; not above 0 (or NaN), nothing is drawn. `thickness` makes a ring
  inward from it; 0 or less, or the radius or more: filled.
- `sweep` cuts an arc of that angle, half on each side of `rotation`, its ends along the radius; 0,
  a whole turn or more (or NaN): the whole circle, the sign ignored. Filled with a sweep: a sector.

**Textures**
- A game's images come from the [asset manager](assets.md); `rb_texture_create` is for the pixels made
  in code. It copies them (`width * height * 4` bytes: RGBA, sRGB, straight alpha, rows from the top)
  to the GPU and waits for the copy: for loading, at any time, `render` included. A zero handle
  on failure (logged): a side of 0 or beyond the GPU's limit, `RB_RENDERER_MAX_TEXTURES` (256)
  alive, out of GPU memory.
- `filter`: `RB_TEXTURE_FILTER_NEAREST` (sharp texels) or `_LINEAR` (blended; the color hidden under
  transparent pixels never shows); edges clamp.
- `rb_texture_get_size`: its sides, in pixels.
- `rb_texture_destroy` waits for the GPU to go idle: for unloading. It ignores stale and zero
  handles, and may be called in `update` but not inside `render` (`RB_ASSERT`). Textures still alive
  are freed at shutdown.

**Draw calls**
- Shapes that follow one another, alike in kind, texture and space, are drawn by the GPU in one call,
  a batch (1024 at most). The game does nothing for it, but the order counts: a hundred sprites from
  one sheet are one call, a hundred from two textures in turn are a hundred. The images of a game's
  characters in one sheet, and a row of buttons drawn before all their texts, keep the calls few.
- `rb_app_frame_stats` counts the shapes (`draws`) and the calls (`batches`)
  ([statistics.md](statistics.md)).

**Running**
- **Vsync:** `config.vsync`, `RB_VSYNC_ON` (the zero) or `RB_VSYNC_OFF`; `rb_renderer_set_vsync`
  changes it while running, from the next frame. On, the loop keeps the monitor's pace; Mesa's CPU
  driver (lavapipe) on X11 does not wait, so there only `max_fps` holds the frame rate.
- **Backend:** `config.backend`, none or `"vulkan"`, or `"null"`; any other name is refused. The
  null one runs only when asked for: a missing Vulkan fails the startup. On it frames, textures and
  their handles work as usual, the limits are a desktop GPU's (16384 pixels a side), vsync waits for
  a simulated 60 Hz refresh, the window stays empty and captures fail (logged).
- **Validation:** `config.validation`, on by default in debug builds of the engine: every Vulkan
  call is checked, problems are logged and counted (`rb_renderer_get_validation_stats`). Without the
  layers installed: a warning, and the renderer runs unchecked.
- **Info:** `rb_renderer_get_info`: the backend, the GPU, the present mode, the vsync last asked
  for, the size and number of the window's images, the GPU memory of the textures and of the frames'
  shapes ([statistics.md](statistics.md)).
- **Captures:** a frame back as pixels ([screen-capture.md](screen-capture.md)).
- **Errors:** a GPU failure while drawing (device lost, out of memory) is logged once; the renderer
  then shows nothing more, and the run goes on.

**Not yet:** layers, the order is that of the calls; smooth edges for a turned sprite with neither
corners nor border; polygons and lines; a sprite that turns about another point; animations that play
once; mipmaps; drawing without a window; 3D.

## Design
```mermaid
flowchart LR
    APP["app.c, games"] --> C["renderer.c<br/>public functions: checks, spaces, batches,<br/>textures by handle, white texture"]
    C --> SP["sprite.c<br/>turned quad, texture region,<br/>nine pieces, corners and border"]
    C --> CI["circle.c<br/>defaults, cosines and sines,<br/>the square's extent"]
    C -- "renderer_backend.h<br/>table of functions" --> R["vulkan/vulkan_renderer.c"]
    C -- "or" --> N["null/null_renderer.c<br/>waits for a simulated refresh"]
```

- **The cut between `renderer.c` and a backend** (`renderer/renderer_backend.h`): above it all that
  does not depend on the GPU, below it batches of shapes ready to draw. `renderer.c` turns a handle
  into a slot, a camera into scale, offset and a clip inside the frame, and decides when a batch ends:
  another kind, texture or space, or the end of the frame. A backend never sees a stale handle, a draw
  outside `render` or a minimized window, so it
  has no check for them. It gets the window's native handles and its size, not the platform. A new
  backend is a file with its table, and a line in `renderer.c`'s list.
- `struct rb_renderer` (`renderer/renderer_state.h`) holds the common part and the backend's state,
  allocated once at the size its table gives, under `RB_MEMORY_TAG_RENDERER`.
- A quad with no texture samples a white one of 1x1 pixels, made at startup: every quad is drawn the
  same way.
- **Premultiplied alpha** (`renderer/premultiply.h`): a texture's pixels are multiplied by their
  alpha as they are uploaded, so that the linear filter gives a transparent pixel's color no weight.
  `rb_color` and `rb_image` keep straight alpha.
- `renderer/sprite_sheet.c` and `renderer/animation.c` are pure, and need no renderer.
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
| Version | What it brought |
|---|---|
| v0.1.0 | Vulkan 1.3: frames, the clear color, quads |
| v0.2.0 | The camera, textures, frame capture, `rb_renderer_get_info` |
| v0.3.0 | Sprites that turn, circles and arcs, vsync switched while running |
| v0.4.0 | Rounded corners and borders; a null backend; `rb_renderer_draw_sprite` alone draws textures; a draw in `update` always stops on an assertion |
| v0.5.0 | Sheets, animations, sprites mirrored, centered, cut in nine; a clip; many shapes in one draw call; no dark edges nor neighbors with the linear filter |
