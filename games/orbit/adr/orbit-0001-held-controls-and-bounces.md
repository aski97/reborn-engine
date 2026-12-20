# orbit-0001 — Orbit: held controls, swept bounces, drawing between steps

- **Status:** Accepted
- **Changed by:** [orbit-0002](orbit-0002-livelier.md) (stars give points too; a miss resets the
  speed; a click on the title starts a game only on PLAY; resuming shows READY first)
- **Date:** 2026-11-28
- **Formerly:** 0030

## Context
Orbit (`TODO.md`, v0.3.0) is the second game: a ball bounces inside a ring; the player turns an arc
along the ring to keep it in, while the ring shrinks. It brings three things Blink did not have:
- **Input that lasts.** Blink's only input is a click, an instant: it becomes an action and the
  step consumes it. Orbit's arc turns for as long as a key is held: a press alone does not say how
  far, and the mouse, a position, is not an event either.
- **Where the ball touches matters.** The sandbox's bounce moves the ball a whole step, then checks
  whether it has passed the ring: the contact happened between the two. At Orbit's top speed, 9
  units per second, the ball travels 0.15 units a step (12 pixels at 720p); arriving at 60° it
  slides 0.13 units sideways, 2° of the ring, past the contact. Whether the arc caught the ball and
  where it sends it are decided by that point: a ball touching 1° inside the arc's end would be
  judged out, Blink's edge problem again (ADR blink-0001).
- **Things that move.** At 60 steps per second on a faster display, or with frames and steps out
  of phase, objects drawn as the last step left them stutter (ADR 0011, C2): the ball, the arc and
  the ring are drawn between the last two states, `alpha` of the way. The arc's angle wraps around
  (3.10 then -3.10 rad), and a ball served from the center jumps there.

ADR 0026 left the angle of a vector, lerp and the rest to their first user: Orbit needs them, and
the sandbox already interpolates by hand.

## Options
**A. How the arc is turned**
1. Keys only (arrows, A/D) — the least; a ring asks for the mouse.
2. Keys, and the mouse aiming: the arc turns toward the mouse's angle about the ring's center at
   the keys' top speed — the two are equal; the last one used leads (a mouse move aims, a turn key
   turns).
3. Keys, and the mouse placing the arc at once — responsive; far easier than the keys, and an arc
   that jumps breaks the drawing between steps.

**B. How held input reaches the rules**
1. A snapshot per step, `orbit_controls` (turn -1..1, an aim angle), made by the input layer from
   the events it has seen (held keys, the mouse); actions stay for instants (start, pause) — what
   Doom's `ticcmd` and Quake's `usercmd` are: a test or a replay feeds snapshots. One more
   parameter to the step.
2. Presses and releases as actions, the rules remembering what is held — Blink's step signature;
   the rules would track the devices, which the input layer is there to keep out.
3. The glue reads `rb_key_is_down` each step — the least code; the input is no longer pure nor
   testable, and the mouse needs the events anyway.

**C. How the ball leaves the arc**
1. From where it hit only (Pong, Breakout): toward the center, turned by its offset from the arc's
   middle, up to 60° at the ends — full control, no paths skimming the ring; the angle it came in at
   does not count.
2. A reflection, turned by the offset — more varied; shallow angles must be clamped, or the ball
   crawls along the ring in quick bounces.
3. A pure reflection (the sandbox) — the path is a fixed star, the player decides nothing.

**D. When the ball touches the ring**
1. At the end of the step (the sandbox) — simplest; the contact off by up to 2°, the ball up to 12
   pixels into the arc for a frame.
2. Substeps — the error divided by their count, never gone.
3. The exact time of impact: `|p + v t| = ρ` solved for `t` within the step, a quadratic; the ball
   bounces there and spends the rest of the step on its new path — exact at any speed; one formula,
   tested.

**E. Where the previous state lives, to draw between steps**
1. In the rules, a `_previous` field per moving thing (the sandbox's ball) — the rules know when a
   jump must not be blended; every moving thing adds a field only drawing needs.
2. The glue keeps a copy of the whole state before each step and the view blends the two ("Fix
   Your Timestep!") — the rules stay a simulation; a new moving thing is one line in the view; a
   jump is told by the step's events. A copy of a few hundred bytes per step.

**F. Names for the new math**
1. `lerp` (Unity, raylib, ADR 0026's own wording).
2. `mix`, as GLSL.

## Decision
**A2, B1, C1, D3, E2, F1.**
- **Math** (`reborn/math.h`, ADR 0026's conventions):
  ```c
  f32     rb_lerp(f32 a, f32 b, f32 t);              /* a + (b - a) t */
  rb_vec2 rb_vec2_lerp(rb_vec2 a, rb_vec2 b, f32 t);
  f32     rb_vec2_angle(rb_vec2 v);                  /* atan2: [-π, π]; the zero vector 0 */
  f32     rb_angle_wrap(f32 radians);                /* the same direction in (-π, π] */
  ```
  The shorter turn from `a` to `b` is `rb_angle_wrap(b - a)`. An angle already in range comes back
  unchanged. Tests in `tests/math/test_math.c`. Sandbox: the ball uses `rb_vec2_lerp`; a needle in
  the bounce ring points at the mouse, turning the shorter way at a capped speed, drawn between
  steps, with its angle under the ring.
- **Game** (`games/orbit/`, the layers of ADR 0014): rules, input, view, glue, `main.c`; rules,
  input and view tested in `games/orbit/tests/`.
- **Controls:** `orbit_step(state, actions, count, &controls, dt, &events)`. Actions: `START`
  (Space, Enter), `CLICK` (left button), `TOGGLE_PAUSE` (P, Escape), `PAUSE` (focus lost: it never
  resumes). Controls: `turn` from the arrows and A/D (right minus left), or `aiming` with `aim`, the
  mouse's angle about the ring's center, when the mouse moved last and lies outside a dead zone
  (0.4 units) around it. The arc turns at most `turn_speed * dt` per step, toward the aim the
  shorter way; it turns in every phase while not paused.
- **The step**, in order: the actions; the arc; then time. While playing the ring shrinks first,
  then the ball sweeps: the time to the contact circle `ρ = ring - ball radius` is the positive root
  of `(v·v) t² + 2 (p·v) t + (p·p - ρ²) = 0` (one root is in the past, since the ball is inside:
  `c < 0`), computed in the form without cancellation. Up to 4 contacts a step. At a contact the
  arc catches the ball when its angle lies within half the sweep plus the angle the ball's radius
  covers at the ring (`asin(r / R)`): flat ends are not collided. A catch sends the ball toward the
  center turned by `-offset * max_deflection` (the offset -1..1 from the middle, clockwise
  positive: it leaves toward the side it hit, as off a paddle), faster by `speed_factor` up to
  `max_speed`, one point. Otherwise the ball keeps going: missed.
- **Phases:** `TITLE` (Space or a click starts), `READY` (the ball waits at the center for
  `ready_time`, then leaves toward the arc's middle, within `launch_spread`, at random), `PLAYING`,
  `MISSED` (the ball flies on for `miss_time`, then the next ball from `READY`, or the game over at
  the last life), `GAME_OVER` (Space at once, a click after `restart_delay`). `paused` is a flag
  beside the phase, set and cleared only while a game runs (`READY`, `PLAYING`, `MISSED`): nothing
  moves. The ring and the speed carry over to the next ball; a new game resets them.
- **Tuning** (`orbit_default_tuning`): field 16x9; ring from 3.8 down to 2.4 at 0.04 units per
  second of play; arc sweep 70°; turn speed 1.25 turns per second; ball radius 0.12; speed 3.5 to
  9 units per second, times 1.05 per bounce; deflection up to 60°; launch spread 45°; READY 0.8 s;
  a lost ball flies 0.7 s; 3 lives; restart delay 1 s.
- **Events** in order, with where: `STARTED`, `READY` (the ball placed at the center: a jump),
  `LAUNCHED`, `BOUNCED` (point, angle, offset, new speed), `MISSED` (point, angle, how far beyond the
  arc's reach), `GAME_OVER`, `PAUSED`, `RESUMED`. `ORBIT_MAX_EVENTS` covers every step the rules
  accept.
- **Drawing between steps (E2):** the glue copies the state before each step; after a step whose
  events hold `READY`, and after `orbit.restart`, the previous copy becomes the current one, so a
  jump is drawn at once. The view blends the ball and the ring with lerp and the arc with
  `rb_angle_wrap` on the difference; everything else comes from the current state.
- **View:** a dark field, the ring as a faint circle with the arc on it (outside the ring, so the
  ball touches the arc's inner edge), the ball; a spark at each bounce, a red burst where a ball
  left; the field dark red at the game over, veiled while paused. HUD in window pixels like Blink (its scale computed
  the same way until the engine has the helper): the score, a pip per life, READY, PAUSED, the
  title and the game over. The window icon drawn in code: a ring, an arc and a ball.
- **Log:** the seed at startup; a line per event (bounce with the score and the speed; a miss with
  how far, at info: it costs a life).
- **Commands:** `orbit.state` (phase, paused, score, lives, best, speed, ring radius, arc angle,
  the ball; while playing, where and when the ball will reach the ring, ignoring the shrink
  meanwhile; the ring, the ball and that point in window pixels) and `orbit.restart <seed>`.

## Consequences
- The arc answers keys and mouse the same way, and a replay is a list of snapshots and actions.
- Contacts are exact at any speed: the ball never sinks into the arc, and a catch at the arc's very
  end counts.
- The view draws motion smoothly at any frame rate without the rules keeping anything for it; a
  jump must be reported by an event, or it is drawn sliding for one frame.
- A second game computes the HUD's scale: the engine helper comes next, and both games move to it.
- The collision code is Orbit's own (a circle inside a circle); the engine's collision and raycasts
  stay in the backlog until a game needs general shapes.
