/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Renderer (ADR 0013): draws through Vulkan 1.3. A game runs under the
 * application layer (reborn/app/app.h), which starts the renderer after the main
 * window and stops it before; the game reaches it through rb_app_get_renderer and
 * configures it in rb_app_config.renderer. Driving it directly, as below, is
 * for tools and tests.
 *
 *   rb_renderer *renderer = rb_renderer_startup(rb_arena_allocator(&arena),
 *                                               &(rb_renderer_config){.validation = true},
 *                                               platform, window);   // vsync on: the zero
 *   ...
 *   rb_renderer_shutdown(renderer);   // logs the validation totals, frees the state
 *
 * Each frame starts cleared to the clear color; the game's `render` draws
 * colored or textured quads on top, upright or turned, with rounded corners or
 * a border (rb_renderer_draw_sprite), and round shapes (rb_renderer_draw_circle),
 * in window pixels or, through a 2D camera, in world units
 * (rb_renderer_set_camera). Pointer parameters must not be NULL, unless stated
 * otherwise (RB_ASSERT in debug builds).
 */
#ifndef RB_RENDERER_RENDERER_H
#define RB_RENDERER_RENDERER_H

#include <reborn/renderer/camera2d.h>
#include <reborn/core/color.h>
#include <reborn/core/defines.h>
#include <reborn/core/memory.h>
#include <reborn/image/image.h>
#include <reborn/platform/platform.h>

/* Opaque: Vulkan types never reach game code. */
typedef struct rb_renderer rb_renderer;

/*
 * Whether a frame waits for the monitor's refresh before it is shown (ADR
 * 0039): what is asked for, not how the GPU does it. More values come with the
 * games that need them (adaptive: wait when on time, tear when late).
 */
typedef enum rb_vsync {
    /* Wait: no tearing, the frame rate never above the refresh rate. The default. */
    RB_VSYNC_ON,
    /*
     * Show each frame as soon as it is ready, without tearing where the
     * surface allows it: for measuring what a frame costs. Where the surface
     * offers nothing else, frames still wait (rb_renderer_info.present_mode).
     */
    RB_VSYNC_OFF,
    RB_VSYNC_COUNT
} rb_vsync;

/* "on", "off"; "unknown" for a value out of range. */
RB_API const char *rb_vsync_name(rb_vsync vsync);

typedef struct rb_renderer_config {
    /*
     * Who draws. NULL or "vulkan": the GPU. "null": nobody, for tests and tools
     * on machines without Vulkan: frames, textures and the waits of vsync (60 a
     * second) go on as usual, the window stays empty, captures fail. A missing
     * Vulkan is a failure to start, never replaced by "null" on its own.
     */
    const char *backend;
    /*
     * Vulkan validation layers: every call is checked and problems are logged
     * and counted (rb_renderer_get_validation_stats). Slow: for development.
     * Needs the layers installed (Vulkan SDK, `vulkan-validationlayers`);
     * without them a warning is logged and the renderer runs unchecked.
     */
    bool validation;
    /* At startup; rb_renderer_set_vsync changes it while running. Zero: on. */
    rb_vsync vsync;
} rb_renderer_config;

/*
 * Draws into `window`. Takes its state from `allocator` (tag
 * RB_MEMORY_TAG_RENDERER) and keeps a copy of it and of `platform`: both, and
 * the window, must outlive the renderer. NULL on failure (logged): a backend
 * that does not exist, no Vulkan, a version below 1.3, no GPU that can present
 * to the window, a stale window, no memory. Nothing is left allocated or open
 * then.
 */
RB_API rb_renderer *rb_renderer_startup(rb_allocator allocator, const rb_renderer_config *config,
                                        const rb_platform *platform, rb_window window);

/* Logs the validation totals, frees everything the renderer holds, the textures too. */
RB_API void rb_renderer_shutdown(rb_renderer *renderer);

/*
 * What every frame starts from, before anything is drawn; dark gray until set.
 * Used from the next frame begun: the current one, if any, has already been
 * cleared (under the application layer, rendering begins before `render`).
 */
RB_API void rb_renderer_set_clear_color(rb_renderer *renderer, rb_color color);

/*
 * The space of the draws that follow (ADR 0016). A camera: world units, drawn
 * only inside its field (the rest of the window, the bars, keeps what is
 * there). NULL: pixels of the window's client area. The camera is copied: later
 * changes need another call. Each frame begins in pixels. Only inside the
 * game's `render`.
 *
 *   rb_renderer_set_camera(renderer, &camera);   // the world
 *   ...
 *   rb_renderer_set_camera(renderer, NULL);      // the HUD, in pixels
 */
RB_API void rb_renderer_set_camera(rb_renderer *renderer, const rb_camera2d *camera);

/*
 * Draws a filled rectangle into the current frame, on top of what was drawn
 * before it (ADR 0015). In the current space (rb_renderer_set_camera): window
 * pixels by default, origin at the top left and y pointing down, like
 * rb_mouse_position; fractions are allowed. Alpha blends with what is
 * underneath: 1 covers, 0 leaves it untouched. Only inside the game's `render`
 * (a frame begun by the application layer). An upright, untextured sprite
 * (rb_renderer_draw_sprite) in short.
 *
 *   rb_renderer_draw_quad(renderer, 100, 50, 200, 100, rb_color_srgb(1, 0, 0, 1));
 */
RB_API void rb_renderer_draw_quad(rb_renderer *renderer, f32 x, f32 y, f32 width, f32 height,
                                  rb_color color);

/* ============================================================================
 * Textures (ADR 0017)
 *
 * Images in GPU memory that quads are drawn with:
 *
 *   rb_texture checker = rb_texture_create(
 *       renderer, &(rb_texture_desc){.width = 8, .height = 8, .pixels = rgba,
 *                                    .filter = RB_TEXTURE_FILTER_NEAREST});
 *   ...
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {10, 10, 64, 64}, .texture = checker,
 *                                                  .color = rb_color_srgb(1, 1, 1, 1)});
 *   ...
 *   rb_texture_destroy(renderer, checker);
 * ========================================================================== */

/* Textures alive at once. */
#define RB_RENDERER_MAX_TEXTURES 256

/* Generational handle (ADR 0007). A zero-initialized rb_texture is never valid. */
typedef struct rb_texture {
    u32 id;
} rb_texture;

/* How a texture is read where its pixels do not land one to one on the screen's. */
typedef enum rb_texture_filter {
    /* The nearest pixel: sharp squares when enlarged. Pixel art, bitmap text. */
    RB_TEXTURE_FILTER_NEAREST,
    /* The four nearest, blended: smooth when scaled, blurred when enlarged a lot. */
    RB_TEXTURE_FILTER_LINEAR,
} rb_texture_filter;

typedef struct rb_texture_desc {
    u32 width; /* pixels, both above 0 and within the GPU's limit (16384 or more on desktops) */
    u32 height;
    /*
     * width * height * 4 bytes: R, G, B, A per pixel, rows from the top. Color
     * as image files store it (sRGB, like rb_color_srgb's arguments), straight
     * alpha. Copied: the caller may free it once the call returns.
     */
    const u8         *pixels;
    rb_texture_filter filter;
} rb_texture_desc;

/*
 * Uploads the pixels to the GPU and waits for the copy (ADR 0017, C1): for
 * loading, not for every frame. Callable at any time, inside `render` too.
 * Zero handle on failure (logged): a size of 0 or beyond the GPU's limit,
 * RB_RENDERER_MAX_TEXTURES already alive, out of GPU memory.
 */
RB_API rb_texture rb_texture_create(rb_renderer *renderer, const rb_texture_desc *desc);

/*
 * Waits for the GPU to finish with every frame (ADR 0017, G1), then frees the
 * texture: for unloading, not for every frame. Not inside `render`, whose
 * frame may already use it (RB_ASSERT). Stale or zero handles are ignored.
 * Textures still alive at rb_renderer_shutdown are freed by it.
 */
RB_API void rb_texture_destroy(rb_renderer *renderer, rb_texture texture);

RB_API bool rb_texture_is_valid(const rb_renderer *renderer, rb_texture texture);

/* ============================================================================
 * Sprites
 *
 * Everything a drawn rectangle can have in one struct: a rotation, a texture
 * and its region, a color, rounded corners, a border. rb_renderer_draw_quad is
 * its plainest case in short.
 *
 *   // A bar 0.4 x 0.1 turned an eighth of a turn about its center, clockwise.
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {x, y, 0.4f, 0.1f},
 *                                                  .rotation = RB_PI / 4,
 *                                                  .color = red});
 *   // A frame of a sprite sheet, spinning.
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {x, y, 32, 32},
 *                                                  .rotation = angle,
 *                                                  .texture = sheet,
 *                                                  .source = {64, 0, 16, 16},
 *                                                  .color = white});
 *   // A button with round ends and a rim 2 pixels wide.
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {x, y, 120, 24},
 *                                                  .color = dark,
 *                                                  .corner_radius = 12,
 *                                                  .border_width = 2,
 *                                                  .border_color = blue});
 * ========================================================================== */

/*
 * One draw. With designated initializers the fields left out are zero, and
 * zero is each field's default (upright, no texture, all of the texture, square
 * corners, no border), except `color`: zero is transparent, so it is left out
 * only to draw a border alone. Fields added later keep the rule: zero leaves a
 * sprite as it was.
 */
typedef struct rb_sprite {
    /* Where it is upright, in the current space (rb_renderer_set_camera); fractions allowed. */
    rb_rect rect;
    /*
     * Radians about the rectangle's center, clockwise on screen for a
     * positive angle (ADR 0026). Any finite value; one that keeps growing
     * loses precision as a float: wrap it into a turn.
     */
    f32 rotation;
    /* Zero or stale: no texture, a plain quad of `color`. */
    rb_texture texture;
    /*
     * The region of the texture stretched over the rectangle, in the texture's
     * pixels, origin at its top left; fractions are allowed. A glyph out of a
     * font's atlas, a frame out of a sprite sheet. Outside the texture its edge
     * pixels repeat; a negative size mirrors. No size (width and height 0): the
     * whole texture.
     */
    rb_rect source;
    /* The quad's color, or the texture's tint (white leaves it as it is); linear (rb_color). */
    rb_color color;
    /*
     * The radius of the four corners, in the current space; they cut the texture
     * too. 0 or less: square. Half the shorter side or more: round ends, and a
     * disc when the sides are equal.
     *
     * With rounded corners or a border every edge fades over one pixel, also
     * where it falls between two; otherwise it ends at a whole pixel.
     */
    f32 corner_radius;
    /*
     * A border this wide, inward from the edge: the sprite never reaches beyond
     * `rect`. 0 or less: none. Half the shorter side or more: all border.
     */
    f32 border_width;
    /* Linear (rb_color). Drawn over `color`, which shows through a translucent one. */
    rb_color border_color;
} rb_sprite;

/*
 * Draws `sprite` into the current frame, on top of what was drawn before it,
 * blending by alpha like the other draws. Only inside the game's `render`.
 */
RB_API void rb_renderer_draw_sprite(rb_renderer *renderer, const rb_sprite *sprite);

/* ============================================================================
 * Circles (ADR 0029)
 *
 * Discs, rings, arcs and sectors, round and with smooth edges at any size:
 * the GPU computes how much of each pixel the shape covers.
 *
 *   // A disc.
 *   rb_renderer_draw_circle(renderer, &(rb_circle){.center = ball, .radius = 0.15f,
 *                                                  .color = yellow});
 *   // A ring 0.05 thick inside a radius of 2.
 *   rb_renderer_draw_circle(renderer, &(rb_circle){.center = c, .radius = 2.0f,
 *                                                  .thickness = 0.05f, .color = white});
 *   // A sixth of that ring, its middle pointing down (a quarter turn clockwise from +x).
 *   rb_renderer_draw_circle(renderer, &(rb_circle){.center = c, .radius = 2.0f,
 *                                                  .thickness = 0.1f,
 *                                                  .rotation = RB_PI / 2,
 *                                                  .sweep = RB_PI / 3, .color = blue});
 * ========================================================================== */

/*
 * One round shape. As in rb_sprite, the fields left out are zero, and zero is
 * each field's default (filled, the whole turn), except `color`: zero is
 * transparent, so it is always given. Fields added later keep the rule.
 */
typedef struct rb_circle {
    /* In the current space (rb_renderer_set_camera). */
    rb_vec2 center;
    /* The outer edge: the shape never reaches beyond it. Not above 0: nothing is drawn. */
    f32 radius;
    /*
     * 0: filled. Otherwise a ring this thick, inward from `radius`. 0 or less,
     * or `radius` or more: filled.
     */
    f32 thickness;
    /*
     * Where the arc's middle points, in radians from +x, clockwise on screen for
     * a positive angle (ADR 0026). Any finite value; no effect on a whole circle.
     */
    f32 rotation;
    /*
     * The arc's angle in radians, half on each side of `rotation`; the ends are
     * cut along the radius. 0, a whole turn or more: the whole circle. Its sign
     * does not matter. Filled with a sweep: a sector (a pie).
     */
    f32 sweep;
    /* Linear (rb_color); alpha blends like the other draws. */
    rb_color color;
} rb_circle;

/*
 * Draws `circle` into the current frame, on top of what was drawn before it,
 * its edges fading over one pixel. Only inside the game's `render`.
 */
RB_API void rb_renderer_draw_circle(rb_renderer *renderer, const rb_circle *circle);

/* Counted since startup. Only messages from the validation layers count, not driver notes. */
typedef struct rb_renderer_validation_stats {
    bool enabled;  /* requested and available */
    u32  errors;   /* API misuse: a bug in the engine or the game */
    u32  warnings; /* legal but suspicious use */
} rb_renderer_validation_stats;

RB_API rb_renderer_validation_stats rb_renderer_get_validation_stats(const rb_renderer *renderer);

/* What the renderer runs on now (ADR 0025): read again after a resize. Strings live until shutdown.
 */
typedef struct rb_renderer_info {
    const char *backend;      /* "vulkan"; or "null", whose next three say "none" */
    const char *gpu_name;     /* as the driver names it */
    const char *gpu_type;     /* "discrete", "integrated", "virtual", "CPU" or "other" */
    const char *present_mode; /* in use: "FIFO" (vsync), "MAILBOX", "IMMEDIATE"...; "none" */
    rb_vsync    vsync;        /* as last asked for; the present mode says what we got */
    u32         width;        /* swapchain images, in pixels; 0 without a swapchain (minimized) */
    u32         height;
    u32         image_count;
} rb_renderer_info;

RB_API rb_renderer_info rb_renderer_get_info(const rb_renderer *renderer);

/*
 * Asks for another vsync while running (ADR 0039): the swapchain is built
 * again when the next frame begins, so the present mode in
 * rb_renderer_get_info changes after it. Asking for the vsync already asked
 * for does nothing. Logged, with the present mode obtained.
 */
RB_API void rb_renderer_set_vsync(rb_renderer *renderer, rb_vsync vsync);

/* ============================================================================
 * Frame capture (ADR 0024)
 *
 * The pixels of a frame as the window shows them, back in CPU memory:
 *
 *   // in render
 *   rb_renderer_capture_frame(renderer);
 *   // after the frame (the next update, say)
 *   const rb_image *shot = rb_renderer_get_captured_image(renderer);
 *   if (shot != NULL) rb_image_write_png(shot, "shot.png", rb_app_get_allocator(app), NULL);
 * ========================================================================== */

/*
 * Books a capture of the frame being drawn (inside the game's render, or
 * between begin and end): when the frame ends, its image is copied, shown as
 * usual, and read back. Everything drawn in the frame is in it, before or after
 * the call. The frame's end then waits for the GPU: a stall of a few
 * milliseconds, fine now and then, not every frame.
 */
RB_API void rb_renderer_capture_frame(rb_renderer *renderer);

/*
 * The frame captured last: RGBA, sRGB, opaque, the window's size in pixels.
 * Owned by the renderer, valid until the next rb_renderer_capture_frame or the
 * shutdown. NULL when none was captured, or the last capture failed (logged:
 * no memory, a GPU whose window images cannot be copied, the null backend).
 */
RB_API const rb_image *rb_renderer_get_captured_image(const rb_renderer *renderer);

#endif /* RB_RENDERER_RENDERER_H */
