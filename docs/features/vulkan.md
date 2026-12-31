# Vulkan backend

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.1.0 (2026-11-17) |
| **Code** | `engine/src/renderer/vulkan/`, `engine/src/core/os/*/…_library.c` |
| **ADRs** | [0013](../adr/0013-vulkan-renderer.md), [0015](../adr/0015-shaders-and-graphics-pipeline.md), [0016](../adr/0016-math-and-2d-camera.md), [0017](../adr/0017-gpu-memory-and-textures.md), [0024](../adr/0024-screen-capture-and-png.md), [0029](../adr/0029-circles-and-arcs.md), [0034](../adr/0034-sandbox-gallery.md), [0039](../adr/0039-vsync-at-run-time.md), [0059](../adr/0059-os-services-and-native-handles.md), [0063](../adr/0063-rounded-corners-and-borders.md), [0065](../adr/0065-renderer-backends.md), [0069](../adr/0069-images-from-png-files.md), [0072](../adr/0072-batched-2d-renderer.md), [0073](../adr/0073-gpu-memory-in-the-renderer-info.md) |

## Summary
What draws on the GPU, under the [renderer](renderer.md)'s table of functions: it opens Vulkan at
run time, picks a GPU, keeps the window's images (the swapchain), records the frames, two in flight,
and draws quads and circles through three pipelines. For who changes it: games see only the
renderer.

## Spec
- **Needs** Vulkan 1.3. The executable never links the loader: it opens `vulkan-1.dll` /
  `libvulkan.so.1` while running, so a machine without Vulkan gets a logged error instead of a
  program that cannot start. To build, the Vulkan headers (Vulkan SDK on Windows, `libvulkan-dev` on
  Linux).
- **GPU:** suitable when it offers Vulkan 1.3, `VK_KHR_swapchain` and a queue family that both draws
  and presents to the window. Among those: discrete > integrated > virtual > CPU, ties in the
  loader's order. Every GPU is logged at INFO with its verdict; a CPU implementation (lavapipe) is
  the last resort, with a warning. Dynamic rendering and synchronization2 are enabled.
- **Swapchain:** `B8G8R8A8_SRGB` or `R8G8B8A8_SRGB` (sRGB nonlinear), else the first format with a
  warning; the driver's minimum image count + 1; one image view per image.
- **Vsync** on: FIFO; off: MAILBOX, else IMMEDIATE, else FIFO. A change rebuilds the swapchain when
  the next frame begins, through the resize's path, so a frame never loses its images. Another
  present mode is logged at INFO (`present mode IMMEDIATE (was FIFO)`).
- **Resize:** when a frame begins, if the window's pixel size changed, or acquire or present
  reported the swapchain out of date or suboptimal, the swapchain is rebuilt (the old one passed as
  `oldSwapchain`); with zero pixels there is none until the window has some again. A failed rebuild
  is logged once and leaves no swapchain until the size or vsync changes. Out of date at acquire
  skips the frame; suboptimal still shows it.
- **Validation:** `VK_LAYER_KHRONOS_validation`, its synchronization checks included (a barrier that
  is missing), and a `VK_EXT_debug_utils` messenger, which also covers instance creation and
  destruction. Messages are logged as `Vulkan <type>: <text>`; error →
  ERROR, warning → WARN, info → DEBUG (loader info → TRACE), verbose → TRACE. Shutdown logs the
  totals. The first error of each message ID (up to 64) stops in an attached debugger, inside the
  offending call.
- **GPU memory:** one `vkAllocateMemory` per image and per buffer, in the first memory type that fits:
  device-local for images, host-visible and coherent for staging and for the frames' shapes. The last
  start at 256 KiB a frame, over 4600 quads, and grow by blocks, each twice the last, which
  stay. The heaps and types are logged at DEBUG at startup.
- Vulkan's host allocations use the driver's allocator (`pAllocator` NULL): not tracked by tag.
- **Tests** need a Vulkan 1.3 driver and the validation layers, those that start a renderer a
  display: lavapipe, `vulkan-validationlayers` and Xvfb in the Linux container
  ([unit-testing.md](unit-testing.md)).
- **Not yet:** GPU memory in blocks, uploads without a stall, recovering from a lost device,
  choosing the GPU by name.

## Design
```mermaid
flowchart LR
    C["renderer.c"] -- "renderer_backend.h" --> R["vulkan_renderer.c"]
    R --> L["vulkan_loader.c<br/>open loader, global table"]
    R --> I["vulkan_instance.c<br/>layers, extensions, vkCreateInstance,<br/>instance table, messenger"]
    I --> D["vulkan_debug.c<br/>callback: log, count, break"]
    R --> S["vulkan_surface.h<br/>surface from the window's<br/>native handles"]
    R --> DEV["vulkan_device.c<br/>GPU choice, vkCreateDevice,<br/>device table, queue"]
    R --> SC["vulkan_swapchain.c<br/>format, mode, extent,<br/>images, views, present semaphores"]
    R --> FR["vulkan_frame.c<br/>per frame in flight: command pool,<br/>command buffer, semaphore, fence"]
    R --> ST["vulkan_stream.c<br/>per frame in flight: the memory<br/>of the batches' records"]
    R --> PL["vulkan_pipeline.c<br/>shader modules, shared layout,<br/>quad, quad edges and circle pipelines"]
    R --> TX["vulkan_texture.c<br/>set layout, pool, samplers,<br/>textures by slot,<br/>staging upload"]
    R --> CAP["vulkan_capture.c<br/>a frame's image read back"]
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

**Calling Vulkan**
- `vulkan_api.h` is the only include of `<vulkan/vulkan.h>`, with `VK_NO_PROTOTYPES`: every function
  is called through a table loaded for the object it belongs to (loader, instance, device), and
  calling one directly does not compile.
- `vulkan_functions.h` names each function once per level (X-macro); the list generates the table
  fields and the loading code.
- `rb_vk_debug` (stats and stopped-on error IDs) lives in the backend's state: its address is the
  messenger's user data, so it must stay put while the instance exists.
- The surface is made from the window's native handles (`platform/window_native.h`), in a file per
  window system (`vulkan_surface_win32.c`, `vulkan_surface_xlib.c`) chosen by CMake: the only ones
  of the renderer with an OS header, and no `#ifdef` per OS.
- `renderer_destroy_objects` destroys whatever exists in reverse order; a startup that fails halfway
  uses it too, so each step only has to leave its own object zeroed on failure.

**The frame**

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

- Begin waits for the frame's fence, acquires an image and begins dynamic rendering, cleared to the
  clear color; end transitions the image for presentation, submits and presents. With FIFO, waiting
  for a free image paces the loop to the monitor's refresh.
- Begin compares the window's pixel size, as of the last pump, with the size the swapchain was built
  for, so a resize event dropped from the queue still triggers the rebuild. It checks everything
  that can fail before acquiring: once an image is acquired, the frame always reaches the present.
  The fence is reset only after a successful acquire, otherwise a skipped frame would leave a fence
  nobody signals.
- The presentation semaphore is per swapchain image, not per frame in flight: present signals
  nothing back, and the image returning from acquire is the only sign that its present is over.
- The swapchain's images and views live in fixed arrays (8): a rebuild allocates nothing that
  outlives it.
- Barriers and the submit use synchronization2 (`vkCmdPipelineBarrier2`, `vkQueueSubmit2`).

**Pipelines and shaders**
- Three pipelines (quad, quad with edges, circle) sharing one layout, built at startup for the
  swapchain's format, which dynamic rendering bakes into them: `rb_vk_pipelines.color_format`
  records it, and a swapchain with another one triggers a rebuild (a failure then stops drawing). No
  culling; viewport and scissor set at each frame's begin and each change of space: the viewport
  always the whole image, the scissor the camera's field clipped to it ([camera2d.md](camera2d.md)).
  A draw binds its pipeline and its texture's set only when they differ from the last draw's.
- Shaders are GLSL in `shaders/`, compiled to SPIR-V by `glslc` at build time and embedded in the
  engine ([build-system.md](build-system.md)): nothing to load at run time, a shader error fails the
  build.
- One draw call for shapes that follow one another with the same kind, texture and space
  (`rb_renderer_batch`, at most 1024). Each has a record: `rb_renderer_quad` (56 bytes: origin, the two
  edges, the region of the texture, color), `rb_renderer_edged_quad` (92), `rb_renderer_circle` (52).
- The records are the only vertex buffer, read once per shape (an instance): `rb_vk_stream`, memory of
  the frame's that the CPU fills and the GPU reads. The vertex shader picks one of six corners of the
  unit square with `gl_VertexIndex` and places it along the record's two edges; a circle's is a
  square around its center.
- The only push constants are the space's scale and offset (`RB_VK_VIEW_PUSH_SIZE`, 16 bytes), pushed
  when the space changes; the pipelines share their layout, so switching keeps them.

A quad through the pipeline (window 800x600, pixels, `draw_quad(100, 50, 200, 100, red)`):

```mermaid
flowchart LR
    B0["begin: push view<br/>ortho(0, 800, 0, 600)"] --> C
    C["draw_quad: a record in the batch<br/>rotation 0, so origin {100,50},<br/>edges {200,0} {0,100}; the white texture; red"] --> D["the batch ends (another texture, kind or space):<br/>records into the frame's stream,<br/>vkCmdDraw(6 vertices, one instance per record)"]
    D --> V["quad.vert x6<br/>place = origin + corner.x × axis_x + corner.y × axis_y<br/>→ place × scale + offset → -1..1<br/>point = the texture's pixel at that corner"]
    V --> RS["rasterizer<br/>pixels 100..299 x 50..149, point interpolated"]
    RS --> FS["quad.frag x20000<br/>out = the texture at point × color"]
    FS --> B["blend: src + dst·(1−a)"]
    B --> IMG["swapchain image"]
```

What the shaders write is premultiplied, each color already times its alpha, so the blending adds it
as it is: textures are multiplied as they are uploaded (`renderer/premultiply.h`), colors in the
shaders. `quad_texel.glsl`, shared by both quads' shaders, keeps the point read between the centers of
the region's first and last pixels: its neighbors in the sheet never show.

A sprite with rounded corners or a border goes through `quad_edges.vert` and `quad_edges.frag`, each
pixel measured from the center. The shader mixes border and fill and blends once: in two draws the
fill would show around the border. A pixel centered outside the quad reads the texture at the last
one inside, not beyond its region.

A sprite with edges (`.rect = {0, 0, 100, 20}, .corner_radius = 10, .border_width = 1`), three
points measured from its center. The smaller rectangle, its sides the radius further in, has half
sides (40, 0):

| Point | Beyond the smaller one | Distance | Less the radius | |
|---|---|---|---|---|
| (46, 7) | (6, 7) | 9.22 | −0.78 | inside, within 1 of the edge: border |
| (46, 8) | (6, 8) | 10 | 0 | on the edge: half covered |
| (47, 8) | (7, 8) | 10.63 | 0.63 | outside: empty |

A circle is a square a pixel larger than the radius each way. The fragment shader gets each pixel's
offset from the center, measures its signed distance from the edge (disc, then the inner edge and
the arc's end with `max`), and covers the pixel by `clamp(0.5 - d / pixel, 0, 1)`, where `pixel`
comes from the offset's derivatives (`dFdx`, `dFdy`).

A circle through the circle pipeline (window pixels, `draw_circle(&(rb_circle){.center = {100, 100},
.radius = 30, .thickness = 6, .color = white})`):

```mermaid
flowchart LR
    C0["draw_circle: a record in the batch<br/>rb_circle_shape_make: outer 30, inner 24,<br/>whole turn (-1, 0), extent 30 + 1 pixel"] --> CD["the batch ends:<br/>vkCmdDraw(6 vertices, one instance per record)"]
    CD --> CV["circle.vert x6<br/>offset = corner × 31<br/>→ (center + offset) through the view"]
    CV --> CR["rasterizer<br/>the 62x62 square,<br/>offset interpolated"]
    CR --> CF["circle.frag x3844<br/>d = max(|offset| − 30, 24 − |offset|)<br/>coverage = clamp(0.5 − d / pixel)<br/>out = color × coverage"]
    CF --> CB["blend: src + dst·(1−a)"]
```

**Textures**
- A texture is an image (optimal tiling, `R8G8B8A8_SRGB`), its memory, a view and a descriptor set
  (binding 0: combined image sampler, read by the fragment shader) written once at creation with the
  sampler of its filter. The set layout is set 0 of the pipeline layout; the pool holds a set for
  each of the `RB_RENDERER_TEXTURE_SLOTS` (the games' 256 and the white texture) and frees them one
  by one. Textures live in a fixed array by slot, which is their handle's index (`rb_handle_pool`,
  in `renderer.c`).
- Upload: a host-visible staging buffer, a transient command pool and a fence per upload; barriers
  UNDEFINED → TRANSFER_DST → copy → SHADER_READ_ONLY (fragment shader reads), submitted on the
  frames' queue, waited for, then freed. The barrier also orders the copy before every later frame
  on the queue.

## History
| Version | What it brought |
|---|---|
| v0.1.0 | The loader opened at run time, the device, the swapchain, the quad's pipeline |
| v0.2.0 | Textures, frame capture |
| v0.3.0 | Circles; a camera's viewport; a present mode changed while running |
| v0.4.0 | A third pipeline, for corners and borders; the surface from the window's native handles |
| v0.5.0 | A draw call for many shapes; premultiplied alpha; barriers checked by the validation |
