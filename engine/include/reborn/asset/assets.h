/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The game's assets: each file loaded once, whoever asks for it, and kept until
 * the end of the run.
 *
 *   rb_assets *assets = rb_app_get_assets(app);
 *   rb_texture sheet = rb_assets_load_texture(assets, RB_STRING("images/town.png"), NULL);
 *   rb_sound   click = rb_assets_load_sound(assets, RB_STRING("sounds/click.wav"), NULL);
 *
 * The first request reads the file, slowly: ask in the game's init. The ones
 * after it give the same handle. Nothing to give back: do not destroy what comes
 * from here, others may be using it.
 *
 * Paths start from the game's asset folder (RB_FILE_ROOT_ASSETS). They are
 * compared as written: ask for a file by the same path everywhere.
 *
 * What does not come from the game's assets, or lives less than the run, has its
 * own functions: rb_texture_create, rb_sound_load.
 */
#ifndef RB_ASSET_ASSETS_H
#define RB_ASSET_ASSETS_H

#include <reborn/audio/audio.h>
#include <reborn/core/defines.h>
#include <reborn/core/string.h>
#include <reborn/renderer/renderer.h>

/** The assets loaded so far, from rb_app_get_assets. */
typedef struct rb_assets rb_assets;

/* Assets loaded at once: as many as the textures and the sounds there can be. */
#define RB_ASSETS_MAX_COUNT (RB_RENDERER_MAX_TEXTURES + RB_AUDIO_MAX_SOUNDS)

/* ============================================================================
 * Loading
 * ========================================================================== */

/** How to load a texture. Every field defaults to zero. */
typedef struct rb_asset_texture_desc {
    /* The same image with another filter is another texture, loaded on its own. */
    rb_texture_filter filter;
} rb_asset_texture_desc;

/**
 * The texture of a PNG file (rb_image_load says which), loaded if it is not yet.
 *
 * @param path from the game's asset folder; copied
 * @param desc NULL: every default
 * @return a zero handle (logged) when the image cannot be loaded or the texture
 *     cannot be made: a sprite with it is a plain rectangle. Asking again tries
 *     again
 */
RB_API rb_texture rb_assets_load_texture(rb_assets *assets, rb_string path,
                                         const rb_asset_texture_desc *desc);

/** How to load a sound: nothing to choose yet, so there is none to make. */
typedef struct rb_asset_sound_desc rb_asset_sound_desc;

/**
 * The sound of a WAV file (rb_sound_load says which), loaded if it is not yet.
 *
 * @param path from the game's asset folder; copied, and the sound's name
 * @param desc NULL
 * @return a zero handle (logged) when the sound cannot be loaded: playing it is
 *     silent. Asking again tries again
 */
RB_API rb_sound rb_assets_load_sound(rb_assets *assets, rb_string path,
                                     const rb_asset_sound_desc *desc);

/* ============================================================================
 * What is loaded
 * ========================================================================== */

typedef enum rb_asset_kind {
    RB_ASSET_KIND_TEXTURE,
    RB_ASSET_KIND_SOUND,
    RB_ASSET_KIND_COUNT,
} rb_asset_kind;

/** The kind's name: "texture", "sound"; "unknown" out of range. */
RB_API rb_string rb_asset_kind_name(rb_asset_kind kind);

/** An asset loaded, from rb_assets_get_infos. */
typedef struct rb_asset_info {
    rb_string         path; /* until the end of the run */
    rb_asset_kind     kind;
    rb_texture        texture; /* zero for a sound */
    rb_texture_filter filter;  /* of a texture */
    rb_sound          sound;   /* zero for a texture */
    /* Its pixels or its samples; what the GPU's driver adds to them is not counted. */
    u64 bytes;
    u32 requests; /* times it was asked for, the first included */
} rb_asset_info;

/**
 * Lists the assets loaded, in the order they were first asked for. For displays.
 *
 * @param out NULL only when `capacity` is 0
 * @param capacity RB_ASSETS_MAX_COUNT is enough for all
 * @return how many were written to `out`
 */
RB_API u32 rb_assets_get_infos(const rb_assets *assets, rb_asset_info *out, u32 capacity);

#endif /* RB_ASSET_ASSETS_H */
