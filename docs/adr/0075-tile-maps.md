# 0075 — Tile maps: a module, read from Tiled, its interface whole from the start

- **Status:** Accepted
- **Date:** 2026-12-23

## Context
Seedling's garden is a map made with Tiled, `maps/garden.tmj`: 48x32 cells of 16 pixels, three
layers of tiles (the ground, what is solid, what covers the character) taken from three sheets, and
a layer of named places (`start`, `well`, `stall`, `plot`...). Tiled writes it as JSON. A cell holds
a number, the gid: the sheets are counted one after the other from 1 (0 is an empty cell), and the
top bits say whether the tile is mirrored.

What the file holds has a future of its own in each part:
- **The format.** Tiled today; a format prepared at build time, or our editor's, later.
- **The grid.** Drawn, asked which tile a cell holds; Hollow collides with it.
- **The sheets.** Shared by the levels of one game.
- **The objects.** A list today; entities when the scene arrives.
- **What a tile or an object means** (solid, for sale) is always the game's.

Three layers are 4608 sprites; at 1280x720 and zoom 3 the window shows about 28x16 cells of each.
Only the cells shown are to be drawn, and for that the area of the world a camera shows is needed:
the sandbox's gallery works it out by itself from the window's size.

The map names its images from its own folder (`../images/tiny_town.png`); the asset manager wants
them from the assets' folder ([ADR 0074](0074-asset-manager.md)).

## Options
**A. Whose the map is**
1. The game's: loaded and destroyed by it, as a JSON document; the textures of its sheets from the
   asset manager, shared — nobody asks for a map twice, a level's map goes with its level.
2. The asset manager's, until the end of the run — nothing to destroy, listed in `assets.list`; a
   cache for what nobody asks for twice.

**B. Where it lives**
1. A module, `modules/tilemap/` ([ADR 0058](0058-source-layout.md)) — an ordinary game does without
   it (Blink, Orbit, Swarm, the 3D games), no part of the engine needs it; above the whole engine,
   it uses the assets and the renderer at once. The first module: the folder and its CMake come
   with it.
2. In `asset` — no new place; the module that lists what is loaded gets a file format and drawing.
3. A new layer between `asset` and `app` — what only two games want, in every game.
4. A reader at the bottom that gives the images' paths, the textures loaded and passed back by the
   game — the same glue in every game: a workaround.

**C. How much of Tiled**
1. What the garden uses, the rest refused — little code; each feature later may change the
   interface.
2. The whole interface decided now, the general case's fields in it from the start (a cell's flips,
   an object's shape, a layer's kind); read now what the garden and the sandbox use, the rest refused
   with its reason — a feature later is a case added, never a call changed.
3. All of it read now — any map saved by Tiled opens; many paths without a user, and guesses on
   Hollow's needs (how parallax should move).

**D. What the game reads**
1. A public struct, its arrays read directly — no functions to write; its layout is the interface,
   and storing the cells in blocks (infinite maps) would change it for all.
2. An opaque map and functions; small public structs for what is read back — how the cells are kept
   can change behind them.

**E. Who draws it**
1. The module: one layer at a time, only its cells inside an area of the world — how a grid of Tiled
   is drawn has one right way; the game keeps the order of the layers and what goes between them.
2. The game, from the cells — every game writes the same loop and the same culling.

## Decision
**A1, B1, C2, D2, E1.**

- **The words**, kept apart because Tiled uses "tile" for both of the first two:

| Word | What |
|---|---|
| tilemap (`rb_tilemap`) | The whole: sheets, layers, objects. Not `map` (the hash map's, and a geographic one), not `level` or `world` (a game's meanings; the scene's later) |
| tile | An image of a tileset |
| cell | A place of a layer's grid: a tile, or none |
| tileset | A sheet and its tiles |
| layer | A grid of cells, a set of objects, an image |
| object | What is placed on the map: a point, a rectangle, a polygon... Not `entity`, the scene's |
| property | A value with a name and a type, set in Tiled on a map, a layer, a tile or an object |

- **The format is apart from the model,** in its own file of the module: another reader later fills
  the same map. `rb_tilemap_load` names no format and tells it from the file, as `rb_image_load`.
- **Read now:** layers of tiles and of objects, visible and opacity; objects that are rectangles and
  points, with id, name, class, rotation; tilesets inside the map, with margin, spacing and the
  offset of their tiles (Tiled's `tileoffset`, how sheets of larger tiles line up); cells
  as a JSON array, with their three flips (their bits must be taken off the gid anyway; a flip and a
  quarter turn of the sprite draw them).
- **Refused, with the reason in the log, its place already in the interface:** groups, image layers,
  tilesets in files of their own, other encodings of the cells (base64, zlib, gzip, zstd), infinite
  maps, orientations other than orthogonal, a layer's offset, tint, parallax and blend mode,
  tilesets of separate images, other shapes of objects, an object's opacity, templates, properties,
  the class of a map, a layer or a tileset, a tile's own data (class, animation, collision shapes),
  a tileset's transparent color, tiles drawn at the grid's size, orders of the cells other than
  right-down. Ignored, as they change nothing in a game: what only the editor uses (terrains, its
  settings), and the bit of a cell that turns the tiles of hexagonal maps, which Tiled may leave
  when a map changes orientation.
- **Not the module's:** what a tile or an object means (the game's, by names and properties), the
  collisions with the cells (the collision subsystem's), objects turned into entities (the scene's,
  which will read them from here).
- **The interface**, in `<reborn/tilemap/tilemap.h>`; a part comes into the header with what it
  reads:

| Function, type | What | When |
|---|---|---|
| `rb_tilemap_load`, `rb_tilemap_destroy` | From a file in the assets; NULL (logged) with the reason. The renderer, beside the assets, tells how large the images are: one too small for its tiles is refused. A description, declared and not defined: NULL until it has a field | Now |
| `rb_tilemap_get_info` | Size in cells, a cell's size in world units (the map's pixels), how many layers and objects | Now |
| `rb_tilemap_find_layer`, `rb_tilemap_get_layer_info` | A layer by its name, or `RB_TILEMAP_NONE`; its name, kind, visible, opacity. Later: offset, tint, parallax, its group, properties | Now |
| `rb_tilemap_get_cell` | `{tile, flip_x, flip_y, flip_diagonal}` at `i32` coordinates (an infinite map's go below zero); empty outside the map or on a layer not of tiles | Now |
| `rb_tilemap_get_object` | By index: id, name, class, shape, rectangle (a point has no size), rotation in radians clockwise as a sprite's, visible, layer. Later: a polygon's points, a tile object's cell, properties | Now |
| `rb_tilemap_draw_layer` | The cells inside `desc.area` (no size: all), how many drawn as its result. Later in the description: where the map is in the world, the time of animated tiles, the camera for parallax | Now |
| The properties' getters, a typed value with a default as JSON's | Of the map, a layer, a tile, an object | With their first user |
| A world point's cell | Under the character, under the hoe | With Seedling's walking |

- **In the engine:** `rb_camera2d_shown_rect`, the world a camera shows inside its field, without the
  bars, for any 2D game. The gallery uses it instead of its own sum.
- **A map's paths** are turned into the assets' (`maps/../images/a.png` into `images/a.png`) inside
  the module; one that leaves the assets' folder is refused. Public when a second reader needs it.
- **Memory:** a tag for every module, `RB_MEMORY_TAG_MODULE`: the engine knows that modules exist,
  not which.
- **CMake:** the module is `Reborn::Tilemap`, asked for by the game that wants it; a test checks that
  the engine includes no module.

## Consequences
- Seedling and the sandbox link the module; Blink and Orbit do not change.
- A map with a feature not read yet does not open: the log says which, and the feature is a case
  added in the reader, not a change for the games. Tiled's defaults (cells as an array, tilesets in
  the map) are what is read.
- Hundreds of cells a layer go to the batched renderer; a change of sheet within a layer ends a
  batch.
- The scene, when it comes, reads the objects from the map; the map does not change for it.
- Hollow brings most of what waits: tilesets shared by its levels, groups, image layers for its
  backgrounds, properties, collisions with the cells.
