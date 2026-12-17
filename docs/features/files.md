# Files and assets

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.0 (2026-11-28) |
| **Updated** | v0.4.0 (2026-12-14) |
| **Code** | `engine/include/reborn/core/file.h`, `engine/src/core/file/`, `engine/src/core/os/*/…_file.c`, `cmake/RebornAssets.cmake` |
| **ADRs** | [0032](../adr/0032-files-and-assets.md), [0046](../adr/0046-saves-folder-and-durable-writes.md) |

## Summary
Whole files read into memory and written in one step, with UTF-8 paths on every system. A game's
assets (sounds, images, levels) live next to its executable and are found from there, wherever
the game is started from; the paths a user types stay relative to where the user is. A game's
saves go to the player's own folder, written so that neither a crash nor a power cut leaves a
broken file.

## Spec
- **Roots:** a path is relative to `RB_FILE_ROOT_CURRENT` (the default: the current directory,
  an absolute path used as is) or `RB_FILE_ROOT_ASSETS` (`<executable's folder>/assets/<its name
  without .exe>/`, found from the executable's path) or `RB_FILE_ROOT_SAVES`
  (`<user data>/reborn/<its name>/`: user data is the Roaming AppData known folder on Windows,
  `$XDG_DATA_HOME` when absolute or else `~/.local/share` on Linux; `--save-dir <folder>`
  replaces it for a run, made absolute against the current directory at startup). Under the
  assets and saves roots the path must be relative: `/x`, `\x` and `C:x` are refused on both
  systems.
- **Read:** the whole file, followed by a `'\0'` not counted in `size`, aligned to 16, from the
  descriptor's allocator (the heap by default), under `RB_MEMORY_TAG_FILE` until freed. A
  regular file takes one allocation of its exact size; a file without one (a pipe) is read in
  chunks doubling from 64 KiB and fitted at the end. `max_size` refuses larger files. With
  `optional`, a missing file (or folder on its path) reads as nothing: true, `bytes` NULL,
  logged at debug; a save before the first one.
- **Write:** to `<path>.tmp`, forced to the disk (`FlushFileBuffers`, `fsync`) and closed, then
  moved over `<path>`, the move forced to the disk too (`MOVEFILE_WRITE_THROUGH`; on Linux the
  folder is flushed, a file system that refuses is logged at debug): the file is the old one or
  the new one, whole, after a crash or a power cut. On Windows the move is tried again for up to
  250 ms while another program holds the file, as an antivirus may with one just written (measured:
  up to 1 write in 100 refused, for 5-35 ms). On failure the temporary file is removed. The
  folder must exist, except under the saves root, where a missing folder is created with every
  folder above it (0700 on Linux). Measured on Windows: about 10 ms for a few bytes, in some runs
  over 100 ms (ADR 0046): not during play.
- **Paths:** UTF-8, `/` on both systems, at most `RB_FILE_PATH_MAX` (4096) bytes with the root.
  Windows converts them to UTF-16 for the `-W` functions; paths it returns come back with `/`.
  Linux passes the bytes on: a path that is not UTF-8 works there and fails on Windows.
- **Command line:** on Windows `rb_app_run` splits `GetCommandLineW` again when it gets main's
  own `argv`, so `--script` takes any path; another `argv` (a test's) is taken as UTF-8.
- **Errors:** logged with the full path and the reason (`errno`), false returned. Missing,
  unreadable and too large are not told apart.
- **Users:** the log file, `--script`, the PNG writer (`screen.capture`), the sandbox.
- **Not yet:** archives, hot reload, streaming and asynchronous reads and writes, listing a
  folder, a root for settings (`~/.config`), writes that skip the flush.

## Design
```mermaid
flowchart LR
    G["game: rb_file_read(name, ASSETS)"] --> F["file.c<br/>root + path, read loop, temp + move"]
    U["log, --script, screen.capture<br/>CURRENT"] --> F
    F --> P["core/os/os_file.h<br/>open, size, replace, remove,<br/>executable path, current dir"]
    P --> W["win32_file.c<br/>_wfopen, FlushFileBuffers, MoveFileExW,<br/>SHGetKnownFolderPath<br/>(win32_utf8.c: UTF-8 ↔ UTF-16)"]
    P --> L["linux_file.c<br/>fopen, fsync, rename, mkdir,<br/>/proc/self/exe, XDG_DATA_HOME"]
    B["build: reborn_add_assets"] --> A["bin/assets/&lt;exe&gt;/"]
    A -.-> G
```
- `core/file/file.c`: roots, path joining, the read loop (`rb_file_read_stream`, internal, tested
  with and without a size), the write through a temporary file, the saves folder and its override
  (`rb_file_set_saves_dir`, internal, called by the app for `--save-dir`).
- `rb_file_prepare_path` (internal): the full path of a file kept open and appended to, its folders
  created; the log's, in `logs/` under the saves root (ADR 0050).
- The saves are the player's: tests move the root under the build folder, and scripts or agents
  that play start the game with `--save-dir`.
- `platform/<os>/<os>_file.c`: C's stdio, opened with a UTF-8 path; the rest of the reading and
  writing is shared. On Windows also the command line in UTF-8 (`CommandLineToArgvW`) and the
  user data folder (`SHGetKnownFolderPath`), both from shell32 opened for that call only: linked,
  it would load into every process.
- `cmake/RebornAssets.cmake`: `reborn_add_assets(<target> <folder>)` copies every file, sub-folders
  kept, into `<runtime output>/assets/<output name>/` when it changes, before the target builds.
  A file deleted from the folder stays in the output until a clean build.

## API
```c
rb_file_data sound;
rb_file_read_desc desc = {.root = RB_FILE_ROOT_ASSETS, .allocator = rb_app_get_allocator(app)};
if (rb_file_read("sounds/bounce.wav", &desc, &sound)) {
    /* sound.bytes, sound.size */
    rb_file_data_free(&sound);
}
rb_file_write("notes.txt", text, strlen(text), NULL);     /* NULL: every default */

char folder[RB_FILE_PATH_MAX];
rb_file_root_path(RB_FILE_ROOT_ASSETS, folder, sizeof(folder));   /* ".../bin/assets/orbit/" */

/* A save: the folder is created on the first write; before it, the read finds nothing. */
rb_file_write("best.json", text, length, &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES});
rb_file_data      save;
rb_file_read_desc desc = {.root = RB_FILE_ROOT_SAVES, .optional = true};
if (rb_file_read("best.json", &desc, &save) && save.bytes != NULL) {
    /* save.bytes */
    rb_file_data_free(&save);
}
```
```cmake
reborn_add_assets(sandbox assets)   # sandbox/assets/ -> bin/assets/sandbox/
```
At startup the engine logs the three folders: `Folders: current C:/.../, assets C:/.../bin/
assets/sandbox/, saves C:/Users/<name>/AppData/Roaming/reborn/sandbox/`. The sandbox's files
hall (5.1) shows the first two, reads `sandbox/assets/città.txt` from the asset folder and reads
it again with F: edit the copy in `bin/assets/sandbox/` and press F. The saves hall (5.6) shows
the saves folder and a count kept there across runs: each click on the hall saves one more and
shows how long the write took.

## Decisions
- Assets copied next to the executable, a folder per executable (ADR 0032, A1).
- A root in the request, the current directory by default (B2).
- C's stdio underneath, opened through `core/os/` (C1).
- Writes through a temporary file and a move (D2).
- UTF-16 conversion in `core/os/`, `argv` included (E1).
- Always `RB_MEMORY_TAG_FILE`: the bytes as read, until whoever decodes them frees them.
- Saves in the Roaming AppData folder and `~/.local/share`, under `reborn/<game>/` (ADR 0046, A1).
- Every write forced to the disk, the move included (B1).
- The saves root creates its folders; the others do not (C1).
- `--save-dir` keeps tests and agents away from the player's saves (D1).
- `optional`: a missing save reads as nothing (E1).

## Future work
- Writes on another thread, when a game saves while it runs (the flush may take over 100 ms).
- Writes that skip the flush, when a tool writes many files.
- A root for settings (`~/.config` on Linux), when a game has settings.
- Missing, unreadable and too large told apart (the backlog's error codes).
- Archives for release packaging; streaming and asynchronous reads on the OS's own calls.

## History
| Version | Date | Change |
|---|---|---|
| v0.3.0 | 2026-11-28 | First version: read and write whole files, roots, UTF-8 paths and `argv` on Windows, `reborn_add_assets`; the log, `--script` and the PNG writer moved to it; the sandbox's files panel |
| v0.3.0 | 2026-11-29 | The sandbox's files panel becomes a hall of the gallery (ADR 0034) |
| v0.3.2 | 2026-12-07 | The saves root and `--save-dir`, every write forced to the disk, a save's folders created, `optional` reads; the sandbox's saves hall (ADR 0046) |
| v0.3.2 | 2026-12-12 | The log in `logs/` under the saves root (ADR 0050) |
| v0.4.0 | 2026-12-14 | Windows: a write waits for a program that holds the file for a moment |
