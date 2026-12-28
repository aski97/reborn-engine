# 0086 — Fullscreen: a window without borders, as large as its monitor

- **Status:** Accepted
- **Date:** 2026-12-28

## Context
The games' settings pages are to offer fullscreen, and the platform has no command that changes a
window once it is open: [ADR 0006](0006-platform-layer.md) left them for this moment (G3). What the
games call and the key in the players' files are hard to change later.

## Options
**A. What fullscreen is**
1. A window without borders, as large as the monitor it is on — Alt+Tab at once, the monitor and the
   other windows untouched; the systems usually skip the desktop's composition for it, so it shows
   frames about as soon as the next option. Always at the monitor's resolution.
2. The monitor taken for the game alone, at a resolution of its own — fewer pixels for a slow GPU; a
   black screen at each switch, the other windows moved, a crash that leaves the wrong resolution.
   Drawing at a lower resolution and enlarging gives the same without touching the monitor.

**B. The interface**
1. A function that sets it and one that tells it, `rb_window_set_fullscreen` and
   `rb_window_is_fullscreen` — on Linux the window manager decides, and the player can change it from
   the desktop, so what was asked and what is are two things.
2. An enum of modes (window, borderless, exclusive) — worth it only with A2.

**C. A game that starts fullscreen**
1. Asked in `init`, as the vsync is — nothing more in the interface; the window is seen at its size
   for a moment.
2. A field of `rb_window_desc` — no such moment; the settings would be read in `configure`, before the
   log starts.

## Decision
**A1, B1, C1.**

- **Windows:** the borders are taken off and the window covers its monitor, at once; its place, size
  and whether it was maximized are kept to give them back. Another resolution of the monitor, or a
  move to a monitor at another scale, and it covers it again. A minimized window is restored first.
- **Linux:** a request to the window manager (`_NET_WM_STATE_FULLSCREEN`, EWMH), which picks the
  monitor, keeps the old size and answers later. Without one that can, as in the tests' container, the
  window stays as it is and the log says so.
- **No event of its own:** the resize that comes with it is what a game acts on.
- **In the games** it is a setting, `"fullscreen": false` in `settings.json` beside the others
  ([ADR 0085](0085-the-players-settings.md)): a row on the page, and F11 anywhere. Not Alt+Enter:
  Enter presses the widget with the focus. It is the player's wish: changed from the Linux desktop, the
  setting stays.
- **`window.fullscreen [on|off]`**, for who drives a game from outside.

## Consequences
- A `settings.json` without the key opens the game in a window, as before.
- Where the desktop changed the window and the setting stayed, the first F11 only brings the setting
  back in line, and the second changes the window. F11 from what the window is would not be better: on
  Linux that comes later, so two quick presses would ask for the same thing.
- C2 can come later as a field that defaults to zero, if the moment at the start disturbs.
- A game too heavy for the monitor's resolution asks for offscreen images, not for A2.
- A native Wayland backend has the same request to its compositor: the interface holds.
