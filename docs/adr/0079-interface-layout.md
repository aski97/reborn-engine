# 0079 — The interface's layout: nine anchors, and strips cut from a rectangle

- **Status:** Accepted
- **Date:** 2026-12-26

## Context
A rectangle is placed from the window's middle or its top right corner
([ADR 0052](0052-user-interface.md)); the rest is sums by hand:

- Seedling's hand, at the bottom left, computes its place from the window's height.
- Blink's menu is a top and a step, `-24 + 2 * 20`; the record under it is at 62, in another file. A
  fifth button, SETTINGS, would cover it.
- The sandbox cuts names that are too long at 26 bytes: half an accented letter may be left, and
  bytes do not say how wide a text is.

Next come Seedling's shop (icon, name, price, button on each row), its action menu, a settings page
in each game.

## Options
**A. Which way a distance goes from an anchor**
1. Inward from an edge, right and down from the middle: 6, 6 is the same margin in every corner. What
   the top right corner does already.
2. Always right and down: one rule; negative numbers in three corners out of four, and today's
   callers change.

**B. Rows, columns, grids**
1. Strips cut from a rectangle, which keeps what is left: one function gives rows, columns, grids and
   margins, of any size, with nothing stored. A panel as large as its contents needs its size worked
   out first.
2. A grid of equal cells: right for icons; a shop's columns are not equal.
3. Containers one inside the other, which measure their contents and then place them (Java's
   `LayoutManager`): panels fit by themselves; a tree to build and two passes before a rectangle is
   known. Much code for a shop and a settings page.

**C. Where the cut lives**
1. In `math.h`, beside `rb_rect`: usable anywhere; its only users are interfaces, and each size is
   multiplied by the unit by hand.
2. In `ui.h`, given the layout: sizes in units, as for the anchors.

**D. A text wider than its room**
1. The part that fits, cut at a character, sharing the text's characters.
2. The same with "..." added: a text to compose in an arena, and a look chosen for every game.

## Decision
**A1, B1, C2, D1.**

- `rb_ui_anchor` has the window's four corners, the middles of its four sides and its middle.
- `rb_ui_layout_cut(layout, rect, side, size, gap)` takes a strip off `rect` and leaves the rest in
  it. With too little room a strip keeps its size and goes past the opposite side, the next ones from
  that side after it: something sticks out, nothing is squashed. Strips cut from opposite sides may
  then overlap.
- `rb_text_fit(style, text, width)` in `text.h`.
- Blink's and Orbit's menus and Blink's shop are cut, and look the same; the line under a menu is cut
  from what its buttons leave.

## Consequences
- One more button moves what is under it.
- The input layer and the view share the function that cuts, so what is drawn beside a button is on
  its row.
- Containers can come later on top of this: they too end in rectangles. The editor of interfaces, if
  there is one, may be what asks for them.
