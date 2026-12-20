# 0070 — A window has its program's icon

- **Status:** Accepted
- **Date:** 2026-12-20

## Context
An application's icon was in two places: drawn by its code for the window (ADR 0020), and in files for
Windows' executable and Linux's menu (ADR 0050). Blink and Orbit copied the same drawing code, a test
compared the copies, and Seedling would have started by writing it a third time. Now the engine reads
PNG files (ADR 0069): the files can be the only copy.

Each system has its own place for a program's icon. Windows keeps it in the executable, at eight
sizes. Linux's executables carry none: the menu reads a PNG file, and a window is given its pixels.

## Options
**A. Where a window's icon comes from**
1. The program's own, taken by the engine: on Windows from the executable, as SDL does; on Linux from
   a PNG file. No code in the games — a convention: the file has a fixed place; on Linux the desktop
   shrinks one image to the sizes it shows.
2. Each game loads PNG files with `rb_image_load` and gives them to the window — explicit; a file per
   size, the same code in every game, and Windows reads again what the executable holds.
3. The `.ico` file read on Linux too — every size sharp everywhere; a decoder more, and the menu still
   wants a PNG.

**B. `icons` and `icon_count` in `rb_window_desc`**
1. Removed: no one uses them any longer.
2. Kept, for a window whose icon is not the program's — more to maintain, with no user.

**C. Where the PNG file is**
1. `assets/icon.png`: the build and the packages already copy that folder — a few KB that Windows'
   packages do not use.
2. Beside the executable, as in the packages until now — a root of its own for files, and a copy rule.

## Decision
**A1, B1, C1.**

- **Windows:** the resource `reborn_add_windows_resources` puts in the executable, loaded at the sizes
  of the window's DPI.
- **Linux:** `icon.png` in the assets, one image up to 256x256, in `_NET_WM_ICON`. The menu's entry
  shows the same file.
- **Without an icon** the window has the system's, with no error; a damaged file is logged.
- **A game's files:** `icon/<name>.ico` and `assets/icon.png`, both asked for by `reborn_add_game`. The
  same picture twice, in the formats the two systems want: no test compares them.

## Consequences
- A new game has its icon by having the files. The drawing code, its tests and their support go.
- An icon can be drawn with any editor, and by hand at the small sizes of the `.ico`.
- A window cannot have an icon of its own; changing it while the program runs brings back images in
  the interface, when a game needs it.
- A menu entry added by an older package shows its icon as long as that package's folder is there.
