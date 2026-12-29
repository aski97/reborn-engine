/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Renderer: draws rectangles, textures and round shapes into a window, through
 * Vulkan 1.3. A game runs under the application layer (reborn/app/app.h), which
 * starts the renderer on the main window, stops it, and begins and ends every
 * frame; the game reaches it through rb_app_get_renderer, configures it in
 * rb_app_config.renderer, and draws in its `render`:
 *
 *   rb_renderer_set_camera(renderer, &camera);   // in world units from here on
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {3, 2, 1, 1}, .color = red});
 *   rb_renderer_set_camera(renderer, NULL);      // back to pixels, for the HUD
 *   rb_renderer_draw_quad(renderer, 16, 16, 200, 24, white);
 *
 * Each frame starts filled with the clear color, its draws in window pixels
 * until a camera is set, over the whole window until a clip is. Every draw goes
 * on top of the ones before it, blending by alpha.
 *
 * A GPU error while drawing (device lost, out of memory) is logged once; from
 * then on `render` is not called and the rest of the game goes on. Pointer
 * parameters must not be NULL unless documented (RB_ASSERT in debug builds).
 * No Vulkan type may appear here: this file reaches game code.
 */
#ifndef RB_RENDERER_RENDERER_H
#define RB_RENDERER_RENDERER_H

#include <reborn/renderer/camera2d.h>
#include <reborn/core/color.h>
#include <reborn/core/defines.h>
#include <reborn/core/memory.h>
#include <reborn/image/image.h>
#include <reborn/platform/platform.h>

/** The renderer's state: the GPU, the window's images, the textures. */
typedef struct rb_renderer rb_renderer;

/**
 * Whether a frame waits for the monitor's refresh before it is shown. It is
 * what is asked for: rb_renderer_info.present_mode is what the GPU does.
 */
typedef enum rb_vsync {
    /*
     * Wait: no tearing, and a frame rate held to the refresh rate. The default.
     * Some drivers do not wait (Mesa's software one): only a frame cap holds it then.
     */
    RB_VSYNC_ON,
    /*
     * Show each frame as soon as it is ready, to measure what it costs: without
     * tearing where the window offers it, still waiting where it offers nothing
     * else.
     */
    RB_VSYNC_OFF,
    RB_VSYNC_COUNT
} rb_vsync;

/** The name, for logs: "on" or "off"; "unknown" out of range. */
RB_API rb_string rb_vsync_name(rb_vsync vsync);

/** How the renderer starts. Every field defaults to zero: the GPU, unchecked, vsync on. */
typedef struct rb_renderer_config {
    /*
     * Who draws. None or "vulkan": the GPU. "null": nobody, for tests and tools
     * on machines without Vulkan: frames, textures and the waits of vsync (60 a
     * second) go on as usual, the window stays empty, captures fail. Only when
     * asked for: a missing Vulkan fails the startup.
     */
    rb_string backend;
    /*
     * Vulkan validation layers: they check every call, and look for missing
     * barriers between what the GPU writes and what it reads. Problems are
     * logged and counted (rb_renderer_get_validation_stats). Slow: for
     * development.
     * Needs the layers installed (Vulkan SDK, `vulkan-validationlayers`);
     * without them a warning is logged and the renderer runs unchecked.
     */
    bool validation;
    /* At startup; rb_renderer_set_vsync changes it while running. */
    rb_vsync vsync;
} rb_renderer_config;

/**
 * What every frame starts from, before anything is drawn: dark gray until set.
 * Used from the next frame begun: set inside `render`, it shows one frame
 * later.
 */
RB_API void rb_renderer_set_clear_color(rb_renderer *renderer, rb_color color);

/**
 * The space of the draws that follow. Only inside `render`; each frame begins
 * in window pixels.
 *
 * @param camera copied: later changes need another call. The draws are in world
 *     units and show only inside its field; the rest of the window (the bars)
 *     keeps what is there. NULL: pixels of the window's client area, origin at
 *     the top left, y pointing down, like rb_mouse_position
 */
RB_API void rb_renderer_set_camera(rb_renderer *renderer, const rb_camera2d *camera);

/**
 * Cuts the draws that follow to a rectangle: only what falls inside shows, half a
 * letter too. For what is larger than the room it has, as the rows of a list that
 * scrolls. Only inside `render`; each frame begins without.
 *
 *   rb_renderer_set_clip(renderer, &panel);
 *   ...                                       // the rows, as if there were room for all
 *   rb_renderer_set_clip(renderer, NULL);
 *
 * One at a time: another takes its place. A camera set later moves the draws, not
 * the clip, and they show where the clip and the camera's field meet.
 *
 * @param rect in the current space (rb_renderer_set_camera), copied; its edges
 *     round to whole pixels. Without an area nothing shows. NULL: no clip
 */
RB_API void rb_renderer_set_clip(rb_renderer *renderer, const rb_rect *rect);

/**
 * Draws a filled rectangle: rb_renderer_draw_sprite with nothing but a place
 * and a color. Only inside `render`.
 *
 * @param x the left edge, as `y` the top one, in the current space
 *     (rb_renderer_set_camera): window pixels by default. Fractions are
 *     allowed; the edges end at the nearest whole pixel
 * @param color its alpha blends with what is underneath: 1 covers, 0 leaves it
 *     untouched
 */
RB_API void rb_renderer_draw_quad(rb_renderer *renderer, f32 x, f32 y, f32 width, f32 height,
                                  rb_color color);

/* ============================================================================
 * Textures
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

/* Textures alive at once: rb_texture_create fails past it. */
#define RB_RENDERER_MAX_TEXTURES 256

/**
 * An image in GPU memory, by a handle that stops being valid when the texture
 * is destroyed and is never given to another. A zero-initialized one is never
 * valid.
 */
typedef struct rb_texture {
    u32 id;
} rb_texture;

/** How a texture is read where its pixels do not land one to one on the screen's. */
typedef enum rb_texture_filter {
    /* The nearest pixel: sharp squares when enlarged. Pixel art, bitmap text. The default. */
    RB_TEXTURE_FILTER_NEAREST,
    /*
     * The four nearest, blended: smooth when scaled, blurred when enlarged a lot.
     * Transparent pixels count for nothing, whatever color they hold.
     * A region (rb_sprite.source) blends only its own pixels: the images of a sheet
     * need no margin between them.
     */
    RB_TEXTURE_FILTER_LINEAR,
} rb_texture_filter;

/** An image for rb_texture_create. */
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

/**
 * Uploads an image to the GPU and waits for the copy: for loading, not for
 * every frame. At any time, inside `render` too.
 *
 * @return a zero handle on failure (logged): a side of 0 or beyond the GPU's
 *     limit, RB_RENDERER_MAX_TEXTURES alive already, out of memory
 */
RB_API rb_texture rb_texture_create(rb_renderer *renderer, const rb_texture_desc *desc);

/**
 * Frees a texture, after waiting for the GPU to finish every frame: for
 * unloading, not for every frame. Not inside `render` (RB_ASSERT), whose frame
 * may already use it. Stale or zero handles are ignored. Those never destroyed
 * go with the renderer.
 */
RB_API void rb_texture_destroy(rb_renderer *renderer, rb_texture texture);

/** Whether the handle names a texture still alive. */
RB_API bool rb_texture_is_valid(const rb_renderer *renderer, rb_texture texture);

/** The size of a texture in pixels, whole numbers; zero for a stale or zero handle. */
RB_API rb_vec2 rb_texture_get_size(const rb_renderer *renderer, rb_texture texture);

/* ============================================================================
 * Sprites
 *
 * Everything a drawn rectangle can have in one struct: a rotation, a texture
 * and its region, a color, rounded corners, a border, a painted frame.
 *
 *   // A bar 0.4 x 0.1 with its center at (x, y), turned an eighth of a turn, clockwise.
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {x, y, 0.4f, 0.1f},
 *                                                  .centered = true,
 *                                                  .rotation = RB_PI / 4,
 *                                                  .color = red});
 *   // A character drawn facing right, on a sheet (reborn/renderer/sprite_sheet.h).
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {x, y, 32, 32},
 *                                                  .texture = sheet,
 *                                                  .source = {96, 0, 16, 16},
 *                                                  .flip_x = facing_left,
 *                                                  .color = white});
 *   // A button with round ends and a rim 2 pixels wide.
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {x, y, 120, 24},
 *                                                  .color = dark,
 *                                                  .corner_radius = 12,
 *                                                  .border_width = 2,
 *                                                  .border_color = blue});
 *   // A panel of any size from a painted one of 24x24, its frame 6 pixels wide.
 *   rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = panel,
 *                                                  .texture = sheet,
 *                                                  .source = {0, 0, 24, 24},
 *                                                  .slice = {6, 6, 6, 6},
 *                                                  .slice_scale = layout.unit,
 *                                                  .color = white});
 * ========================================================================== */

/**
 * Where an image is cut in nine, so that it fits a rectangle of any size without
 * its frame changing (a nine-slice): the four corners keep their shape, the sides
 * between them stretch only along the edge they are on, the middle both ways.
 *
 *     left        right
 *      +--+--------+--+
 *      |  |  <-->  |  | top
 *      +--+--------+--+
 *      |^ |   ^    |^ |
 *      |  |  <-->  |  |
 *      |v |   v    |v |
 *      +--+--------+--+
 *      |  |  <-->  |  | bottom
 *      +--+--------+--+
 *
 * How far each cut is from its side of the region, in the texture's pixels; 0 or
 * less: no cut there. Cuts that would cross meet instead.
 */
typedef struct rb_sprite_slice {
    f32 left;
    f32 top;
    f32 right;
    f32 bottom;
} rb_sprite_slice;

/**
 * A rectangle to draw. The fields left out of its initializer are zero, the
 * default of each (upright, no texture, all of the texture, in one piece, square
 * corners, no border), except `color`: zero is transparent, so it is left out only
 * to draw a border alone.
 */
typedef struct rb_sprite {
    /*
     * Where it is upright, in the current space (rb_renderer_set_camera); fractions
     * allowed. A negative size goes the other way from x or y, the texture mirrored.
     */
    rb_rect rect;
    /* `rect.x` and `rect.y` are its center, as a circle's, instead of its top-left corner. */
    bool centered;
    /*
     * Radians about the rectangle's center, clockwise on screen for a positive
     * angle. Any finite value; one that keeps growing loses precision as a float:
     * wrap it into a turn.
     */
    f32 rotation;
    /* Zero or stale: no texture, a plain quad of `color`. */
    rb_texture texture;
    /*
     * The region of the texture stretched over the rectangle (a glyph of a font's
     * atlas, a frame of a sprite sheet), in the texture's pixels, origin at its top
     * left; fractions allowed. Outside the texture its edge pixels repeat; a
     * negative size mirrors. No size (width and height 0): the whole texture.
     */
    rb_rect source;
    /*
     * The texture mirrored in its place: left and right swapped, top and bottom
     * swapped. Mirrored first, then turned: `rotation` goes the same way.
     */
    bool flip_x;
    bool flip_y;
    /*
     * The image cut in nine; no cuts: stretched whole. Up to nine shapes in the
     * frame's counts, in one batch. The image has its own corners and border:
     * `corner_radius` and `border_width` then do nothing.
     */
    rb_sprite_slice slice;
    /*
     * How large a pixel of the image is in the corners and across the sides, in the
     * current space: in an interface, its unit (rb_ui_layout.unit). 0 or less: 1. In
     * a rectangle smaller than its corners they all shrink alike, as much as it takes.
     */
    f32 slice_scale;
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

/** Draws a sprite on top of what was drawn before it. Only inside `render`. */
RB_API void rb_renderer_draw_sprite(rb_renderer *renderer, const rb_sprite *sprite);

/* ============================================================================
 * Circles
 *
 * Discs, rings, arcs and sectors, round and with smooth edges at any size.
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

/**
 * A round shape to draw. The fields left out of its initializer are zero, the
 * default of each (filled, the whole turn), except `color`: zero is
 * transparent, so it is always given.
 */
typedef struct rb_circle {
    /* In the current space (rb_renderer_set_camera). */
    rb_vec2 center;
    /* The outer edge: the shape never reaches beyond it. 0 or less: nothing is drawn. */
    f32 radius;
    /* A ring this thick, inward from `radius`. 0 or less, or `radius` or more: filled. */
    f32 thickness;
    /*
     * Where the arc's middle points, in radians from +x, clockwise on screen for
     * a positive angle. Any finite value; no effect on a whole circle.
     */
    f32 rotation;
    /*
     * The arc's angle in radians, half on each side of `rotation`; the ends are
     * cut along the radius. 0, a whole turn or more: the whole circle. Its sign
     * does not matter. Filled with a sweep: a sector (a pie).
     */
    f32 sweep;
    /* Linear (rb_color). */
    rb_color color;
} rb_circle;

/**
 * Draws a circle on top of what was drawn before it, its edges fading over one
 * pixel. Only inside `render`.
 */
RB_API void rb_renderer_draw_circle(rb_renderer *renderer, const rb_circle *circle);

/**
 * How many problems the validation layers reported since startup. The notes of
 * the driver and the loader do not count: they are only logged.
 */
typedef struct rb_renderer_validation_stats {
    bool enabled;  /* requested and available */
    u32  errors;   /* API misuse: a bug in the engine or the game */
    u32  warnings; /* legal but suspicious use */
} rb_renderer_validation_stats;

/** The counts as they are now; all zero when validation is off. */
RB_API rb_renderer_validation_stats rb_renderer_get_validation_stats(const rb_renderer *renderer);

/** What the renderer runs on, and the GPU memory it takes. Strings live until the shutdown. */
typedef struct rb_renderer_info {
    rb_string backend;      /* "vulkan"; or "null", whose next three say "none" */
    rb_string gpu_name;     /* as the driver names it */
    rb_string gpu_type;     /* "discrete", "integrated", "virtual", "CPU" or "other" */
    rb_string present_mode; /* "FIFO" (waits), "MAILBOX", "IMMEDIATE" or "other"; "none" */
    rb_vsync  vsync;        /* as last asked for, at once */
    /*
     * The size of the frames, in pixels: kept while the window is minimized, a side
     * of 0 while it has no pixels (then there are no images, the mode is "none").
     */
    u32 width;
    u32 height;
    u32 image_count; /* the window's images, drawn in turn; 0 with none, or on "null" */
    /*
     * The memory the GPU works with, as the renderer asked for it: padding included,
     * without the window's images, which are the driver's. On "null" only the
     * textures are counted: the rest is 0.
     */
    u32 texture_count; /* alive, the fonts' too; RB_RENDERER_MAX_TEXTURES at most */
    u64 texture_bytes; /* with the renderer's own white pixel, which is not counted */
    u32 buffer_count;  /* for the frames' shapes: as the heaviest frame needed, never fewer */
    u64 buffer_bytes;
} rb_renderer_info;

/**
 * What the renderer runs on, as of the last frame begun: a resize or another
 * vsync shows here after the next one begins. Textures and buffers as they are now.
 */
RB_API rb_renderer_info rb_renderer_get_info(const rb_renderer *renderer);

/**
 * Asks for another vsync while running, from the next frame begun:
 * rb_renderer_info.present_mode then tells what was obtained. The one already
 * asked for changes nothing.
 */
RB_API void rb_renderer_set_vsync(rb_renderer *renderer, rb_vsync vsync);

/* ============================================================================
 * Frame capture
 *
 * The pixels of a frame as the window shows them, back in CPU memory:
 *
 *   // in render
 *   rb_renderer_capture_frame(renderer);
 *   // after the frame (the next update, say)
 *   const rb_image *shot = rb_renderer_get_captured_image(renderer);
 *   if (shot != NULL) {
 *       rb_image_write_png(shot, RB_STRING("shot.png"), rb_app_get_allocator(app), NULL);
 *   }
 * ========================================================================== */

/**
 * Asks for the pixels of the frame being drawn, with everything drawn in it,
 * before or after the call: rb_renderer_get_captured_image gives them once it
 * has ended. Only inside `render`.
 *
 * The end of the frame then waits for the GPU and copies the pixels: about 10
 * ms for a full HD window, fine now and then, not every frame.
 */
RB_API void rb_renderer_capture_frame(rb_renderer *renderer);

/**
 * The frame captured last, as the window showed it.
 *
 * @return RGBA, sRGB, opaque, the window's size in pixels; the renderer's,
 *     valid until the next rb_renderer_capture_frame or the shutdown. NULL when
 *     none was captured, until the frame asked for has ended, and when its
 *     capture failed (logged): out of memory, a GPU whose window images cannot
 *     be copied, the "null" backend
 */
RB_API const rb_image *rb_renderer_get_captured_image(const rb_renderer *renderer);

#endif /* RB_RENDERER_RENDERER_H */
