# Files

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.0 (2026-11-28) |
| **Code** | `engine/include/reborn/core/file.h`, `engine/src/core/file/`, `engine/src/core/os/*/…_file.c`, `cmake/RebornAssets.cmake` |
| **ADRs** | [0032](../adr/0032-files-and-assets.md), [0046](../adr/0046-saves-folder-and-durable-writes.md), [0077](../adr/0077-files-written-in-the-background.md), [0094](../adr/0094-the-outcome-of-a-files-last-write.md) |

## Summary
Whole files read into memory and written in one step, with UTF-8 paths on every system. A game's
assets live next to its executable and are found from there, wherever the game is started from; the
paths a user types stay relative to where the user is. A game's saves go to the player's own folder,
written so that neither a crash nor a power cut leaves a broken file, and in the background, so that
the game does not wait for the disk.

A game's images, sounds and fonts come through the [asset manager](assets.md); these functions are for
its other files: levels, numbers, saves.

## API
```c
rb_file_data level;
rb_file_read_desc desc = {.root = RB_FILE_ROOT_ASSETS, .allocator = rb_app_get_allocator(app)};
if (rb_file_read(RB_STRING("levels/1.txt"), &desc, &level)) {
    /* level.bytes, level.size */
    rb_file_data_free(&level);
}
rb_string text = RB_STRING("hello");
rb_file_write(RB_STRING("notes.txt"), text.data, text.length, NULL);   /* NULL: every default */

char      path[RB_FILE_PATH_MAX];
/* ".../bin/assets/orbit/" */
rb_string folder = rb_file_root_path(RB_FILE_ROOT_ASSETS, path, sizeof(path));

/* A save: the folder is created on the first write; before it, the read finds nothing. */
rb_file_write(RB_STRING("best.json"), text.data, text.length,
              &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES, .background = true});
if (rb_file_get_write_state(RB_STRING("best.json"), RB_FILE_ROOT_SAVES) == RB_FILE_WRITE_FAILED) {
    /* some frames later: the player should know */
}
rb_file_data      save;
rb_file_read_desc save_desc = {.root = RB_FILE_ROOT_SAVES, .optional = true};
if (rb_file_read(RB_STRING("best.json"), &save_desc, &save) && save.bytes != NULL) {
    rb_string saved = rb_file_data_get_text(&save);       /* until the free */
    rb_file_data_free(&save);
}
```
```cmake
reborn_add_assets(sandbox assets)   # sandbox/assets/ -> bin/assets/sandbox/
```
At startup the engine logs the three folders: `Folders: current C:/.../, assets C:/.../bin/
assets/sandbox/, saves C:/Users/<name>/AppData/Roaming/reborn/sandbox/`.

## Spec
- **Roots:** a path is relative to `RB_FILE_ROOT_CURRENT` (the default: the current directory,
  an absolute path used as is) or `RB_FILE_ROOT_ASSETS` (`<executable's folder>/assets/<its name
  without .exe>/`, found from the executable's path) or `RB_FILE_ROOT_SAVES`
  (`<user data>/reborn/<its name>/`: user data is the Roaming AppData known folder on Windows,
  `$XDG_DATA_HOME` when absolute or else `~/.local/share` on Linux; `--save-dir <folder>`
  replaces it for a run, made absolute against the current directory at startup). Under the
  assets and saves roots the path must be relative: `/x`, `\x` and `C:x` are refused on both
  systems.
- **Read:** the whole file, aligned to 16, from the descriptor's allocator (the heap by default),
  under `RB_MEMORY_TAG_FILE` until freed; `rb_file_data_get_text` gives it as a text. A regular file
  takes one allocation of its exact size; a file without one (a pipe) is read in chunks doubling
  from 64 KiB and fitted at the end. `max_size` refuses larger files. With `optional`, a missing
  file (or folder on its path) reads as nothing: true, `bytes` NULL, logged at debug; a save before
  the first one.
- **Write:** to a temporary file, forced to the disk, then moved over `<path>`: the file is the old
  one or the new one, whole, after a crash or a power cut. The folder must exist, except under the
  saves root, where the missing ones are created. Measured on Windows: about 10 ms for a few bytes,
  in some runs over 100 ms: during play, in the background.
- **In the background:** the call copies the bytes and returns; a thread writes the files in the order
  asked for. Its `true` means accepted: how the write went is told by `rb_file_get_write_state`. A
  read, or a write not in the background, waits for those queued first; `rb_app_run` writes them all
  before it returns. A crash loses what was still waiting, never the file it was to replace. Eight
  files at most wait: one more waits for the oldest.
- **Paths:** UTF-8, `/` on both systems, shorter than `RB_FILE_PATH_MAX` (4096) bytes with the root;
  one that holds a zero byte is refused. Windows converts them to UTF-16 for the `-W` functions;
  paths it returns come back with `/`. Linux passes the bytes on: a path that is not UTF-8 works
  there and fails on Windows.
- **Errors:** logged with the full path and the reason (`errno`), false returned. Missing,
  unreadable and too large are not told apart.
- **Not yet:** archives, hot reload, streaming and reads in the background, listing a folder, a root
  for settings (`~/.config`), writes that skip the flush.

## Design
```mermaid
flowchart LR
    G["game: rb_file_read(name, ASSETS)"] --> F["file.c<br/>root + path, read loop, temp + move"]
    U["log, --script, screen.capture<br/>CURRENT"] --> F
    F -- "background" --> Q["file_writer.c<br/>a copy in a queue of 8,<br/>the thread files"]
    Q --> P
    F --> P["core/os/os_file.h<br/>open, size, replace, remove,<br/>executable path, current dir"]
    P --> W["win32_file.c<br/>_wfopen, FlushFileBuffers, MoveFileExW,<br/>SHGetKnownFolderPath<br/>(win32_utf8.c: UTF-8 ↔ UTF-16)"]
    P --> L["linux_file.c<br/>fopen, fsync, rename, mkdir,<br/>/proc/self/exe, XDG_DATA_HOME"]
    B["build: reborn_add_assets"] --> A["bin/assets/&lt;exe&gt;/"]
    A -.-> G
```
- `core/file/file.c`: roots, path joining, the read loop (`rb_file_read_stream`, internal, tested
  with and without a size), the write through a temporary file, the saves folder and its override
  (`rb_file_set_saves_dir`, internal, called by the app for `--save-dir`).
- The write: `<path>.tmp`, flushed (`FlushFileBuffers`, `fsync`) and closed, then the move, flushed
  too (`MOVEFILE_WRITE_THROUGH`; on Linux the folder, and a file system that refuses is logged at
  debug). On Windows the move is tried again for up to 250 ms while another program holds the file,
  as an antivirus may with one just written (measured: up to 1 write in 100 refused, for 5-35 ms).
  On failure the temporary file is removed. Folders created are 0700 on Linux.
- `core/file/file_writer.c`: a fixed queue between the main thread and the writer, started by the
  first such write. Two semaphores ([threads.md](threads.md)) pass its slots from one to the other and
  back. Without the thread, or memory for the copy, the call writes the file itself.
- `rb_file_prepare_path` (internal): the full path of a file kept open and appended to, its folders
  created; the log's, in `logs/` under the saves root (ADR 0050).
- The saves are the player's: tests move the root under the build folder, and scripts or agents
  that play start the game with `--save-dir`.
- `core/os/<os>/<os>_file.c`: C's stdio, opened with a UTF-8 path; the rest of the reading and
  writing is shared. On Windows also the command line in UTF-8 (`CommandLineToArgvW`) and the user
  data folder (`SHGetKnownFolderPath`), both from shell32 opened for that call only: linked, it
  would load into every process.
- `cmake/RebornAssets.cmake`: `reborn_add_assets(<target> <folder>)` copies every file, sub-folders
  kept, into `<runtime output>/assets/<output name>/` when it changes, before the target builds.
  A file deleted from the folder stays in the output until a clean build.
- **Command line:** on Windows `rb_app_run` splits `GetCommandLineW` again when it gets main's
  own `argv`, so `--script` takes any path; another `argv` (a test's) is taken as UTF-8.

## History
| Version | What it brought |
|---|---|
| v0.3.0 | Whole files read and written, the roots, UTF-8 paths, `reborn_add_assets` |
| v0.3.2 | The saves' folder, `--save-dir`, writes forced to the disk, `optional` reads |
| v0.4.0 | Windows: a write waits for a program that holds the file for a moment; `rb_file_data_get_text`, and no zero after the contents |
| v0.5.0 | Writes in the `background`; how the last write of a file went |
