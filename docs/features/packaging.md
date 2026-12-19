# Packaging

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.2 (2026-12-08) |
| **Updated** | v0.4.0 (2026-12-14) |
| **Code** | `cmake/RebornGame.cmake`, `cmake/RebornPackage.cmake`, `cmake/RebornWindowsResources.cmake`, `cmake/RebornWindowsConsole.cmake`, `cmake/app.rc.in`, `cmake/add-to-menu.sh.in`, `CMakeLists.txt` (C runtime, packages), `CMakePresets.json`, `games/<name>/package/`, `games/<name>/icon/`, `docker/linux-package.Dockerfile`, `docker/build-packages.sh`, `scripts/linux-package.*`, `scripts/release-notes.sh`, `.github/workflows/ci.yml` |
| **ADRs** | [0050](../adr/0050-game-packages.md), [0054](../adr/0054-continuous-integration.md) (releases), [0060](../adr/0060-a-game-declared-once.md) (the game's declaration) |

## Summary
Each game becomes one archive a player downloads, extracts anywhere and runs, with nothing to
install: the executable with its icon, its assets, a README for the player, the credits and the
license. Built by CMake's install rules and CPack.

## Spec
- One archive per game: `<game>-<version>-windows-x64.zip`, `<game>-<version>-linux-x64.tar.gz`,
  holding one folder of the same name laid out as `bin/` (ADR 0032 finds the assets the same way):
  ```
  blink-0.3.2-windows-x64/
      blink.exe
      assets/blink/sounds/...
      README.txt      for the player: start, controls, requirements, saves
      CREDITS.md
      LICENSE
      add-to-menu.sh  Linux only: puts the game in the applications menu
      blink.png       Linux only: the icon shown there
  ```
- The version is the repository's (`project(VERSION)`); the executable is stripped of symbols.
- Windows 10 or later, nothing to install: release builds carry the C runtime inside the
  executable ([build-system.md](build-system.md)).
- Linux: packages built on Ubuntu 22.04, so they need glibc 2.35 or later (Blink asks for 2.34 at
  most today); Xlib, a Vulkan loader and driver on the player's system, PulseAudio or PipeWire for
  sound (silent without).
- **Icon and version on Windows:** inside the executable, shown by Explorer, shortcuts and the
  taskbar; name and version in Properties > Details, the name in Task Manager. The games and the
  sandbox.
- **Applications menu on Linux:** `./add-to-menu.sh` adds the game for this user, with its name and
  icon; `--remove` takes it away. The entry holds the folder's path: to run again after moving the
  folder. A folder with `%` in its path is refused (GNOME would not find the game).
- **Started with a double click**, a game opens no console window on Windows (release builds). When
  it cannot start, an error box says why and where the log is. From a terminal it writes there as
  before, but the terminal does not wait for it.
- **The log** is in the player's folder, `logs/<game>.log.jsonl` beside the saves
  ([app.md](app.md)).
- **Releases:** every push builds the packages on both systems; a tag drafts the release on GitHub
  ([Releasing](#releasing)).
- Not yet: an installer.

## Design

```mermaid
flowchart LR
    G["games/&lt;name&gt;/CMakeLists.txt<br/>reborn_add_game"] -- install rules, component &lt;name&gt; --> C["CPack<br/>one archive per component"]
    C --> W["build/release/packages/<br/>&lt;name&gt;-&lt;version&gt;-windows-x64.zip"]
    S["scripts/linux-package.*"] -- docker run --> D["reborn-linux-package image<br/>Ubuntu 22.04, Clang 23"]
    D --> L["build/linux-packages/<br/>&lt;name&gt;-&lt;version&gt;-linux-x64.tar.gz"]
```

- `reborn_add_game` (`cmake/RebornGame.cmake`) declares a whole game: the executable, its tests and,
  through the functions below, its package.
- `reborn_add_assets` records the assets folder on the target; `reborn_add_game_package` installs
  it under `<package>/assets/<game>/`, with the executable, the README (renamed `README.txt`), the
  repository's `LICENSE` and the files after `FILES` at the top. A file after `FILES` inside the
  assets folder (the credits) is left out of `assets/`: it is at the top already.
- Every install rule writes under `<game>-<version>-<platform>/` and CPack adds no folder of its
  own (`CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY OFF`): CPack would name it after the project.
- `reborn_configure_packages()`, called last by the top-level `CMakeLists.txt`, sets CPack up:
  ZIP or TGZ, one archive per registered game (`CPACK_ARCHIVE_COMPONENT_INSTALL`), output in
  `build/<preset>/packages/`.
- `reborn_add_windows_resources` fills `cmake/app.rc.in` (icon, version block) and adds it to the
  target's sources: CMake compiles it with `llvm-rc`. The `.rc` depends on the `.ico` explicitly
  (`OBJECT_DEPENDS`): the resource compiler's scan does not follow it.
- `add-to-menu.sh` writes the whole menu entry: the name and the comment from the game's
  declaration, `Exec` and `Icon`, absolute and escaped as the standard asks, and `StartupWMClass`,
  the `WM_CLASS` the engine gives the game's windows ([platform.md](platform.md)).
- `tests/package/test_add_to_menu.sh`, a CTest test per package on Linux
  (`<game>_package.add_to_menu`), runs the configured script from a folder with a difficult name.
- `reborn_hide_console(<game>)` marks release builds as window programs (`WIN32_EXECUTABLE`) that
  still start from `main` (`/ENTRY:mainCRTStartup`). `rb_os_console_attach` joins the
  terminal's console; when there is none and the start fails, `app_failure.c` picks the reason from
  the log and `rb_os_show_error` shows it.
- The icon exists twice until the engine decodes images: in `icon/` and in the view's drawing
  function for the window. `rb_test_icon_files_check` (`tests/support/icon_files.h`,
  `reborn_add_icon_test` in CMake) fails when one changes alone.
- The Linux packaging image differs from the test image (`linux.Dockerfile`, Ubuntu 26.04) only
  where 22.04 falls short: CMake from Kitware's APT repository, `glslc` taken from LunarG's
  Vulkan SDK (`VULKAN_SDK_VERSION`), Vulkan headers 1.3.204. It builds only the games, without
  tests, sandbox or tools.

## API

```sh
cmake --preset release && cmake --build --preset release
cpack --preset release              # build/release/packages/<game>-<version>-<platform>.zip
./scripts/linux-package.ps1         # build/linux-packages/<game>-<version>-linux-x64.tar.gz
                                    # (linux-package.sh on Linux)
```

A game's `CMakeLists.txt`:

```cmake
reborn_add_game(blink
    NAME "Blink"                                  # RB_GAME_NAME in the code
    COMMENT "Click the square before it vanishes" # Linux's menu
    LAYERS src/blink_input.c ...                  # shared with the tests
    SOURCES src/blink_game.c src/main.c
    TESTS tests/test_blink_input.c ...            # rb_test_icon_files_check in one of them
)
```

The other files have a fixed place in the game's folder
([games/README.md](../../games/README.md#declaring-a-game)). CMake stops when a parameter or one of
the package's files is missing.

## Releasing

1. In one commit: the changelog's `[Unreleased]` becomes `[X.Y.Z] - date` (with its link at the
   bottom), `project(VERSION)` in `CMakeLists.txt` is raised, the README's *What it does
   today* follows, and so does the roadmap.
   `sh scripts/release-notes.sh vX.Y.Z` (in Git Bash on Windows) prints what the release will say, or
   what is missing.
2. Once the CI has passed on that commit, the tag: its message is the release's title.
   ```sh
   git tag -a vX.Y.Z -m "vX.Y.Z — Title"
   git push origin vX.Y.Z
   ```
3. The CI runs again on the tag and leaves a draft in the repository's *Releases*, seen only by who
   can write there: read it, try a package, *Publish*.

When the run fails there is no draft: delete the tag (`git push --delete origin vX.Y.Z`,
`git tag -d vX.Y.Z`), fix, tag again.

## Decisions
- `install()` and CPack, one archive per game → [ADR 0050](../adr/0050-game-packages.md) (A1, B1).
- Microsoft's C runtime linked statically in release builds → ADR 0050 (C1).
- Linux packages built on Ubuntu 22.04, in a container of their own → ADR 0050 (D1).
- The icon as files in the repository, a menu script on Linux, a version block on Windows →
  ADR 0050 (E2, F1, G1).
- One call declares a game, its name written once → [ADR 0060](../adr/0060-a-game-declared-once.md).
- The log beside the saves, no console window, an error box when the start fails → ADR 0050
  (H–K); the menu script tested in shell (L1).
- The player's README is plain text, 72 columns: Notepad and any terminal read it.

## Future work
- The window icon read from the icon's file, once the engine decodes images: one copy.
- An installer (an external tool, to approve).

## History
| Version | Date | Change |
|---|---|---|
| v0.3.2 | 2026-12-08 | First version: archives for Blink and Orbit, static C runtime, Linux on Ubuntu 22.04 |
| v0.3.2 | 2026-12-12 | Icon and version in the Windows executables; `add-to-menu.sh` and the icon in the Linux packages |
| v0.3.2 | 2026-12-12 | No console window in Windows release builds, an error box when the start fails; the menu script tested |
| v0.4.0 | 2026-12-13 | Built by the CI on every push; a tag drafts a release; `linux-package.sh` |
| v0.4.0 | 2026-12-14 | `reborn_add_game` declares a game, its name written once; `add-to-menu.sh` takes the menu's texts from there, not from a file per game |
