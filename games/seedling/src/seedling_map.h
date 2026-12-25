/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The garden's map, made with Tiled (assets/maps/garden.tmj): what the rules
 * need of it, and its layers for the view.
 *
 * What the game looks for by name: the layers of tiles `ground`, `solid` (every
 * cell with a tile stops the farmer) and `above` (drawn over the farmer); the
 * point `start`, where the farmer's feet begin, in a cell that is not solid; the
 * rectangles `land` (the player's), `meadow` (where wild seeds appear) and `well`,
 * each of the cells it touches.
 */
#ifndef SEEDLING_MAP_H
#define SEEDLING_MAP_H

#include <reborn/asset/assets.h>
#include <reborn/renderer/renderer.h>
#include <reborn/tilemap/tilemap.h>

#include "seedling_rules.h"

typedef struct seedling_map {
    rb_tilemap *tiles;
    u32         ground; /* its layers of tiles */
    u32         solid;
    u32         above;
    rb_vec2     start;
} seedling_map;

/*
 * Loads the map and fills `ground` with what each cell is. False (logged) when it
 * cannot be read or something the game looks for is missing or misplaced:
 * nothing to free.
 */
bool seedling_map_load(seedling_map *map, rb_assets *assets, rb_renderer *renderer,
                       seedling_ground *ground);

/* Frees the map. */
void seedling_map_unload(seedling_map *map);

#endif /* SEEDLING_MAP_H */
