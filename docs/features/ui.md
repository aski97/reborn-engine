# User interface

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.3 (2026-12-13) |
| **Updated** | v0.4.0 (2026-12-14) |
| **Code** | `engine/include/reborn/ui/ui.h`, `engine/src/ui/ui.c` |
| **ADRs** | [0052](../adr/0052-user-interface.md), [0031](../adr/0031-hud-scale-and-clamp.md), [0044](../adr/0044-blink-buttons-and-pause.md), [0062](../adr/0062-public-functions-read-again.md) |

## Summary
Buttons for menus and HUDs. The engine knows how they behave (where each one is, which the mouse is
on, what a press does); each game draws them its own way.

## Spec
- **Never draws:** a widget has no color, font or texture. The game goes through the list and draws
  each widget by its state.
- **Immediate:** the list is made again from the game's state whenever it is needed. The one drawn
  and the one a press is tested against come from the same function, so they agree.
- **Layout:** `rb_ui_layout` measures the window in units of a whole number of pixels
  (`rb_text_pixel_scale`); `rb_ui_layout_rect` places a rectangle in units from the window's middle
  or its top right corner.
- **Widgets:** `rect`, `label` (31 characters), `name` (unique in the list: the identity, whatever
  the label says), `disabled`, `action` (the game's own number). At most 32 a list. Where two
  overlap, the last added is on top and gets the press.
- **Press:** the left button goes down on a widget, which is then held, and comes up over the same
  one, found by `name`: `pressed`. Let go elsewhere, or when the window loses the focus, it does
  nothing. The interface takes both events, on a disabled widget too, which is never pressed: the
  game beneath does not see them.
- **State:** `RB_UI_STATE_IDLE`, `RB_UI_STATE_HOVERED` (only the topmost under the mouse),
  `RB_UI_STATE_HELD` (while the mouse is over it; meanwhile the others stay idle),
  `RB_UI_STATE_DISABLED`.
- **Agents:** `rb_ui_list_reply` adds a `widgets` object to a command's reply: each by name, with
  label, `disabled`, and the rectangle and center in window pixels, where `input.click` goes: it
  presses in the next step and releases, when the widget acts, in the one after (`step 2`).
- Nothing allocated, no global state, any thread (an `rb_ui` by one at a time).
- **Not yet:** sliders, check boxes, text fields, panels; keyboard and pad navigation; a ready-made
  look for tools.

## Design
```mermaid
flowchart LR
    S["game state"] --> L["the game's function<br/>rb_ui_list_add..."]
    L --> Q["rb_ui_list"]
    E["rb_event"] --> B["rb_ui_handle_event"]
    Q --> B
    B -->|pressed: action| I["game input"]
    B -->|not taken| I
    Q --> T["rb_ui_get_state"]
    B --> U["rb_ui<br/>(the mouse, the widget held)"]
    U --> T
    T --> D["the game's drawing"]
```

In a game's layers (ADR 0014): the input layer makes the list and gives it the events, the view
draws it, the glue replies with it.

## API
```c
/* Input: the list, from the state. */
static void my_widgets(const my_state *state, rb_vec2 window, rb_ui_list *out) {
    rb_ui_layout layout = rb_ui_layout_make(window, 180.0f);
    out->count = 0;
    rb_rect rect = rb_ui_layout_rect(&layout, RB_UI_ANCHOR_CENTER, 0, 0, 80, 14);
    rb_ui_list_add(out, &(rb_ui_widget){.rect = rect,
                                        .label = "BUY 20", .name = "lamp",
                                        .disabled = state->coins < 20, .action = MY_BUY_LAMP});
}

/* on_event: the interface first. */
rb_ui_response response = rb_ui_handle_event(&game->ui, &list, event);
if (response.pressed != NULL) {
    my_do(response.pressed->action);
} else if (!response.taken) {
    my_game_event(event);
}

/* render: this game's look. */
for (u32 i = 0; i < list.count; ++i) {
    my_draw_button(&list.items[i], rb_ui_get_state(&game->ui, &list, &list.items[i]));
}
```
Examples: Blink (square, framed), Orbit (pills that fill under the mouse), the sandbox's hall 2.2,
which changes look with a button.

## Decisions
- The engine's behavior, the game's look; a list made from the state, not objects kept; events to
  the interface first (ADR 0052: A1, B1, C1). A press acts at the release (ADR 0062: C1, D1, which
  replaces D1 of ADR 0052).
- `name` apart from `label`: "BUY 20" becomes "ON", the lamp stays `lamp`.

## Future work
- The debug UI and the console (sliders, panels, text) and the editor's windows, on this behavior,
  with a look of their own shared among the tools.
- Keyboard and pad navigation.

## History
| Version | Date | Change |
|---|---|---|
| v0.3.3 | 2026-12-13 | First version: layout, buttons, hover, press, the reply (ADR 0052) |
| v0.4.0 | 2026-12-14 | A press acts at the release, over the same widget; `RB_UI_STATE_HELD` (ADR 0062) |
| v0.4.0 | 2026-12-17 | Names by the rules (ADR 0057): `rb_ui_list_`, `rb_ui_get_state`; the enums' values `RB_UI_ANCHOR_`, `RB_UI_STATE_` |
