---
paths:
  - "**/*.{c,h,vert,frag,glsl}"
  - "**/*.h.in"
---

# C code

Before writing new code read `docs/conventions.md`: the verbs of the names, the form of the comments,
with examples. Here is what is needed at every line.

- `<reborn/core/defines.h>` types (`u32`, `f32`, `usize`...) when size matters.
- A text is an `rb_string` (`<reborn/core/string.h>`), passed by value and composed with
  `rb_string_format` in the frame arena; `const char *` only for formats and where C or the system
  wants it.
- `static` functions have a short prefix without `rb_` (`log_write`). `get_` only to read an object's
  state. Constants in upper case, globals that change `g_`.
- Public functions live in `engine/include/reborn/` (a module's in its own `include/reborn/`),
  marked `RB_API`, with a `/** */` comment that says what the signature does not: NULL, limits,
  ownership, what a failure leaves.
- Comments inside the code say *why*, not what. The reason goes in words, never as an ADR's number.
- System calls only in `core/os/<os>/`, `platform/<os>/` and a subsystem's backend.
- Public and system headers with `<>`, internal ones with `""` relative to `engine/src/` (a module's
  to its `src/`).
- In the engine and the games, diagnostics go through `RB_LOG_*`, never `printf`; files through
  `<reborn/core/file.h>`, never `fopen` outside `core/os/`.
- Engine code belongs to the main thread unless its comment says otherwise. Shared data through
  `<stdatomic.h>`, or plain data handed over with a semaphore (`core/os/os_semaphore.h`); other
  threads reach a main-thread system by messages, never by locks taken on the audio thread
  (`docs/features/threads.md`).
- `RB_ASSERT` only for bugs in the calling code: required pointers at public entry points, invariants
  whose violation would silently corrupt state. What input or the environment can cause (missing
  file, no X server) is logged and returned. Conditions have no side effects: release drops them.

Hooks format a `.c` or `.h` file after Edit and Write, and check the sources' rules at the end of the
turn. One changed from the shell is not formatted: `clang-format -i` on it. Shaders are formatted by
hand, and so are `*.in` templates: clang-format breaks their `@VAR@`.
