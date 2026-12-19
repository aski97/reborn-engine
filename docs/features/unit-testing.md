# Unit testing

| | |
|---|---|
| **Status** | Stable |
| **Since** | v0.1.0 (2026-11-15) |
| **Updated** | v0.4.0 (2026-12-17) |
| **Code** | `tests/`, `cmake/RebornTesting.cmake`, `cmake/RebornDiscoverTests.cmake`, `CMakePresets.json` (`testPresets`) |
| **ADRs** | [0004](../adr/0004-unit-testing.md), [0054](../adr/0054-continuous-integration.md), [0056](../adr/0056-comments.md), [0058](../adr/0058-source-layout.md) |

## Summary
A single-header test framework with no dependencies. Tests register themselves before `main`;
CTest runs each one in its own process, so a crash fails only that test.

## Spec
- `RB_EXPECT_*` records a failure and continues; `RB_REQUIRE_*` stops the test (test body only).
- Failures print `file:line: error: ...` plus the values of both operands.
- Each test is a separate CTest entry named `suite.name`; JUnit written to `build/<preset>/junit.xml`.
- Duplicate `suite.name` across files fails the build.
- Some tests are in shell, run on Linux only (`tests/package/`): a package's script that adds a game
  to the menu (ADR 0050, L1; added to CTest by `reborn_add_game_package`), the release notes, the
  toolchain's versions, the same in every file that names them.
- The rules of the sources that Clang does not see are a test too (`source_rules.followed`, Linux
  only): `sh tests/source/check_source_rules.sh .` lists each place that breaks one. Today: the SPDX
  lines at the top of every C file and shader; no `#include` of a layer above in the engine (a new
  subsystem is given its layer there); a `/** */` comment right above every `RB_API` declaration,
  shared by those with no blank line between them; no ADR cited and no TODO in the code, the build
  files and the scripts.
- Clang and GCC only.
- The tests that start the platform, the renderer or the whole app open a window: they need a
  display, and fail without it. On a Linux machine without one: `xvfb-run -a ctest ...`.
- Only the suites about Vulkan itself (`vulkan_renderer`, `vulkan_instance`, `vulkan_loader`) need a
  Vulkan 1.3 driver (lavapipe is enough) and fail without it. The app's and the fonts' tests run on
  the null renderer (ADR 0065).
- Whole games played again and compared with a reference: [replay-tests.md](replay-tests.md).
- Not yet: automatic setup and teardown, testing that `RB_ASSERT` fires, fuzzing, coverage.

## Design

```mermaid
flowchart LR
    T["tests/**/test_*.c<br/>RB_TEST(...)"] -- "constructor<br/>before main" --> R["registry<br/>(sorted list)"]
    R --> M["rb_test.c main()"]
    B["build"] -- "POST_BUILD:<br/>reborn_tests --list" --> D["RebornDiscoverTests.cmake"]
    D --> L["reborn_tests_list.cmake<br/>add_test() per test"]
    L --> C["ctest"]
    C -- "reborn_tests --run suite.name<br/>(one process each)" --> M
```

- Test sources are compiled directly into `reborn_tests`, never into a library: the linker would
  drop their objects (nothing references them) and the tests would disappear silently.
- `reborn_add_test_executable(<target> <sources>...)` (`cmake/RebornTesting.cmake`) makes a test
  executable: the runner, the sources, the compiler options, the discovery after each build.
  `reborn_tests` and each game's tests (`games/<name>/tests/`, e.g. `blink_tests`, declared by
  `reborn_add_game`) use it; one `ctest` runs them all.
- Registry nodes are `static`: no allocation before `main`. The list is kept sorted because
  constructor order across files is unspecified.
- `stdout` is unbuffered so the output of a crashing test is not lost.
- `tests/` mirrors `engine/src/`; tests may include internal headers from `engine/src/`.
- Tests run in parallel, eight at a time, so each stays independent of the others and of the
  machine: no shared file or port (names from the test, port 0), and no check on how fast
  something happens. A test counts the events it checks (renders, steps) and uses real time only
  as a generous deadline (`tests/app/test_app_run.c`, `tests/core/os/test_clock.c`).
- Test helpers live in `tests/support/` (on the include path): the failing allocator, with tests of
  its own, walks error paths by failing the N-th allocation (see [memory.md](memory.md)); the PNG
  reader decodes what the engine writes; the icon check compares a game's icon files with the icon
  it draws ([packaging.md](packaging.md)); `window_fixture.h` opens a real window, with a renderer
  when asked, and fails the test if the validation layers complained; `common_fixture.h` puts
  windows and events in the platform's common state, without a display.

## API

```c
#include "rb_test.h"

RB_TEST(arena, push_returns_aligned_memory) {
    rb_arena arena;
    RB_REQUIRE(rb_arena_init(&arena, RB_MIB(1)));
    void *p = rb_arena_push(&arena, 24, 16);
    RB_REQUIRE(p != NULL);
    RB_EXPECT_EQ_UINT((usize)p % 16, 0);
    rb_arena_deinit(&arena);
}
```

| Macro (`RB_EXPECT_*` / `RB_REQUIRE_*`) | Check |
|---|---|
| `(cond)` | condition is true |
| `_EQ_INT(a, b)` / `_EQ_UINT(a, b)` | integers equal (as `i64` / `u64`) |
| `_EQ_STR(a, b)` | strings equal, `NULL`-safe |
| `_NEAR(a, b, eps)` | `fabs(a - b) <= eps`, `f32` or `f64`; NaN fails |
| `_VEC2_NEAR(v, x, y, eps)` / `_RECT_NEAR(r, x, y, w, h, eps)` | the same, field by field (`RB_EXPECT_*` only) |

```sh
ctest --preset debug                # all tests, in parallel (debug-asan for sanitizers)
ctest --preset debug -R arena -j1   # filter, one at a time
./build/debug/bin/reborn_tests      # all tests in one process, quickest to debug
./build/debug/bin/reborn_tests --list | --run suite.name
```

Runner exit codes: `0` passed, `1` failed, `2` usage error / unknown test / duplicate name.
CMake option: `REBORN_BUILD_TESTS` (default `ON`).

## Decisions
In [ADR 0004](../adr/0004-unit-testing.md), the window tests in
[ADR 0054](../adr/0054-continuous-integration.md):
- Own framework with auto-registration, run through CTest.
- One CTest entry per test, `return`-based `REQUIRE`, no automatic setup and teardown: a test calls
  the fixtures of `tests/support/` itself.
- Tests in `tests/` mirroring `engine/src/`, those that open a window too; test helpers in
  `tests/support/`. Fuzz targets and benchmarks, when there are any, in `fuzz/` and `bench/`.
- Typed macros (`_INT`, `_UINT`...) instead of `_Generic`: explicit, and `u64`/`usize` are the same
  type on Linux, which would make a `_Generic` list fail to compile.

## Future work
`longjmp`-based `REQUIRE` and an `RB_ASSERT` handler hook (death tests), automatic setup
and teardown, ULP float comparisons, fuzzing (libFuzzer), coverage (`llvm-cov`).

## History
| Version | Date | Change |
|---|---|---|
| v0.1.0 | 2026-11-15 | First version |
| v0.1.0 | 2026-11-16 | `tests/support/`: failing allocator |
| v0.2.0 | 2026-11-24 | `reborn_add_test_executable`, shared with the games' tests |
| v0.2.0 | 2026-11-26 | Test presets run the tests in parallel on every core |
| v0.3.2 | 2026-12-12 | Test helpers for icons: a PNG reader, the icon files check |
| v0.4.0 | 2026-12-13 | The window tests run on Linux too, under Xvfb; eight tests at a time |
| v0.4.0 | 2026-12-14 | A test that the toolchain's versions agree |
| v0.4.0 | 2026-12-16 | `_NEAR` takes `f32` without casts; vectors and rectangles; shared windows for the tests |
| v0.4.0 | 2026-12-16 | The app's and the fonts' tests need no Vulkan; the renderer's common part tested on a backend that writes down what it gets |
| v0.4.0 | 2026-12-17 | The sources' rules checked: SPDX lines, layers |
| v0.4.0 | 2026-12-19 | The sources' rules checked: no ADR cited, no TODO |
