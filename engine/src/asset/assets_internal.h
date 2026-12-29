/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The asset manager's engine-side entry points: the app starts it and stops it. */
#ifndef RB_ASSET_ASSETS_INTERNAL_H
#define RB_ASSET_ASSETS_INTERNAL_H

#include <reborn/asset/assets.h>
#include <reborn/core/memory.h>

/*
 * The renderer and the audio must outlive it. The allocator serves every load,
 * during the run: not an arena that others rewind. NULL (logged) when out of
 * memory.
 */
rb_assets *rb_assets_startup(rb_allocator allocator, rb_renderer *renderer, rb_audio *audio);

/*
 * Destroys the fonts and forgets the rest, which the renderer and the audio free
 * when they stop, right after: each texture destroyed here waits for the GPU once
 * more. NULL does nothing.
 */
void rb_assets_shutdown(rb_assets *assets);

#endif /* RB_ASSET_ASSETS_INTERNAL_H */
