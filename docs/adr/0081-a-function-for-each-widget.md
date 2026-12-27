# 0081 — A function for each kind of widget: what it cannot do without is a parameter

- **Status:** Accepted
- **Date:** 2026-12-27

## Context
`rb_ui_list_add` takes an `rb_ui_widget`, which since the sliders
([ADR 0080](0080-sliders-and-check-boxes.md)) has the fields of three kinds. In a struct a field left
out is zero, and compiles: a widget without a name or a slider without limits is found only by
running the program. So is a `checked` given to a slider, which does nothing. Text fields will add
more fields.

## Options
**A. How a kind's fields are kept**
1. One struct with those of every kind: one array, one loop to test and to draw.
2. A union of them: says whose each field is; C does not check which one is read. It saves nothing
   today: 88 bytes either way.
3. A struct for each kind around a common part: of different sizes, they no longer fit in one array.

**B. How a widget is added**
1. One function that takes the struct, as today: a new field breaks no caller, nothing is required.
2. A function for each kind, every field a parameter: nothing is forgotten; five numbers in a row are
   easily swapped, and each new field breaks every caller.
3. A function for each kind, with a struct of its own: a field of another kind does not compile, one
   left out does; three more public types.
4. A function for each kind: what it cannot do without is a parameter, the rest is set on the widget
   returned.

**C. A slider's limits**
1. `value`, `min`, `max`: one left out does not compile, two swapped do.
2. A struct with limits and step: the opposite.

## Decision
**A1, B4, C1.**

- `rb_ui_list_add_button(list, rect, name, action)`, `rb_ui_list_add_check_box(..., checked)` and
  `rb_ui_list_add_slider(..., value, min, max)` replace `rb_ui_list_add`. The common part comes
  first, always in the same order.
- `label`, `disabled`, `step` and `thumb_width` are set on the widget returned: zero already means
  something for each. `label` beside `name`, of the same type, would be easily swapped with it.
- A slider's limits are checked when it is added too: the call that has them wrong stops, not a
  later one that draws or drags it.

A function for each kind, and not one for all, because each kind asks for different data.

## Consequences
- A new kind brings its function; a new optional field breaks no caller.
- The widget returned has every field: `checked` can still be written on a slider, to no effect.
- `rb_ui_widget` stays public, for the game to draw by. With a kind that has many fields of its own,
  A can be decided again without changing these functions' parameters.
