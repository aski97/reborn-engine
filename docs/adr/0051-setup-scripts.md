# 0051 — Setup scripts for who builds from source

- **Status:** Accepted
- **Date:** 2026-12-13

## Context
Building the engine takes Clang, CMake, Ninja, the Vulkan SDK, Microsoft's Build Tools on Windows,
and several development packages on Linux. The README listed the commands to copy, and nobody ran
them: on Windows one step was left to the reader (LLVM's installer does not add itself to `PATH`),
on Linux `libpulse-dev` was missing since audio arrived (ADR 0036), so CMake stopped. The tests'
container (ADR 0005) had it: its Dockerfile was a second list.

## Options
**A. The form**
1. One script per system: `scripts/setup.ps1` (winget) and `scripts/setup.sh`. They leave alone what
   is there and check the result — the manual steps disappear; two scripts to keep.
2. On Windows a declarative file (`winget configure`), a script on Linux — the modern form, but
   `PATH` and the final check stay outside it.
3. The README corrected — nothing to maintain, and free to go stale again.

**B. Linux distributions**
1. Ubuntu and Debian (`apt`); elsewhere the script stops and names what is needed.
2. Fedora and Arch too — more people covered, three lists to keep and to try.

**C. A distribution whose Clang is older than 17**
1. The script stops and says what to do.
2. With an option, `--llvm`, it installs LLVM's Clang from apt.llvm.org. It adds a package source to
   the system: asked for, never done silently.

**D. Keeping the list true**
1. The tests' container runs `setup.sh` — one list, tried whenever the image is built.
2. Two lists.

## Decision
**A1, B1, C1 with C2 behind `--llvm`, D1.**
- **Linux:** the tools count however they were installed, if recent enough; the libraries are
  packages. A package too old or missing is refused before anything is installed (with `--llvm`,
  a release LLVM does not have is refused after `curl` only, which asks for it). Ubuntu 24.04 and
  Debian 13 have everything; Debian 12 needs `--llvm` (Clang 14); Ubuntu 22.04 is refused (CMake
  3.22, no `glslc`). `apt` shows its list and asks, unless there is no terminal.
- **`--llvm`** installs the Clang major used on Windows (`llvm_version` in the script, 23) and makes
  `clang` point to it. `docker/linux.Dockerfile` is Ubuntu plus `setup.sh --llvm`; its build
  context is `scripts/`.
- **Windows:** winget installs what is missing, each package under its own questions and licenses;
  `%ProgramFiles%\LLVM\bin` joins the user's `PATH`. `-WhatIf` says what would be done. Any edition
  of Visual Studio with the C++ tools counts as the Build Tools. The final check builds a small
  Windows program with Clang.
- **Checked** on clean `ubuntu:24.04`, `debian:12` (`--llvm`) and `debian:13` containers, as a user
  with `sudo`: setup, a second run that finds nothing to do, then `debug` and `debug-asan` built and
  tested. On Windows on a machine that has everything, and with `-WhatIf` hiding it: **not yet** on
  a clean Windows.

## Consequences
- A new library for Linux goes into `setup.sh`: the tests' container fails without it, the README
  needs no change.
- Windows has no such container: its list is tried only by who runs the script.
- `llvm_version` is raised together with the Windows toolchain, and with
  `docker/linux-package.Dockerfile`, which keeps a list of its own: an old Ubuntu, with CMake and
  `glslc` from elsewhere (ADR 0050, D1).
- The tests' image also holds `curl`, which the script needs for `--llvm`.
