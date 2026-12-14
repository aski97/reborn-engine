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

## Decision
**A1, B1.** B1 replaces J1 of ADR 0013.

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

The surface changes now. The files move in the pass over the layout and take the prefix `rb_os_` in
the one over the names.

## Consequences
- With the moves, no folder includes one above it.
- The renderer includes an OS header in one file per system, where ADR 0013 had none.
- A window system added beside Xlib needs its surface file, a field in `rb_window_native` that says
  which one it is, and a choice between the two at run time.
