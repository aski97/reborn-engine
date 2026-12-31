# Conventions

How the code is named, commented and laid out. The reasons, with the alternatives, are in the ADRs on
[names](adr/0057-names.md), [comments](adr/0056-comments.md), [layout](adr/0058-source-layout.md),
[the system's services](adr/0059-os-services-and-native-handles.md) and
[what goes into the engine](adr/0061-what-goes-into-the-engine.md).

## Names

**Functions:** `rb_<type>_<verb>_<detail>`, the type being the one acted on: `rb_sound_play`,
`rb_renderer_draw_quad` (the renderer does the drawing). Typing `rb_texture_` in an editor lists all
that can be done with a texture.

- `get_` reads an object's state (`rb_app_get_window`); what computes or converts has none
  (`rb_color_srgb`). Yes or no: `is_`, `was_`, `has_`.
- `2d` and `3d` only where the same name would mean two things: `rb_camera2d`, but `rb_angle_lerp`.
- The verbs, each with its opposite:

| Verbs | For |
|---|---|
| `startup` / `shutdown` | A system of the engine |
| `create` / `destroy` | An object the engine owns and hands out: a pointer, a handle |
| `init` / `deinit` | A struct of the caller's, prepared and then emptied; no `deinit` when there is nothing to give back |
| `make` | A plain value, nothing to free |
| `load` / `unload`, or the object's own `destroy` | Something made from a file |
| `open` / `close` | Something outside the program: a library, a socket |
| `start` / `stop` | What goes on by itself: a thread, a server, a voice |
| `begin` / `end` | A stretch to open and close; the verb goes last: `rb_json_write_object_begin` |
| `free` | Memory that a read or a parse returned |

**Types:** `_config` starts a system, `_desc` describes an object or an operation, `_info` and
`_stats` are read back.

**Enums:** a value begins with its type's name, without an ending that only says what kind of type it
is: `RB_UI_STATE_HELD` of `rb_ui_state`, `RB_EVENT_KEY_PRESSED` of `rb_event_type`.

**Constants and variables:** upper case for macros and for constants outside functions, tables
included. Globals that change `g_`, a thread's own `t_`. Limits: `MAX_` before what is counted
(`RB_AUDIO_MAX_SOUNDS`), `_MAX` after a measure (`RB_FILE_PATH_MAX`).

**Prefixes:**

| Prefix | For |
|---|---|
| `rb_`, `RB_` | What other files of the engine, or the games, see |
| `rb_os_` | The system's services, in `core/os/` |
| `rb_win32_`, `rb_xlib_`, `rb_vk_` | What is of one system or backend and other files see |
| a short one, no `rb_` (`log_write`) | `static` functions |
| the game's name (`blink_`) | A game's code |

**Files** take the name of their main type or subject: `hash_map.c`. An internal header ends with
`_internal.h` when a public one has its name; system code carries the system's (`win32_file.c`,
`wasapi_audio.c`).

## Layout

One folder per subsystem, the same in `engine/include/reborn/`, `engine/src/` and `tests/`;
subfolders only where the code is (`<reborn/core/random.h>` for `src/core/math/random.c`).

Layers, each using only those below:

| Layer | What |
|---|---|
| `app` | The game loop, the engine's systems started together |
| `ui`, `asset` | Widgets; the game's files, loaded once |
| `text`, `command` | |
| `renderer`, `audio` | |
| `platform` | Windows and input |
| `image` | |
| `core` | What the rest is written with: math, memory, containers, files, JSON, log; uses no one |

- **The system's services** (console, memory, files, libraries, threads, sockets, clock, the user's
  languages) are in `core/os/`: headers `os_<subject>.h`, the code in `win32/` and `linux/`. System
  calls are only there, in `platform/<os>/` and in the backends.
- **A backend** is one implementation behind a public API, in its subsystem's folder
  (`audio/wasapi/`). No public header shows a type of its library.
- **A module** is an optional library in `modules/<name>/`, which a game asks for in CMake: what an
  ordinary game can do without and no part of the engine needs. It uses the engine, never the
  reverse. Its public headers are in `modules/<name>/include/reborn/<name>/`, its code and internal
  headers in `src/`, its tests and their assets in `tests/`.
- **Header guards** follow the path: `RB_RENDERER_CAMERA2D_H`.
- **Includes:** public and system headers with `<>`, internal ones with `""` relative to
  `engine/src/` (`"core/containers/ring.h"`), a module's to its own `src/`.

## Comments

Every C file and shader opens with the two SPDX lines, then its description: what it is, an example
for a public header, what holds for the whole file.

```c
/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Files: whole files read into memory and written in one step.
 *
 *   rb_file_write(RB_STRING("notes.txt"), text.data, text.length, NULL);   // NULL: every default
 *
 * Failures are logged and return false.
 */
```

Public functions and types have a `/** */`: what it does first, for a reader who sees only the
header, then `@param` and `@return` only for what the signature does not say: NULL allowed, units,
limits, who owns the memory, what a failure leaves.

```c
/**
 * Creates or replaces the file at `path` in one step: it is the old one whole
 * or the new one whole, never half written, even after a power cut.
 *
 * Slow, at times over 100 ms: in the middle of play, `background`.
 *
 * @param path relative to the root; its folder must exist, except under the saves
 * @param desc NULL: every default
 * @return false (logged) when it cannot be written; the old file is untouched
 */
```

- The thread only when it is not the main one alone. Macros called like functions follow the same
  rules. Declarations with no blank line between them share the comment above the first.
- An `RB_API` function always has one; a type or an inline function whose name says everything has
  none. Fields and enum values keep a plain comment.
- Internal and `static` functions: a plain comment, when the name is not enough.
- Inside the code: why (constraints, trade-offs, pitfalls), never what.
- A file with several parts separates them with a divider:
  ```c
  /* ============================================================================
   * Section name
   * ========================================================================== */
  ```
  In CMake: `# ---...---` lines around the name.
- No ADR cited: the comment gives the reason in words, the feature's page leads to the decision. No
  TODO: they live in `TODO.md`. No `@author`, `@date`.
- In an example, here and in the documents, what is not the engine's begins with `my_`: `my_enemy`.

## Changelog

`[Unreleased]` is the difference from the last release, in *Added*, *Changed*, *Removed*, *Fixed*.
Each entry opens with its label, and those on the same subject sit together, in this order: the
engine from the lowest layer up (`Project`, `Build`, `Tests`, `Core`, `Containers`, `Log`,
`Platform`, `Clock`, `Memory`, `Threads`, `Files`, `JSON`, `App`, `Math`, `Color`, `Renderer`,
`Image`, `Camera`, `Text`, `UI`, `Audio`, `Random`, `Commands`, `Tools`, `Docs`), the modules
(`Localization`, `Tilemap`), the games, then `Sandbox`.

## Checked by tools

The hooks are Claude Code's, in `.claude/settings.json`.

| What | By |
|---|---|
| Formatting | `.clang-format` (not for `*.in` templates: it breaks their `@VAR@`); for agents, a hook after each file written |
| A tag that does not match the signature | `-Wdocumentation`, an error in the CI |
| SPDX lines, layers, a comment on every `RB_API`, no ADR and no TODO in the code | `sh tests/source/check_source_rules.sh .`, a test on Linux; for agents, a hook at the end of a turn |
| The engine's names in documents and in the comments of C files and shaders are there; so are the files, links and commands in documents | `sh tests/source/check_doc_names.sh .`, the same |
