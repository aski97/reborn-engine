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
 *   const rb_font *font = rb_assets_load_font(
 *       assets, RB_STRING("images/font.png"),
 *       &(rb_asset_font_desc){.baseline = 8, .space_width = 3, .spacing = 1, .line_gap = 1});
 *
 * The first request reads the file, slowly: ask in the game's init. The ones
 * after it give back the same asset. Nothing to free: do not destroy what comes
 * from here, others may be using it.
 *
 * Paths start from the game's asset folder (RB_FILE_ROOT_ASSETS). They are
 * compared as written: ask for a file by the same path everywhere.
 *
 * What does not come from the game's assets, or lives less than the run, has its
 * own functions: rb_texture_create, rb_sound_load. So has the engine's font,
 * rb_font_create_builtin.
 */
#ifndef RB_ASSET_ASSETS_H
#define RB_ASSET_ASSETS_H

#include <reborn/audio/audio.h>
#include <reborn/core/defines.h>
#include <reborn/core/string.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>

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
 * The sound of a WAV or QOA file (rb_sound_load says which), loaded if it is not yet.
 *
 * @param path from the game's asset folder; copied, and the sound's name
 * @param desc NULL
 * @return a zero handle (logged) when the sound cannot be loaded: playing it is
 *     silent. Asking again tries again
 */
RB_API rb_sound rb_assets_load_sound(rb_assets *assets, rb_string path,
                                     const rb_asset_sound_desc *desc);

/**
 * What the image of a font does not say, in its pixels. Every field may be left
 * out: the characters are then ASCII, but the letters touch and a space has no
 * width, which only a few fonts want.
 */
typedef struct rb_asset_font_desc {
    /*
     * The characters drawn, in the order of their cells: RB_FONT_MAX_CHARACTERS at
     * most, each once. Copied. Empty: RB_FONT_ASCII.
     */
    rb_string characters;
    /* Rows of a cell above the line the letters sit on; those below are for g, p, y. 0: all. */
    u32 baseline;
    u32 space_width; /* how wide a space is, as if it had been drawn */
    u32 spacing;     /* after each character, the space too */
    u32 line_gap;    /* between the cells of a line and those of the next */
} rb_asset_font_desc;

/**
 * The font drawn in a PNG file (rb_image_load says which), loaded if it is not
 * yet.
 *
 * The image is a grid of 16 columns of equal cells, of any size, and as many rows
 * as it takes: the characters of `desc->characters` in order, then the one shown
 * for those that are missing, then nothing. ASCII alone takes 6 rows.
 *
 *       ! " # $ % & ' ( ) * + , - . /
 *     0 1 2 3 4 5 6 7 8 9 : ; < = > ?
 *     @ A B C ...
 *
 * Only how opaque a pixel is counts: the color is the text's. A character is as
 * wide as what is drawn of it, wherever it is in its cell from side to side; from
 * top to bottom it stays where it is. Digits that must not move as a number
 * changes are drawn all of one width. A cell left empty shows the missing one.
 *
 * It is read RB_TEXTURE_FILTER_NEAREST: sharp at a whole multiple of the cell's
 * height, which is the font's own size.
 *
 * @param path from the game's asset folder; copied
 * @param desc NULL: every default. With another one the same image is another
 *     font, loaded on its own
 * @return until the end of the run, not to be destroyed; NULL (logged) when the
 *     image cannot be loaded or is not such a grid; when something is drawn in the
 *     space's cell or after the missing one's, or nothing in the missing one's;
 *     when the characters are too many, not UTF-8, or one is there twice; when the
 *     baseline is more than a cell's rows, or the font cannot be made. Asking again
 *     tries again
 */
RB_API const rb_font *rb_assets_load_font(rb_assets *assets, rb_string path,
                                          const rb_asset_font_desc *desc);

/* ============================================================================
 * What is loaded
 * ========================================================================== */

typedef enum rb_asset_kind {
    RB_ASSET_TEXTURE,
    RB_ASSET_SOUND,
    RB_ASSET_FONT,
    RB_ASSET_COUNT,
} rb_asset_kind;

/** The kind's name: "texture", "sound", "font"; "unknown" out of range. */
RB_API rb_string rb_asset_kind_name(rb_asset_kind kind);

/** An asset loaded, from rb_assets_get_infos. */
typedef struct rb_asset_info {
    rb_string         path; /* until the end of the run */
    rb_asset_kind     kind;
    rb_texture        texture; /* zero for what is not one; a font's is rb_font_get_atlas's */
    rb_texture_filter filter;  /* of a texture */
    rb_sound          sound;   /* zero for what is not one */
    const rb_font    *font;    /* NULL for what is not one */
    /*
     * Its pixels (a font's: its atlas's), its samples, or its QOA file; what the
     * driver adds is not counted.
     */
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
