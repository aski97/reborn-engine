# Screen capture

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.2.0 (2026-11-26) |
| **Code** | `engine/include/reborn/renderer/renderer.h`, `engine/src/renderer/vulkan/vulkan_capture.c`, `engine/src/app/app_screen.c` |
| **ADRs** | [0024](../adr/0024-screen-capture-and-png.md), [0098](../adr/0098-captures-written-by-a-thread.md) |

## Summary
A frame as the window shows it, back in CPU memory and saved as PNG ([images.md](images.md)): an agent
opens the file and sees what the player sees (`screen.capture`), a game saves screenshots or makes
thumbnails.

## API
```c
/* In render: */
rb_renderer_capture_frame(rb_app_get_renderer(app));

/* After the frame (the next update): */
const rb_image *shot = rb_renderer_get_captured_image(rb_app_get_renderer(app));
usize           bytes;
if (shot != NULL && rb_image_write_png(shot, RB_STRING("shot.png"), rb_app_get_allocator(app),
                                       &bytes)) {
    /* shot->pixels can also become a texture: rb_texture_create */
}
```
```sh
./build/debug/bin/reborn-cmd 7777 "step 30" "screen.capture after.png"
```

## Spec
- **Capture:** `rb_renderer_capture_frame` inside `render` books it; when the frame ends its
  swapchain image is copied to a host-visible buffer, presented as usual, and read back after the
  frame's fence. `rb_renderer_get_captured_image` returns RGBA, sRGB, opaque pixels at the window's
  pixel size, owned by the renderer until the next capture.
- **Cost:** the frame's end waits for the GPU. A 1600x900 frame takes about 0.1 s in release and up
  to 1 s in debug, from capture to file: for debugging and occasional screenshots, not for video.
- **Command:** `screen.capture [path]` renders a frame of its own (the game's render with alpha 0)
  and writes the PNG; default `screenshot-<frame>.png` in the working directory. Replies `path`,
  `width`, `height`, `bytes`, `frame`, `step`, once the file is there. Errors: minimized window, no
  capture on this GPU, file not written. For a connection a thread encodes the file, and the game goes
  on: the reply comes some steps after the image's. A script waits.
- **Limits:** swapchain formats B8G8R8A8 and R8G8B8A8 (sRGB or UNORM); a GPU whose window images
  cannot be copied (`TRANSFER_SRC`) has no captures (warned at startup).
- **Memory:** tag `RB_MEMORY_TAG_IMAGE`: the last capture's pixels (heap, reused while the size
  stays).

## Design
```mermaid
flowchart LR
    R["render<br/>rb_renderer_capture_frame"] --> E["end frame<br/>copy to a readback buffer"]
    E --> F["fence, read back<br/>BGRA → RGBA"]
    F --> I["rb_image"]
    I -- "script" --> P["PNG encoded and written"]
    I -- "connection" --> C["a copy, the thread capture"] --> P
```
- `renderer/vulkan/vulkan_capture.c`: the copy's barriers and buffer, the read back, the
  conversion.
- `app/app_screen.c`: the command; a thread for each capture, one at a time, on a copy of the pixels.

## History
| Version | What it brought |
|---|---|
| v0.2.0 | Frame capture, `screen.capture`, the PNG writer |
| v0.3.0 | UTF-8 paths on Windows; a capture replaces an old file only when whole |
| v0.5.0 | From a connection, the game goes on while the file is made |
