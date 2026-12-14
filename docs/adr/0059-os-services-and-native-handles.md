# 0059 — What the platform is: windows and input, over the system's services in `core`

- **Status:** Proposed
- **Date:** 2026-12-14

## Context
[ADR 0058](0058-source-layout.md) says that `core` uses no one and that each layer uses only those
below. Two places break it, both in `platform/`, which does two jobs:

- **The system's services:** files, virtual memory, threads, clock, console, dynamic libraries,
  sockets. Stateless, useful to a program without a window (`reborn-cmd`), needed by the log, the
  arenas and the files, which are in `core`.
- **Windows and input**, with a state, on top of the first.

Together they make a circle: the log asks the platform to write to the console, and the platform
logs its errors. The second break is the Vulkan surface, the object Vulkan needs to present to a
window: the platform creates it (J1 of [ADR 0013](0013-vulkan-renderer.md)), so it includes Vulkan.

Besides the layers, the two window backends (Win32, Xlib) implement the public functions whole, so
each repeats what does not depend on the system: the state's memory, the window slots, the checks on
the arguments.

## Options
**A. The system's services**
1. In `core/os/` — `platform` uses `core`, never the reverse; a new window system (Wayland) replaces
   windows and input only; calls to one system are in two folders. Godot has a `core/os/` too.
2. A layer below `core` — no circle even inside `core`; those services could not log, and every
   error would travel to the caller with less to say.
3. Where they are, the circle accepted.

**B. The surface**
1. The platform hands out the window's native handles, the Vulkan backend creates the surface — the
   platform knows no graphics API, another one would use the same handles; they are untyped, so the
   compiler does not check the conversion, and the backend has a file per window system.
2. The platform creates it, as today — SDL and GLFW do: they serve engines they do not know. We have
   both sides.

**C. What the window backends have in common**
1. `platform.c` implements the public functions and calls the backend for the system's part; CMake
   still chooses the backend — the sequence is written and tested once, a new backend writes only
   what is its own; one more internal header.
2. Helpers that each backend calls in the right order — less to move; the order itself, where the
   mistakes are, stays repeated.
3. A table of functions chosen at run time — several backends in one program; nothing needs it yet,
   and it can follow from 1 without touching the backends' functions.

## Decision
**A1, B1, C1.** B1 replaces J1 of ADR 0013.

- **`src/core/os/`**, with `win32/` and `linux/`: the files named after the system (`win32_file.c`,
  `linux_memory.c`...) and the headers they implement. The clock goes with them, as the log stamps
  its records: its public header is `reborn/core/clock.h`.
- **`src/platform/`** keeps windows, input and events: `win32_platform.c`, `xlib_platform.c` and
  what belongs to them.
- **Inside `core`** the log and these services still use each other. Those the log calls (console,
  clock) do not log.
- **`platform/window_native.h`:** `rb_window_get_native` gives a `rb_window_native`: the display
  (`HINSTANCE`, `Display *`) and the window (`HWND`, `Window`). Internal to the engine.
- **`renderer/vulkan/vulkan_surface.h`:** the extension the instance needs, and the surface from the
  handles; `vulkan_surface_win32.c` and `vulkan_surface_xlib.c`, one chosen by CMake. With a single
  window system per OS, the handles need not say which one they belong to.
- **`platform/platform_backend.h`:** what a window backend implements: startup, shutdown, opening and
  closing the window of a slot, its native handles. The pump too, which is public as it is: its loop
  is the system's own.

The surface and the window backends change now. The files move in the pass over the layout and take the prefix `rb_os_` in
the one over the names.

## Consequences
- With the moves, no folder includes one above it.
- The renderer includes an OS header in one file per system, where ADR 0013 had none.
- A window system added beside Xlib needs its surface file, a field in `rb_window_native` that says
  which one it is, and a choice between the two at run time.
