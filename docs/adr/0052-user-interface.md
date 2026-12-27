# 0052 — User interface: the engine's behavior, each game's look

- **Status:** Accepted
- **Changed by:** [0062](0062-public-functions-read-again.md) (D1: a button acts when the mouse's
  button comes up over it), [0082](0082-the-keys-on-the-widgets.md) (A1: hovered is focused, by the
  mouse or by the keys)
- **Date:** 2026-12-13

## Context
Blink draws its own buttons (ADR blink-0003) and Orbit, the second game, wants them: a menu, a
pause, a resume. Both need the same things: rectangles from anchors of the window in whole pixels
(ADR 0031), which button a press is for, which one the mouse is on, a list an agent can read and
click. They must not look the same: a game's buttons are part of its art.

More users are planned: the debug UI, the in-game console, the editor, each with sliders, text
fields and panels, and a look of their own. What is chosen here must hold for them.

## Options
**A. What the engine owns**
1. The behavior: layout, hit test, hover, press, disabled. A widget carries what it is (rectangle,
   label, name, state, the game's number for its action), never a color; the game draws the list.
2. Behavior and drawing, with a style (colors, borders) to fill — quick for plain buttons; every
   look a style did not foresee (Orbit's pills, a sprite, an animation) asks for a new field.
3. Only a rectangle test; each game keeps its buttons — the same code twice, a third with the debug
   UI.

**B. How widgets live**
1. A list made again from the state whenever it is needed (immediate mode, as in Blink): nothing to
   keep in step with the game; what lasts between events (today the mouse) sits in a small `rb_ui`.
2. Objects created once, shown and hidden, with callbacks (retained mode) — a second state beside
   the game's, to keep in step by hand.
3. Widgets that act while they are drawn (`if (button(...))`) — the shortest to write; the rules and
   the input would run inside `render`, against the games' layers (ADR 0014).

**C. How the game learns of a press**
1. An event goes to the interface first: the reply says which widget was pressed and whether the
   event was the interface's. The game gets only the rest.
2. The game asks which widget is under the mouse and decides itself — each game writes again that a
   disabled button swallows a click.

**D. A press acts when the button goes down, or when it comes up over the same widget**
1. Down: what Blink does, immediate, right for a game.
2. Up, as desktop programs do: a press can be taken back by moving away.

## Decision
**A1, B1, C1, D1**: `reborn/ui.h`.
- `rb_ui_layout_make(window, design_height)` and `rb_ui_rect(&layout, anchor, x, y, w, h)`: units of
  whole pixels, from the window's middle or its top right corner (other anchors with their first
  user).
- `rb_ui_widget {rect, label, name, disabled, action}` in an `rb_ui_list`, at most 32, in drawing
  order: where two overlap, the last is on top. `name` is the identity, unique in the list: an
  agent asks for it whatever the label says now.
- `rb_ui_event(&ui, &list, event)` → `{pressed, taken}`; `rb_ui_state_of(&ui, &list, widget)` →
  idle, hovered or disabled, what a game draws by. A disabled widget takes its press and does
  nothing: the game beneath never sees it.
- `rb_ui_reply` puts the list in a command's reply, as `widgets`.
- `rb_rect_contains(rect, point)` in `reborn/math.h`: the test Blink had twice.
- Blink migrates and looks the same; its `blink.state` says `widgets` and `disabled` where it said
  `buttons` and `dim`.

**How it grows**, each with its first user and without breaking a caller:
- other kinds (slider, checkbox, text field): a `kind` in the widget, zero being the button, and the
  kind's values;
- what lasts between events (the widget being dragged, the one with the keyboard's focus) in
  `rb_ui`, matched by name, so that it survives the list made again;
- keyboard and pad navigation, a press on release: in `rb_ui_event`, whose reply has room for it;
- a ready-made look for the tools of the engine (debug UI, console, editor), in a module of its own
  on top of this one: the games go on drawing theirs.

## Consequences
- A game writes the list and the drawing, and nothing else of its interface. Orbit's input layer has
  no hit test.
- Building the list twice a frame costs a few hundred bytes of copies: nothing for a menu. Lists of
  hundreds of rows will want scrolling, not a larger cap.
- A widget's pointer is good only until its list is made again: what must last is its name.
