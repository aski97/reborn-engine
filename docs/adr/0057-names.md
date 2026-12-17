# 0057 — Names: functions, types, constants, files

- **Status:** Accepted
- **Date:** 2026-12-14

## Context
C has no packages and no classes: every function of every library in a program shares one list of
names, and types share it with functions. The prefix `rb_` keeps ours apart; what follows it decides
whether a name can be guessed. Among the 204 public functions most can, with these exceptions:

- **Two orders:** `rb_window_create`, but `rb_audio_create_sound` and `rb_renderer_create_texture`.
- **`get_` now and then:** `rb_app_window`, but `rb_app_get_frame_stats`. There is a reason the
  caller cannot see: `rb_app_frame_stats` is already a type, and C refuses a function of the same
  name. It holds for 14 of our 20 `get_`.
- **Verbs without a fixed meaning:** `rb_arena_create` fills the caller's struct, as
  `rb_hash_map_init` does, and both end with `destroy`; so do the `rb_vk_*_create`.
- **Constants in three styles:** `LENGTH_BASE`, `wav_guid_tail`, `g_memory_tag_names`; upper case
  leads in the engine, lower case in the games.

## Options
**A. What a name begins with**
1. The type it acts on, as a method belongs to its class: `rb_sound_play`, `rb_texture_create` —
   everything about a texture begins with `rb_texture_`; that it needs the renderer is told by the
   first parameter only.
2. The system in charge: `rb_audio_play_sound` — the subsystem shows; windows would have to change.

**B. `get_`**
1. Always, to read an object's state — predictable, never in conflict with a type; longer names.
2. Only where a type has the name, as today — shorter; the caller has to remember which.
3. Never, with types ending in `_t` — changes every type, and POSIX reserves that suffix.

**C. Constants**
1. Upper case, `g_` for globals that change, `t_` for a thread's own — a `g_` marks shared state.
2. Lower case, upper case for macros only — macros stand out; a constant looks like a variable.

## Decision
**A1, B1, C1.**

**Functions:** `rb_<type>_<verb>_<detail>`.
- The type is the one acted on, without its `_desc` or `_info`: `rb_sound_play(audio, sound, ...)`,
  `rb_voice_stop`, `rb_renderer_draw_quad` (the renderer does the drawing).
- `2d` and `3d` only where the same name would mean two things (`rb_camera2d`): not where the type
  tells (`rb_vec2`), nor where both dimensions share it (`rb_angle_lerp`).
- `get_` reads an object's state: `rb_app_get_window`. A question answered by yes or no keeps
  `is_`, `was_`, `has_`. What computes or converts from its arguments has no `get_`:
  `rb_color_srgb`, `rb_log_level_name`.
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
`_stats` are read back. A system's type is its name: `rb_platform`, as `rb_renderer`, not
`rb_platform_state`.

**Enums:** a value begins with its type's name, without an ending that only says what kind of type
it is (`_type`, `_kind`, `_result`, `_id`): `RB_UI_STATE_HELD`, `RB_EVENT_KEY_PRESSED` of
`rb_event_type`. The two alignments share `RB_TEXT_ALIGN_`, no value being in both.

**Constants and variables**
- Constants outside functions, tables included, and macros: upper case.
- Globals that change: `g_`; `t_` when each thread has its own. Constants inside a function are
  named as any local.
- Limits: `MAX_` before what is counted (`RB_AUDIO_MAX_SOUNDS`), `_MAX` after a measure
  (`RB_FILE_PATH_MAX`).

**Prefixes:** `rb_` and `RB_` for what other files of the engine see. `static` functions take a
short one, the file's or the subsystem's (`log_write`), without `rb_`. A game uses its own name in
place of `rb_`.
- The system's services in `core/os/` are `rb_os_` (ADR 0059): `rb_os_file_open`. What is of one
  system or of one backend, when other files see it, says which: `rb_win32_`, `rb_xlib_`, `rb_vk_`.

**Files** are named after their main type or subject, words split as in the code: `hash_map.c`,
`hall_hash_map.c`. Internal headers end with `_internal.h` when a public one has the same name.

The names that existed changed together, in one pass after the architecture and the layout; new code
follows the rules from the start.

Left as they are, each a judgment: the steps of a walk (`rb_json_next`) and what looks an item up by
its place (`rb_thread_at`); what draws a number (`rb_rng_u32`); `rb_time_now`; `rb_heap_allocator`
and `rb_arena_allocator`, which make a plain value; the JSON getters, `rb_json_get_u32` and not
`rb_json_value_get_u32`, since the argument tells it is a value.

## Consequences
- Typing `rb_texture_` in an editor lists all that can be done with a texture.
- Every game, the sandbox and the tests change with the engine: one pass, checked by the compiler
  and by the replay tests.
- Commands keep their names (`audio.volume`): they are read by scripts and agents, not by C.
- Names in the older ADRs stay as they were then; the feature pages follow the code.
