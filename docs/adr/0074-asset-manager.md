# 0074 — Asset manager: a file is loaded once, and stays

- **Status:** Accepted
- **Changed by:** [0087](0087-a-font-from-an-image.md) (fonts too, from an image)
- **Date:** 2026-12-21

## Context
Each game loads its files by hand. Three problems meet in Seedling:
- **The same file twice.** The map names the images of its tiles, the game's code those of its
  characters: `images/seedling.png` is in both, and neither knows of the other. Two textures of one
  image take twice the memory and break the batches (ADR 0072).
- **Whose it is.** A texture that two share cannot be destroyed by either.
- **The same code in every game.** Orbit's and Blink's functions that load and destroy a table of
  sounds are equal; from a PNG file to a texture the way is in the sandbox, for Seedling to copy.

## Options
**A. What the game holds**
1. A handle for any asset, `rb_asset`, turned into a texture or a sound where it is used — one type
   for all; a conversion at every use, and the compiler no longer tells a sound from an image.
2. The handles that exist, `rb_texture` and `rb_sound` — nothing changes in drawing and playing; a
   function per kind of asset.
3. A handle with its type, but not the renderer's (`rb_texture_asset`) — what the large engines have,
   whose image and GPU resource live apart (streaming, a thread that renders); for us two handles
   that say the same.

**B. Where what is loaded is remembered**
1. A module above the renderer and the audio — one place that knows what is loaded.
2. The renderer and the audio, each its own files — no new module; the same rule written twice.

**C. When an asset is freed**
1. At the end of the run — nothing to free, nothing to get wrong; not enough for a game of many
   levels.
2. With its last user, counted — as early as can be; in C each release is written by hand: one
   forgotten is a leak, one too many takes the asset from who uses it.
3. By groups ("level 1"), given back at once, as an arena — one release a level; no game has levels
   yet.

## Decision
**A2, B1, C1.**

- **`rb_assets`** (`<reborn/asset/assets.h>`), from `rb_app_get_assets`. `rb_assets_load_texture` and
  `rb_assets_load_sound` take a path in the game's assets and give the handle: the same for the same
  file. An image asked with another filter is another texture.
- **`rb_texture` is already apart from the GPU's image:** a number that the renderer turns into a
  slot. The content of a slot can change under the same handle, for hot reload or to unload what is
  not drawn: A3 would add nothing.
- **The layer:** `asset` is beside `ui`, above `text`, whose fonts may come from files one day.
- **A file that fails** is logged and gives a zero handle, as before; it is not remembered, so asking
  again tries again.
- **What the options would be, later:** each function takes a description, which may be NULL. The
  sound's has no field yet: it is declared and not defined, so that NULL is all it can be.
- **`assets.list`** and `rb_assets_get_infos`: what is loaded, its bytes, how many times it was asked
  for.
- **Found by comparing the paths,** one by one: 512 at most (the textures and the sounds there can
  be), at each request, which games make while they load. No hash map.
- **Not here:** fonts (the only one is in the engine), JSON files (read by one user each).

## Consequences
- Blink and Orbit have no more sounds to destroy. `rb_sound_load` and `rb_texture_create` stay, for
  what is not a game's asset or lives less than the run.
- **Groups come with Hollow,** as a field of the descriptions whose zero is "to the end of the run":
  the games of today will not change.
- **A path is compared as written:** `maps/../images/a.png` is another file than `images/a.png`. The
  maps name their images from their own folder (`../images/a.png`): whoever reads them will have to
  give the path from the assets' folder.
- `assets.list` tells about a hundred assets, then its reply is too long (16 KiB) and fails.
