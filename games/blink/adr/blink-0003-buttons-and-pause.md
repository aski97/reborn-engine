# blink-0003 — Blink: buttons on screen, title pages, a pause

- **Status:** Accepted
- **Changed by:** [0052](../../../docs/adr/0052-user-interface.md) (A1: how the buttons work is the engine's;
  `blink.state` calls them `widgets`), [0082](../../../docs/adr/0082-the-keys-on-the-widgets.md) (the
  arrows, Enter and Space use the buttons; with none in focus Space plays from the menu, not from a
  page)
- **Date:** 2026-12-06
- **Formerly:** 0044

## Context
Blink's title shows the logo and waits for Space; what each kind does and who made the sounds have
nowhere to go, and a player who must step away loses the game. What is missing are
buttons a mouse can press: a legend and the credits behind them, and a pause and resume on screen.

The field fills the window and targets may spawn anywhere, under the HUD too: a button over the
field and a target under it would compete for the same click. A pause in a reflex game must stay
fair: a player who sees the field while time stands still can aim, and click the moment it runs.

## Options
**A. Where the button lives**
1. In Blink, immediate mode: the input layer lays the buttons out from the state and the window
   (rectangles in pixels, a label, the action each stands for), the view draws the same list. When
   a second game wants buttons (Orbit's pause), it moves to the engine with its ADR, Blink's
   migration and a sandbox hall.
2. In the engine now (`rb_ui_button`): ready for Orbit, but shaped on one user.

**B. What a pause does**
1. A pause in the rules: time stops, the field hides (targets, effects, popups); PAUSED and a
   RESUME button; resuming shows READY for `ready_time`, then the field and the time come back.
2. Time stops, the field stays visible but dimmed, resuming is immediate: simpler, but the player
   can aim while paused.
3. The engine's pause (ADR 0022): it stops every update, but it is the agents' tool (`pause`,
   `step N`); a game paused by its player would advance under an agent's steps.

**C. A target under the pause button**
1. A keep-out rectangle in the tuning (world units): no target spawns over it; the button sits in
   it, in the window's top right corner.
2. The button always takes the click: a target under it cannot be clicked there, and can cost a
   life.

## Decision
**A1, B1, C1**, with:
- Title pages in the rules (`blink_page`: menu, legend, credits), shown by `BLINK_ACTION_PAGE`;
  the menu's buttons PLAY, LEGEND, CREDITS, a page's BACK. A click on the title outside a button
  does nothing (it used to start a game): a click beside LEGEND must not start one.
- `BLINK_ACTION_PAUSE` while READY, PLAYING or LEVEL, `BLINK_ACTION_RESUME` while paused (a pause
  during the READY that follows stops it again); events PAUSED and RESUMED, for the log.
- Keys: Space plays, L and C show the legend and the credits (again: back), Esc pauses and
  resumes; the window losing its focus or minimized pauses.
- The keep-out rectangle by default: 1.1 units square in the field's top right corner. The HUD's
  unit is a whole number of pixels, at most a twentieth of a world unit's (ADR 0031): the button,
  12 HUD units with its 6 of margin, always fits inside. The lives move to its left.
- `blink.state` adds `page`, `paused`, `resume_wait` and the `buttons` with their pixels, for agents
  to press them.

## Consequences
- A game can be paused and left; it resumes fairly. Old seeds play slightly differently: a target
  that would have spawned in the corner moves out of it.
- The input layer reads the state (which buttons show) besides the event.
- Buttons, focus-lost pause and the keep-out are Blink's: the second game that needs them brings
  them to the engine. There the split is already drawn: the engine's GUI owns the rules (layout,
  hit test, hover and press, the action a button stands for: `blink_input_buttons` and
  `blink_button_at` today), each game its look (colors, textures, sprites: `blink_draw_buttons`).
