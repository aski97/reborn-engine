# 0090 — Panels that scroll: a widget that holds the others

- **Status:** Accepted
- **Date:** 2026-12-30

## Context
Seedling's shop has more rows than its panel has room for. The renderer can cut them to the panel
([ADR 0089](0089-draws-cut-to-a-rectangle.md)); what is missing is the behavior. With eight rows of 20
in 100, the contents can go from 0 to 60: the wheel, a bar and the keys are three ways to change that
one number.

The delicate part is the rows. One that is hidden must not be pressed where it would be, over the
button below the panel; one the arrows go to must come in view.

## Options
**A. What the panel is**
1. A widget of the list: those added between its begin and its end are inside it, and presses, focus
   and commands know what shows.
2. A thing apart, which only keeps the place: every game connects presses and arrows to it, and gets
   them wrong in its own way.

**B. Who remembers how far it is**
1. The game, as a slider's value ([ADR 0080](0080-sliders-and-check-boxes.md)): the engine answers
   with the new place.
2. The engine: a variable less in the game, a rule unlike the other widgets', and a shop opened again
   that starts nobody knows where.

**C. Which way**
1. Both, each when the contents are larger that way.
2. Down only: less code, an interface to change when a map comes.

**D. The bar**
1. The engine says where it is, the game draws it, as a slider's thumb.
2. The engine draws it: the same in every game.

**E. The arrows**
1. They move the focus, and the panel follows it.
2. They scroll: right for a long text; in a shop the row chosen may be left behind.

## Decision
**A1, B1, C1, D1, E1.**
```c
rb_rect rows = rb_ui_list_scroll_begin(&list, panel, RB_STRING("seeds"), MY_SEEDS,
                                       &(rb_ui_scroll_desc){.content = {0.0f, height},
                                                            .scroll = my_scroll,
                                                            .bar_width = bar});
/* the rows, cut from `rows` and added as ever */
rb_ui_list_scroll_end(&list);
```
- **The contents' size** is the game's to say; 0 is as large as the view, so rows as wide as it need
  no sum. A bar takes its room from the view only when there is something to scroll.
- **What is hidden** is neither pressed nor found under the mouse. An arrow goes through all of a
  panel before it leaves it; from outside, it enters where the panel shows something. Enter on a
  hidden widget only brings it in view: nothing is done to what the player does not see.
- **The wheel** goes to the panel under the mouse, and is taken at its end too: the game beneath does
  not zoom by surprise. A panel that scrolls only sideways goes by the ordinary wheel.
- **A bar** is a slider along a side: grabbed, dragged and pressed beside its thumb alike.
- **Fractions** of a fine wheel are kept in the place, while the contents go to whole pixels.
- **A command's reply** says of each widget inside whether it shows, and its center is that of the
  part that does.

## Consequences
- A smooth scroll is the game's choice: it goes toward the place asked for a little at a time.
- The rows hidden count among the 32 widgets of a list.
- A place in pixels means less after the window changes size: past the end it shows the end.
- The two bars of a panel have one state, and light together.
- A screen that opens on a hidden row has still to work out how far to scroll by itself.
