/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The map read: its layers and its places by name, the solid cells copied for the rules. */
#include "seedling_map.h"

#include <reborn/core/log.h>

#define MAP_PATH RB_STRING("maps/garden.tmj")

/* False (logged) when there is no such layer of tiles. */
static bool map_find_tiles(const rb_tilemap *tiles, rb_string name, u32 *out) {
    *out = rb_tilemap_find_layer(tiles, name);
    if (*out == RB_TILEMAP_NONE ||
        rb_tilemap_get_layer_info(tiles, *out).kind != RB_TILEMAP_LAYER_KIND_TILES) {
        RB_LOG_ERROR("Map: no layer of tiles named '" RB_STRING_FMT "'", RB_STRING_ARG(name));
        return false;
    }
    return true;
}

static bool map_find_start(const rb_tilemap *tiles, rb_vec2 *out) {
    const rb_tilemap_object *object;
    for (u32 i = 0; (object = rb_tilemap_get_object(tiles, i)) != NULL; ++i) {
        if (rb_string_equals(object->name, RB_STRING("start"))) {
            *out = (rb_vec2){object->rect.x, object->rect.y};
            return true;
        }
    }
    RB_LOG_ERROR("Map: no object named 'start'");
    return false;
}

/* False (logged) when the farmer could not move from there. */
static bool map_check_start(const seedling_ground *ground, rb_vec2 start) {
    /* In the garden before the cell: a number too large for it has none. */
    bool inside = start.x >= 0.0f && start.x < (f32)ground->width * SEEDLING_CELL &&
                  start.y >= 0.0f && start.y < (f32)ground->height * SEEDLING_CELL;
    if (!inside ||
        seedling_is_solid(ground, (i32)(start.x / SEEDLING_CELL), (i32)(start.y / SEEDLING_CELL))) {
        RB_LOG_ERROR("Map: 'start' at (%g, %g) is %s", (double)start.x, (double)start.y,
                     inside ? "in a solid cell" : "outside the garden");
        return false;
    }
    return true;
}

static bool map_read(seedling_map *map, seedling_ground *ground) {
    rb_tilemap_info info = rb_tilemap_get_info(map->tiles);
    if (info.cell_size.x != SEEDLING_CELL || info.cell_size.y != SEEDLING_CELL ||
        (u64)info.width * info.height > SEEDLING_MAX_CELLS) {
        RB_LOG_ERROR("Map: %u x %u cells of %.0f x %.0f; at most %u, of %.0f x %.0f", info.width,
                     info.height, (double)info.cell_size.x, (double)info.cell_size.y,
                     SEEDLING_MAX_CELLS, (double)SEEDLING_CELL, (double)SEEDLING_CELL);
        return false;
    }
    if (!map_find_tiles(map->tiles, RB_STRING("ground"), &map->ground) ||
        !map_find_tiles(map->tiles, RB_STRING("solid"), &map->solid) ||
        !map_find_tiles(map->tiles, RB_STRING("above"), &map->above) ||
        !map_find_start(map->tiles, &map->start)) {
        return false;
    }
    *ground = (seedling_ground){.width = info.width, .height = info.height};
    for (u32 y = 0; y < info.height; ++y) {
        for (u32 x = 0; x < info.width; ++x) {
            ground->solid[y * info.width + x] =
                rb_tilemap_get_cell(map->tiles, map->solid, (i32)x, (i32)y).tile != 0;
        }
    }
    return map_check_start(ground, map->start);
}

bool seedling_map_load(seedling_map *map, rb_assets *assets, rb_renderer *renderer,
                       seedling_ground *ground) {
    *map = (seedling_map){.tiles = rb_tilemap_load(assets, renderer, MAP_PATH, NULL)};
    if (map->tiles == NULL) {
        return false;
    }
    if (!map_read(map, ground)) {
        seedling_map_unload(map);
        return false;
    }
    RB_LOG_INFO("Garden: %u x %u cells", ground->width, ground->height);
    return true;
}

void seedling_map_unload(seedling_map *map) {
    rb_tilemap_destroy(map->tiles);
    map->tiles = NULL;
}
