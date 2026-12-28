/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The garden's map, made with Tiled (assets/maps/garden.tmj): what the rules
 * need of it, and its layers for the view.
 *
 * What the game looks for by name: the layers of tiles `ground`, `solid` (every
 * cell with a tile stops the farmer) and `above` (drawn over the farmer); one
 * layer for each kind of obstacle, `weeds`, `trees`, `stones`, `trunks`,
 * `boulders` and `brambles`: their tiles are for who edits the map, the game draws
 * its own, since they are cleared; the point `start`, where the farmer's feet
 * begin, in a cell that does not stop the farmer; the rectangles, one or more of
 * each, that mark the cells they touch: `land` (the player's), `lot` (land for
 * sale, closed until it is bought; its fence is not in the map), `meadow` (where
 * wild seeds appear) and `well` (where the can is filled, a pond in a lot too).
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

/*
 * Covers the cell at `spot`, inside the garden. False (logged) when it is solid or
 * covered already: once cleared, it must be free.
 */
bool seedling_map_put_obstacle(seedling_ground *ground, seedling_spot spot,
                               seedling_obstacle obstacle);

/* Frees the map. */
void seedling_map_unload(seedling_map *map);

#endif /* SEEDLING_MAP_H */
