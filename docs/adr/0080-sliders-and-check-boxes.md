# 0080 — Sliders and check boxes: a value the game owns, a thumb the engine places

- **Status:** Accepted
- **Date:** 2026-12-26

## Context
A button is the only widget ([ADR 0052](0052-user-interface.md)): it acts once, when it is let go.
The settings pages ask for two more:

- **A check box** (vsync): pressed as a button is, with a state to show.
- **A slider** (volume): it acts while it is held, follows the mouse out of its rectangle, and turns
  a place in pixels into a value.

How they look stays each game's. What a drag does is the same everywhere, and easy to get slightly
wrong.

## Options
**A. Who keeps the value**
1. The game: the widget carries a copy, the response says the new one, the game stores it. It goes
   through the game's actions as any input does; a line more for each slider.
2. The interface writes it, through a pointer in the widget: shorter; the state changes where no rule
   sees it.

**B. What a value is measured in**
1. From 0 to 1, always: the least to write in the engine; each game converts and rounds.
2. The game's own limits and step (0 to 100 by 5): an agent reads 70; the step is what a key will
   move by.

**C. When it changes**
1. While it is dragged: the volume is heard at once. A game that saves it does so once, later.
2. When it is let go: one change; it is set blindly.

**D. Where the thumb is**, the piece that is grabbed
1. The rectangle's edges are the limits: right for a bar that fills; a thumb drawn there sticks out,
   and the part outside cannot be grabbed.
2. The widget says how wide its thumb is, and the engine where: what is seen and what is grabbed are
   the same. None wide, it is the bar of the first option.

## Decision
**A1, B2, C1, D2.**

- `rb_ui_widget` has a `kind`, zero being the button; `checked` for a check box; `value`, `min`,
  `max`, `step` and `thumb_width` for a slider. A step of 0 is a continuous one.
- `rb_ui_response` has `changed`, the slider that moved, and its new `value`. A slider is never
  `pressed`; a check box is, and the game flips it.
- `rb_ui_slider_thumb(widget)` is the thumb's rectangle, to draw.
- A press beside the thumb brings it there, and the drag goes on from it; one on the thumb moves
  nothing until the mouse does. Both limits can be reached, whatever the step.
- While a slider is held the mouse's moves are the interface's, and it stays held wherever the mouse
  goes. A drag that the system cuts short (the window loses the focus) leaves the last value.
- A command's reply says `checked` for a check box, the slider's fields for a slider; a button's is
  as before.

## Consequences
- Blink and Orbit do not change: what they list are buttons.
- A slider that saves at each change would write the file many times in a drag: a settings page saves
  when it is left.
- A slider with a step has already what a key moves it by; a continuous one does not. Which widget the
  keys act on is still to decide.
- Sliders are horizontal. A vertical one, or a scroll bar, would be a field more.
