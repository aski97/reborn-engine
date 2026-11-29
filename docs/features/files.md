# Files and assets

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.0 (2026-11-28) |
| **Updated** | v0.3.0 (2026-11-29) |
| **Code** | `engine/include/reborn/file.h`, `engine/src/file/`, `engine/src/platform/*/…_file.c`, `cmake/RebornAssets.cmake` |
| **ADRs** | [0032](../adr/0032-files-and-assets.md) |

## Summary
Whole files read into memory and written in one step, with UTF-8 paths on every system. A game's
assets (sounds, images, levels) live next to its executable and are found from there, wherever
the game is started from; the paths a user types stay relative to where the user is.

## Spec
- **Roots:** a path is relative to `RB_FILE_ROOT_CURRENT` (the default: the current directory,
  an absolute path used as is) or `RB_FILE_ROOT_ASSETS` (`<executable's folder>/assets/<its name
  without .exe>/`, found from the executable's path; the path must be relative: `/x`, `\x` and
  `C:x` are refused on both systems).
- **Read:** the whole file, followed by a `'\0'` not counted in `size`, aligned to 16, from the
  descriptor's allocator (the heap by default), under `RB_MEMORY_TAG_FILE` until freed. A
  regular file takes one allocation of its exact size; a file without one (a pipe) is read in
  chunks doubling from 64 KiB and fitted at the end. `max_size` refuses larger files.
- **Write:** to `<path>.tmp`, flushed and closed, then moved over `<path>`: the file is the old
  one or the new one, whole. On failure the temporary file is removed. The folder must exist.
  Not forced to the disk: a power cut may lose the new contents.
- **Paths:** UTF-8, `/` on both systems, at most `RB_FILE_PATH_MAX` (4096) bytes with the root.
  Windows converts them to UTF-16 for the `-W` functions; paths it returns come back with `/`.
  Linux passes the bytes on: a path that is not UTF-8 works there and fails on Windows.
- **Command line:** on Windows `rb_app_run` splits `GetCommandLineW` again when it gets main's
  own `argv`, so `--script` takes any path; another `argv` (a test's) is taken as UTF-8.
- **Errors:** logged with the full path and the reason (`errno`), false returned. Missing,
  unreadable and too large are not told apart.
- **Users:** the log file, `--script`, the PNG writer (`screen.capture`), the sandbox.
- **Not yet:** archives, hot reload, streaming and asynchronous reads, folders (create, list),
  roots for saves and settings.

## Design
```mermaid
flowchart LR
    G["game: rb_file_read(name, ASSETS)"] --> F["file.c<br/>root + path, read loop, temp + move"]
    U["log, --script, screen.capture<br/>CURRENT"] --> F
    F --> P["platform_os.h<br/>open, size, replace, remove,<br/>executable path, current dir"]
    P --> W["win32_file.c<br/>_wfopen, MoveFileExW<br/>(win32_utf8.c: UTF-8 ↔ UTF-16)"]
    P --> L["linux_file.c<br/>fopen, rename, /proc/self/exe"]
    B["build: reborn_add_assets"] --> A["bin/assets/&lt;exe&gt;/"]
    A -.-> G
```
- `file/file.c`: roots, path joining, the read loop (`rb_file_read_stream`, internal, tested with
  and without a size), the write through a temporary file.
- `platform/<os>/<os>_file.c`: C's stdio, opened with a UTF-8 path; the rest of the reading and
  writing is shared. On Windows also the command line in UTF-8 (`CommandLineToArgvW`, from
  shell32 opened for that call only: linked, it would load into every process).
- `cmake/RebornAssets.cmake`: `reborn_add_assets(<target> <folder>)` copies every file, sub-folders
  kept, into `<runtime output>/assets/<output name>/` when it changes, before the target builds.
  A file deleted from the folder stays in the output until a clean build.

## API
```c
rb_file_data sound;
rb_file_read_desc desc = {.root = RB_FILE_ROOT_ASSETS, .allocator = rb_app_allocator(app)};
if (rb_file_read("sounds/bounce.wav", &desc, &sound)) {
    /* sound.bytes, sound.size */
    rb_file_data_free(&sound);
}
rb_file_write("notes.txt", text, strlen(text), NULL);     /* NULL: every default */

char folder[RB_FILE_PATH_MAX];
rb_file_root_path(RB_FILE_ROOT_ASSETS, folder, sizeof(folder));   /* ".../bin/assets/orbit/" */
```
```cmake
reborn_add_assets(orbit assets)   # games/orbit/assets/ -> bin/assets/orbit/
```
At startup the engine logs both folders: `Folders: current C:/.../, assets C:/.../bin/assets/
sandbox/`. The sandbox's files hall (5.1) shows them, reads
`sandbox/assets/città.txt` from the asset folder and reads it again with F: edit the copy in
`bin/assets/sandbox/` and press F.

## Decisions
- Assets copied next to the executable, a folder per executable (ADR 0032, A1).
- A root in the request, the current directory by default (B2).
- C's stdio underneath, opened through the platform layer (C1).
- Writes through a temporary file and a move (D2).
- UTF-16 conversion in the platform layer, `argv` included (E1).
- Always `RB_MEMORY_TAG_FILE`: the bytes as read, until whoever decodes them frees them.

## Future work
- Flushing to the disk (`fsync`), with save games.
- Roots for saves and settings (`%APPDATA%`, `~/.local/share`), when a game saves.
- Missing, unreadable and too large told apart (the backlog's error codes).
- Archives for release packaging; streaming and asynchronous reads on the OS's own calls.

## History
| Version | Date | Change |
|---|---|---|
| v0.3.0 | 2026-11-28 | First version: read and write whole files, roots, UTF-8 paths and `argv` on Windows, `reborn_add_assets`; the log, `--script` and the PNG writer moved to it; the sandbox's files panel |
| v0.3.0 | 2026-11-29 | The sandbox's files panel becomes a hall of the gallery (ADR 0034) |
