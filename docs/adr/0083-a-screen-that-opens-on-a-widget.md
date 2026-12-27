# 0083 — A screen that opens on a widget of the game's choice

- **Status:** Accepted
- **Date:** 2026-12-27

## Context
With the keys, a screen starts from its first widget or from where they left it
([ADR 0082](0082-the-keys-on-the-widgets.md)). Seedling's menu must open on what was chosen last,
which may not be where the keys were: the player moved and left with Esc, or chose with the mouse.
The shop will ask for the same. The focus lives in `rb_ui`: without the engine a game would write its
fields by hand.

## Options
1. **A function, called when the screen opens** — says when, which only the game knows; one more
   call to remember.
2. **A field of the list, "start here"** — nothing to call; the list is made again at each use, and
   the engine cannot tell a screen that opens from one already open: whether the field or the focus
   left there wins has no right answer.
3. **The widget wanted put first in the list** — nothing new; the entries change place each time, and
   the hand cannot learn them.

## Decision
**1.** `rb_ui_set_focus(ui, name)` gives the focus to the keys, on that widget.

- By name, as everything else asks for a widget: the list may not be made yet.
- The mouse lying over the screen does not take the focus; it does as soon as it is used.
- A widget missing or disabled leaves it to the first enabled one, as in any screen.

## Consequences
- Nothing changes for the screens that do not call it.
- The sandbox's interface hall opens on the widget pressed last.
