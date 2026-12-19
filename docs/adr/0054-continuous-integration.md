# 0054 — Continuous integration

- **Status:** Accepted
- **Changed by:** [0065](0065-renderer-backends.md) (B2: Windows leaves out only the suites that
  test Vulkan itself)
- **Date:** 2026-12-13

## Context
The tests run when someone remembers to run them, on one PC: a commit that breaks Linux is
found commits later, and a file never committed is not missed there. The refactoring of v0.4.0
moves and renames most files with one rule, *tests green after every commit*: a machine has to
check it, starting from what is in the repository and nothing else.

GitHub Actions runs *workflows* (a file in `.github/workflows/`) on virtual machines that start
empty, free for public repositories. They have no GPU. 64 tests start the renderer or the whole app
(`app_run`, `renderer`, `vulkan_renderer`, `font`): they need a display and a Vulkan driver, and so
far were built on Windows only, the Linux container having no display. Two more suites
(`vulkan_instance`, `vulkan_loader`) need Vulkan without a window. They are the only ones that
run the Vulkan code under the validation layers: a wrong synchronization often shows nothing on one
GPU and a black screen on another.

## Options
**A. The Linux environment** (3.5 minutes to build the test container's image from nothing)
1. The same image, built in the job and kept in GitHub's cache, under a key made of the files that
   define it — one definition, the one used locally; nothing to publish.
2. The image published on GitHub's registry (GHCR) — anyone can download it; a second workflow,
   versions to keep in step with the Dockerfile.
3. No container, `setup.sh` on the runner — the simplest; not what runs locally.

**B. The tests that need Vulkan, on Windows**
1. lavapipe there too, from the builds of mesa-dist-win — everything tested (wgpu does this); an
   external binary to pin and check, the runners' trouble with windows to work around.
2. Left out by name; Linux runs them all — the renderer is the same code on both systems, and
   Windows with a real GPU is where it is developed (Godot and Bevy test Vulkan on Linux only).
   An error seen only on Windows, only with Vulkan, is found on the PC and not by the CI.
3. A developer's PC as a runner — a real GPU; in a public repository, a stranger's pull request
   could run code on it.

**C. The compiler on Windows** (the runners have Clang 20, we use 23)
1. Our version, installed by the job — the same warnings everywhere, changed when we decide; more
   time per job.
2. The runner's — faster, and an older Clang tried; it changes when GitHub decides.

**D. What runs on each push**
1. `debug`, `release` and `debug-asan` on both systems: six jobs side by side.
2. `debug` only, the others before a release — less waiting, errors found late.

**E. Releases**
1. Pushing a tag `v*` prepares a draft: the games' packages (ADR 0050) and the changelog's section;
   it is read, then published by hand.
2. Published at once — a click less, and a wrong tag is public immediately.

**F. Actions** (ready-made steps, run with our repository's permissions)
1. GitHub's own only, pinned to a commit; the rest is our scripts.
2. Third parties' too — fewer lines of ours, more code to trust.

## Decision
**A1, B2, C1, D1, E1, F1.**
- **The workflow:** `.github/workflows/ci.yml`, on each push to `main`, on pull requests and by
  hand. On each system a first job prepares the tools and keeps them in the cache; three jobs, one
  per preset, build and test. On Linux they call `scripts/linux-build.sh`, the script used locally:
  `REBORN_LINUX_IMAGE` names the image taken from the cache.
- **Windows' tools:** Clang from LLVM's release, `glslc`, the headers and the import library from
  the Vulkan SDK, both with their SHA-256 in the workflow; the Windows SDK, CMake and Ninja are the
  runner's. Only what a build uses is kept: 325 MB.
- **Warnings are errors** in the CI and in `scripts/linux-build`, where the compiler is ours; a
  build of one's own still accepts them, as another Clang may have new ones.
- **Window tests on Linux:** the same sources on both systems; the container has Xvfb, an X server
  that draws in memory, and lavapipe, Mesa's Vulkan driver on the CPU. `linux-build.ps1`/`.sh` run
  `ctest` under `xvfb-run`, with `-noreset`: an X server starts over when its last client leaves,
  and refused a test that connected then (1 of 951, in the first CI run). Xvfb is installed by
  `docker/linux.Dockerfile`, not by `setup.sh`: a developer's desktop has a display.
- **Left out by name on Windows, never skipped when Vulkan is missing:** the six suites above, 74
  tests of 954. A test that skips itself would hide,
  on Linux, a driver that no longer starts. There, without a display, they fail.
- **Leaks under ASan:** lavapipe keeps 112 bytes in its globals, which look leaked once the driver
  is unloaded. The `debug-asan` test preset sets the Vulkan loader's
  `VK_LOADER_DISABLE_DYNAMIC_LIBRARY_UNLOADING`: the drivers stay loaded and our leaks are still
  found. No suppression list.
- **Eight tests at a time** (`jobs: 8` in the test presets; `-j` on the command line wins). `0`
  meant *no limit*, not *one per core*: 949 processes at once, and ASan tests past the 60 s timeout.
  One per core can be written in a preset only from CMake 4.3; we ask for 3.25.
- **Packages on every run**, not only for a release: `docker/linux-package.Dockerfile` is cached
  like the test image, `scripts/linux-package.sh` is the twin of the PowerShell script; on Windows
  they come from the `release` build just tested. A run keeps them for 7 days.
- **A release:** the same workflow, started by a tag `v*`. Only when every test and package
  succeeded, one more job, the only one that may write to the repository, drafts it with GitHub's
  `gh`: the tag's message as title, the four archives, and the changelog's section printed by
  `scripts/release-notes.sh`, which refuses a tag that is not the project's version. Tried with a
  trial tag, deleted afterwards: the draft's packages played the replay tests' sessions (ADR 0055)
  on both systems.

## Consequences
- A run checks the last commit of a push: commits pushed together are not tested one by one.
- A tag whose run fails leaves no draft: the tag is deleted, and pushed again once fixed.
- `LLVM_VERSION` in the workflow is raised with `setup.sh`'s and `linux-package.Dockerfile`'s.
- The renderer, the app's loop and the captures are checked on Linux by every
  `scripts/linux-build` run: 944 tests (951 with ASan), in 4 to 25 seconds.
- `ctest` on a Linux machine opens windows, and needs a display: without one, `xvfb-run -a ctest`.
- B1 can follow with one more step in the workflow: when an error escapes that only Windows with
  Vulkan shows, or when someone works on the engine without a Windows PC.
- The 19 `app_run` tests need a renderer only because the app always starts one: a null renderer
  would bring them to Windows' CI.
