# 0096 — The window's size, by command

- **Status:** Accepted
- **Date:** 2026-12-31

## Context
Who tries a game must see it in a small window and in a narrow one: that is where the interface gets
out of its place. An agent had no way to: the size is given once, when the window opens, and nothing
could change it. It opens larger where the desktop is scaled, too, so a session with the mouse
recorded on one computer does not fit another.

## Options
**A. Who can change it**
1. The command alone, over a function inside the engine — what is needed today; a game that wants the
   sizes on its settings page waits for the public one.
2. A public function too, `rb_window_set_size` — ready for that page; no game asks for it, and one
   taken back later breaks who used it.

**B. The measure**
1. Pixels of the window's inside — those of `input.click`, of the captures and of a game's state; the
   same on every computer.
2. Logical units, as in `rb_window_desc` — as large to the eye everywhere; other pixels for each
   desktop's scale.

**C. A fullscreen or minimized window**
1. Refused, with the reason — nothing happens that was not asked.
2. Brought back to a normal window first — one command less; the player's fullscreen is lost.

## Decision
**A1, B1, C1.** `window.size [<width> <height>]`, beside `window.fullscreen` and with its reply:
`fullscreen`, `width`, `height`, as they are now.

- The system has the last word: Windows limits a window to about the screen's size, at once; on Linux
  the window manager decides, and the size changes in one of the next frames. So the reply says what
  the window is, not what was asked.
- A maximized window becomes a normal one on Windows.

## Consequences
- A session that begins with `window.size` plays the same on every computer whose screen has room.
- When a game wants it, the function moves to the public header as it is.
