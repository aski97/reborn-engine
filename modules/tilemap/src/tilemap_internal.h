/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The map as the module keeps it, the reader that fills it and what the drawing
 * works out: for the module's files and its tests.
 */
#ifndef RB_TILEMAP_TILEMAP_INTERNAL_H
#define RB_TILEMAP_TILEMAP_INTERNAL_H

#include <reborn/core/json.h>
#include <reborn/core/memory.h>
#include <reborn/tilemap/tilemap.h>

/*
 * Tiled keeps a cell's flips in the top bits of its number; the tile is the rest.
 * The bit between them (0x10000000) turns the tiles of hexagonal maps: ignored, as
 * a map changed from hexagonal to orthogonal may keep it.
 */
#define RB_TILEMAP_FLIP_X        0x80000000u
#define RB_TILEMAP_FLIP_Y        0x40000000u
#define RB_TILEMAP_FLIP_DIAGONAL 0x20000000u
#define RB_TILEMAP_TILE_MASK     0x0FFFFFFFu

/*
 * A map's side, in cells, past which the reader refuses it: the cells' count
 * stays far from u32's, and a cell's coordinates within i32.
 */
#define RB_TILEMAP_SIDE_MAX 16384u

/* Long enough for the reason and the layer, tileset or object it is about. */
#define RB_TILEMAP_ERROR_MAX 192u

/* What an animated tile shows, for a while. */
typedef struct rb_tilemap_frame {
    u32 tile; /* from 0, the tileset's first */
    u64 end;  /* milliseconds from the animation's start, when the next takes over */
} rb_tilemap_frame;

typedef struct rb_tilemap_animation {
    u32                     tile;        /* the one drawn as its frames, from 0 */
    u32                     frame_count; /* above 0 */
    const rb_tilemap_frame *frames;      /* the last one's end is the whole's length, above 0 */
} rb_tilemap_animation;

typedef struct rb_tilemap_tileset {
    u32                   first_tile; /* the tile number of its first image */
    u32                   tile_count;
    u32                   columns;
    rb_vec2               tile_size; /* in the image's pixels, the world's too */
    f32                   margin;    /* around the images, in pixels */
    f32                   spacing;   /* between two of them */
    rb_vec2               offset;    /* where its tiles are drawn, from Tiled's place */
    rb_string             image;     /* from the assets' folder */
    rb_texture            texture;   /* zero until rb_tilemap_load asks the assets */
    u32                   animation_count;
    rb_tilemap_animation *animations; /* by their tile, from the lowest */
} rb_tilemap_tileset;

typedef struct rb_tilemap_layer {
    rb_tilemap_layer_info info;
    /* Tiled's numbers, flips included, row by row: width x height; NULL on a layer of objects. */
    const u32 *cells;
} rb_tilemap_layer;

/*
 * Where any tile can reach from its cell's top-left corner, all the tilesets
 * together: a tile larger than its cell rises above it, and an offset moves it.
 */
typedef struct rb_tilemap_reach {
    f32 left, top, right, bottom;
} rb_tilemap_reach;

/* One block: the struct, then its arrays and its texts. */
struct rb_tilemap {
    rb_allocator        allocator;
    usize               block_size; /* for rb_free */
    u32                 width;
    u32                 height;
    rb_vec2             cell_size;
    rb_tilemap_reach    reach;
    u32                 tileset_count;
    rb_tilemap_tileset *tilesets; /* by their first tile, from the lowest */
    u32                 layer_count;
    rb_tilemap_layer   *layers;
    u32                 object_count;
    rb_tilemap_object  *objects;
};

/*
 * A map from Tiled's JSON, without its textures. The folder of `path` is where
 * the images' paths start.
 *
 * @param error filled with the reason when NULL is returned, a C string
 * @return NULL when the document is not a map, holds what is not read, or
 *     memory runs out
 */
rb_tilemap *rb_tiled_read(const rb_json_value *root, rb_string path, rb_allocator allocator,
                          char error[RB_TILEMAP_ERROR_MAX]);

/*
 * `relative` from the folder of the file at `path`, both from the assets'
 * folder: "maps/a.tmj" and "../images/b.png" give "images/b.png". Either
 * separator is read, '/' is written.
 *
 * @return in `out`; none when it leaves the assets' folder, is absolute or does
 *     not fit
 */
rb_string rb_tiled_resolve_path(rb_string path, rb_string relative, char *out, usize capacity);

/* The cells of a range, `last` included; none when a last is below its first. */
typedef struct rb_tilemap_range {
    i32 first_x, first_y;
    i32 last_x, last_y;
} rb_tilemap_range;

/* The cells of the map whose tile may reach into `area`; no size: all of them. */
rb_tilemap_range rb_tilemap_range_of_area(const rb_tilemap *map, rb_rect area);

/* The pixels of the image a tileset's tiles reach, from its top-left corner. */
rb_vec2 rb_tilemap_tileset_extent(const rb_tilemap_tileset *tileset);

/* The tileset that holds a tile; NULL when none does. */
const rb_tilemap_tileset *rb_tilemap_tileset_of(const rb_tilemap *map, u32 tile);

/*
 * What a tile of a tileset, both from 0, shows after `time` seconds: itself, unless
 * it is animated. Before the start it goes on backward, as rb_animation_cell_at.
 */
u32 rb_tilemap_tile_at(const rb_tilemap_tileset *tileset, u32 tile, f32 time);

/*
 * The sprite of a cell of a layer of tiles after `time` seconds, its color the
 * layer's opacity.
 *
 * @return false for an empty cell
 */
bool rb_tilemap_cell_sprite(const rb_tilemap *map, const rb_tilemap_layer *layer, i32 x, i32 y,
                            f32 time, rb_sprite *out);

#endif /* RB_TILEMAP_TILEMAP_INTERNAL_H */
