/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The garden's map, in Tiled's format (assets/maps/garden.tmj, which art/build.py
 * makes of art/garden.txt): what the rules need of it, and its layers for the view.
 *
 * What the game looks for by name: the layers of tiles `ground` and `details`,
 * drawn under everything; `props`, what stands on the ground and stays, whose tiles
 * are the signs of the props, its trees and its hedge the wood; `solid` (every
 * cell with a tile stops the farmer), never drawn; one layer for each kind of
 * obstacle, `weeds`, `trees`, `stones`, `trunks`, `boulders` and `brambles`: their
 * tiles are for who looks at the map, the game draws its own, since they are cleared;
 * the point `start`, where the farmer's feet begin, in a cell that does not stop the
 * farmer; the rectangle `road`, along whose middle the customers walk from its left end
 * to its right one, stopping at the last cell of the first `stall`; the rectangles,
 * one or more of each, that mark the cells they touch: `land` (the player's, one only),
 * `lot` (land for sale, closed until it is bought; its fence is not in the map), as large
 * as the land and on the grid that starts from it, `meadow` (where wild seeds appear, but
 * for the cells a prop hides),
 * `well` (where the can is filled, a pond in a lot too), `stall` (where the harvest is
 * sold) and `shop`.
 */
#ifndef SEEDLING_MAP_H
#define SEEDLING_MAP_H

#include <reborn/asset/assets.h>
#include <reborn/renderer/renderer.h>
#include <reborn/tilemap/tilemap.h>

#include "seedling_rules.h"
#include "seedling_sheets.h"

typedef struct seedling_map {
    rb_tilemap *tiles;
    u32         ground; /* its layers of tiles */
    u32         details;
    u32         props;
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

/*
 * Where the customers walk and stop, as told above. False (logged) when `road` is not a
 * rectangle whole inside the garden, or the stop is not between its ends.
 */
bool seedling_map_put_road(seedling_ground *ground, const rb_tilemap_object *road,
                           const rb_tilemap_object *stall);

/*
 * The farmer's first land, from which the lots are counted. False (logged) when it is not
 * a rectangle of whole cells inside the garden.
 */
bool seedling_map_put_land(seedling_ground *ground, const rb_tilemap_object *land);

/*
 * False (logged) when `lot` is not one of the grid of `ground`'s land: as large as it, and
 * whole lots away.
 */
bool seedling_map_check_lot(const seedling_ground *ground, const rb_tilemap_object *lot);

/* False (logged) when a cell of `layer` has a tile that is not the sign of a prop. */
bool seedling_map_check_props(const rb_tilemap *tiles, u32 layer);

/* What stands at `spot`, and stays; SEEDLING_PROP_COUNT: nothing, as outside the garden. */
seedling_prop seedling_map_get_prop(const seedling_map *map, seedling_spot spot);

/* Frees the map. */
void seedling_map_unload(seedling_map *map);

#endif /* SEEDLING_MAP_H */
