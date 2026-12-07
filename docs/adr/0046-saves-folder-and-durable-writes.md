# 0046 — The saves folder and writes that survive a power cut

- **Status:** Accepted
- **Date:** 2026-12-07

## Context
Blink forgets everything when it closes: the best score and, next, the coins live only in memory.
Keeping them means a file, and a file of the player's raises problems the assets did not
(ADR 0032):
- **Where.** Beside the executable does not work: an installed game sits in `Program Files`,
  where a user cannot write since Windows Vista, and two users of one PC must not share a best
  score. Each system gives each user a folder for the programs' data.
- **A power cut.** `rb_file_write` already writes a temporary file and moves it over the old one,
  so a crash of the process leaves the old file or the new one, whole. The OS still keeps written
  bytes in memory for seconds before they reach the disk; the move may reach it first. In 2009
  ext4's delayed allocation showed it: after a crash of the system, programs that saved this way
  (KDE's and GNOME's settings) found their files empty. The data must be forced to the disk
  before the move.
- **The first run.** No save exists yet: reading it fails, and today a failed read is an error in
  the log.
- **Tests and agents.** Scripts and agents play the games too: they must never touch the player's
  saves.

What a save contains and in which format is another decision (its own ADR). This one is the layer
underneath: where the files go and how they are written.

## Options
**A. The folder**
1. Windows `%APPDATA%` (Roaming), Linux `$XDG_DATA_HOME` or `~/.local/share` — the user's data,
   following them across PCs on a domain with roaming profiles; SDL's `SDL_GetPrefPath`, Godot,
   Minecraft. Caches (Vulkan's pipeline cache, one day) go to `%LOCALAPPDATA%` and `~/.cache`:
   the same split as XDG's.
2. `%LOCALAPPDATA%` — this machine only (Unity's `LocalLow`, Unreal); a roaming user loses the
   saves on another PC, and saves and caches share a folder.
3. `Saved Games` (`FOLDERID_SavedGames`) — meant for it since Vista, used by few.
4. `Documents\My Games` — common in large games; OneDrive syncs `Documents` and may hold a file
   locked while the game writes it.

**B. Forcing writes to the disk (`fsync`, `FlushFileBuffers`)**
1. Every `rb_file_write` — one rule; writes are rare (saves, captures), and costing a few
   milliseconds is cheap. A writer of many files (a tool baking assets) will want to opt out:
   a descriptor field whose zero keeps the safe default, added then without touching any caller.
2. A field asking for it — the default is the unsafe one, and every save must remember it.
3. By root (only the saves') — a hidden link between where a file goes and how it is written.

**C. The folders a save needs**
1. Created by `rb_file_write` under the saves root only — the root (`reborn/<game>/`) and its
   sub-folders are the engine's to make; under the current directory a mistyped folder still
   fails (ADR 0032).
2. Created under every root — one rule, but a typo in `screen.capture shots/x.png` silently
   makes a folder tree.
3. A public `rb_file_make_dir` — every game calls it before its first save.

**D. Keeping tests and agents away from the player's saves**
1. `--save-dir <folder>`, an engine option that replaces the saves root for the run.
2. An environment variable — invisible in a copied command line.
3. Nothing: no test saves; Blink's best score would go untested.

**E. A save that does not exist yet**
1. `optional` in `rb_file_read_desc`: a missing file reads as nothing (true, `bytes` NULL),
   logged at debug; any other failure is still an error. The descriptor grows by a field that
   defaults to zero.
2. `rb_file_exists` before the read — two calls, and the file may vanish between them.
3. Error codes from `rb_file_read` — the backlog's larger change, for one case.

## Decision
**A1, B1, C1, D1, E1.**
- **`RB_FILE_ROOT_SAVES`:** `<user data>/reborn/<executable's name>/`, the name as for the asset
  root (without `.exe`), `reborn/` so a game called "blink" does not meet another program's folder.
  User data: `SHGetKnownFolderPath(FOLDERID_RoamingAppData)` on Windows, from shell32 opened for
  that call (as `CommandLineToArgvW`: linked, it would load into every process); on Linux
  `$XDG_DATA_HOME` when set and absolute (the XDG spec ignores a relative one), else
  `$HOME/.local/share`, else the home directory from the user database. Paths must be relative.
- **`--save-dir <folder>`:** replaces the saves root for the run, made absolute against the
  current directory when it starts. The startup log line `Folders:` names the saves folder too.
- **Writes:** the temporary file is flushed to the disk before the move; the move is written
  through on Windows (`MOVEFILE_WRITE_THROUGH`) and its folder flushed on Linux (the move is a
  change of the folder). A folder that refuses to be flushed (some network or WSL file systems)
  is logged at debug and not an error: the file's bytes are already on the disk.
- **Folders:** a write under the saves root that finds its folder missing creates every folder of
  its path (0700 on Linux, as XDG asks for user data), then opens the file again.
- **`optional`:** a missing file, or a missing folder on its path, reads as nothing.
- **Sandbox:** a saves hall (5.6): the saves folder, a count the sandbox keeps there across runs,
  one more at each click on the hall, how long the last write and the slowest took.

## Consequences
- A game saves with `rb_file_write("best.json", ..., &(rb_file_write_desc){.root =
  RB_FILE_ROOT_SAVES})` and reads with `.optional = true`; the folder exists when needed.
- Every write is slower by the flush, and by more than expected. Measured on the owner's Windows
  PC (an SSD), a few bytes: 7–10 ms most of the time, the flush about 7 of them; in some runs every
  write took 60–170 ms, the flush and the written-through move tens of ms each (the cause was not
  found: other work on the disk, an antivirus scanning new files). A save during play could hold a
  frame for that long: games save between games (a game over, a menu); writes on another thread
  come when a game saves while it runs. Writers of many files get an opt-out when one appears.
- The log and settings will want their folders next to the saves (`~/.config` for settings on
  Linux): new roots, with the games that need them.
