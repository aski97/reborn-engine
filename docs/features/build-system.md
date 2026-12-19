# Build system

| | |
|---|---|
| **Status** | Stable |
| **Since** | v0.1.0 (2026-11-15) |
| **Code** | `CMakeLists.txt`, `CMakePresets.json`, `cmake/`, `engine/CMakeLists.txt`, `engine/include/reborn/core/defines.h`, `docker/`, `scripts/linux-build.*`, `scripts/setup.*`, `.github/workflows/ci.yml` |
| **ADRs** | [0001](../adr/0001-build-system-compiler-standard.md), [0002](../adr/0002-static-engine-library.md), [0003](../adr/0003-versioning-and-repo-layout.md), [0005](../adr/0005-linux-build-container.md), [0015](../adr/0015-shaders-and-graphics-pipeline.md), [0051](../adr/0051-setup-scripts.md), [0054](../adr/0054-continuous-integration.md), [0066](../adr/0066-no-shared-engine-option.md) |

## Summary
CMake + Ninja + Clang, C17. The engine is the static library `reborn`, which the games, the sandbox
and the tools link. It provides the shared foundations (`defines.h`) and a version written in one
place.

## API

| Symbol | Purpose |
|---|---|
| `u8…u64`, `i8…i64`, `f32`, `f64`, `usize`, `isize` | fixed-width types |
| `RB_PLATFORM_WINDOWS` / `RB_PLATFORM_LINUX` | target platform |
| `RB_COMPILER_CLANG` / `_GCC` / `_MSVC` | compiler |
| `RB_API` | marks a public function; empty, as the engine is static |
| `RB_DEBUG` / `RB_RELEASE` | build configuration |
| `RB_INLINE`, `RB_UNUSED`, `RB_ARRAY_COUNT`, `RB_KIB/MIB/GIB` | utilities |
| `rb_version_string()`, `rb_version_number()` | version of the linked engine |

CMake options: `REBORN_WARNINGS_AS_ERRORS`, `REBORN_ENABLE_SANITIZERS`, `REBORN_BUILD_SANDBOX`,
`REBORN_BUILD_GAMES` (the games under `games/`), `REBORN_BUILD_TOOLS` (`tools/`: `reborn-cmd`),
`REBORN_BUILD_TESTS` (see [unit-testing.md](unit-testing.md)), `REBORN_REPLAY_TESTS` (off, on in the
Linux container: [replay-tests.md](replay-tests.md)). Each configure preset has a matching test
preset, which runs eight tests at a time (`-j1` runs them one at a time, `-j16` sixteen).

The Linux build, from Windows with Docker:

```powershell
./scripts/linux-build.ps1                          # debug: configure, build, ctest
./scripts/linux-build.ps1 debug release debug-asan # several presets, stops at first failure
./scripts/linux-build.ps1 -Shell                   # bash inside the container
docker volume rm reborn-linux-build                # wipe Linux build output
```

On a Linux/macOS host use `scripts/linux-build.sh` (`--shell`).

The scripts run `ctest` under `xvfb-run`: the tests that open a window find a display in memory
(Xvfb) and a Vulkan driver on the CPU (lavapipe). In `-Shell`, write `xvfb-run -a ctest ...` too.
The steps run in the container are in `docker/build-and-test.sh`; the games'
[replays](replay-tests.md) leave what they gave in `build/linux-replay/`. The sandbox runs on a
Linux desktop (a WSL distro with WSLg, or a Linux machine), outside these scripts.

## Spec
- Same toolchain and flags on Windows and Linux.
- C17 without compiler extensions; extended warnings on every target, also for documentation
  comments that do not match their function.
- Presets: `debug`, `release`, `debug-asan` (AddressSanitizer + UBSan).
- Version declared once, available at compile time and at runtime.
- Consumers only see `<reborn/...>`, never engine internals.
- Linux build verifiable from Windows through Docker.
- Shaders: `glslc` (Vulkan SDK on Windows, `glslc` package on Linux) compiles each GLSL file in
  `engine/src/renderer/vulkan/shaders/` to SPIR-V at build time, written as a C initializer list
  (`generated/shaders/<name>.inc`) and embedded in the engine. A shader error fails the build;
  editing an included file recompiles the shaders that include it (depfile).
- Release builds on Windows carry Microsoft's C runtime inside each executable (`/MT`); debug builds
  link its DLL.
- Packages for players (`cpack --preset release`): [packaging.md](packaging.md).
- What a build needs is installed by `scripts/setup.ps1` (winget) and `scripts/setup.sh` (Ubuntu
  24.04+, Debian 12+; `--llvm`: Clang from apt.llvm.org). They skip what is there and check the
  result; a new Linux library goes into `setup.sh`, which the container below runs too.
- CI (GitHub Actions): each push to `main` and each pull request builds and tests the three presets
  on both systems, warnings as errors; see *Continuous integration* below.
- Not yet: in Windows' CI, the tests that need Vulkan.

## Design

```mermaid
flowchart LR
    subgraph engine["reborn (STATIC)"]
        PUB["include/reborn/ — public API"]
        SRC["src/ — private"]
        GEN["generated/reborn/core/version.h"]
    end
    SANDBOX["sandbox (EXE)"]
    OPTS["cmake/RebornCompilerOptions.cmake"]

    SANDBOX -- links --> engine
    SANDBOX -. includes .-> PUB
    SANDBOX -. includes .-> GEN
    OPTS -- warnings, defines, sanitizers --> engine
    OPTS --> SANDBOX
```

Version flow:

```mermaid
flowchart LR
    A["project(VERSION X.Y.Z)"] -- configure_file --> B["version.h"]
    B --> C["RB_VERSION_STRING<br/>(compile time)"]
    B --> D["rb_version_string()<br/>(runtime)"]
    C & D --> E["mismatch check<br/>headers and library<br/>of different versions"]
```

The Linux build from Windows, inside:

```mermaid
flowchart LR
    S["scripts/linux-build.ps1"] -- docker build --> I["reborn-linux image<br/>Ubuntu 26.04 + setup.sh --llvm + Xvfb"]
    S -- docker run --> C["container"]
    R["repo (host)"] -- "/src (read-only)" --> C
    V[("volume<br/>reborn-linux-build")] -- /src/build --> C
    C -- /out --> O["build/linux-replay/ (host)"]
```

Continuous integration (`.github/workflows/ci.yml`):

```mermaid
flowchart LR
    P["push to main<br/>pull request"] --> LI["Linux image<br/>(in the cache)"]
    P --> WT["Windows tools<br/>(in the cache)"]
    LI --> L["Linux: debug, release, debug-asan<br/>scripts/linux-build.sh, every test"]
    WT --> W["Windows: debug, release, debug-asan<br/>every test but those that need Vulkan"]
    P --> LP["Linux packages<br/>scripts/linux-package.sh"]
    L & W & LP -- a tag v* --> R["Draft release"]
```

The first jobs build the container's image, and download Clang and the Vulkan SDK's few files, only
when what defines them changes (the Dockerfile and `setup.sh`; the versions and checksums in the
workflow) or GitHub drops them, after a week unused. A failed run is reproduced locally with
`linux-build` and the same preset, or with the preset's three commands on Windows. When a Linux job
fails, what the replays gave is kept as an artifact of the run (`replay-<preset>`).

The games' packages are artifacts too (`packages-windows`, `packages-linux`), and a tag `v*` drafts
a release with them: [packaging.md](packaging.md#releasing).

`RB_DEBUG` is the engine's own, not C's `NDEBUG`: the engine decides what stays enabled in release.
The version is packed as `VK_MAKE_API_VERSION` does, so Vulkan takes it as it is. `RB_API` is empty,
as no DLL is built, and stays on the public functions: it tells them apart, and the sources' rules
check their comments by it.

## History
| Version | What it brought |
|---|---|
| v0.1.0 | Presets, the Linux container, the tests, shaders compiled and embedded |
| v0.2.0 | The games and the tools; tests in parallel |
| v0.3.2 | Setup scripts; packages; static C runtime in Windows release builds |
| v0.4.0 | CI on GitHub Actions; window and replay tests in the container; `REBORN_SHARED` removed |
