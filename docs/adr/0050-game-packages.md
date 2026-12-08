# 0050 — A game to take home: packages for players

- **Status:** Proposed
- **Date:** 2026-12-08

## Context
Blink runs only where it was built: from `build/<preset>/bin/`, on a machine with Clang, the
Vulkan SDK and Visual Studio's build tools. Copied alone to another PC, it fails three ways:
- **Windows refuses to start it:** `blink.exe` imports `VCRUNTIME140.dll`, a part of Microsoft's
  C runtime that comes with Visual Studio or the *Visual C++ Redistributable*, not with Windows.
  The rest of the runtime (the UCRT, `api-ms-win-crt-*`) is part of Windows since 10. The Vulkan
  loader is not a problem: it comes with the GPU driver, and the engine opens it at run time
  (ADR 0013), reporting a missing one itself.
- **The sounds are missing:** the game reads them from `assets/<game>/` beside the executable
  (ADR 0032), a folder the build makes and nobody copies.
- **Linux refuses to load it** (`GLIBC_2.xx not found`): glibc versions its symbols, a program asks
  for the versions it was linked against, and an older glibc refuses newer ones (the reverse
  works). glibc cannot be linked statically into a program that uses `dlopen` (Vulkan, PulseAudio).
  Our build container is Ubuntu 26.04: its programs would not start on Ubuntu 24.04 LTS.

A player needs one archive to download, extract anywhere and run, with nothing to install.
Installers and releases built by the CI come later; the application icon and where an installed
game writes its log are the next decisions of this ADR.

## Options
**A. How the package is made**
1. CMake `install()` rules and CPack (part of CMake) — the standard way; the same command on both
   systems (`cpack --preset release`); the same rules will feed an installer (NSIS, WiX, `.deb`)
   and the CI. Another part of CMake to learn, with many options.
2. A script of our own (PowerShell and bash) that copies files and compresses them — everything in
   sight, but two scripts to keep in step with the build, touched by every new game.

**B. What a package holds**
1. One per game — the player downloads Blink, not the engine; each game says what goes in.
2. One with every game — simpler, but each game carries the others.

**C. Microsoft's C runtime**
1. Linked statically in release builds (`/MT`) — the executable stands alone. The UCRT comes along
   too (about 280 KB more for Blink). Only with the static engine: an engine DLL and an executable
   would each hold a runtime, and memory allocated by one and freed by the other breaks. Debug
   builds keep the DLL: they never reach a player, and the debug runtime may not be
   redistributed.
2. `vcruntime140.dll` copied beside the executable ("app-local", allowed by Microsoft) — it must be
   found on the building machine, and security updates never reach it.
3. The player installs the Redistributable — the extra step we want to remove.

**D. Which glibc the Linux package is built on**
1. A second container, for packages only, on Ubuntu 22.04 (glibc 2.35) — runs on Ubuntu 22.04 and
   later, Debian 12, Fedora 36+, Mint 21+, SteamOS 3. CMake 3.25 and `glslc` must come from outside
   Ubuntu's packages. Valve builds Steam's Linux games the same way, in an old "Steam Runtime".
2. The test container (26.04), stating "a 2026 distribution" — nothing more to keep, but most
   Linux players left out.

## Decision
**A1, B1, C1, D1.**
- **The archive:** `<game>-<version>-<platform>.zip` on Windows, `.tar.gz` on Linux (the
  executable bit kept), `<platform>` being `windows-x64`, `linux-x64`; the version is the
  repository's until a game has its own. Inside, one folder of the same name, laid out as `bin/`:
  the executable, `assets/<game>/`, the player's `README.txt` (how to start and play, the
  requirements, where the saves are), `CREDITS.md`, `LICENSE`. The folder at the top is named by
  the install rules, not by CPack, which would name it after the project.
- **CMake:** `reborn_add_game_package(<game> README <file> FILES <file>...)` in
  `cmake/RebornPackage.cmake`, one line per game next to `reborn_add_assets`: one CPack component
  per game, one archive per component. A file listed in `FILES` that lies in the assets folder
  goes to the top only. `cpack --preset release`, after a release build, writes the archives to
  `build/release/packages/`. Debug symbols are stripped.
- **The runtime:** `CMAKE_MSVC_RUNTIME_LIBRARY` is `MultiThreaded` in release builds,
  `MultiThreadedDebugDLL` in debug, untouched with `REBORN_SHARED`. Blink's executable grew from
  225 KB to 499 KB and imports only Windows' own DLLs.
- **Linux:** `docker/linux-package.Dockerfile`, Ubuntu 22.04 with LLVM's Clang (the test
  container's version), CMake from Kitware's APT repository, `glslc` from LunarG's Vulkan SDK
  (22.04 has no `glslc` package; only that file is kept from the archive), the Vulkan headers of
  22.04 (1.3.204).
  `scripts/linux-package.ps1` builds the packages there into `build/linux-packages/`. Blink's
  newest glibc symbol is `GLIBC_2.34`.
- **Checked** by extracting each archive into an empty folder and playing it: on Windows with a
  `PATH` of Windows' folders only; on clean `ubuntu:22.04` and `ubuntu:24.04` containers with only
  Xlib, the Vulkan loader, lavapipe and Xvfb installed.

## Consequences
- A player downloads one archive per game and runs it from any folder; no installer, nothing
  written outside the saves folder.
- Release executables are larger (the C runtime inside) and do not share the runtime's updates
  with Windows: a fix in it reaches players with our next build.
- Two Linux containers to keep: the tests' (recent) and the packages' (old). The packages' needs
  the Vulkan SDK download (about 350 MB) when its image is built, and its pinned version raised
  by hand.
- The engine's Vulkan headers on Linux packages are 1.3.204's: an extension newer than that needs
  the SDK's headers too.
- A new game gets its package with one line, a `README.txt` for players and its credits.
