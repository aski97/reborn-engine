/*
 * Orbit's rules (ADR 0014, ADR 0030): pure, deterministic for a seed and a
 * sequence of actions, controls and steps.
 */
#include "orbit_rules.h"

#include <reborn/assert.h>

const orbit_tuning orbit_default_tuning = {
    .field = {16.0f, 9.0f},
    .ring_radius = 3.8f,
    .min_ring_radius = 2.4f,
    /* From 3.8 to 2.4 in 35 s of play: the time between bounces shrinks with it. */
    .shrink_speed = 0.04f,
    .arc_sweep = 70.0f * RB_PI / 180.0f,
    /*
     * Half a turn in 0.4 s: less than the ball takes to cross the smallest
     * ring at top speed (4.8 units at 9 per second), so a straight bounce
     * can always be caught.
     */
    .turn_speed = 2.5f * RB_PI,
    .ball_radius = 0.12f,
    .first_speed = 3.5f,
    .speed_factor = 1.05f,
    /* Reached after about 20 bounces. 0.15 units a step: the contact is computed, not sampled. */
    .max_speed = 9.0f,
    .max_deflection = RB_PI / 3.0f,
    .launch_spread = RB_PI / 4.0f,
    .ready_time = 0.8f,
    .miss_time = 0.7f,
    .lives = 3,
    .restart_delay = 1.0f,
};

static f32 clamp_f32(f32 value, f32 lo, f32 hi) {
    return value < lo ? lo : value > hi ? hi : value;
}

static f32 min_f32(f32 a, f32 b) {
    return a < b ? a : b;
}

/* A game runs: pausing means something, and the ball is on the field. */
static bool orbit_in_game(orbit_phase phase) {
    return phase == ORBIT_PHASE_READY || phase == ORBIT_PHASE_PLAYING ||
           phase == ORBIT_PHASE_MISSED;
}

void orbit_start(orbit_state *state, const orbit_tuning *tuning, u64 seed) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(tuning != NULL);
    RB_ASSERT(tuning->ball_radius > 0.0f);
    /* The ball's center needs room inside the ring, even at its smallest. */
    RB_ASSERT(tuning->min_ring_radius > tuning->ball_radius);
    RB_ASSERT(tuning->ring_radius >= tuning->min_ring_radius);
    RB_ASSERT(tuning->shrink_speed >= 0.0f);
    RB_ASSERT(tuning->arc_sweep > 0.0f && tuning->arc_sweep <= 2.0f * RB_PI);
    RB_ASSERT(tuning->turn_speed >= 0.0f);
    RB_ASSERT(tuning->first_speed > 0.0f && tuning->max_speed >= tuning->first_speed);
    RB_ASSERT(tuning->speed_factor >= 1.0f);
    /* Below a quarter turn a bounce heads inward: it cannot touch the ring again at once. */
    RB_ASSERT(tuning->max_deflection >= 0.0f && tuning->max_deflection < RB_PI * 0.5f);
    RB_ASSERT(tuning->launch_spread >= 0.0f);
    RB_ASSERT(tuning->ready_time >= 0.0f && tuning->miss_time >= 0.0f);
    RB_ASSERT(tuning->lives > 0);
    rb_vec2 center = rb_vec2_scale(tuning->field, 0.5f);
    *state = (orbit_state){
        .tuning = *tuning,
        .rng = rb_rng_create(seed),
        .phase = ORBIT_PHASE_TITLE,
        .center = center,
        .ring_radius = tuning->ring_radius,
        /* At the top: the first ball leaves upward, away from the HUD's middle. */
        .arc_angle = -RB_PI * 0.5f,
        .ball = center,
        .speed = tuning->first_speed,
    };
}

/* ============================================================================
 * Contact with the ring
 * ========================================================================== */

f32 orbit_time_to_ring(rb_vec2 offset, rb_vec2 velocity, f32 radius) {
    /*
     * |p + v t|^2 = r^2 is (v.v) t^2 + 2 (p.v) t + (p.p - r^2) = 0: a, 2b and
     * c below. Halving the middle term keeps the formula short:
     * t = (-b +- sqrt(b^2 - a c)) / a.
     */
    f32 a = rb_vec2_dot(velocity, velocity);
    f32 b = rb_vec2_dot(offset, velocity);
    f32 c = rb_vec2_dot(offset, offset) - radius * radius;
    if (c >= 0.0f) {
        /* On the circle or past it: touching now if moving outward, never if not. */
        return b > 0.0f ? 0.0f : -1.0f;
    }
    if (a <= 0.0f) {
        return -1.0f;
    }
    /*
     * Inside, c < 0: the roots multiply to c / a < 0, one in the past, one
     * ahead, and the discriminant is positive. The one ahead is
     * (-b + s) / a; when b > 0 that subtracts two close numbers and loses
     * the digits that matter, so the same root is taken as c / the other one.
     */
    f32 s = sqrtf(b * b - a * c);
    if (b > 0.0f) {
        return -c / (b + s);
    }
    return (s - b) / a;
}

bool orbit_next_contact(const orbit_state *state, f32 *angle, f32 *seconds) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(angle != NULL && seconds != NULL);
    if (state->phase != ORBIT_PHASE_PLAYING) {
        return false;
    }
    rb_vec2 offset = rb_vec2_sub(state->ball, state->center);
    f32     t =
        orbit_time_to_ring(offset, state->velocity, state->ring_radius - state->tuning.ball_radius);
    if (t < 0.0f) {
        return false;
    }
    *angle = rb_vec2_angle(rb_vec2_add(offset, rb_vec2_scale(state->velocity, t)));
    *seconds = t;
    return true;
}

/* ============================================================================
 * Step
 * ========================================================================== */

/* ORBIT_MAX_EVENTS covers every step orbit_step accepts: running out means a bug here. */
static void orbit_emit(orbit_events *events, orbit_event event) {
    RB_ASSERT(events->count < ORBIT_MAX_EVENTS);
    events->items[events->count++] = event;
}

/* The ball back at the center, still: READY until it leaves. */
static void orbit_serve(orbit_state *state, orbit_events *events) {
    state->phase = ORBIT_PHASE_READY;
    state->phase_time = 0.0f;
    state->ball = state->center;
    state->velocity = (rb_vec2){0.0f, 0.0f};
    orbit_emit(events, (orbit_event){.type = ORBIT_EVENT_READY});
}

static void orbit_new_game(orbit_state *state, orbit_events *events) {
    state->score = 0;
    state->lives = state->tuning.lives;
    state->ring_radius = state->tuning.ring_radius;
    state->speed = state->tuning.first_speed;
    state->paused = false;
    orbit_emit(events, (orbit_event){.type = ORBIT_EVENT_STARTED});
    orbit_serve(state, events);
}

/*
 * Toward the arc, a little off its middle at random: a player who has not
 * moved still has to, but never half a turn with the ball already fast.
 */
static void orbit_launch(orbit_state *state, orbit_events *events) {
    f32 spread = state->tuning.launch_spread;
    f32 direction =
        rb_angle_wrap(state->arc_angle + rb_rng_range_f32(&state->rng, -spread, spread));
    state->velocity = rb_vec2_scale(rb_vec2_from_angle(direction), state->speed);
    state->phase = ORBIT_PHASE_PLAYING;
    state->phase_time = 0.0f;
    orbit_emit(events, (orbit_event){.type = ORBIT_EVENT_LAUNCHED,
                                     .point = state->ball,
                                     .angle = direction,
                                     .speed = state->speed});
}

static void orbit_apply(orbit_state *state, const orbit_action *action, orbit_events *events) {
    switch (action->type) {
    case ORBIT_ACTION_TOGGLE_PAUSE:
    case ORBIT_ACTION_PAUSE:
        if (!orbit_in_game(state->phase)) {
            return;
        }
        if (state->paused && action->type == ORBIT_ACTION_TOGGLE_PAUSE) {
            state->paused = false;
            orbit_emit(events, (orbit_event){.type = ORBIT_EVENT_RESUMED});
        } else if (!state->paused) {
            state->paused = true;
            orbit_emit(events, (orbit_event){.type = ORBIT_EVENT_PAUSED});
        }
        return;
    case ORBIT_ACTION_START:
    case ORBIT_ACTION_CLICK:
        /*
         * After a game over, the delay keeps a click meant for something else
         * from starting the next game unseen; Space is deliberate. On the
         * title nothing came before: any click starts.
         */
        if (state->phase == ORBIT_PHASE_TITLE ||
            (state->phase == ORBIT_PHASE_GAME_OVER &&
             (action->type == ORBIT_ACTION_START ||
              state->phase_time >= state->tuning.restart_delay))) {
            orbit_new_game(state, events);
        }
        return;
    }
}

/* At most turn_speed * dt, toward the aim the shorter way, or as the keys say. */
static void orbit_turn_arc(orbit_state *state, const orbit_controls *controls, f32 dt) {
    f32 most = state->tuning.turn_speed * dt;
    f32 turn = controls->aiming
                   ? clamp_f32(rb_angle_wrap(controls->aim - state->arc_angle), -most, most)
                   : clamp_f32(controls->turn, -1.0f, 1.0f) * most;
    state->arc_angle = rb_angle_wrap(state->arc_angle + turn);
}

/*
 * The ball at the contact circle: caught if any of it lies within the arc,
 * that is its angle within half the sweep plus the angle its radius covers at
 * the ring. The arc's flat ends are not collided: within that reach the ball
 * bounces off the arc, beyond it the ball passes beside it.
 */
static bool orbit_contact(orbit_state *state, orbit_events *events) {
    const orbit_tuning *tuning = &state->tuning;
    rb_vec2             offset = rb_vec2_sub(state->ball, state->center);
    f32                 angle = rb_vec2_angle(offset);
    f32                 from_middle = rb_angle_wrap(angle - state->arc_angle);
    f32                 half = tuning->arc_sweep * 0.5f;
    f32 reach = half + asinf(min_f32(tuning->ball_radius / state->ring_radius, 1.0f));
    if (fabsf(from_middle) > reach) {
        --state->lives;
        state->phase = ORBIT_PHASE_MISSED;
        state->phase_time = 0.0f;
        orbit_emit(events, (orbit_event){.type = ORBIT_EVENT_MISSED,
                                         .point = state->ball,
                                         .angle = angle,
                                         .offset = fabsf(from_middle) - reach});
        return false;
    }
    /*
     * Toward the center, turned by where it hit, as off a paddle: a positive
     * turn tilts the path counterclockwise, so the clockwise end (+1) turns
     * it by a negative angle and sends it on clockwise, toward the side it hit.
     */
    f32     along = clamp_f32(from_middle / half, -1.0f, 1.0f);
    rb_vec2 inward = rb_vec2_scale(rb_vec2_normalize(offset), -1.0f);
    rb_vec2 direction = rb_vec2_rotate(inward, -along * tuning->max_deflection);
    state->speed = min_f32(state->speed * tuning->speed_factor, tuning->max_speed);
    state->velocity = rb_vec2_scale(direction, state->speed);
    ++state->score;
    orbit_emit(events, (orbit_event){.type = ORBIT_EVENT_BOUNCED,
                                     .point = state->ball,
                                     .angle = angle,
                                     .offset = along,
                                     .speed = state->speed});
    return true;
}

/*
 * The ball's step: to the next contact, if it comes within the time left,
 * then on from there with what the contact made of it. Never sampled at the
 * step's end, so it never sinks into the arc and the contact is where the
 * player saw it.
 */
static void orbit_move_ball(orbit_state *state, f32 dt, orbit_events *events) {
    f32 left = dt;
    f32 contact_radius = state->ring_radius - state->tuning.ball_radius;
    for (u32 i = 0; i < ORBIT_MAX_CONTACTS; ++i) {
        f32 t = orbit_time_to_ring(rb_vec2_sub(state->ball, state->center), state->velocity,
                                   contact_radius);
        if (t < 0.0f || t > left) {
            break;
        }
        state->ball = rb_vec2_add(state->ball, rb_vec2_scale(state->velocity, t));
        left -= t;
        if (!orbit_contact(state, events)) {
            break; /* missed: it flies on, out of the ring */
        }
    }
    state->ball = rb_vec2_add(state->ball, rb_vec2_scale(state->velocity, left));
}

static void orbit_advance(orbit_state *state, f32 dt, orbit_events *events) {
    if (state->paused) {
        return;
    }
    state->phase_time += dt;
    switch (state->phase) {
    case ORBIT_PHASE_TITLE:
    case ORBIT_PHASE_GAME_OVER:
        return;
    case ORBIT_PHASE_READY:
        /* At full time even if the step ran past ready_time: less than a step at 60 per second. */
        if (state->phase_time >= state->tuning.ready_time) {
            orbit_launch(state, events);
        }
        return;
    case ORBIT_PHASE_PLAYING: {
        /*
         * The wall first, then the ball against it: within one step the ring
         * moves a thousandth of a unit, far below anything the eye can tell.
         */
        f32 shrunk = state->ring_radius - state->tuning.shrink_speed * dt;
        state->ring_radius =
            shrunk > state->tuning.min_ring_radius ? shrunk : state->tuning.min_ring_radius;
        orbit_move_ball(state, dt, events);
        return;
    }
    case ORBIT_PHASE_MISSED:
        state->ball = rb_vec2_add(state->ball, rb_vec2_scale(state->velocity, dt));
        if (state->phase_time < state->tuning.miss_time) {
            return;
        }
        if (state->lives > 0) {
            orbit_serve(state, events);
            return;
        }
        state->phase = ORBIT_PHASE_GAME_OVER;
        state->phase_time = 0.0f;
        state->best = state->score > state->best ? state->score : state->best;
        orbit_emit(events, (orbit_event){.type = ORBIT_EVENT_GAME_OVER});
        return;
    }
}

void orbit_step(orbit_state *state, const orbit_action *actions, u32 count,
                const orbit_controls *controls, f32 dt, orbit_events *events) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(actions != NULL || count == 0);
    RB_ASSERT(count <= ORBIT_MAX_ACTIONS);
    RB_ASSERT(controls != NULL);
    RB_ASSERT(events != NULL);
    events->count = 0;
    for (u32 i = 0; i < count; ++i) {
        orbit_apply(state, &actions[i], events);
    }
    if (!state->paused) {
        orbit_turn_arc(state, controls, dt);
    }
    orbit_advance(state, dt, events);
}
