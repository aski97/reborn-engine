# Packaging

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.2 (2026-12-08) |
| **Updated** | v0.3.2 (2026-12-08) |
| **Code** | `cmake/RebornPackage.cmake`, `CMakeLists.txt` (C runtime, packages), `CMakePresets.json`, `games/<name>/package/`, `docker/linux-package.Dockerfile`, `scripts/linux-package.ps1` |
| **ADRs** | [0050](../adr/0050-game-packages.md) |

## Summary
Each game becomes one archive a player downloads, extracts anywhere and runs, with nothing to
install: the executable, its assets, a README for the player, the credits and the license. Built
by CMake's install rules and CPack.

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
  ```
- The version is the repository's (`project(VERSION)`); the executable is stripped of symbols.
- Windows 10 or later, nothing to install: release builds carry the C runtime inside the
  executable ([build-system.md](build-system.md)).
- Linux: packages built on Ubuntu 22.04, so they need glibc 2.35 or later (Blink asks for 2.34 at
  most today); Xlib, a Vulkan loader and driver on the player's system, PulseAudio or PipeWire for
  sound (silent without).
- Not yet: an installer, the application icon in the executable, the log written outside the
  game's folder, packages built by the CI.

## Design

```mermaid
flowchart LR
    G["games/&lt;name&gt;/CMakeLists.txt<br/>reborn_add_assets + reborn_add_game_package"] -- install rules, component &lt;name&gt; --> C["CPack<br/>one archive per component"]
    C --> W["build/release/packages/<br/>&lt;name&gt;-&lt;version&gt;-windows-x64.zip"]
    S["scripts/linux-package.ps1"] -- docker run --> D["reborn-linux-package image<br/>Ubuntu 22.04, Clang 23"]
    D --> L["build/linux-packages/<br/>&lt;name&gt;-&lt;version&gt;-linux-x64.tar.gz"]
```

- `reborn_add_assets` records the assets folder on the target; `reborn_add_game_package` installs
  it under `<package>/assets/<game>/`, with the executable, the README (renamed `README.txt`), the
  repository's `LICENSE` and the files after `FILES` at the top. A file after `FILES` inside the
  assets folder (the credits) is left out of `assets/`: it is at the top already.
- Every install rule writes under `<game>-<version>-<platform>/` and CPack adds no folder of its
  own (`CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY OFF`): CPack would name it after the project.
- `reborn_configure_packages()`, called last by the top-level `CMakeLists.txt`, sets CPack up:
  ZIP or TGZ, one archive per registered game (`CPACK_ARCHIVE_COMPONENT_INSTALL`), output in
  `build/<preset>/packages/`.
- The Linux packaging image differs from the test image (`linux.Dockerfile`, Ubuntu 26.04) only
  where 22.04 falls short: CMake from Kitware's APT repository, `glslc` taken from LunarG's
  Vulkan SDK (`VULKAN_SDK_VERSION`), Vulkan headers 1.3.204. It builds only the games, without
  tests, sandbox or tools.

## API

```sh
cmake --preset release && cmake --build --preset release
cpack --preset release              # build/release/packages/<game>-<version>-<platform>.zip
./scripts/linux-package.ps1         # build/linux-packages/<game>-<version>-linux-x64.tar.gz
```

A game's `CMakeLists.txt`, after its assets:

```cmake
reborn_add_assets(blink assets)
reborn_add_game_package(blink README package/README.txt FILES assets/CREDITS.md)
```

## Decisions
- `install()` and CPack, one archive per game → [ADR 0050](../adr/0050-game-packages.md) (A1, B1).
- Microsoft's C runtime linked statically in release builds → ADR 0050 (C1).
- Linux packages built on Ubuntu 22.04, in a container of their own → ADR 0050 (D1).
- The player's README is plain text, 72 columns: Notepad and any terminal read it.

## Future work
- The application icon: in the executable on Windows, a `.desktop` file on Linux.
- The log in the player's folder, next to the saves: an installed game cannot write beside its
  executable.
- An installer (an external tool, to approve); packages built and published by the CI (v0.4.0).

## History
| Version | Date | Change |
|---|---|---|
| v0.3.2 | 2026-12-08 | First version: archives for Blink and Orbit, static C runtime, Linux on Ubuntu 22.04 |
