# Vulkan renderer

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.1.0 (2026-11-17) |
| **Updated** | v0.4.0 (2026-12-19) |
| **Code** | `engine/include/reborn/renderer/renderer.h`, `engine/include/reborn/core/color.h`, `engine/src/core/color.c`, `engine/src/renderer/`, `engine/src/core/os/*/…_library.c` |
| **ADRs** | [0013](../adr/0013-vulkan-renderer.md), [0015](../adr/0015-shaders-and-graphics-pipeline.md), [0016](../adr/0016-math-and-2d-camera.md), [0017](../adr/0017-gpu-memory-and-textures.md), [0018](../adr/0018-bitmap-font-and-glyph-atlas.md), [0024](../adr/0024-screen-capture-and-png.md), [0025](../adr/0025-frame-statistics.md), [0027](../adr/0027-sprites-and-rotation.md), [0029](../adr/0029-circles-and-arcs.md), [0034](../adr/0034-sandbox-gallery.md), [0039](../adr/0039-vsync-at-run-time.md), [0059](../adr/0059-os-services-and-native-handles.md), [0062](../adr/0062-public-functions-read-again.md), [0063](../adr/0063-rounded-corners-and-borders.md), [0065](../adr/0065-renderer-backends.md) |

## Summary
Draws through Vulkan 1.3 into a window, on Windows and Linux. Built step by step; so
far it opens the Vulkan loader at run time, creates an instance with validation layers reporting
to the engine's log, picks a GPU, opens a device, keeps a swapchain sized to the window and
presents a frame cleared to a color the game sets, with two frames in flight. The game draws
colored or textured quads, upright or turned, with rounded corners or a border (sprites), and
circles (discs, rings, arcs, sectors) with smooth edges, through three graphics pipelines, their
shaders compiled at build time, in window pixels or in world units through a 2D camera
([camera2d.md](camera2d.md)). Textures are created from RGBA pixels and live in GPU memory. A null
backend, chosen by name, draws nothing: for tests and tools on machines without Vulkan.

## Spec
- `rb_renderer_startup(allocator, config, platform, window)`, internal, returns an opaque
  `rb_renderer`, or NULL (logged) when Vulkan is missing, offers less than 1.3, no GPU can present
  to the window, the window is stale, or memory runs out; nothing is left allocated or open then.
  The state is tagged `RB_MEMORY_TAG_RENDERER`. The platform and the window must outlive the
  renderer.
- **Backend** (ADR 0065): `config.backend`, NULL or `"vulkan"`, or `"null"`. A name that does not
  exist is refused. The null one runs only when asked for: a missing Vulkan fails the startup. On it
  frames, textures and their handles work as usual, the limits are a desktop GPU's (16384 pixels a
  side), vsync waits for a simulated 60 Hz refresh, the window stays empty and captures fail
  (logged). The rest of this section is about Vulkan where it says what the GPU does.
- A window is required: rendering without one is in the backlog (tools, offscreen tests).
- The application layer starts it on the main window and stops it before the window; games reach
  it with `rb_app_get_renderer` and configure it in `rb_app_config.renderer`.
- **GPU:** suitable when it offers Vulkan 1.3, `VK_KHR_swapchain` and a queue family that both
  draws and presents to the window. Among those: discrete > integrated > virtual > CPU, ties in the
  loader's order. Every GPU is logged at INFO with its verdict; a CPU implementation (lavapipe)
  is used as a last resort, with a warning. Dynamic rendering and synchronization2 are enabled.
- **Swapchain:** `B8G8R8A8_SRGB` or `R8G8B8A8_SRGB` (sRGB nonlinear), else the first format with a
  warning; the driver's minimum image count + 1; one image view per image.
- **Vsync** (ADR 0039): `config.vsync` is an `rb_vsync`, `RB_VSYNC_ON` (the zero) or
  `RB_VSYNC_OFF`. On: FIFO; off: MAILBOX, else IMMEDIATE, else FIFO. `rb_renderer_set_vsync`
  changes it while running: the swapchain is rebuilt when the next frame begins, through the
  resize's path, so a frame never loses its images; asking again for the same vsync does nothing.
  A rebuilt swapchain with another present mode is logged at INFO (`present mode IMMEDIATE (was
  FIFO)`). `rb_vsync_name` gives `on` or `off`.
- **Frame:** the app calls `rb_renderer_begin_frame`; when it returns true, the game's `render`,
  then `rb_renderer_end_frame`. Begin waits for the frame's fence, acquires a swapchain image and
  begins dynamic rendering, cleared to the clear color; end transitions the image for
  presentation, submits and presents. Two frames in flight: the CPU records one while the GPU
  draws the other. With FIFO, waiting for a free image paces the loop to the monitor's refresh.
- **Clear color:** `rb_renderer_set_clear_color(renderer, rb_color)`, dark gray by default, used
  from the next frame begun (the current one is already cleared).
- **Quads:** `rb_renderer_draw_quad(renderer, x, y, width, height, color)` from the game's
  `render`: a filled rectangle in the current space, by default `f32` pixels of the client area,
  origin top left, y down (the coordinates of `rb_mouse_position`), fractions allowed. Drawn in
  call order, each on top of the previous ones; alpha blends with what is underneath (straight
  alpha). Outside a frame: `RB_ASSERT`. One draw call per quad.
- **Space:** `rb_renderer_set_camera(renderer, &camera)` switches the following draws to world
  units, clipped to the camera's field (bars elsewhere), in the whole window or in the camera's
  viewport; `NULL` back to window pixels. Each frame begins in pixels. Details in
  [camera2d.md](camera2d.md).
- **Textures:** `rb_texture_create(renderer, &(rb_texture_desc){width, height, pixels,
  filter})` copies `width * height * 4` bytes (RGBA, sRGB, straight alpha, rows from the top) to
  the GPU and waits for the copy; callable at any time, `render` included. Zero handle on failure
  (logged): a side of 0 or beyond `maxImageDimension2D`, `RB_RENDERER_MAX_TEXTURES` (256) alive,
  out of GPU memory. `filter`: `RB_TEXTURE_FILTER_NEAREST` (sharp texels) or `_LINEAR` (blended);
  edges clamp, no mipmaps. `rb_texture_destroy` waits for the GPU to go idle (a stall:
  for unloading), ignores stale and zero handles, and may be called in `update` but not inside
  `render` (`RB_ASSERT` once the frame has drawn a quad). Textures still alive are freed at
  shutdown.
- **Sprites** (ADR 0027): `rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect, .rotation,
  .texture, .source, .color, .corner_radius, .border_width, .border_color})`, the general
  draw; `rb_renderer_draw_quad` is its plainest case in short. `rect` is where the quad is upright; `rotation` turns it about the rectangle's center, in
  radians, clockwise on screen for a positive angle (ADR 0026), any finite value. The texture and
  its region turn with it, each pixel multiplied by `color`. A field left out is zero, which is its
  default: upright, no texture (a plain quad, as for a stale handle: an internal 1x1 white texture),
  and a `source` with no size (width and height 0) is the whole texture. `color` has no default:
  zero is transparent, so it is left out only to draw a border alone.
- **Rounded corners and border** (ADR 0063): `corner_radius` rounds the four corners, the texture's
  too; half the shorter side or more gives round ends, a disc when the sides are equal.
  `border_width` is a border inward from the edge, so the sprite stays inside `rect`; half the
  shorter side or more is all border. `border_color` lies over `color`, which shows through a
  translucent one. 0, negative or NaN: square corners, no border. With either, every edge fades over
  one pixel of the current space, at any size or angle, and stays sharp on whole pixels; with
  neither, the edges end at a whole pixel, in steps when turned.
- **Texture regions:** `source` is a rectangle of the texture, in its pixels, origin at the top
  left, fractions allowed: a glyph out of a font's atlas (ADR 0018). Outside the texture its edge
  pixels repeat; a negative size mirrors.
- **Circles** (ADR 0029): `rb_renderer_draw_circle(renderer, &(rb_circle){.center, .radius,
  .thickness, .rotation, .sweep, .color})`. `radius` is the outer edge; not above 0 (or NaN), nothing
  is drawn. `thickness` makes a ring inward from the radius; 0 or less, or the radius or more:
  filled. `sweep` cuts an arc of that angle, half on each side of `rotation` (radians, clockwise on
  screen, ADR 0026), its ends along the radius; 0, a whole turn or more (or NaN): the whole circle,
  the sign ignored. Filled with a sweep: a sector. Fields left out are zero, their default (a
  disc), except `color`. Edges fade over one pixel of the current space, at any size or zoom.
  Drawn in call order with the quads.
- **Pipelines:** three (quad, quad with edges, circle) sharing one layout, built at startup for the
  swapchain's format (a failure fails the startup), rebuilt only if a new swapchain comes with another format
  (a failure then stops drawing). No vertex buffers, no culling, viewport and scissor set at each
  frame's begin and each change of space: the viewport always the whole image, the scissor the
  camera's field clipped to it (ADR 0034). A draw binds its pipeline only when the last draw used
  another.
- **Shaders:** GLSL in `engine/src/renderer/vulkan/shaders/`, compiled to SPIR-V by `glslc` at
  build time and embedded in the engine (see the build system page): nothing to load at run
  time, a shader error fails the build.
- **Colors** (`reborn/core/color.h`): `rb_color` is linear RGB with straight alpha. `rb_color_srgb`
  takes color-picker values and converts them with the exact sRGB curve (clamped to [0, 1], alpha
  untouched); `rb_color_linear` takes linear values as they are (above 1 allowed).
- **Resize:** at the start of every frame (begin), when the window's pixel size changed, or
  acquire or present reported the swapchain out of date or suboptimal, the swapchain is rebuilt
  (the old one passed as `oldSwapchain`). Not while minimized; with zero pixels there is no
  swapchain until the window has some again. A failed rebuild is logged once and leaves no
  swapchain until the size or vsync changes. Out of date at acquire skips the frame; suboptimal
  still shows it.
- **Errors:** any other Vulkan failure while drawing (device lost, out of memory) is logged once;
  the renderer then shows nothing more, and the run goes on.
- The executable never links the Vulkan loader: it opens `vulkan-1.dll` / `libvulkan.so.1` while
  running, so a machine without Vulkan gets a logged error instead of a program that cannot start.
- **Validation** (`config.validation`, default on in debug builds of the engine): enables
  `VK_LAYER_KHRONOS_validation` and a `VK_EXT_debug_utils` messenger, which also covers instance
  creation and destruction. Without the layer: a warning, and the renderer runs unchecked.
- **Messages:** logged as `Vulkan <type>: <text>`; error → ERROR, warning → WARN, info → DEBUG
  (loader info → TRACE), verbose → TRACE. Validation errors and warnings are counted
  (`rb_renderer_get_validation_stats`); shutdown logs the totals. The first error of each message
  ID (up to 64) stops in an attached debugger, inside the offending Vulkan call.
- **Info** (`rb_renderer_get_info`, ADR 0025): the backend, GPU name and type, present mode in use,
  vsync as last asked for, swapchain size and image count, read from the current state
  ([statistics.md](statistics.md)).
- Every Vulkan function is called through a table loaded for the object it belongs to (loader,
  instance, device); calling one directly does not compile (`VK_NO_PROTOTYPES`).
- Vulkan's host allocations use the driver's allocator (`pAllocator` NULL): not tracked by tag.
- **GPU memory:** one `vkAllocateMemory` per image and per staging buffer, in the first memory
  type that fits: device-local for images, host-visible and coherent for staging. The heaps and
  types are logged at DEBUG at startup.
- Needs the Vulkan headers to build (Vulkan SDK on Windows, `libvulkan-dev` on Linux). The tests
  about Vulkan itself need a Vulkan 1.3 driver and the validation layers, those that start a renderer
  a display (lavapipe, `vulkan-validationlayers` and Xvfb in the Linux container, ADR 0054).
- Mesa's CPU driver (lavapipe) on X11 does not wait for the refresh with FIFO: the frame rate is
  unbounded there (Xvfb and WSLg included) unless `max_fps` is set.

## Design
```mermaid
flowchart LR
    APP["app.c, games"] --> C["renderer.c<br/>public functions: checks, spaces,<br/>textures by handle, white texture"]
    C --> SP["sprite.c<br/>turned quad, texture region,<br/>corners and border"]
    C --> CI["circle.c<br/>defaults, cosines and sines,<br/>the square's extent"]
    C -- "renderer_backend.h<br/>table of functions" --> R["vulkan_renderer.c"]
    C -- "or" --> N["null_renderer.c<br/>waits for a simulated refresh"]
    R --> L["vulkan_loader.c<br/>open loader, global table"]
    R --> I["vulkan_instance.c<br/>layers, extensions, vkCreateInstance,<br/>instance table, messenger"]
    I --> D["vulkan_debug.c<br/>callback: log, count, break"]
    R --> S["vulkan_surface.h<br/>surface from the window's<br/>native handles"]
    R --> DEV["vulkan_device.c<br/>GPU choice, vkCreateDevice,<br/>device table, queue"]
    R --> SC["vulkan_swapchain.c<br/>format, mode, extent,<br/>images, views, present semaphores"]
    R --> FR["vulkan_frame.c<br/>per frame in flight: command pool,<br/>command buffer, semaphore, fence"]
    R --> PL["vulkan_pipeline.c<br/>shader modules, shared layout,<br/>quad, quad edges and circle pipelines"]
    R --> TX["vulkan_texture.c<br/>set layout, pool, samplers,<br/>textures by slot,<br/>staging upload"]
    TX --> MEM["vulkan_memory.c<br/>memory type choice,<br/>allocations, host buffers"]
    R & SC & TX --> IM["vulkan_image.c<br/>layout changes (barriers), views"]
    TX -. "set layout" .-> PL
    SH["shaders/*.vert, *.frag<br/>glslc → generated/shaders/*.inc"] --> PL
    L --> P["core/os/os_library.h<br/>rb_os_library_*"]
    F["vulkan_functions.h<br/>X-macro lists"] --> L
    F --> I
    F --> DEV
```

Startup order (shutdown is the reverse): loader → instance (+ messenger) → surface → device →
textures (shared objects) → swapchain → pipelines → frames in flight; then `renderer.c` makes the
white texture.

A quad through the pipeline (window 800x600, pixels, `draw_quad(100, 50, 200, 100, red)`):

```mermaid
flowchart LR
    B0["begin: push view<br/>ortho(0, 800, 0, 600)"] --> C
    C["draw_quad: bind the white texture's set if another is bound,<br/>rb_sprite_quad_make: rotation 0, so origin {100,50},<br/>edges {200,0} {0,100}; push constants from offset 16<br/>red, origin, edges, uv {0,0} {1,1}<br/>+ vkCmdDraw(6)"] --> V["quad.vert x6<br/>point = origin + corner.x × axis_x + corner.y × axis_y<br/>→ point × scale + offset → -1..1<br/>uv = uv_offset + corner × uv_size"]
    V --> RS["rasterizer<br/>pixels 100..299 x 50..149, uv interpolated"]
    RS --> FS["quad.frag x20000<br/>out = texture(tex, uv) × color"]
    FS --> B["blend: src·a + dst·(1−a)"]
    B --> IMG["swapchain image"]
```

A circle through the circle pipeline (window pixels, `draw_circle(&(rb_circle){.center = {100, 100},
.radius = 30, .thickness = 6, .color = white})`):

```mermaid
flowchart LR
    C0["draw_circle: rb_circle_shape_make<br/>outer 30, inner 24, whole turn (-1, 0),<br/>extent 30 + 1 pixel; bind the circle pipeline<br/>if a quad came last; push from offset 16<br/>+ vkCmdDraw(6)"] --> CV["circle.vert x6<br/>offset = corner × 31<br/>→ (center + offset) through the view"]
    CV --> CR["rasterizer<br/>the 62x62 square,<br/>offset interpolated"]
    CR --> CF["circle.frag x3844<br/>d = max(|offset| − 30, 24 − |offset|)<br/>coverage = clamp(0.5 − d / pixel)<br/>out = color, alpha × coverage"]
    CF --> CB["blend: src·a + dst·(1−a)"]
```

A sprite with edges (`.rect = {0, 0, 100, 20}, .corner_radius = 10, .border_width = 1`), three
points measured from its center. The smaller rectangle, its sides the radius further in, has half
sides (40, 0):

| Point | Beyond the smaller one | Distance | Less the radius | |
|---|---|---|---|---|
| (46, 7) | (6, 7) | 9.22 | −0.78 | inside, within 1 of the edge: border |
| (46, 8) | (6, 8) | 10 | 0 | on the edge: half covered |
| (47, 8) | (7, 8) | 10.63 | 0.63 | outside: empty |

A frame, over time (two frames in flight, F0 and F1):

```mermaid
sequenceDiagram
    participant CPU
    participant GPU
    participant PE as Presentation
    CPU->>CPU: begin F0: wait fence F0 (free: created signaled)
    CPU->>PE: acquire image i (signals acquired F0)
    CPU->>CPU: reset fence and pool F0, record: barrier, clear, bind the quad pipeline, game render (quads, circles), barrier
    CPU->>GPU: submit F0 (waits acquired F0, signals rendered[i] + fence F0)
    CPU->>PE: present i (waits rendered[i])
    CPU->>CPU: begin F1 while the GPU works on F0
    GPU-->>CPU: fence F0 signaled: F0 can be recorded again
```

- **The cut between `renderer.c` and a backend** (`renderer/renderer_backend.h`, ADR 0065): above it
  all that does not depend on the GPU, below it shapes ready to draw. `renderer.c` turns a handle
  into a slot, a region into fractions of the texture, a camera into scale, offset and a clip inside
  the frame. A backend never sees a stale handle, a draw outside a frame or a minimized window, so it
  has no check for them. It gets the window's native handles and its size, not the platform. A new
  backend is a file with its table, and a line in `renderer.c`'s list.
- `struct rb_renderer` (`renderer/renderer_state.h`) holds the common part and the backend's state,
  allocated once at the size its table gives.
- `vulkan_api.h` is the only include of `<vulkan/vulkan.h>`, with `VK_NO_PROTOTYPES`.
- `vulkan_functions.h` names each function once per level (X-macro); the list generates the table
  fields and the loading code.
- `rb_vk_debug` (stats and stopped-on error IDs) lives in the backend's state: its address is the
  messenger's user data, so it must stay put while the instance exists.
- Dynamic libraries are a service of the system (`core/os/os_library.h`, stateless, internal).
- The surface is made from the native handles the platform gives (`platform/window_native.h`), in a
  file per window system (`vulkan_surface_win32.c`, `vulkan_surface_xlib.c`) chosen by CMake: the
  only ones of the renderer with an OS header, and no `#ifdef` per OS (ADR 0059).
- `renderer_destroy_objects` destroys whatever exists in reverse order; a startup that fails
  halfway uses it too, so each step only has to leave its own object zeroed on failure.
- The swapchain's images and views live in fixed arrays (8): a rebuild allocates nothing that
  outlives it.
- `rb_renderer_startup` / `_shutdown` and `rb_renderer_begin_frame` / `_end_frame`
  (`renderer/renderer_internal.h`) are for the app only: it drives the frame. The Vulkan begin
  compares the window's pixel size, as of the last pump, with the size the swapchain was built for,
  so a resize event dropped from the queue still triggers the rebuild.
- Begin checks everything that can fail before acquiring: once an image is acquired, the frame
  always reaches the present. The fence is reset only after a successful acquire, otherwise a
  skipped frame would leave a fence nobody signals.
- The presentation semaphore is per swapchain image, not per frame in flight: present signals
  nothing back, and the image returning from acquire is the only sign that its present is over.
- Barriers and the submit use synchronization2 (`vkCmdPipelineBarrier2`, `vkQueueSubmit2`).
- A quad needs no GPU memory: the vertex shader picks one of six corners of the unit square with
  `gl_VertexIndex` and places it along the quad's two edges, received as push constants.
  `rb_vk_quad_push` (108 of the 128 bytes guaranteed: the view's scale and offset, color, origin, the
  two edges, UV offset and size, then what only corners and border need) mirrors the block in
  `shaders/quad.glsl`, shared by the quads' shaders; `_Static_assert`s check the offsets. The view
  (16 bytes) is pushed when the space changes, a plain quad pushes 56 bytes, one with edges 92: push
  constants persist across draws. The renderer divides a draw's source rectangle by the texture's
  size: shaders sample in fractions of the texture.
- A sprite with rounded corners or a border goes through `quad_edges.vert` and `quad_edges.frag`:
  drawn a pixel larger on each side, so the fading edge fits, each pixel measured from the center.
  `rb_sprite_edges_make` (`sprite.c`) limits the radius and tells the two kinds apart. The shader
  mixes border and fill and blends once: in two draws the fill would show around the border. A pixel
  centered outside the quad reads the texture at the last one inside, not beyond its region.
- The CPU turns the quad (`renderer/sprite.c`, backend-independent and pure, like `camera2d.c`):
  `rb_sprite_quad_make` gives the corner and the edges `(w cos, w sin)`, `(-h sin, h cos)`, with
  the C library's sine and cosine, accurate at any angle (Vulkan guarantees the GPU's only within
  [-π, π]). Written so that 0 gives exactly `(x, y)`, `(w, 0)`, `(0, h)`: no rounding moves an
  upright quad to other pixels.
- A texture is an image (optimal tiling, `R8G8B8A8_SRGB`), its memory, a view and a descriptor
  set (binding 0: combined image sampler, read by the fragment shader) written once at creation
  with the sampler of its filter. The set layout is set 0 of the pipeline layout; the pool holds
  a set for each of the `RB_RENDERER_TEXTURE_SLOTS` (the games' 256 and the white texture) and frees
  them one by one. Textures live in a fixed array by slot, which is their handle's index
  (`rb_handle_pool`, in `renderer.c`).
- Upload: a host-visible staging buffer, a transient command pool and a fence per upload;
  barriers UNDEFINED → TRANSFER_DST → copy → SHADER_READ_ONLY (fragment shader reads), submitted
  on the frames' queue, waited for, then freed. The barrier also orders the copy before every
  later frame on the queue.
- Each frame begins with no set bound (`bound_set`); a draw binds its texture's set only when it
  differs from the last one.
- Dynamic rendering bakes the image format into the pipelines: `rb_vk_pipelines.color_format`
  records it, so a swapchain with another format triggers a rebuild.
- A circle is a square around its center, a pixel larger than the radius each way, so the edge's
  fading half pixel fits; the renderer keeps the size of a pixel of the current space
  (`pixel_size`: 1 in pixels, `rb_camera2d_pixel_size` through a camera). `renderer/circle.c`
  (pure, like `sprite.c`) resolves the defaults and turns the angles into cosines and sines with
  the C library; `(-1, 0)` for half the sweep means the whole circle. The fragment shader gets each
  pixel's offset from the center, measures its signed distance from the edge (disc, then the inner
  edge and the arc's end with `max`), and covers the pixel by `clamp(0.5 - d / pixel, 0, 1)`,
  where `pixel` comes from the offset's derivatives (`dFdx`, `dFdy`).
- The circle pipeline shares the quad's layout: same push constant range and texture set, so
  switching keeps the pushed view and the bound set. `rb_vk_circle_push` (68 bytes) keeps `view`
  at 0 and `color` at 16, then center, outer and inner radius, the middle's and the half sweep's
  cosine and sine, the extent; each circle pushes 52 bytes. `_Static_assert`s check it against
  `shaders/circle.glsl` and against the quad's offsets.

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

/* The app and the tests drive it directly (renderer/renderer_internal.h). */
rb_renderer *renderer = rb_renderer_startup(rb_heap_allocator(),
                                            &(rb_renderer_config){.validation = true}, /* vsync on */
                                            platform, window);
rb_renderer_set_vsync(renderer, RB_VSYNC_OFF); /* the next frame's begin rebuilds the swapchain */
rb_renderer_validation_stats stats = rb_renderer_get_validation_stats(renderer);
rb_renderer_shutdown(renderer); /* "Vulkan validation: no errors or warnings" */
```

## Decisions
- Headers from the SDK / distro packages, not vendored (ADR 0013, A1).
- Loader opened at run time by our own code, not linked and not `volk` (ADR 0013, B2).
- Function pointers in per-object tables with full Vulkan names, not globals (ADR 0013, C2).
- Vulkan 1.3 minimum: dynamic rendering and synchronization2 in core (ADR 0013, D3).
- Validation from the build type, overridable in the config (E2, I1); logged, counted, debugger
  stop on the first error of each kind (F3).
- Public API now, started by the application layer (G2, H1).
- Windows searches libraries only in the application folder and System32 (no DLL planting).
- Surface created by the platform (J1); a window is required (K2).
- GPU ranked by type, lavapipe as last resort (L2, M1); one queue for graphics and present (N1).
- `vsync` in the config (O2), an enum of intents changed at run time too (ADR 0039, A2, B1);
  sRGB swapchain (P1); rebuilt when the window's pixel size changes,
  checked each frame (Q1).
- Command buffers and synchronization before shaders (R2); two frames in flight (S2); presentation
  semaphore per swapchain image (T2); one command pool per frame, reset whole (U1).
- The app brackets `render` with begin / end frame (V1); public clear color setter (W3); no frame
  cap by default (X2).
- Colors: linear inside, sRGB and linear constructors (Y3), in their own header (Z2).
- A public `rb_renderer_draw_quad` after a first triangle (ADR 0015, A3), in window pixels (B1).
- GLSL (C1) compiled by `glslc` at build time (D1), embedded for the engine's own shaders (E3).
- Corners in the shader, quad data as push constants (F1); dynamic viewport and scissor (G1);
  straight alpha blending (H2).
- A view matrix replaces the target size; a current camera, `NULL` for pixels (ADR 0016, A1, G1).
- Public textures with create, destroy and tinted draw (ADR 0017, A2); one device allocation per
  resource (B1); blocking staging upload (C1); one descriptor set per texture (D1); nearest or
  linear per texture (E3); RGBA8 sRGB (F1); destroy waits for the GPU (G1).
- A source rectangle per textured draw, in texture pixels (ADR 0018, A1).
- One general draw taking a sprite struct (ADR 0027, A2), the plain quad its only shorthand
  (ADR 0062, B1);
  turned about the center (B1); the CPU builds the quad as a corner and two edges (C3); a source
  left out is the whole texture (D1).
- Circles computed per pixel from a signed distance, in a pipeline of their own (ADR 0029, A2);
  one struct for discs, rings, arcs and sectors (B2); flat arc ends (C1).
- Rounded corners and a border as fields of the sprite (ADR 0063, A2), fill and border in one draw
  (B2), the border over the fill (C1).
- Backends behind a table of functions, chosen by name at startup (ADR 0065, A2), cut below the
  geometry (B2); the null one only when asked for (C1).
- Frame capture from the swapchain image, `TRANSFER_SRC` where offered (ADR 0024, B1): see
  [screen-capture.md](screen-capture.md).

## Future work
- Batched 2D renderer with vertex buffers, when a game draws many sprites, taking arrays of
  `rb_sprite`; bindless textures or atlases with it (ADR 0017, D2).
- Sprite fields when a game needs them (ADR 0027): a pivot (zero: the center), flipping, scale;
  only `sprite.c` changes. Nine-slice images (ADR 0063).
- Circle fields when a game needs them (ADR 0029): round arc ends, a texture, an outline.
- Antialiased edges for turned sprites (multisampling, or coverage at a quad's edges).
- Polygons and lines as triangles in a vertex buffer, with the batched renderer.
- GPU memory block allocator, uploads without a stall, deferred destruction (ADR 0017, B2, C2,
  G2); premultiplied alpha with image decoding.
- Shaders as files next to the executable, with hot reload (ADR 0015, E2).
- Recovering from a lost device instead of stopping.
- Rendering without a window; choosing the GPU by name or index (backlog).
- The game's name in `VkApplicationInfo` (drivers use it for per-game profiles).
- Route Vulkan's host allocations through `rb_allocator` if tracking needs it.

## History
| Version | Date | Change |
|---|---|---|
| v0.1.0 | 2026-11-17 | Vulkan loader opened at run time, global function table |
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
| v0.3.0 | 2026-11-29 | A camera's viewport: the Vulkan viewport stays the whole image, the projection places the field, the scissor is clipped to the image (ADR 0034) |
| v0.3.0 | 2026-12-06 | Vsync at run time: `rb_vsync` instead of a `bool`, `rb_renderer_set_vsync`, a new present mode logged (ADR 0039) |
| v0.4.0 | 2026-12-14 | The Vulkan backend creates its surface, from the window's native handles (internal, ADR 0059) |
| v0.4.0 | 2026-12-14 | `rb_renderer_draw_texture` and `rb_renderer_draw_texture_region` removed: `rb_renderer_draw_sprite` does both (ADR 0062) |
| v0.4.0 | 2026-12-14 | `rb_texture_destroy` allowed in `update` again, where late sampling has already begun the frame |
| v0.4.0 | 2026-12-15 | Sprites: `corner_radius`, `border_width`, `border_color`; a third pipeline; the view pushed as scale and offset (ADR 0063) |
| v0.4.0 | 2026-12-16 | Backends: `config.backend`, the null one; `renderer.c` over a table of functions, the Vulkan one below it; `renderer.info` says which runs (ADR 0065) |
| v0.4.0 | 2026-12-17 | Names by the rules (ADR 0057): `rb_texture_create`, `_destroy`, `_is_valid`; `rb_renderer_get_captured_image` |
| v0.4.0 | 2026-12-19 | `rb_renderer_startup` and `rb_renderer_shutdown` internal: only the app can begin a frame |
| v0.4.0 | 2026-12-19 | Borders that meet leave no line of `color`; a failed wait for an upload or a capture no longer destroys what the GPU uses |
