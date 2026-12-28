/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Tile maps: grids of cells, each showing a tile of a tileset (an image of a
 * sheet), in layers, with objects placed among them. Made with Tiled and read
 * from its JSON (.tmj).
 *
 *   rb_tilemap *map = rb_tilemap_load(rb_app_get_assets(app), rb_app_get_renderer(app),
 *                                     RB_STRING("maps/garden.tmj"), NULL);
 *   if (map == NULL) { ... }                      // the log says why
 *   u32 ground = rb_tilemap_find_layer(map, RB_STRING("ground"));
 *   ...
 *   rb_renderer_set_camera(renderer, &camera);    // in render
 *   rb_tilemap_draw_layer(map, renderer, ground, &(rb_tilemap_draw_desc){
 *                         .area = rb_camera2d_shown_rect(&camera, window)});
 *   ...
 *   rb_tilemap_destroy(map);
 *
 * The world's units are the map's pixels: cell (x, y) starts at x times the
 * cell's width, y times its height; y points down. The game draws the layers in
 * the order it wants, its characters between them. What a tile or an object
 * means (solid, for sale) is the game's: by their names.
 *
 * A module: a game asks for it in CMake (Reborn::Tilemap). Main thread only.
 */
#ifndef RB_TILEMAP_TILEMAP_H
#define RB_TILEMAP_TILEMAP_H

#include <reborn/asset/assets.h>
#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/core/string.h>
#include <reborn/renderer/renderer.h>

/** A map loaded from a file: the game's, until rb_tilemap_destroy. */
typedef struct rb_tilemap rb_tilemap;

/* No layer: what rb_tilemap_find_layer gives when there is none. */
#define RB_TILEMAP_NONE UINT32_MAX

/* ============================================================================
 * Loading
 * ========================================================================== */

/** How to load a map: nothing to choose yet, so there is none to make. */
typedef struct rb_tilemap_desc rb_tilemap_desc;

/**
 * Loads a map, and the images of its tilesets from the asset manager: shared
 * with whoever else asks for them, kept when the map goes.
 *
 * Read: orthogonal maps of a fixed size; layers of tiles and of objects;
 * objects that are rectangles or points; tilesets inside the map, one image
 * each, with margin, spacing, offset and animated tiles; cells written as
 * arrays, flipped or not. Anything else the file holds that changes the game
 * refuses the map, with the reason; what only the editor uses is skipped, its
 * background color too.
 *
 * @param renderer the one `assets` loads its textures on: it knows how large the
 *     images are
 * @param path from the game's asset folder. The map names its images from its
 *     own folder; none may lie outside the assets
 * @param desc NULL
 * @return NULL (logged, with the reason) when the file cannot be read, is not a
 *     map, holds what is not read, or an image cannot be loaded or is too small for
 *     its tiles
 */
RB_API rb_tilemap *rb_tilemap_load(rb_assets *assets, rb_renderer *renderer, rb_string path,
                                   const rb_tilemap_desc *desc);

/** Frees the map; its textures stay with the asset manager. NULL does nothing. */
RB_API void rb_tilemap_destroy(rb_tilemap *map);

/* ============================================================================
 * Reading
 * ========================================================================== */

/** What a map holds, read back. */
typedef struct rb_tilemap_info {
    u32     width; /* in cells */
    u32     height;
    rb_vec2 cell_size; /* in world units, the map's pixels */
    u32     layer_count;
    u32     object_count;
} rb_tilemap_info;

/** The map's size and how much it holds. */
RB_API rb_tilemap_info rb_tilemap_get_info(const rb_tilemap *map);

typedef enum rb_tilemap_layer_kind {
    RB_TILEMAP_LAYER_TILES,
    RB_TILEMAP_LAYER_OBJECTS,
} rb_tilemap_layer_kind;

/** A layer, read back. */
typedef struct rb_tilemap_layer_info {
    rb_string             name; /* as long as the map */
    rb_tilemap_layer_kind kind;
    bool                  visible; /* in Tiled: a hidden layer draws nothing */
    f32                   opacity; /* 0 to 1 */
} rb_tilemap_layer_info;

/**
 * The layer named `name`: an index from 0, in Tiled's order, the lowest first.
 *
 * @return the first of that name; RB_TILEMAP_NONE when there is none
 */
RB_API u32 rb_tilemap_find_layer(const rb_tilemap *map, rb_string name);

/**
 * A layer's name, kind and look.
 *
 * @param layer any index: RB_TILEMAP_NONE gives all zero, the name empty
 */
RB_API rb_tilemap_layer_info rb_tilemap_get_layer_info(const rb_tilemap *map, u32 layer);

/** What a cell shows. All zero: nothing. */
typedef struct rb_tilemap_cell {
    /*
     * The tile, numbered across the map's tilesets one after the other from 1,
     * as Tiled does (its "gid"); 0: none.
     */
    u32 tile;
    /*
     * As Tiled flips it: the diagonal first (the tile's corners top-right and
     * bottom-left swapped), then left with right, then top with bottom.
     */
    bool flip_x;
    bool flip_y;
    bool flip_diagonal;
} rb_tilemap_cell;

/**
 * The cell at column `x`, row `y`, from the top-left one.
 *
 * @param layer any index: RB_TILEMAP_NONE gives an empty cell
 * @return empty outside the map, and on a layer that is not of tiles
 */
RB_API rb_tilemap_cell rb_tilemap_get_cell(const rb_tilemap *map, u32 layer, i32 x, i32 y);

typedef enum rb_tilemap_object_shape {
    RB_TILEMAP_OBJECT_SHAPE_RECT,
    RB_TILEMAP_OBJECT_SHAPE_POINT,
} rb_tilemap_object_shape;

/** An object placed on the map, read back. */
typedef struct rb_tilemap_object {
    u32       id;   /* Tiled's, unique in the map */
    rb_string name; /* as long as the map; may be empty, or shared by several */
    /*
     * Tiled's "class" (written "type" in every file but 1.9's): a kind of the
     * game's; may be empty.
     */
    rb_string               class_name;
    rb_tilemap_object_shape shape;
    /*
     * In world units, from its top-left corner as Tiled places it. A point has
     * no size.
     */
    rb_rect rect;
    /* Radians about the rectangle's top-left corner, clockwise on screen as a sprite's. */
    f32  rotation;
    bool visible;
    u32  layer; /* the layer of objects it is in */
} rb_tilemap_object;

/**
 * An object by its index, below rb_tilemap_info.object_count: every layer's,
 * in the order of the layers, then of Tiled's list.
 *
 * @return as long as the map; NULL past the last
 */
RB_API const rb_tilemap_object *rb_tilemap_get_object(const rb_tilemap *map, u32 index);

/* ============================================================================
 * Drawing
 * ========================================================================== */

/** What rb_tilemap_draw_layer covers. Every field defaults to zero. */
typedef struct rb_tilemap_draw_desc {
    /*
     * The world to cover, in the current space: rb_camera2d_shown_rect. Only the
     * cells whose tile reaches into it are drawn. No size: the whole layer.
     */
    rb_rect area;
    /*
     * Seconds, for the animated tiles: all in step, each back to its first frame
     * after its last, as Tiled plays them. The game keeps it: with a time that
     * stands still they do too. 0: their first frame.
     */
    f32 time;
} rb_tilemap_draw_desc;

/**
 * Draws the cells of a layer that reach into the area, as sprites on top of
 * what was drawn before, row by row from the top. A tile larger than its cell
 * stands on the cell's bottom-left corner and rises from it, as in Tiled. Only
 * inside `render`.
 *
 * @param layer any index: one not of tiles, hidden in Tiled, or RB_TILEMAP_NONE
 *     draws nothing
 * @param desc NULL: the whole layer
 * @return the cells drawn, the empty ones not counted: for displays
 */
RB_API u32 rb_tilemap_draw_layer(const rb_tilemap *map, rb_renderer *renderer, u32 layer,
                                 const rb_tilemap_draw_desc *desc);

#endif /* RB_TILEMAP_TILEMAP_H */
