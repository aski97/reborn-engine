# Assets

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.5.0 (2026-12-21) |
| **Code** | `engine/include/reborn/asset/assets.h`, `engine/src/asset/assets.c`, `cmake/RebornAssets.cmake` |
| **ADRs** | [0074](../adr/0074-asset-manager.md), [0087](../adr/0087-a-font-from-an-image.md), [0092](../adr/0092-the-characters-of-a-font-from-an-image.md) |

## Summary
A game's images, sounds and fonts, each file loaded once whoever asks for it, and kept until the end
of the run. A farmer drawn by three parts of the game is one texture, and nobody has to know who
frees it.

## API
```c
rb_assets *assets = rb_app_get_assets(app);     /* in init: the first request reads the file */
rb_texture sheet = rb_assets_load_texture(assets, RB_STRING("images/town.png"), NULL);
rb_sound   click = rb_assets_load_sound(assets, RB_STRING("sounds/click.wav"), NULL);
rb_sound   song = rb_assets_load_sound(assets, RB_STRING("music/song.qoa"), NULL);
const rb_font *font = rb_assets_load_font(
    assets, RB_STRING("images/font.png"),
    &(rb_asset_font_desc){.baseline = 8, .space_width = 3, .spacing = 1, .line_gap = 1});
```
```cmake
reborn_add_assets(my_game assets)   # assets/ -> bin/assets/my_game/
```

## Spec
- **Loading** reads the file at once, on the main thread: in `init`, not during play. Asking again
  gives back the same asset. What each file may be: [images.md](images.md), [audio.md](audio.md),
  [font.md](font.md).
- **Paths** start from the game's asset folder ([files.md](files.md)) and are compared as written:
  the same file by two paths is loaded twice. So is an image asked for with another filter, or a font
  with another description.
- **Nothing to free:** the assets go with the run. None is destroyed by who asked for it, as others
  may be using it.
- **A file that cannot be loaded** is logged and gives a zero handle (NULL for a font), with which the
  game goes on: a plain rectangle, a silent sound, no text. Asking again tries again.
- **At most** `RB_ASSETS_MAX_COUNT` (512): the textures and the sounds there can be.
- **What is loaded:** `rb_assets_get_infos`, and the command `assets.list`
  ([commands.md](commands.md)): each file, its bytes, how many times it was asked for.
- What is not a game's file, or lives less than the run, has its own functions: `rb_texture_create`,
  `rb_sound_load`, `rb_font_create_builtin`.
- **Not yet:** groups freed before the end of the run (a level's), loading in the background, hot
  reload, archives.

## Design
```mermaid
flowchart LR
    G["game: rb_assets_load_texture(path)"] --> T{"in the table?"}
    T -- yes --> H["the same handle,<br/>one request more"]
    T -- no --> L["image, audio, text:<br/>read, decoded, uploaded"]
    L --> E["a new entry: a copy of the path"] --> H
```
- One table, searched by comparing the paths one by one: a game asks while it loads, not at each
  frame.
- The textures are the renderer's and the sounds the audio's; only the fonts are the manager's own.
  At the end of the run it forgets the first two, which their systems free all together: a texture
  destroyed alone waits for the GPU.
- The table and its copies of the paths are under `RB_MEMORY_TAG_ASSET`; what is loaded is under the
  tag of who loads it.

## History
| Version | What it brought |
|---|---|
| v0.5.0 | Textures, sounds and fonts loaded once; `assets.list` |
