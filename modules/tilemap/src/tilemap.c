/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The map: loaded from a file through its reader, read back, drawn cell by
 * cell, only where the area asked for reaches.
 */
#include "tilemap_internal.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>

/* ============================================================================
 * Loading
 * ========================================================================== */

rb_vec2 rb_tilemap_tileset_extent(const rb_tilemap_tileset *tileset) {
    u32 columns = tileset->tile_count < tileset->columns ? tileset->tile_count : tileset->columns;
    u32 rows = (tileset->tile_count - 1) / tileset->columns + 1;
    /* The spacing is between two tiles: none after the last. */
    f32 margin = tileset->margin - tileset->spacing;
    return (rb_vec2){margin + (f32)columns * (tileset->tile_size.x + tileset->spacing),
                     margin + (f32)rows * (tileset->tile_size.y + tileset->spacing)};
}

/* A tileset's texture from the assets; false (logged) when its tiles cannot come from it. */
static bool tilemap_load_texture(rb_assets *assets, rb_renderer *renderer, rb_string path,
                                 rb_tilemap_tileset *tileset) {
    tileset->texture = rb_assets_load_texture(assets, tileset->image, NULL);
    if (tileset->texture.id == 0) {
        RB_LOG_ERROR("Tilemap: " RB_STRING_FMT ": the image " RB_STRING_FMT
                     " of a tileset cannot be loaded",
                     RB_STRING_ARG(path), RB_STRING_ARG(tileset->image));
        return false;
    }
    /* An image changed after the map was saved would show the wrong pixels, and nothing else. */
    rb_vec2 size = rb_texture_get_size(renderer, tileset->texture);
    rb_vec2 extent = rb_tilemap_tileset_extent(tileset);
    if (extent.x > size.x || extent.y > size.y) {
        RB_LOG_ERROR("Tilemap: " RB_STRING_FMT ": the image " RB_STRING_FMT
                     " is %.0f x %.0f, its tiles need %.0f x %.0f",
                     RB_STRING_ARG(path), RB_STRING_ARG(tileset->image), (double)size.x,
                     (double)size.y, (double)extent.x, (double)extent.y);
        return false;
    }
    return true;
}

rb_tilemap *rb_tilemap_load(rb_assets *assets, rb_renderer *renderer, rb_string path,
                            const rb_tilemap_desc *desc) {
    RB_ASSERT(assets != NULL);
    RB_ASSERT(renderer != NULL);
    (void)desc;
    rb_json_doc *doc = NULL;
    /* The reasons a file cannot be read or is not JSON are logged by the read. */
    if (!rb_json_read_file(path, &(rb_file_read_desc){.root = RB_FILE_ROOT_ASSETS}, NULL, &doc)) {
        return NULL;
    }
    /* The only format read yet: Tiled's, which says what it is in its "type". */
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map = rb_tiled_read(rb_json_get_root(doc), path, rb_heap_allocator(), error);
    rb_json_free(doc);
    if (map == NULL) {
        RB_LOG_ERROR("Tilemap: " RB_STRING_FMT ": %s", RB_STRING_ARG(path), error);
        return NULL;
    }
    for (u32 i = 0; i < map->tileset_count; ++i) {
        if (!tilemap_load_texture(assets, renderer, path, &map->tilesets[i])) {
            rb_tilemap_destroy(map);
            return NULL;
        }
    }
    rb_tilemap_info info = rb_tilemap_get_info(map);
    RB_LOG_INFO("Tilemap: " RB_STRING_FMT ", %u x %u cells, %u layers, %u objects",
                RB_STRING_ARG(path), info.width, info.height, info.layer_count, info.object_count);
    return map;
}

void rb_tilemap_destroy(rb_tilemap *map) {
    if (map == NULL) {
        return;
    }
    rb_free(map->allocator, map, map->block_size, _Alignof(rb_tilemap), RB_MEMORY_TAG_MODULE);
}

/* ============================================================================
 * Reading
 * ========================================================================== */

rb_tilemap_info rb_tilemap_get_info(const rb_tilemap *map) {
    RB_ASSERT(map != NULL);
    return (rb_tilemap_info){
        .width = map->width,
        .height = map->height,
        .cell_size = map->cell_size,
        .layer_count = map->layer_count,
        .object_count = map->object_count,
    };
}

u32 rb_tilemap_find_layer(const rb_tilemap *map, rb_string name) {
    RB_ASSERT(map != NULL);
    for (u32 i = 0; i < map->layer_count; ++i) {
        if (rb_string_equals(map->layers[i].info.name, name)) {
            return i;
        }
    }
    return RB_TILEMAP_NONE;
}

rb_tilemap_layer_info rb_tilemap_get_layer_info(const rb_tilemap *map, u32 layer) {
    RB_ASSERT(map != NULL);
    /* The index often comes from a lookup by a name the map's file holds. */
    return layer < map->layer_count ? map->layers[layer].info : (rb_tilemap_layer_info){0};
}

/* Tiled's number at a cell of a layer of tiles; 0 outside it. */
static u32 tilemap_number_at(const rb_tilemap *map, const rb_tilemap_layer *layer, i32 x, i32 y) {
    if (layer->cells == NULL || x < 0 || y < 0 || (u32)x >= map->width || (u32)y >= map->height) {
        return 0;
    }
    return layer->cells[(usize)y * map->width + (u32)x];
}

rb_tilemap_cell rb_tilemap_get_cell(const rb_tilemap *map, u32 layer, i32 x, i32 y) {
    RB_ASSERT(map != NULL);
    if (layer >= map->layer_count) {
        return (rb_tilemap_cell){0};
    }
    u32 number = tilemap_number_at(map, &map->layers[layer], x, y);
    if ((number & RB_TILEMAP_TILE_MASK) == 0) {
        return (rb_tilemap_cell){0};
    }
    return (rb_tilemap_cell){
        .tile = number & RB_TILEMAP_TILE_MASK,
        .flip_x = (number & RB_TILEMAP_FLIP_X) != 0,
        .flip_y = (number & RB_TILEMAP_FLIP_Y) != 0,
        .flip_diagonal = (number & RB_TILEMAP_FLIP_DIAGONAL) != 0,
    };
}

const rb_tilemap_object *rb_tilemap_get_object(const rb_tilemap *map, u32 index) {
    RB_ASSERT(map != NULL);
    return index < map->object_count ? &map->objects[index] : NULL;
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/* The cells as whole numbers, clamped to the map: far areas and NaN stay defined. */
static i32 tilemap_clamp(f32 cell, u32 count) {
    if (!(cell > 0.0f)) {
        return 0;
    }
    return cell < (f32)count ? (i32)cell : (i32)count;
}

rb_tilemap_range rb_tilemap_range_of_area(const rb_tilemap *map, rb_rect area) {
    RB_ASSERT(map != NULL);
    rb_tilemap_range all = {0, 0, (i32)map->width - 1, (i32)map->height - 1};
    if (!(area.width > 0.0f && area.height > 0.0f)) {
        return all;
    }
    /*
     * Cell x's tile spans from x * width + reach.left to x * width + reach.right:
     * it reaches into the area while that span overlaps it, edges apart.
     */
    rb_tilemap_reach reach = map->reach;
    rb_vec2          cell = map->cell_size;
    f32              first_x = floorf((area.x - reach.right) / cell.x) + 1.0f;
    f32              first_y = floorf((area.y - reach.bottom) / cell.y) + 1.0f;
    f32              end_x = ceilf((area.x + area.width - reach.left) / cell.x);
    f32              end_y = ceilf((area.y + area.height - reach.top) / cell.y);
    return (rb_tilemap_range){
        tilemap_clamp(first_x, map->width),
        tilemap_clamp(first_y, map->height),
        tilemap_clamp(end_x, map->width) - 1,
        tilemap_clamp(end_y, map->height) - 1,
    };
}

const rb_tilemap_tileset *rb_tilemap_tileset_of(const rb_tilemap *map, u32 tile) {
    /* The tilesets are in the order of their numbers: the last that starts at or below it. */
    for (u32 i = map->tileset_count; i-- > 0;) {
        const rb_tilemap_tileset *tileset = &map->tilesets[i];
        if (tile >= tileset->first_tile) {
            return tile - tileset->first_tile < tileset->tile_count ? tileset : NULL;
        }
    }
    return NULL;
}

/* The animation of a tile, from 0; NULL when it has none. */
static const rb_tilemap_animation *tilemap_find_animation(const rb_tilemap_tileset *tileset,
                                                          u32                       tile) {
    u32 first = 0;
    u32 end = tileset->animation_count;
    while (first < end) {
        u32 middle = first + (end - first) / 2;
        if (tileset->animations[middle].tile < tile) {
            first = middle + 1;
        } else {
            end = middle;
        }
    }
    bool found = first < tileset->animation_count && tileset->animations[first].tile == tile;
    return found ? &tileset->animations[first] : NULL;
}

u32 rb_tilemap_tile_at(const rb_tilemap_tileset *tileset, u32 tile, f32 time) {
    const rb_tilemap_animation *animation = tilemap_find_animation(tileset, tile);
    if (animation == NULL) {
        return tile;
    }
    const rb_tilemap_frame *frames = animation->frames;
    f64                     length = (f64)frames[animation->frame_count - 1].end;
    f64                     at = fmod((f64)time * 1000.0, length);
    at = at < 0.0 ? at + length : at;
    for (u32 i = 0; i < animation->frame_count; ++i) {
        if (at < (f64)frames[i].end) {
            return frames[i].tile;
        }
    }
    /* A time that is no number, or a hair before the start rounded to the end. */
    return frames[0].tile;
}

bool rb_tilemap_cell_sprite(const rb_tilemap *map, const rb_tilemap_layer *layer, i32 x, i32 y,
                            f32 time, rb_sprite *out) {
    u32 number = tilemap_number_at(map, layer, x, y);
    u32 tile = number & RB_TILEMAP_TILE_MASK;
    if (tile == 0) {
        return false;
    }
    /* The reader checked that every tile has its tileset. */
    const rb_tilemap_tileset *tileset = rb_tilemap_tileset_of(map, tile);
    u32                       index = rb_tilemap_tile_at(tileset, tile - tileset->first_tile, time);
    rb_vec2                   size = tileset->tile_size;
    f32                       column = (f32)(index % tileset->columns);
    f32                       row = (f32)(index / tileset->columns);
    *out = (rb_sprite){
        /* Standing on the cell's bottom-left corner, as Tiled draws a tile larger than its cell. */
        .rect = {(f32)x * map->cell_size.x + tileset->offset.x,
                 (f32)(y + 1) * map->cell_size.y - size.y + tileset->offset.y, size.x, size.y},
        .texture = tileset->texture,
        .source = {tileset->margin + column * (size.x + tileset->spacing),
                   tileset->margin + row * (size.y + tileset->spacing), size.x, size.y},
        .color = {1.0f, 1.0f, 1.0f, layer->info.opacity},
    };
    bool flip_x = (number & RB_TILEMAP_FLIP_X) != 0;
    bool flip_y = (number & RB_TILEMAP_FLIP_Y) != 0;
    if ((number & RB_TILEMAP_FLIP_DIAGONAL) == 0) {
        out->flip_x = flip_x;
        out->flip_y = flip_y;
        return true;
    }
    /*
     * Tiled swaps the diagonal's corners first, then flips. A sprite mirrors first,
     * then turns: the swap is a mirror top with bottom and a quarter turn
     * clockwise, and a flip after the turn is the other flip before it.
     */
    out->rotation = RB_PI * 0.5f;
    out->flip_x = flip_y;
    out->flip_y = !flip_x;
    return true;
}

/* Edges apart: a tile that only touches the area's side is not in it. */
static bool tilemap_overlaps(rb_rect a, rb_rect b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
           b.y < a.y + a.height;
}

u32 rb_tilemap_draw_layer(const rb_tilemap *map, rb_renderer *renderer, u32 layer,
                          const rb_tilemap_draw_desc *desc) {
    RB_ASSERT(map != NULL);
    RB_ASSERT(renderer != NULL);
    if (layer >= map->layer_count) {
        return 0;
    }
    const rb_tilemap_layer *drawn = &map->layers[layer];
    if (drawn->cells == NULL || !drawn->info.visible) {
        return 0;
    }
    rb_rect          area = desc != NULL ? desc->area : (rb_rect){0};
    f32              time = desc != NULL ? desc->time : 0.0f;
    bool             all = !(area.width > 0.0f && area.height > 0.0f);
    rb_tilemap_range range = rb_tilemap_range_of_area(map, area);
    u32              count = 0;
    for (i32 y = range.first_y; y <= range.last_y; ++y) {
        for (i32 x = range.first_x; x <= range.last_x; ++x) {
            rb_sprite sprite;
            /* The range is the largest tile's: a smaller one at its edge may stay outside. */
            if (rb_tilemap_cell_sprite(map, drawn, x, y, time, &sprite) &&
                (all || tilemap_overlaps(sprite.rect, area))) {
                rb_renderer_draw_sprite(renderer, &sprite);
                ++count;
            }
        }
    }
    return count;
}
