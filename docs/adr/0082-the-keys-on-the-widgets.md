# 0082 — The keys on the widgets: one focus, of the mouse or of the keys

- **Status:** Accepted
- **Date:** 2026-12-27

## Context
Widgets answer to the mouse alone ([ADR 0052](0052-user-interface.md),
[0080](0080-sliders-and-check-boxes.md)). Seedling is played with the keyboard and its menu will be
too; the settings pages have sliders. The mouse says by itself which widget is meant; a key does not:
one widget must have the **focus**, which the arrows move and Enter presses.

The arrows belong to the games as well: in Orbit they turn the arc, with a pause button on screen.

## Options
**A. The mouse and the keys**
1. One widget lit, of whichever was used last: a state for each game to draw, as today.
2. The focus and the mouse's widget apart, as on a desktop: two lit buttons, one state more to draw.
   A text field will need it: the mouse passing over a button must not take the keyboard from it.

**B. Who says which keys**
1. The engine, always: it would take the arrows from Orbit's game.
2. The game, which turns each key into a call: free; every game writes again what a held key does.
3. The engine, for the screens that ask: a field of the list, zero being no key.

**C. Where an arrow goes**
1. The next in the list: simple; wrong in a grid.
2. The nearest that way, by the rectangles: right for columns, rows and grids with nothing to say.
3. Neighbors written for each widget: full control, much to write and to keep right.

**D. Where the focus starts**
1. Nowhere, until an arrow: the first press only shows it, and Enter does nothing in a pause.
2. The first widget, always: a button lit far from the mouse, for who plays with it.
3. The first widget, unless the mouse was used last.

**E. How far a key moves a slider without steps**
1. A twentieth of its range.
2. As much as a new field says: nobody asks for it yet.

## Decision
**A1, B3, C2, D3, E1.**

- `keys` of `rb_ui_list`: `RB_UI_KEYS_NONE`, `RB_UI_KEYS_ARROWS`, `RB_UI_KEYS_ARROWS_AND_WASD` (for a
  game that walks with either; Blink's S is its shop). Enter and Space press, at once.
- `RB_UI_STATE_HOVERED` becomes `RB_UI_STATE_FOCUSED`: a press would act on it, whoever it is from.
  A state for the mouse alone comes back with text fields, when the two can differ.
- Any key gives the focus to the keys, also one that is the game's: Esc shows a pause with its first
  button ready. The first place the mouse is seen at is no move: the system tells it when the window
  opens.
- A widget lies on the side where it is farther, so none is out of every arrow's way; in a scattered
  layout a nearer one can still hide another. Those disabled are passed over; past the last one an
  arrow does nothing.
- With steps, a key brings a slider to the next one (72 goes to 75 or 70, by 5).
- Nothing with the focus: Enter and Space are the game's. So are releases, shortcuts with Ctrl, Alt or
  Super, and the repeats of a key pressed before the screen took keys.
- `rb_ui_list_reply` takes the `rb_ui` too, and says which widget is `focused`.

What Space does on a title with nothing in focus, whether it starts a game, stays each game's.

## Consequences
- Blink and Orbit draw no new state; their titles open with PLAY lit.
- A list must be zeroed, or its `keys` set, as its `count`.
- A pad will move the same focus, by its own events.
- A screen that opens on a widget other than the first (Seedling's last choice) will ask for a way to
  say so.
