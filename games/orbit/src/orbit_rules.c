/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The rules of Orbit: the same seed, actions, controls and steps give the same game. */
#include "orbit_rules.h"

#include <reborn/core/assert.h>

#define ORBIT_DEGREES(d) ((d) * RB_PI / 180.0f)

const orbit_tuning ORBIT_DEFAULT_TUNING = {
    .field = {16.0f, 9.0f},
    .ring_radius = 3.8f,
    .min_ring_radius = 2.4f,
    /* From 3.8 to 2.4 in 35 s of level 1: the time between bounces shrinks with it. */
    .shrink_speed = 0.04f,
    .arc_sweep = ORBIT_DEGREES(70.0f),
    /*
     * Half a turn in 0.4 s: less than a ball takes to cross the smallest
     * ring at top speed (4.6 units at 9 per second), so a straight bounce
     * can always be caught.
     */
    .turn_speed = 2.5f * RB_PI,
    .ball_radius = 0.12f,
    .first_speed = 3.5f,
    .max_speed = 6.5f,
    .speed_factor = 1.04f,
    .max_deflection = RB_PI / 3.0f,
    .launch_spread = RB_PI / 4.0f,
    .ready_time = 0.8f,
    .miss_time = 0.7f,
    .lives = 3,
    .restart_delay = 1.0f,

    .start_level = 1,
    .level_stars = 5,
    .level_time = 1.4f,
    .level_shrink = 0.01f,
    .level_speed = 0.5f,
    .top_first_speed = 5.5f,
    .top_speed = 9.0f,
    .level_sweep = ORBIT_DEGREES(2.0f),
    .min_arc_sweep = ORBIT_DEGREES(50.0f),
    .bumpers_from = 3,
    .bumpers_every = 2,
    .bumper_radius = 0.3f,
    /* Clear of the center, where balls wait, and of the smallest ring by more than a ball. */
    .bumper_distance = 1.3f,

    .bounce_points = 1,
    .star_points = 20,
    .star_points_least = 5,
    /* A fifth of the half arc: 7 degrees either side of its middle. */
    .middle = 0.2f,
    .combo = {4, 8},

    .pickup_radius = 0.28f,
    /*
     * A bounce can be turned up to 60 degrees off the center: from anywhere on
     * the ring it reaches every point within sin 60 = 0.87 of the ring. 0.8
     * keeps it off the arc too.
     */
    .pickup_reach = 0.8f,
    .pickup_center = 0.8f,
    .pickup_gap = 0.2f,
    .star_wait = 0.8f,
    .star_time = 10.0f,
    .power_time = 8.0f,

    .powers =
        {
            [ORBIT_PICKUP_WIDE] = {.weight = 3, .from_level = 1},
            [ORBIT_PICKUP_SLOW] = {.weight = 3, .from_level = 1},
            [ORBIT_PICKUP_SHIELD] = {.weight = 2, .from_level = 2},
            [ORBIT_PICKUP_SPLIT] = {.weight = 2, .from_level = 2},
        },
    .no_power_weight = 9,
    .wide_factor = 1.6f,
    .wide_time = 10.0f,
    /* 42 degrees in three quarters of a second: the arc's end never jumps away from a ball. */
    .sweep_speed = 1.0f,
    .slow_factor = 0.6f,
    .slow_time = 8.0f,
    .split_angle = ORBIT_DEGREES(25.0f),
};

static f32 min_f32(f32 a, f32 b) {
    return a < b ? a : b;
}

static f32 max_f32(f32 a, f32 b) {
    return a > b ? a : b;
}

/* ============================================================================
 * What the state says
 * ========================================================================== */

bool orbit_is_in_game(const orbit_state *state) {
    RB_ASSERT(state != NULL);
    return state->phase == ORBIT_PHASE_READY || state->phase == ORBIT_PHASE_PLAYING ||
           state->phase == ORBIT_PHASE_MISSED || state->phase == ORBIT_PHASE_LEVEL;
}

bool orbit_is_resumable(const orbit_state *state) {
    RB_ASSERT(state != NULL);
    return state->paused && state->resume_wait <= 0.0f;
}

bool orbit_is_on_settings(const orbit_state *state) {
    RB_ASSERT(state != NULL);
    return state->page == ORBIT_PAGE_SETTINGS &&
           (state->phase == ORBIT_PHASE_TITLE || orbit_is_resumable(state));
}

bool orbit_has_restart_delay_passed(const orbit_state *state) {
    RB_ASSERT(state != NULL);
    return state->phase == ORBIT_PHASE_GAME_OVER &&
           state->phase_time >= state->tuning.restart_delay;
}

u32 orbit_multiplier(const orbit_state *state) {
    RB_ASSERT(state != NULL);
    u32 multiplier = 1;
    for (u32 i = 0; i < ORBIT_COMBO_STEPS; ++i) {
        multiplier += state->combo >= state->tuning.combo[i] ? 1u : 0u;
    }
    return multiplier;
}

u32 orbit_balls_in_play(const orbit_state *state) {
    RB_ASSERT(state != NULL);
    u32 count = 0;
    for (u32 i = 0; i < state->ball_count; ++i) {
        count += state->balls[i].out ? 0u : 1u;
    }
    return count;
}

/* `first` raised by each level past the first, up to `top`. */
static f32 level_speed_of(const orbit_state *state, f32 first, f32 top) {
    return min_f32(first + state->tuning.level_speed * (f32)(state->level - 1),
                   max_f32(first, top));
}

/* The arc the level and WIDE ask for: arc_sweep is on its way to it. */
static f32 wanted_sweep(const orbit_state *state) {
    const orbit_tuning *tuning = &state->tuning;
    f32 sweep = max_f32(tuning->arc_sweep - tuning->level_sweep * (f32)(state->level - 1),
                        min_f32(tuning->arc_sweep, tuning->min_arc_sweep));
    return min_f32(state->wide_left > 0.0f ? sweep * tuning->wide_factor : sweep, 2.0f * RB_PI);
}

static u32 level_bumpers(const orbit_state *state) {
    const orbit_tuning *tuning = &state->tuning;
    if (state->level < tuning->bumpers_from) {
        return 0;
    }
    u32 count = 1 + (state->level - tuning->bumpers_from) / tuning->bumpers_every;
    return count < ORBIT_MAX_BUMPERS ? count : ORBIT_MAX_BUMPERS;
}

/* ============================================================================
 * Contacts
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

f32 orbit_time_to_disc(rb_vec2 offset, rb_vec2 velocity, f32 radius) {
    /* The same equation: from outside, the smaller root, (-b - s) / a, is the one that counts. */
    f32 a = rb_vec2_dot(velocity, velocity);
    f32 b = rb_vec2_dot(offset, velocity);
    f32 c = rb_vec2_dot(offset, offset) - radius * radius;
    if (b >= 0.0f) {
        return -1.0f; /* still, across or away */
    }
    if (c <= 0.0f) {
        return 0.0f;
    }
    f32 discriminant = b * b - a * c;
    if (discriminant < 0.0f) {
        return -1.0f;
    }
    /* As c over the larger root: b is negative, so nothing close is subtracted. */
    return c / (sqrtf(discriminant) - b);
}

/* What a ball meets first on a straight path, after `time` seconds at its velocity. */
typedef enum orbit_hit_type {
    ORBIT_HIT_NONE,
    ORBIT_HIT_RING,
    ORBIT_HIT_BUMPER,
    ORBIT_HIT_PICKUP,
} orbit_hit_type;

typedef struct orbit_hit {
    orbit_hit_type type;
    u32            index; /* BUMPER, PICKUP */
    f32            time;
} orbit_hit;

/* `hit` becomes this one when it comes sooner; a negative time is never. */
static void nearer_hit(orbit_hit *hit, orbit_hit_type type, u32 index, f32 time) {
    if (time >= 0.0f && (hit->type == ORBIT_HIT_NONE || time < hit->time)) {
        *hit = (orbit_hit){.type = type, .index = index, .time = time};
    }
}

/* The ring or a bumper: what turns a ball. */
static orbit_hit next_wall(const orbit_state *state, rb_vec2 position, rb_vec2 velocity) {
    f32       ball = state->tuning.ball_radius;
    orbit_hit hit = {0};
    nearer_hit(&hit, ORBIT_HIT_RING, 0,
               orbit_time_to_ring(rb_vec2_sub(position, state->center), velocity,
                                  state->ring_radius - ball));
    for (u32 i = 0; i < state->bumper_count; ++i) {
        nearer_hit(&hit, ORBIT_HIT_BUMPER, i,
                   orbit_time_to_disc(rb_vec2_sub(position, state->bumpers[i]), velocity,
                                      state->tuning.bumper_radius + ball));
    }
    return hit;
}

/* A wall, or a pickup before it. */
static orbit_hit next_hit(const orbit_state *state, rb_vec2 position, rb_vec2 velocity) {
    orbit_hit hit = next_wall(state, position, velocity);
    for (u32 i = 0; i < state->pickup_count; ++i) {
        nearer_hit(&hit, ORBIT_HIT_PICKUP, i,
                   orbit_time_to_disc(rb_vec2_sub(position, state->pickups[i].position), velocity,
                                      state->tuning.pickup_radius + state->tuning.ball_radius));
    }
    return hit;
}

/* `velocity` off the bumper a ball at `position` touches: a plain reflection. */
static rb_vec2 off_bumper(rb_vec2 position, rb_vec2 bumper, rb_vec2 velocity) {
    return rb_vec2_reflect(velocity, rb_vec2_normalize(rb_vec2_sub(position, bumper)));
}

/* Seconds a ball moves in each second: SLOW slows their time, their speed stays. */
static f32 ball_time(const orbit_state *state) {
    return state->slow_left > 0.0f ? state->tuning.slow_factor : 1.0f;
}

bool orbit_next_contact(const orbit_state *state, f32 *angle, f32 *seconds) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(angle != NULL && seconds != NULL);
    if (state->phase != ORBIT_PHASE_PLAYING) {
        return false;
    }
    bool found = false;
    for (u32 b = 0; b < state->ball_count; ++b) {
        if (state->balls[b].out) {
            continue;
        }
        rb_vec2 position = state->balls[b].position;
        rb_vec2 velocity = state->balls[b].velocity;
        f32     time = 0.0f;
        /* From bumper to bumper until the ring: longer chains are not worth following. */
        for (u32 i = 0; i < ORBIT_MAX_CONTACTS; ++i) {
            orbit_hit hit = next_wall(state, position, velocity);
            if (hit.type == ORBIT_HIT_NONE) {
                break;
            }
            time += hit.time;
            position = rb_vec2_add(position, rb_vec2_scale(velocity, hit.time));
            if (hit.type == ORBIT_HIT_RING) {
                f32 wait = time / ball_time(state);
                if (!found || wait < *seconds) {
                    *angle = rb_vec2_angle(rb_vec2_sub(position, state->center));
                    *seconds = wait;
                    found = true;
                }
                break;
            }
            velocity = off_bumper(position, state->bumpers[hit.index], velocity);
        }
    }
    return found;
}

/* ============================================================================
 * Phases
 * ========================================================================== */

/* ORBIT_MAX_EVENTS covers every step orbit_step accepts: running out means a bug here. */
static void emit(orbit_events *events, orbit_event event) {
    RB_ASSERT(events->count < ORBIT_MAX_EVENTS);
    events->items[events->count++] = event;
}

static void enter_phase(orbit_state *state, orbit_phase phase) {
    state->phase = phase;
    state->phase_time = 0.0f;
}

/* The field as a game finds it: the level's ring and arc, nothing inside. */
static void clear_field(orbit_state *state) {
    state->level = state->tuning.start_level;
    state->ring_radius = state->tuning.ring_radius;
    state->ball_count = 0;
    state->bumper_count = 0;
    state->pickup_count = 0;
    state->star_wait = state->tuning.star_wait;
    state->wide_left = 0.0f;
    state->slow_left = 0.0f;
    state->shield = false;
    state->arc_sweep = wanted_sweep(state);
}

void orbit_start(orbit_state *state, const orbit_tuning *tuning, u64 seed,
                 const orbit_progress *progress) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(tuning != NULL);
    RB_ASSERT(tuning->ball_radius > 0.0f);
    /* The ball's center needs room inside the ring, even at its smallest. */
    RB_ASSERT(tuning->min_ring_radius > tuning->ball_radius);
    RB_ASSERT(tuning->ring_radius >= tuning->min_ring_radius);
    RB_ASSERT(tuning->shrink_speed >= 0.0f && tuning->level_shrink >= 0.0f);
    RB_ASSERT(tuning->arc_sweep > 0.0f && tuning->arc_sweep <= 2.0f * RB_PI);
    RB_ASSERT(tuning->min_arc_sweep > 0.0f && tuning->level_sweep >= 0.0f);
    RB_ASSERT(tuning->sweep_speed > 0.0f && tuning->wide_factor >= 1.0f);
    RB_ASSERT(tuning->turn_speed >= 0.0f);
    RB_ASSERT(tuning->first_speed > 0.0f && tuning->max_speed >= tuning->first_speed);
    RB_ASSERT(tuning->speed_factor >= 1.0f && tuning->level_speed >= 0.0f);
    RB_ASSERT(tuning->slow_factor > 0.0f && tuning->slow_factor <= 1.0f);
    /* Below a quarter turn a bounce heads inward: it cannot touch the ring again at once. */
    RB_ASSERT(tuning->max_deflection >= 0.0f && tuning->max_deflection < RB_PI * 0.5f);
    RB_ASSERT(tuning->launch_spread >= 0.0f);
    RB_ASSERT(tuning->ready_time >= 0.0f && tuning->miss_time >= 0.0f);
    RB_ASSERT(tuning->lives > 0);
    RB_ASSERT(tuning->start_level > 0 && tuning->level_stars > 0 && tuning->level_time > 0.0f);
    RB_ASSERT(tuning->star_time > 0.0f && tuning->star_points >= tuning->star_points_least);
    RB_ASSERT(tuning->bumpers_every > 0);
    /* A ball waits at the center clear of the bumpers, and passes between them and the ring. */
    RB_ASSERT(tuning->bumper_distance > tuning->bumper_radius + tuning->ball_radius);
    RB_ASSERT(tuning->bumper_distance + tuning->bumper_radius + 2.0f * tuning->ball_radius <
              tuning->min_ring_radius);
    RB_ASSERT(tuning->no_power_weight > 0); /* a draw always has something to draw */
    *state = (orbit_state){
        .tuning = *tuning,
        .progress = progress != NULL ? *progress : (orbit_progress){0},
        .rng = rb_rng_make(seed),
        .phase = ORBIT_PHASE_TITLE,
        .center = rb_vec2_scale(tuning->field, 0.5f),
        /* At the top: the first ball leaves upward. */
        .arc_angle = -RB_PI * 0.5f,
        .next_id = 1,
    };
    clear_field(state);
}

/* One ball at the center, still: READY until it leaves. */
static void serve(orbit_state *state, orbit_events *events) {
    enter_phase(state, ORBIT_PHASE_READY);
    state->ball_count = 1;
    state->balls[0] =
        (orbit_ball){.id = state->next_id++, .position = state->center, .earned = true};
    emit(events, (orbit_event){.type = ORBIT_EVENT_READY});
}

/* The level's bumpers, evenly around the center from an angle drawn for it. */
static void place_bumpers(orbit_state *state) {
    state->bumper_count = level_bumpers(state);
    if (state->bumper_count == 0) {
        return;
    }
    f32 first = rb_rng_range_f32(&state->rng, -RB_PI, RB_PI);
    for (u32 i = 0; i < state->bumper_count; ++i) {
        f32 angle = first + 2.0f * RB_PI * (f32)i / (f32)state->bumper_count;
        state->bumpers[i] = rb_vec2_add(
            state->center, rb_vec2_scale(rb_vec2_from_angle(angle), state->tuning.bumper_distance));
    }
}

static void new_game(orbit_state *state, orbit_events *events) {
    clear_field(state);
    place_bumpers(state);
    state->page = ORBIT_PAGE_MENU;
    state->score = 0;
    state->combo = 0;
    state->stars = 0;
    state->lives = state->tuning.lives;
    state->new_best = false;
    emit(events, (orbit_event){.type = ORBIT_EVENT_STARTED});
    serve(state, events);
}

/* The last star: the field empties, the ring grows back while LEVEL shows. */
static void next_level(orbit_state *state, orbit_events *events) {
    ++state->level;
    state->stars = 0;
    state->ball_count = 0;
    state->pickup_count = 0;
    state->star_wait = state->tuning.star_wait;
    place_bumpers(state);
    enter_phase(state, ORBIT_PHASE_LEVEL);
    emit(events, (orbit_event){.type = ORBIT_EVENT_LEVEL, .value = state->level});
}

static void game_over(orbit_state *state, orbit_events *events) {
    enter_phase(state, ORBIT_PHASE_GAME_OVER);
    /* A game begun at a later level is practice: not the same measure. */
    state->new_best = state->tuning.start_level == 1 && state->score > state->progress.best;
    if (state->new_best) {
        state->progress.best = state->score;
    }
    emit(events, (orbit_event){.type = ORBIT_EVENT_GAME_OVER, .new_best = state->new_best});
}

/*
 * Toward the arc, off its middle at random: unless a bumper turns the ball, the
 * first catch asks for a small turn, never for half a ring.
 */
static void launch(orbit_state *state, orbit_events *events) {
    const orbit_tuning *tuning = &state->tuning;
    f32                 spread = tuning->launch_spread;
    f32                 direction =
        rb_angle_wrap(state->arc_angle + rb_rng_range_f32(&state->rng, -spread, spread));
    f32         speed = level_speed_of(state, tuning->first_speed, tuning->top_first_speed);
    orbit_ball *ball = &state->balls[0];
    ball->velocity = rb_vec2_scale(rb_vec2_from_angle(direction), speed);
    enter_phase(state, ORBIT_PHASE_PLAYING);
    emit(events, (orbit_event){.type = ORBIT_EVENT_LAUNCHED,
                               .point = ball->position,
                               .angle = direction,
                               .speed = speed});
}

/* ============================================================================
 * Actions
 * ========================================================================== */

static void pause_game(orbit_state *state, orbit_events *events) {
    /* While resuming too: the wait stops, paused again. Once is enough otherwise. */
    if (orbit_is_in_game(state) && !orbit_is_resumable(state)) {
        state->paused = true;
        state->resume_wait = 0.0f;
        emit(events, (orbit_event){.type = ORBIT_EVENT_PAUSED});
    }
}

static void resume_game(orbit_state *state, orbit_events *events) {
    /* The next pause opens on itself, not on the settings left open. */
    state->page = ORBIT_PAGE_MENU;
    state->resume_wait = state->tuning.ready_time;
    state->paused = state->resume_wait > 0.0f;
    emit(events, (orbit_event){.type = ORBIT_EVENT_RESUMED});
}

static void show_page(orbit_state *state, orbit_page page) {
    if (state->phase == ORBIT_PHASE_GAME_OVER) {
        enter_phase(state, ORBIT_PHASE_TITLE);
        clear_field(state);
    }
    if (state->phase == ORBIT_PHASE_TITLE ||
        (orbit_is_resumable(state) && (page == ORBIT_PAGE_SETTINGS || page == ORBIT_PAGE_MENU))) {
        state->page = page;
    }
}

static void apply(orbit_state *state, const orbit_action *action, orbit_events *events) {
    switch (action->type) {
    case ORBIT_ACTION_TOGGLE_PAUSE:
        if (orbit_is_resumable(state)) {
            resume_game(state, events);
        } else {
            pause_game(state, events);
        }
        return;
    case ORBIT_ACTION_PAUSE:
        pause_game(state, events);
        return;
    case ORBIT_ACTION_RESUME:
        if (orbit_is_resumable(state)) {
            resume_game(state, events);
        }
        return;
    case ORBIT_ACTION_PAGE:
        show_page(state, action->page);
        return;
    case ORBIT_ACTION_START:
        if (!orbit_is_in_game(state)) {
            new_game(state, events);
        }
        return;
    case ORBIT_ACTION_CLICK:
        /*
         * After a game over, the delay keeps a click meant for something else
         * from starting the next game unseen; Space is deliberate. On the
         * title a click beside the buttons is nothing.
         */
        if (orbit_has_restart_delay_passed(state)) {
            new_game(state, events);
        }
        return;
    }
}

/* ============================================================================
 * The combo
 *
 * Every flight must count: a bounce on the arc's middle feeds the combo, and
 * so does a star. A ball back at the ring after a bounce away from the middle
 * and nothing taken breaks it; with several balls in play none does.
 * ========================================================================== */

static void feed_combo(orbit_state *state, orbit_ball *ball, orbit_events *events) {
    u32 before = orbit_multiplier(state);
    ++state->combo;
    ball->earned = true;
    u32 after = orbit_multiplier(state);
    if (after > before) {
        emit(events,
             (orbit_event){.type = ORBIT_EVENT_COMBO, .point = ball->position, .value = after});
    }
}

static void break_combo(orbit_state *state, orbit_events *events) {
    u32 lost = orbit_multiplier(state);
    state->combo = 0;
    if (lost > 1) {
        emit(events, (orbit_event){.type = ORBIT_EVENT_COMBO_LOST, .value = lost});
    }
}

/* ============================================================================
 * Pickups
 * ========================================================================== */

/* Tries for a free place. All failed, a star waits for the next step, a power-up is skipped. */
#define ORBIT_PLACE_TRIES 16u

static bool apart(rb_vec2 a, rb_vec2 b, f32 distance) {
    return rb_vec2_length(rb_vec2_sub(a, b)) >= distance;
}

/* Whether a pickup at `point` keeps clear of everything already in the ring. */
static bool pickup_fits(const orbit_state *state, rb_vec2 point) {
    const orbit_tuning *tuning = &state->tuning;
    f32                 clear = tuning->pickup_radius + tuning->pickup_gap;
    bool                fits = true;
    for (u32 i = 0; i < state->bumper_count; ++i) {
        fits = fits && apart(point, state->bumpers[i], clear + tuning->bumper_radius);
    }
    for (u32 i = 0; i < state->pickup_count; ++i) {
        fits = fits && apart(point, state->pickups[i].position, clear + tuning->pickup_radius);
    }
    for (u32 i = 0; i < state->ball_count; ++i) {
        fits = fits && apart(point, state->balls[i].position, clear + tuning->ball_radius);
    }
    return fits;
}

/* The ring's radius after `seconds` more of play. */
static f32 ring_after(const orbit_state *state, f32 seconds) {
    const orbit_tuning *tuning = &state->tuning;
    f32 shrink = tuning->shrink_speed + tuning->level_shrink * (f32)(state->level - 1);
    return max_f32(state->ring_radius - shrink * seconds, tuning->min_ring_radius);
}

/*
 * For `time` seconds, where the ring will still hold it as it goes: placed by
 * the ring of now, it would end over the arc. Nothing appears when no free
 * place was found.
 */
static void place_pickup(orbit_state *state, orbit_pickup_kind kind, f32 time,
                         orbit_events *events) {
    const orbit_tuning *tuning = &state->tuning;
    f32                 nearest = tuning->pickup_center;
    f32                 farthest =
        max_f32(nearest, tuning->pickup_reach * (ring_after(state, time) - tuning->ball_radius));
    RB_ASSERT(state->pickup_count < ORBIT_MAX_PICKUPS);
    for (u32 i = 0; i < ORBIT_PLACE_TRIES; ++i) {
        f32     angle = rb_rng_range_f32(&state->rng, -RB_PI, RB_PI);
        f32     distance = rb_rng_range_f32(&state->rng, nearest, farthest);
        rb_vec2 point =
            rb_vec2_add(state->center, rb_vec2_scale(rb_vec2_from_angle(angle), distance));
        if (pickup_fits(state, point)) {
            state->pickups[state->pickup_count++] = (orbit_pickup){
                .id = state->next_id++, .kind = kind, .position = point, .remaining = time};
            emit(events, (orbit_event){.type = ORBIT_EVENT_APPEARED, .point = point, .kind = kind});
            return;
        }
    }
}

static void remove_pickup(orbit_state *state, u32 index) {
    for (u32 i = index; i + 1 < state->pickup_count; ++i) {
        state->pickups[i] = state->pickups[i + 1];
    }
    --state->pickup_count;
}

/* After a star: a power-up or nothing, drawn by weight among those of use now. */
static void draw_power(orbit_state *state, orbit_events *events) {
    const orbit_tuning *tuning = &state->tuning;
    if (state->pickup_count > 0) {
        return; /* one waits already */
    }
    u32 weights[ORBIT_PICKUP_COUNT];
    for (u32 kind = 0; kind < ORBIT_PICKUP_COUNT; ++kind) {
        const orbit_power_tuning *power = &tuning->powers[kind];
        weights[kind] = state->level >= power->from_level ? power->weight : 0;
    }
    weights[ORBIT_PICKUP_STAR] = tuning->no_power_weight; /* in the star's place: nothing */
    if (state->shield) {
        weights[ORBIT_PICKUP_SHIELD] = 0;
    }
    if (orbit_balls_in_play(state) > 1) {
        weights[ORBIT_PICKUP_SPLIT] = 0;
    }
    u32 kind = rb_rng_pick_weighted(&state->rng, weights, ORBIT_PICKUP_COUNT);
    if (kind != ORBIT_PICKUP_STAR) {
        place_pickup(state, (orbit_pickup_kind)kind, tuning->power_time, events);
    }
}

/*
 * Two more balls where `ball` is, its path between theirs. SPLIT comes only
 * with one ball in play, so `ball` takes the first place and the others, on
 * their way out, give up theirs.
 */
static void split(orbit_state *state, orbit_ball ball) {
    f32 angle = state->tuning.split_angle;
    state->balls[0] = ball;
    for (u32 i = 1; i < ORBIT_MAX_BALLS; ++i) {
        state->balls[i] = ball;
        state->balls[i].id = state->next_id++;
        state->balls[i].velocity = rb_vec2_rotate(ball.velocity, i == 1 ? -angle : angle);
    }
    state->ball_count = ORBIT_MAX_BALLS;
}

/*
 * What a star gives now: less as its time runs out, so going for it pays more
 * than waiting for it on the ball's way; and by the combo, which bounces on
 * the middle feed but only a star cashes in.
 */
static u32 star_points(const orbit_state *state, const orbit_pickup *star) {
    const orbit_tuning *tuning = &state->tuning;
    f32                 left = rb_clamp(star->remaining / tuning->star_time, 0.0f, 1.0f);
    f32 points = rb_lerp((f32)tuning->star_points_least, (f32)tuning->star_points, left);
    return (u32)(points + 0.5f) * orbit_multiplier(state);
}

/* Ball `index` takes a star: by the combo before it, the one it brings is for the next. */
static void take_star(orbit_state *state, u32 index, orbit_pickup star, orbit_events *events) {
    u32 points = star_points(state, &star);
    state->score += points;
    state->star_wait = state->tuning.star_wait;
    emit(events, (orbit_event){.type = ORBIT_EVENT_TAKEN,
                               .point = star.position,
                               .kind = star.kind,
                               .points = points});
    feed_combo(state, &state->balls[index], events);
    if (++state->stars >= state->tuning.level_stars) {
        next_level(state, events);
    } else {
        draw_power(state, events);
    }
}

/* Ball `index` takes a power-up: it keeps the combo, worth a detour, without feeding it. */
static void take_power(orbit_state *state, u32 index, orbit_pickup power, orbit_events *events) {
    emit(events,
         (orbit_event){.type = ORBIT_EVENT_TAKEN, .point = power.position, .kind = power.kind});
    state->balls[index].earned = true;
    switch (power.kind) {
    case ORBIT_PICKUP_WIDE:
        state->wide_left = state->tuning.wide_time;
        break;
    case ORBIT_PICKUP_SLOW:
        state->slow_left = state->tuning.slow_time;
        break;
    case ORBIT_PICKUP_SHIELD:
        state->shield = true;
        break;
    case ORBIT_PICKUP_SPLIT:
        split(state, state->balls[index]);
        break;
    case ORBIT_PICKUP_STAR:
    case ORBIT_PICKUP_COUNT:
        RB_ASSERT(false); /* not a power-up */
        break;
    }
}

/* The pickups' time, then the next star's. */
static void age_pickups(orbit_state *state, f32 dt, orbit_events *events) {
    bool star = false;
    for (u32 i = 0; i < state->pickup_count;) {
        orbit_pickup *pickup = &state->pickups[i];
        pickup->remaining -= dt;
        if (pickup->remaining > 0.0f) {
            star = star || pickup->kind == ORBIT_PICKUP_STAR;
            ++i;
            continue;
        }
        if (pickup->kind == ORBIT_PICKUP_STAR) {
            state->star_wait = state->tuning.star_wait;
        }
        emit(events, (orbit_event){.type = ORBIT_EVENT_EXPIRED,
                                   .point = pickup->position,
                                   .kind = pickup->kind});
        remove_pickup(state, i);
    }
    if (star) {
        return;
    }
    state->star_wait -= dt;
    if (state->star_wait <= 0.0f) {
        place_pickup(state, ORBIT_PICKUP_STAR, state->tuning.star_time, events);
    }
}

static void age_power(f32 *left, orbit_pickup_kind kind, f32 dt, orbit_events *events) {
    if (*left > 0.0f) {
        *left = max_f32(*left - dt, 0.0f);
        if (*left <= 0.0f) {
            emit(events, (orbit_event){.type = ORBIT_EVENT_POWER_ENDED, .kind = kind});
        }
    }
}

/* ============================================================================
 * The arc and the balls
 * ========================================================================== */

/* Toward the aim the shorter way, or as the keys say; its width toward the wanted one. */
static void turn_arc(orbit_state *state, const orbit_controls *controls, f32 dt) {
    f32 most = state->tuning.turn_speed * dt;
    f32 turn = controls->aiming
                   ? rb_clamp(rb_angle_wrap(controls->aim - state->arc_angle), -most, most)
                   : rb_clamp(controls->turn, -1.0f, 1.0f) * most;
    state->arc_angle = rb_angle_wrap(state->arc_angle + turn);
    f32 widen = state->tuning.sweep_speed * dt;
    state->arc_sweep += rb_clamp(wanted_sweep(state) - state->arc_sweep, -widen, widen);
}

/* Past the arc: the shield sends it back, or it is out, and a life with the last one. */
static void pass_arc(orbit_state *state, orbit_ball *ball, f32 angle, f32 beyond,
                     orbit_events *events) {
    if (state->shield) {
        /* Straight through the center, no faster: a ball saved, not a bounce earned. */
        state->shield = false;
        ball->velocity = rb_vec2_scale(rb_vec2_from_angle(angle), -rb_vec2_length(ball->velocity));
        ball->earned = true;
        emit(events,
             (orbit_event){.type = ORBIT_EVENT_SHIELDED, .point = ball->position, .angle = angle});
        return;
    }
    ball->out = true;
    bool last = orbit_balls_in_play(state) == 0;
    emit(events, (orbit_event){.type = last ? ORBIT_EVENT_MISSED : ORBIT_EVENT_BALL_LOST,
                               .point = ball->position,
                               .angle = angle,
                               .offset = beyond});
    if (last) {
        --state->lives;
        enter_phase(state, ORBIT_PHASE_MISSED);
        break_combo(state, events);
    }
}

/*
 * A ball at the contact circle: caught if any of it lies within the arc, that
 * is its angle within half the sweep plus the angle its radius covers at the
 * ring. The arc's flat ends are not collided: within that reach the ball
 * bounces off the arc, beyond it the ball passes beside it.
 */
static void touch_ring(orbit_state *state, orbit_ball *ball, orbit_events *events) {
    const orbit_tuning *tuning = &state->tuning;
    rb_vec2             offset = rb_vec2_sub(ball->position, state->center);
    f32                 angle = rb_vec2_angle(offset);
    f32                 from_middle = rb_angle_wrap(angle - state->arc_angle);
    f32                 half = state->arc_sweep * 0.5f;
    f32 reach = half + asinf(min_f32(tuning->ball_radius / state->ring_radius, 1.0f));
    if (fabsf(from_middle) > reach) {
        pass_arc(state, ball, angle, fabsf(from_middle) - reach, events);
        return;
    }
    if (!ball->earned && orbit_balls_in_play(state) == 1) {
        break_combo(state, events);
    }
    ball->earned = false;
    /*
     * Toward the center, turned by where it hit, as off a paddle: a positive
     * turn tilts the path counterclockwise, so the clockwise end (+1) turns
     * it by a negative angle and sends it on clockwise, toward the side it hit.
     */
    f32     along = rb_clamp(from_middle / half, -1.0f, 1.0f);
    rb_vec2 inward = rb_vec2_scale(rb_vec2_normalize(offset), -1.0f);
    rb_vec2 direction = rb_vec2_rotate(inward, -along * tuning->max_deflection);
    f32     speed = min_f32(rb_vec2_length(ball->velocity) * tuning->speed_factor,
                            level_speed_of(state, tuning->max_speed, tuning->top_speed));
    ball->velocity = rb_vec2_scale(direction, speed);
    u32  points = tuning->bounce_points;
    bool middle = fabsf(along) <= tuning->middle;
    state->score += points;
    emit(events, (orbit_event){.type = ORBIT_EVENT_BOUNCED,
                               .point = ball->position,
                               .angle = angle,
                               .offset = along,
                               .speed = speed,
                               .points = points,
                               .middle = middle});
    if (middle) {
        feed_combo(state, ball, events);
    }
}

/*
 * A ball's step: to the next thing on its path, if it comes within the time
 * left, then on from there with what it made of the ball. Never sampled at
 * the step's end, so it never sinks into the arc and the contact is where the
 * player saw it. Stops where the level ends: there are no balls any more.
 */
static void move_ball(orbit_state *state, u32 index, f32 dt, orbit_events *events) {
    f32 left = dt * ball_time(state);
    for (u32 i = 0; i < ORBIT_MAX_CONTACTS && !state->balls[index].out; ++i) {
        orbit_ball *ball = &state->balls[index];
        orbit_hit   hit = next_hit(state, ball->position, ball->velocity);
        if (hit.type == ORBIT_HIT_NONE || hit.time > left) {
            break;
        }
        ball->position = rb_vec2_add(ball->position, rb_vec2_scale(ball->velocity, hit.time));
        left -= hit.time;
        if (hit.type == ORBIT_HIT_RING) {
            touch_ring(state, ball, events);
        } else if (hit.type == ORBIT_HIT_BUMPER) {
            rb_vec2 bumper = state->bumpers[hit.index];
            ball->velocity = off_bumper(ball->position, bumper, ball->velocity);
            emit(events,
                 (orbit_event){.type = ORBIT_EVENT_BUMPED,
                               .point = ball->position,
                               .angle = rb_vec2_angle(rb_vec2_sub(ball->position, bumper))});
        } else {
            orbit_pickup pickup = state->pickups[hit.index];
            remove_pickup(state, hit.index);
            if (pickup.kind == ORBIT_PICKUP_STAR) {
                take_star(state, index, pickup, events);
                if (state->phase != ORBIT_PHASE_PLAYING) {
                    return;
                }
            } else {
                take_power(state, index, pickup, events);
                /* A split puts the ball first. */
                index = pickup.kind == ORBIT_PICKUP_SPLIT ? 0 : index;
            }
        }
    }
    orbit_ball *ball = &state->balls[index];
    ball->position = rb_vec2_add(ball->position, rb_vec2_scale(ball->velocity, left));
}

/* Those past the arc fly on; gone from the field, they are no more. */
static void move_out_balls(orbit_state *state, f32 dt) {
    f32     radius = state->tuning.ball_radius;
    rb_rect seen = {-radius, -radius, state->tuning.field.x + 2.0f * radius,
                    state->tuning.field.y + 2.0f * radius};
    u32     kept = 0;
    for (u32 i = 0; i < state->ball_count; ++i) {
        orbit_ball ball = state->balls[i];
        if (ball.out) {
            ball.position =
                rb_vec2_add(ball.position, rb_vec2_scale(ball.velocity, dt * ball_time(state)));
            if (!rb_rect_contains(seen, ball.position)) {
                continue;
            }
        }
        state->balls[kept++] = ball;
    }
    state->ball_count = kept;
}

/* ============================================================================
 * Step
 * ========================================================================== */

/*
 * The wall first, then the balls against it: within one step the ring moves a
 * thousandth or two of a unit, far below anything the eye can tell.
 */
static void play(orbit_state *state, f32 dt, orbit_events *events) {
    state->ring_radius = ring_after(state, dt);
    age_power(&state->wide_left, ORBIT_PICKUP_WIDE, dt, events);
    age_power(&state->slow_left, ORBIT_PICKUP_SLOW, dt, events);
    age_pickups(state, dt, events);
    move_out_balls(state, dt);
    /* The balls a split adds start with the next step. */
    const u32 first_new = state->next_id;
    for (u32 i = 0; i < state->ball_count && state->phase == ORBIT_PHASE_PLAYING; ++i) {
        if (!state->balls[i].out && state->balls[i].id < first_new) {
            move_ball(state, i, dt, events);
        }
    }
}

static void advance(orbit_state *state, f32 dt, orbit_events *events) {
    const orbit_tuning *tuning = &state->tuning;
    state->phase_time += dt;
    switch (state->phase) {
    case ORBIT_PHASE_TITLE:
    case ORBIT_PHASE_GAME_OVER:
        return;
    case ORBIT_PHASE_READY:
        /* What the step ran past the wait is not given to play: less than a step. */
        if (state->phase_time >= tuning->ready_time) {
            launch(state, events);
        }
        return;
    case ORBIT_PHASE_PLAYING:
        play(state, dt, events);
        return;
    case ORBIT_PHASE_MISSED:
        move_out_balls(state, dt);
        if (state->phase_time < tuning->miss_time) {
            return;
        }
        if (state->lives > 0) {
            serve(state, events);
        } else {
            game_over(state, events);
        }
        return;
    case ORBIT_PHASE_LEVEL: {
        /* Even the smallest ring is whole again by the end. */
        f32 growth = (tuning->ring_radius - tuning->min_ring_radius) / tuning->level_time;
        state->ring_radius = min_f32(state->ring_radius + growth * dt, tuning->ring_radius);
        if (state->phase_time >= tuning->level_time) {
            state->ring_radius = tuning->ring_radius;
            serve(state, events);
        }
        return;
    }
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
        apply(state, &actions[i], events);
    }
    if (state->paused) {
        /* Only a resumed game's wait runs, then all of it again from the next step. */
        if (state->resume_wait > 0.0f) {
            state->resume_wait = max_f32(state->resume_wait - dt, 0.0f);
            state->paused = state->resume_wait > 0.0f;
        }
        return;
    }
    turn_arc(state, controls, dt);
    advance(state, dt, events);
}
