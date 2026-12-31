# User interface

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.3 (2026-12-13) |
| **Code** | `engine/include/reborn/ui/ui.h`, `engine/src/ui/ui.c` |
| **ADRs** | [0052](../adr/0052-user-interface.md), [0031](../adr/0031-hud-scale-and-clamp.md), [blink-0003](../../games/blink/adr/blink-0003-buttons-and-pause.md), [0062](../adr/0062-public-functions-read-again.md), [0079](../adr/0079-interface-layout.md), [0080](../adr/0080-sliders-and-check-boxes.md), [0081](../adr/0081-a-function-for-each-widget.md), [0082](../adr/0082-the-keys-on-the-widgets.md), [0083](../adr/0083-a-screen-that-opens-on-a-widget.md), [0090](../adr/0090-panels-that-scroll.md) |

## Summary
Buttons, check boxes, sliders and panels that scroll, for menus and HUDs, used with the mouse or the
keyboard. The engine knows how they behave (where each one is, which has the focus, what a press or a
drag does); each game draws them its own way.

## API
```c
/* Input: the list, from the state. */
static void my_widgets(const my_state *state, rb_vec2 window, rb_ui_list *out) {
    rb_ui_layout layout = rb_ui_layout_make(window, 180.0f);
    out->count = 0;
    out->keys = RB_UI_KEYS_ARROWS;                         /* a menu: the arrows go through it */
    rb_rect panel = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER, 0, 0, 120, 60);
    rb_rect row = rb_ui_layout_cut(&layout, &panel, RB_UI_SIDE_TOP, 14, 4);   /* 14 high, a gap of 4 */
    rb_ui_widget *lamp = rb_ui_list_add_button(out, row, RB_STRING("lamp"), MY_BUY_LAMP);
    lamp->label = RB_STRING("BUY 20");
    lamp->disabled = state->coins < 20;
    row = rb_ui_layout_cut(&layout, &panel, RB_UI_SIDE_TOP, 14, 4);
    rb_ui_widget *volume = rb_ui_list_add_slider(out, row, RB_STRING("volume"), MY_VOLUME,
                                                 state->volume, 0, 100);
    volume->step = 5;
    volume->thumb_width = 6 * layout.unit;
}

/* on_event: the interface first. */
rb_ui_response response = rb_ui_handle_event(&game->ui, &list, event);
if (response.pressed != NULL) {
    my_do(response.pressed->action);                       /* a button; a check box to flip */
} else if (response.changed != NULL) {
    my_set(response.changed->action, response.value);      /* a slider; a panel: response.scroll */
} else if (!response.taken) {
    my_game_event(event);
}

/* render: this game's look. */
for (u32 i = 0; i < list.count; ++i) {
    my_draw_widget(&list.items[i], rb_ui_get_state(&game->ui, &list, &list.items[i]));
}
```
Examples: Blink (square, framed), Orbit (pills that fill under the mouse), Seedling (painted frames,
rows that scroll), the [sandbox](sandbox.md)'s halls, where a button changes the look.

## Spec
- **Never draws:** a widget has no color, font or texture. The game goes through the list and draws
  each widget by its state.
- **Immediate:** the list is made again from the game's state whenever it is needed. The one drawn
  and the one a press is tested against come from the same function, so they agree.
- **Layout:** `rb_ui_layout` measures the window in units of a whole number of pixels
  (`rb_text_pixel_scale`); `rb_ui_layout_rect` places a rectangle in units from the window's middle,
  a corner or the middle of a side. `rb_ui_layout_cut` takes strips off it: rows, columns, the cells
  of a grid, and what no cut took has the room that remains.
- **Widgets:** `rect`, `label` (of any length, composed in the frame arena when it changes), `name`
  (unique in the list: the identity, whatever the label says), `disabled`, `action` (the game's own
  number). At most 32 a list. Where two overlap, the last added is on top and gets the press.
- **The values are the game's:** a widget shows a copy, the response says the new one, the game keeps
  it.
- **Press:** the left button goes down on a widget, which is then held, and comes up over the same
  one, found by `name`: `pressed`. Let go elsewhere, or when the window loses the focus, it does
  nothing. The interface takes both events, on a disabled widget too, which is never pressed: the
  game beneath does not see them. A check box is pressed as a button.
- **Sliders** change while they are dragged, wherever the mouse goes, by whole steps or to any value.
  A press beside the thumb brings it there. `rb_ui_slider_thumb` tells where to draw it; without a
  `thumb_width` the slider is a bar that fills.
- **Panels that scroll:** the widgets added between `rb_ui_list_scroll_begin` and `_end` are inside,
  all of them, seen or not, and count among the 32. The wheel moves the panel the mouse is on, a drag
  its bars (`rb_ui_scroll_bar`), one way or both. To draw, each widget is cut to its panel's `view`
  (`rb_ui_list_get_panel`, `rb_renderer_set_clip`).
- **Keyboard:** a list says which keys it takes, `RB_UI_KEYS_ARROWS` or `_ARROWS_AND_WASD`; none by
  default, as while the game is played. The arrows move the focus to the nearest enabled widget that
  way, left and right move a slider, Enter and Space press at once; a panel follows the focus. The
  focus is one, of the mouse or of the keys, whichever was used last. With no focus Enter and Space
  are the game's.
- **A screen that opens** starts from its first enabled widget, or the one `rb_ui_set_focus` names:
  the item chosen last.
- **State:** `RB_UI_STATE_IDLE`, `RB_UI_STATE_FOCUSED` (the mouse or the keys are on it, one at most),
  `RB_UI_STATE_HELD` (while the mouse is over it; meanwhile the others stay idle),
  `RB_UI_STATE_DISABLED`.
- **Agents:** `rb_ui_list_reply` adds to a command's reply `focused`, the name of the widget with the
  focus, and a `widgets` object: each by name, with its label, `disabled`, what its kind has
  (`checked`, `value`, `scroll_y`...), and the rectangle and center in window pixels, where
  `input.click` goes: it presses in the next step and releases, when the widget acts, in the one after
  (`step 2`).
- Nothing allocated, no global state, any thread (an `rb_ui` by one at a time).
- **Not yet:** text fields, navigation with a pad, panels inside panels, a ready-made look for tools.

## Design
```mermaid
flowchart LR
    S["game state"] --> L["the game's function<br/>rb_ui_list_add_button..."]
    L --> Q["rb_ui_list"]
    E["rb_event"] --> B["rb_ui_handle_event"]
    Q --> B
    B -->|pressed, changed| I["game input"]
    B -->|not taken| I
    Q --> T["rb_ui_get_state"]
    B --> U["rb_ui<br/>(the mouse, the widget held,<br/>the one the keys are on)"]
    U --> T
    T --> D["the game's drawing"]
```

In a game's layers (ADR 0014): the input layer makes the list and gives it the events, the view
draws it, the glue replies with it.

`name` is apart from `label` because a label changes: "BUY 20" becomes "ON", the lamp stays `lamp`.

## History
| Version | What it brought |
|---|---|
| v0.3.3 | Layout, buttons, hover, press, the command reply |
| v0.4.0 | A press acts at the release, over the same widget; `RB_UI_STATE_HELD`; labels of any length; `rb_ui_list_`, `rb_ui_get_state`: new names |
| v0.5.0 | Check boxes, sliders, panels that scroll; the keyboard; rows, columns and grids; every corner and side; a function for each kind (`rb_ui_list_add_button`); `RB_UI_STATE_FOCUSED` in place of `_HOVERED` |
