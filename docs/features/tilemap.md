# Tile maps

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.5.0 (2026-12-25) |
| **Code** | the module `modules/tilemap/`: `include/reborn/tilemap/tilemap.h`, `src/` |
| **ADRs** | [0075](../adr/0075-tile-maps.md) |

## Summary
Places made of small images on a grid, drawn by hand in [Tiled](https://www.mapeditor.org/) and read
from its files: layers of tiles, and objects placed among them (a door, where the player starts). A
module: a game that has no maps does not carry it.

## API
```cmake
target_link_libraries(my_game PRIVATE Reborn::Tilemap)
```
```c
/* In init. The map's images come from the asset manager. */
game->map = rb_tilemap_load(rb_app_get_assets(app), rb_app_get_renderer(app),
                            RB_STRING("maps/garden.tmj"), NULL);
if (game->map == NULL) { return false; }                  /* the log says why */
game->ground = rb_tilemap_find_layer(game->map, RB_STRING("ground"));
game->roofs = rb_tilemap_find_layer(game->map, RB_STRING("roofs"));

/* In render, in world units: a layer, the characters, what covers them. */
rb_renderer_set_camera(renderer, &camera);
rb_tilemap_draw_desc seen = {
    .area = rb_camera2d_shown_rect(&camera, rb_app_get_window_pixels(app)), .time = game->time};
rb_tilemap_draw_layer(game->map, renderer, game->ground, &seen);
my_draw_characters(game, renderer);
rb_tilemap_draw_layer(game->map, renderer, game->roofs, &seen);

/* In shutdown. */
rb_tilemap_destroy(game->map);
```

## Spec
| Word | What |
|---|---|
| tile | An image of a tileset, which is a sheet of them |
| cell | A place of the grid: a tile, or none |
| layer | A grid of cells, or a set of objects |
| object | A rectangle or a point on the map, with a name and a class |

- **The world's units are the map's pixels:** cell (x, y) starts at x times the cell's width. y points
  down.
- **Meaning is the game's:** the module tells where things are and what they are called; which tile is
  solid, or what a "door" does, is decided by their names.
- **Drawing** is a layer at a time, in the order the game wants, with its characters in between. Only
  the cells that reach into `area` are drawn; a tile larger than its cell rises from the cell's
  bottom-left corner, as in Tiled. Animated tiles follow `time`, which the game keeps: paused with it.
- **Reading back:** `rb_tilemap_get_info`, `rb_tilemap_get_layer_info`, `rb_tilemap_get_cell` (empty
  outside the map), `rb_tilemap_get_object`.
- **What is read:** the `.tmj` format, orthogonal maps of a fixed size (16384 cells a side at most),
  tilesets kept inside the map, cells saved as arrays (Tiled's *CSV*), flipped cells, animated tiles.
- **Anything else that would change the game refuses the map,** with the reason in the log, rather
  than drawing it wrong. What only the editor uses is skipped.
- **Images** are named by the map from its own folder (`../images/a.png`) and must lie in the game's
  assets.
- **Not yet:** tilesets in files of their own, groups and image layers, properties, polygons and tile
  objects, compressed or infinite maps, parallax, collisions with the cells.

## Design
```mermaid
flowchart LR
    F[".tmj"] --> J["core/json"] --> T["tiled.c<br/>checks and counts,<br/>then copies"]
    T --> M["rb_tilemap<br/>one block of memory"]
    M --> D["tilemap.c<br/>the cells in the area"] --> S["rb_renderer_draw_sprite"]
    M -- "its images" --> A["asset manager"]
```
- `src/tiled.c` alone knows the format: another one would fill the same map.
- The document is walked twice, to check and count, then to copy into one block of the right size: the
  second walk cannot fail.
- Each cell is a sprite, so a map drawn from one sheet costs a draw call every 1024 cells
  ([renderer.md](renderer.md)).
- Memory: `RB_MEMORY_TAG_MODULE`.

## History
| Version | What it brought |
|---|---|
| v0.5.0 | Maps from Tiled: layers, objects, animated tiles |
