# 0032 — Files and the games' assets

- **Status:** Accepted
- **Changed by:** [0046](0046-saves-folder-and-durable-writes.md) (writes are forced to the disk);
  [0050](0050-game-packages.md) (the log goes beside the saves);
  [0068](0068-strings.md) (a file's bytes are no longer followed by a `'\0'`);
  [0076](0076-the-log-read-afterwards.md) (C1: on Windows a file is opened with `CreateFileW`, so that
  it can be renamed while open)
- **Date:** 2026-11-28

## Context
Orbit's sounds will be the engine's first assets: data files a game loads (sounds, images,
levels). ADR 0014 (D1) left where they live to the first game that has any. Three places already
use files, each with its own `fopen`: the log (written line by line), `--script` (read whole) and
`screen.capture` (a PNG written whole). With assets, three problems become real:
- **Relative to what.** A relative path is resolved against the process's current directory,
  which depends on how it was started: `./build/debug/bin/orbit` from the repository root, a
  double click in the file manager (the executable's folder), a debugger (its working folder).
  Assets must be found wherever the game is launched from; the paths a user types (`--script`,
  `screen.capture`, the log file) must stay relative to where the user is.
- **Non-ASCII paths on Windows.** `fopen` reads its path in the ANSI code page, the engine's
  strings are UTF-8: `città.png` becomes `cittÃ .png`, a path outside the code page fails.
  `argv` arrives in the code page too, so `--script città.txt` works today only because both sides
  use the same code page: converting paths from UTF-8 alone would break it.
- **Half-written files.** A crash or a full disk during a write leaves a truncated file, and the
  old contents are already gone. The PNG writer removes a file it failed to write; a crash still
  leaves one, and a save game would be lost.

## Options
**A. Where assets live and how they reach the executable**
1. `games/<name>/assets/`, copied by the build into `bin/assets/<executable>/` — the same
   layout in debug, release and a shipped folder; a changed file is copied again by the next
   build, nothing is recompiled. An edited sound needs a build; a deleted file stays in `bin/`
   until a clean build.
2. Read from the source tree while developing (an absolute path compiled in), copied only to
   ship — edits show at once; the debug executable depends on where the repository is and behaves
   unlike a shipped one.
3. Embedded in the executable, as the shaders are (ADR 0015) — nothing to find; every change
   recompiles and relinks, the executable grows, music and sprite sheets do not fit.
4. One archive per game (`orbit.pak`) — one file to ship, quick to open; needs a format and a
   packing tool: release packaging.

**B. How a game names an asset**
1. The engine returns the asset folder, the game joins the strings — every game repeats the join
   and its buffers.
2. A root in the request (`.root = RB_FILE_ROOT_ASSETS`), the path relative to it; the default
   root (zero) is the current directory, the path as given — new roots (saves, config) are new
   enum values; no configuration: the asset folder follows from the executable's path.
3. A prefix in the string (`"assets://bounce.wav"`, as Godot's `res://`) — one string carries the
   root, handy in level files and commands; parsed on every call, and on Windows a colon already
   names a drive (`C:foo`).
4. `chdir` to the executable's folder at startup — every relative path becomes the executable's;
   the user's paths (script, captures, log) would land there instead of where the user is.

**C. The layer underneath**
1. C's stdio: `_wfopen` on Windows, `fopen` on Linux, the rest shared — the log keeps its
   buffered `FILE *`; one code path to test.
2. The OS calls (`CreateFileW`/`ReadFile`, `open`/`read`) — the base for asynchronous reads and
   memory-mapped files (streamed music); two backends now for a need that does not exist yet.

**D. Writes**
1. Into the file, removed if writing fails (the PNG writer today) — a crash leaves a truncated
   file, the old one lost.
2. Into `<path>.tmp`, then renamed over the file (`rename`, `MoveFileExW`) — readers find the old
   file whole or the new one whole; a `.tmp` stays if the process is killed mid-write
   (overwritten by the next write).

**E. UTF-8 paths on Windows, `argv` included**
1. Converted to UTF-16 in the platform layer, as titles and library names are (ADR 0006, 0013);
   `rb_app_run` rebuilds `argv` from `GetCommandLineW` — every executable works however it is
   built; no game changes its `main`.
2. An application manifest with `activeCodePage` UTF-8 (Windows 10 1903+) — `fopen`, `argv` and
   every `-A` function take UTF-8 with no code; every executable must embed it (games, sandbox,
   tests, `reborn-cmd`), one that does not breaks silently; untried with our toolchain.
3. Paths converted, `argv` left as it is until the engine provides the entry point (backlog) —
   `--script` with a non-ASCII path stops working.

## Decision
**A1, B2, C1, D2, E1.**
- **Layout:** a game's assets in `games/<name>/assets/`, the sandbox's in `sandbox/assets/`.
  `reborn_add_assets(<target> <folder>)` (`cmake/RebornAssets.cmake`) copies every file under the
  folder, sub-folders kept, to `<runtime output dir>/assets/<target's output name>/` when it
  changes, before the target builds. A folder per executable: they all share `bin/`, and two
  games may both have a `click.wav`.
- **`reborn/file.h`:** `rb_file_read` reads a whole file into memory and `rb_file_write` writes
  one, each with a descriptor whose fields default to zero (NULL: every default):
  - `root`: `RB_FILE_ROOT_CURRENT` (0, the current directory: the path as given, absolute or
    relative) or `RB_FILE_ROOT_ASSETS` (`<executable's folder>/assets/<executable's name>/`,
    without `.exe`: the name CMake gives the target's output). Under the asset root the path must be relative (an absolute one is
    refused, logged).
  - reads: `allocator` (default the heap) and `max_size` (0: no limit). The bytes are followed by
    a `'\0'` not counted in the size, so text reads as a C string; aligned to 16 bytes, so a
    decoder can read 16-bit samples in place. Always tagged `RB_MEMORY_TAG_FILE`, a new tag: the
    bytes as read, until whoever decodes them frees them. `rb_file_data` keeps its allocator, so
    `rb_file_data_free` takes only the data.
  - The size is asked first (`fstat`), so a regular file takes one allocation of its exact size;
    a file that has none (a pipe) is read in growing chunks.
  - `rb_file_root_path` writes a root's absolute folder, `/`-separated and ending with `/` (the
    current directory too), for logs and the sandbox.
  - Paths are UTF-8; `/` works on both systems. Failures are logged and return false; missing,
    unreadable and too large are not told apart yet (the backlog's error codes).
- **Platform layer** (`platform_os.h`, `win32_file.c`, `linux_file.c`): open a `FILE *` from a
  UTF-8 path, replace a file with another, remove one, the executable's path, the current
  directory, the arguments in UTF-8. On Windows paths go to UTF-16 and the `-W` functions,
  `\` comes back as `/`. Paths up to `RB_FILE_PATH_MAX` (4096) bytes.
- **`argv` on Windows:** when the `argv` given to `rb_app_run` is the C runtime's own (`__argv`,
  what `main` received), the engine splits `GetCommandLineW` with `CommandLineToArgvW` and uses
  its UTF-8 copy; any other `argv` (a test's) is taken as UTF-8, as is. shell32, which has
  `CommandLineToArgvW`, is opened for that call (ADR 0013's library loading), not linked: a
  linked DLL is loaded into every process at startup with all it imports, tests included. Linux passes `argv` on
  unchanged. This takes the "argv in UTF-8" part out of the engine-provided entry point.
- **Writes:** `<path>.tmp`, flushed and closed, then moved over `<path>`; on failure the temporary
  file is removed and the old file is untouched. Nothing is forced to the disk (`fsync`): a crash
  of the process cannot leave a half file, a power cut still may lose the new contents. Flushing
  to the disk comes with save games.
- **Migrated:** the log opens its file through the platform layer; `--script` reads with
  `rb_file_read` (its limit as `max_size`, freed when the commands stop); the PNG writer writes
  with `rb_file_write`. Their paths stay relative to the current directory.
- **Sandbox:** a "Files" panel: the asset and current folders, the text of
  `sandbox/assets/città.txt` read from the asset folder (the accented name proves the UTF-8 path),
  its size, a key to read it again from the disk; a file that cannot be read is shown in red.

## Consequences
- A game finds its assets wherever it is launched from, and names them with a path relative to
  its asset folder.
- Paths with any character work on both systems, the command line's too.
- A file written by the engine is either the old one or the new one, never a half.
- Assets are files next to the executable: a shipped game copies `bin/assets/<game>/` along with
  it. Packing them into an archive, hot reload and streaming are later steps; the read function
  stays the same for its callers.
- A deleted asset stays in `bin/` until a clean build.
