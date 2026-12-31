/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The map read: its layers and its places by name, what each cell is copied for the rules. */
#include "seedling_map.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include "seedling_names.h"

#define MAP_PATH RB_STRING("maps/garden.tmj")

/* False (logged) when there is no such layer of tiles. */
static bool map_find_tiles(const rb_tilemap *tiles, rb_string name, u32 *out) {
    *out = rb_tilemap_find_layer(tiles, name);
    if (*out == RB_TILEMAP_NONE ||
        rb_tilemap_get_layer_info(tiles, *out).kind != RB_TILEMAP_LAYER_TILES) {
        RB_LOG_ERROR("Map: no layer of tiles named '" RB_STRING_FMT "'", RB_STRING_ARG(name));
        return false;
    }
    return true;
}

/* The first object with this name; NULL (logged) when there is none. */
static const rb_tilemap_object *map_find_object(const rb_tilemap *tiles, rb_string name) {
    const rb_tilemap_object *object;
    for (u32 i = 0; (object = rb_tilemap_get_object(tiles, i)) != NULL; ++i) {
        if (rb_string_equals(object->name, name)) {
            return object;
        }
    }
    RB_LOG_ERROR("Map: no object named '" RB_STRING_FMT "'", RB_STRING_ARG(name));
    return NULL;
}

static bool map_find_start(const rb_tilemap *tiles, rb_vec2 *out) {
    const rb_tilemap_object *object = map_find_object(tiles, RB_STRING("start"));
    if (object == NULL) {
        return false;
    }
    *out = (rb_vec2){object->rect.x, object->rect.y};
    return true;
}

/* False (logged) when the object is not a rectangle whole inside the garden. */
static bool map_check_rect(const rb_tilemap_object *object, const seedling_ground *ground) {
    rb_rect rect = object->rect;
    /* Checked before the cells are worked out: a number too large for a u32 has none. */
    if (!(rect.width > 0.0f && rect.height > 0.0f && rect.x >= 0.0f && rect.y >= 0.0f &&
          rect.x + rect.width <= (f32)ground->width * SEEDLING_CELL &&
          rect.y + rect.height <= (f32)ground->height * SEEDLING_CELL)) {
        RB_LOG_ERROR("Map: '" RB_STRING_FMT "' at (%g, %g) is not a rectangle inside the garden",
                     RB_STRING_ARG(object->name), (double)rect.x, (double)rect.y);
        return false;
    }
    return true;
}

/*
 * The cells that every rectangle named `name` touches become `place`, closed or
 * not. False (logged) when there is none, or one is not whole inside the garden.
 */
static bool map_mark(const rb_tilemap *tiles, rb_string name, seedling_place place, bool closed,
                     seedling_ground *ground) {
    if (map_find_object(tiles, name) == NULL) {
        return false;
    }
    const rb_tilemap_object *object;
    for (u32 i = 0; (object = rb_tilemap_get_object(tiles, i)) != NULL; ++i) {
        if (!rb_string_equals(object->name, name)) {
            continue;
        }
        if (!map_check_rect(object, ground)) {
            return false;
        }
        rb_rect rect = object->rect;
        u32     last_x = (u32)ceilf((rect.x + rect.width) / SEEDLING_CELL);
        u32     last_y = (u32)ceilf((rect.y + rect.height) / SEEDLING_CELL);
        for (u32 y = (u32)(rect.y / SEEDLING_CELL); y < last_y; ++y) {
            for (u32 x = (u32)(rect.x / SEEDLING_CELL); x < last_x; ++x) {
                seedling_cell *cell = &ground->cells[y * ground->width + x];
                cell->place = place;
                cell->closed = cell->closed || closed;
            }
        }
    }
    return true;
}

bool seedling_map_put_obstacle(seedling_ground *ground, seedling_spot spot,
                               seedling_obstacle obstacle) {
    RB_ASSERT(ground != NULL && seedling_get_cell(ground, spot) != NULL);
    seedling_cell *cell = &ground->cells[(u32)spot.y * ground->width + (u32)spot.x];
    if (cell->solid || cell->obstacle != SEEDLING_OBSTACLE_NONE) {
        RB_LOG_ERROR("Map: '" RB_STRING_FMT "' at %d, %d is on something solid or on another "
                     "obstacle",
                     RB_STRING_ARG(seedling_obstacle_name(obstacle)), spot.x, spot.y);
        return false;
    }
    cell->obstacle = obstacle;
    return true;
}

/*
 * Every cell with a tile in an obstacle's layer has that obstacle. False (logged)
 * when a layer is missing or a cell cannot have it.
 */
static bool map_read_obstacles(const rb_tilemap *tiles, seedling_ground *ground) {
    static const rb_string LAYERS[SEEDLING_OBSTACLE_COUNT] = {
        [SEEDLING_OBSTACLE_WEEDS] = RB_STRING("weeds"),
        [SEEDLING_OBSTACLE_TREE] = RB_STRING("trees"),
        [SEEDLING_OBSTACLE_STONE] = RB_STRING("stones"),
        [SEEDLING_OBSTACLE_TRUNK] = RB_STRING("trunks"),
        [SEEDLING_OBSTACLE_BOULDER] = RB_STRING("boulders"),
        [SEEDLING_OBSTACLE_BRAMBLES] = RB_STRING("brambles"),
    };
    for (u32 kind = SEEDLING_OBSTACLE_NONE + 1; kind < SEEDLING_OBSTACLE_COUNT; ++kind) {
        u32 layer;
        if (!map_find_tiles(tiles, LAYERS[kind], &layer)) {
            return false;
        }
        for (u32 i = 0; i < ground->width * ground->height; ++i) {
            seedling_spot spot = {(i32)(i % ground->width), (i32)(i / ground->width)};
            if (rb_tilemap_get_cell(tiles, layer, spot.x, spot.y).tile != 0 &&
                !seedling_map_put_obstacle(ground, spot, (seedling_obstacle)kind)) {
                return false;
            }
        }
    }
    return true;
}

bool seedling_map_put_road(seedling_ground *ground, const rb_tilemap_object *road,
                           const rb_tilemap_object *stall) {
    RB_ASSERT(ground != NULL && road != NULL && stall != NULL);
    if (!map_check_rect(road, ground)) {
        return false;
    }
    /* At the stall's last cell: the others are left to the farmer, whom a customer would hide. */
    ground->road =
        (seedling_road){.y = rb_rect_center(road->rect).y,
                        .from_x = road->rect.x,
                        .stall_x = stall->rect.x + stall->rect.width - SEEDLING_CELL * 0.5f,
                        .to_x = road->rect.x + road->rect.width};
    if (ground->road.stall_x <= ground->road.from_x || ground->road.stall_x >= ground->road.to_x) {
        RB_LOG_ERROR("Map: the stop at 'stall' is not between the ends of 'road'");
        return false;
    }
    return true;
}

/* False when `rect` does not begin and end at the edges of cells. */
static bool map_is_whole_cells(rb_rect rect) {
    return fmodf(rect.x, SEEDLING_CELL) == 0.0f && fmodf(rect.y, SEEDLING_CELL) == 0.0f &&
           fmodf(rect.width, SEEDLING_CELL) == 0.0f && fmodf(rect.height, SEEDLING_CELL) == 0.0f;
}

bool seedling_map_put_land(seedling_ground *ground, const rb_tilemap_object *land) {
    RB_ASSERT(ground != NULL && land != NULL);
    if (!map_check_rect(land, ground)) {
        return false;
    }
    if (!map_is_whole_cells(land->rect)) {
        RB_LOG_ERROR("Map: 'land' is not of whole cells");
        return false;
    }
    ground->land = (seedling_land){
        .first = {(i32)(land->rect.x / SEEDLING_CELL), (i32)(land->rect.y / SEEDLING_CELL)},
        .width = (i32)(land->rect.width / SEEDLING_CELL),
        .height = (i32)(land->rect.height / SEEDLING_CELL)};
    return true;
}

bool seedling_map_check_lot(const seedling_ground *ground, const rb_tilemap_object *lot) {
    RB_ASSERT(ground != NULL && lot != NULL && ground->land.width > 0);
    const f32 width = (f32)ground->land.width * SEEDLING_CELL;
    const f32 height = (f32)ground->land.height * SEEDLING_CELL;
    if (lot->rect.width != width || lot->rect.height != height ||
        fmodf(lot->rect.x - (f32)ground->land.first.x * SEEDLING_CELL, width) != 0.0f ||
        fmodf(lot->rect.y - (f32)ground->land.first.y * SEEDLING_CELL, height) != 0.0f) {
        RB_LOG_ERROR("Map: 'lot' at (%g, %g) is not as large as 'land', or not whole lots from it",
                     (double)lot->rect.x, (double)lot->rect.y);
        return false;
    }
    return true;
}

static bool map_read_land(const rb_tilemap *tiles, seedling_ground *ground) {
    const rb_tilemap_object *land = map_find_object(tiles, RB_STRING("land"));
    if (land == NULL || !seedling_map_put_land(ground, land)) {
        return false;
    }
    const rb_tilemap_object *object;
    for (u32 i = 0; (object = rb_tilemap_get_object(tiles, i)) != NULL; ++i) {
        if (rb_string_equals(object->name, RB_STRING("lot")) &&
            !seedling_map_check_lot(ground, object)) {
            return false;
        }
    }
    return true;
}

static bool map_read_road(const rb_tilemap *tiles, seedling_ground *ground) {
    const rb_tilemap_object *road = map_find_object(tiles, RB_STRING("road"));
    const rb_tilemap_object *stall = map_find_object(tiles, RB_STRING("stall"));
    return road != NULL && stall != NULL && seedling_map_put_road(ground, road, stall);
}

/* False (logged) when the farmer could not move from there. */
static bool map_check_start(const seedling_ground *ground, rb_vec2 start) {
    /* In the garden before the cell: a number too large for it has none. */
    bool inside = start.x >= 0.0f && start.x < (f32)ground->width * SEEDLING_CELL &&
                  start.y >= 0.0f && start.y < (f32)ground->height * SEEDLING_CELL;
    if (!inside || seedling_is_solid(ground, (seedling_spot){(i32)(start.x / SEEDLING_CELL),
                                                             (i32)(start.y / SEEDLING_CELL)})) {
        RB_LOG_ERROR("Map: 'start' at (%g, %g) is %s", (double)start.x, (double)start.y,
                     inside ? "in a cell that stops the farmer" : "outside the garden");
        return false;
    }
    return true;
}

/* The first prop's sign: the numbers of the map's tiles begin at 1. */
#define MAP_FIRST_PROP ((u32)SEEDLING_TILE_PROPS + 1u)

bool seedling_map_check_props(const rb_tilemap *tiles, u32 layer) {
    rb_tilemap_info info = rb_tilemap_get_info(tiles);
    for (u32 y = 0; y < info.height; ++y) {
        for (u32 x = 0; x < info.width; ++x) {
            u32 tile = rb_tilemap_get_cell(tiles, layer, (i32)x, (i32)y).tile;
            if (tile != 0 &&
                (tile < MAP_FIRST_PROP || tile - MAP_FIRST_PROP >= (u32)SEEDLING_PROP_COUNT)) {
                RB_LOG_ERROR("Map: tile %u at %u, %u of 'props' is not the sign of a prop", tile, x,
                             y);
                return false;
            }
        }
    }
    return true;
}

seedling_prop seedling_map_get_prop(const seedling_map *map, seedling_spot spot) {
    RB_ASSERT(map != NULL);
    u32 tile = rb_tilemap_get_cell(map->tiles, map->props, spot.x, spot.y).tile;
    return tile == 0 ? SEEDLING_PROP_COUNT : (seedling_prop)(tile - MAP_FIRST_PROP);
}

/* The props' trees, and the hedge around them: not to chop, axe or not, and the farmer is told. */
static void map_mark_wood(const seedling_map *map, seedling_ground *ground) {
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        seedling_spot spot = {(i32)(i % ground->width), (i32)(i / ground->width)};
        seedling_prop prop = seedling_map_get_prop(map, spot);
        if (prop == SEEDLING_PROP_TREE_1 || prop == SEEDLING_PROP_TREE_2 ||
            prop == SEEDLING_PROP_PINE || prop == SEEDLING_PROP_HEDGE) {
            ground->cells[i].place = SEEDLING_PLACE_WOOD;
        }
    }
}

/* Seeds would grow unseen in the row above a prop, which its picture covers. */
static void map_clear_hidden(const seedling_map *map, seedling_ground *ground) {
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        const seedling_spot below = {(i32)(i % ground->width), (i32)(i / ground->width) + 1};
        if (ground->cells[i].place == SEEDLING_PLACE_MEADOW &&
            seedling_map_get_prop(map, below) != SEEDLING_PROP_COUNT) {
            ground->cells[i].place = SEEDLING_PLACE_NONE;
        }
    }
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
    u32 solid;
    if (!map_find_tiles(map->tiles, RB_STRING("ground"), &map->ground) ||
        !map_find_tiles(map->tiles, RB_STRING("details"), &map->details) ||
        !map_find_tiles(map->tiles, RB_STRING("props"), &map->props) ||
        !map_find_tiles(map->tiles, RB_STRING("solid"), &solid) ||
        !seedling_map_check_props(map->tiles, map->props) ||
        !map_find_start(map->tiles, &map->start)) {
        return false;
    }
    *ground = (seedling_ground){.width = info.width, .height = info.height};
    for (u32 y = 0; y < info.height; ++y) {
        for (u32 x = 0; x < info.width; ++x) {
            ground->cells[y * info.width + x].solid =
                rb_tilemap_get_cell(map->tiles, solid, (i32)x, (i32)y).tile != 0;
        }
    }
    /* The wells after the lots: a pond is inside one. */
    bool marked = map_mark(map->tiles, RB_STRING("land"), SEEDLING_PLACE_LAND, false, ground) &&
                  map_mark(map->tiles, RB_STRING("lot"), SEEDLING_PLACE_LAND, true, ground) &&
                  map_mark(map->tiles, RB_STRING("meadow"), SEEDLING_PLACE_MEADOW, false, ground) &&
                  map_mark(map->tiles, RB_STRING("well"), SEEDLING_PLACE_WELL, false, ground) &&
                  map_mark(map->tiles, RB_STRING("stall"), SEEDLING_PLACE_STALL, false, ground) &&
                  map_mark(map->tiles, RB_STRING("shop"), SEEDLING_PLACE_SHOP, false, ground);
    if (!marked || !map_read_land(map->tiles, ground) || !map_read_road(map->tiles, ground)) {
        return false;
    }
    map_mark_wood(map, ground); /* last: pines stand in the meadow too */
    map_clear_hidden(map, ground);
    return map_read_obstacles(map->tiles, ground) && map_check_start(ground, map->start);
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
