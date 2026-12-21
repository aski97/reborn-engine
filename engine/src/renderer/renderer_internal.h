/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Renderer functions for the application layer, not for games: the app checks
 * the config, starts and stops the renderer and drives the frame, the game only
 * renders inside it.
 *
 *   if (rb_renderer_begin_frame(renderer)) {
 *       ... the game's render ...
 *       rb_renderer_end_frame(renderer);
 *   }
 */
#ifndef RB_RENDERER_RENDERER_INTERNAL_H
#define RB_RENDERER_RENDERER_INTERNAL_H

#include <reborn/renderer/renderer.h>

struct rb_renderer_backend;

/* False (logged) for an unknown backend or a vsync out of range. */
bool rb_renderer_config_validate(const rb_renderer_config *config);

/*
 * Starts the renderer on a window. `allocator` is kept until the shutdown: the
 * state behind it (an arena) must outlive the renderer, as `platform` and
 * `window` must. NULL on failure (logged), with nothing left allocated or open:
 * an unknown backend, no Vulkan 1.3, no GPU that can present to the window, a
 * stale window, out of memory.
 */
rb_renderer *rb_renderer_startup(rb_allocator allocator, const rb_renderer_config *config,
                                 const rb_platform *platform, rb_window window);

/* rb_renderer_startup on a given backend, whatever the config names: for tests with their own. */
rb_renderer *rb_renderer_startup_on(const struct rb_renderer_backend *backend,
                                    rb_allocator allocator, const rb_renderer_config *config,
                                    const rb_platform *platform, rb_window window);

/*
 * Frees the renderer with all it holds, the textures still alive and the last
 * capture included, and logs the validation totals.
 */
void rb_renderer_shutdown(rb_renderer *renderer);

/*
 * Starts a frame, cleared to the clear color. It waits for the GPU to be done
 * with an earlier frame and, with vsync, for the monitor: this is what paces
 * the loop.
 *
 * False when there is nothing to draw into: the window is minimized or has no
 * pixels, its images are out of date (the next call makes new ones) or could
 * not be made (logged once), or the renderer stopped after an unrecoverable
 * error (logged once).
 */
bool rb_renderer_begin_frame(rb_renderer *renderer);

/*
 * Whether the frame begun takes draws: it does from its begin. For an app that
 * begins it ahead of the updates, so that a draw in one of them stops on an
 * assert instead of showing only with that order. While it does not, textures
 * may be destroyed. Only inside a frame.
 */
void rb_renderer_set_draws_allowed(rb_renderer *renderer, bool allowed);

/*
 * Ends the frame begun by a successful rb_renderer_begin_frame (required, and
 * only then) and shows it.
 */
void rb_renderer_end_frame(rb_renderer *renderer);

typedef struct rb_renderer_frame_counts {
    u32 draws;   /* shapes: a glyph of a text is one */
    u32 batches; /* the draw calls they took */
} rb_renderer_frame_counts;

/* Of the last frame begun: complete once it has ended. */
rb_renderer_frame_counts rb_renderer_get_frame_counts(const rb_renderer *renderer);

#endif /* RB_RENDERER_RENDERER_INTERNAL_H */
