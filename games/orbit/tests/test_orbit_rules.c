/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's rules: actions and controls in, state and events out, no window. Time
 * is fed in steps chosen by the test, so every case is exact.
 */
#include "rb_test.h"

#include "orbit_rules.h"

#define STEP (1.0f / 60.0f)

static const orbit_controls STILL = {0};

static orbit_events step(orbit_state *state, const orbit_action *actions, u32 count,
                         const orbit_controls *controls, f32 dt) {
    orbit_events events;
    orbit_step(state, actions, count, controls, dt, &events);
    return events;
}

static orbit_events act(orbit_state *state, orbit_action_type type) {
    orbit_action action = {.type = type};
    return step(state, &action, 1, &STILL, 0.0f);
}

static orbit_events wait(orbit_state *state, f32 seconds) {
    return step(state, NULL, 0, &STILL, seconds);
}

static orbit_controls aim_at(f32 angle) {
    return (orbit_controls){.aiming = true, .aim = angle};
}

static bool has(const orbit_events *events, orbit_event_type type) {
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type == type) {
            return true;
        }
    }
    return false;
}

static const orbit_event *find(const orbit_events *events, orbit_event_type type) {
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type == type) {
            return &events->items[i];
        }
    }
    return NULL;
}

/* The ring fixed, empty, the ball launched straight at the arc's middle: paths known in advance. */
static orbit_tuning fixed_tuning(void) {
    orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
    tuning.shrink_speed = 0.0f;
    tuning.level_shrink = 0.0f;
    tuning.launch_spread = 0.0f;
    tuning.star_wait = 1e9f;
    return tuning;
}

/* Past the title and READY: the ball has just left the center, toward the arc (straight up). */
static void begin(orbit_state *state, const orbit_tuning *tuning, u64 seed) {
    orbit_start(state, tuning, seed, NULL);
    act(state, ORBIT_ACTION_START);
    wait(state, tuning->ready_time);
}

static f32 distance_from_center(const orbit_state *state) {
    return rb_vec2_length(rb_vec2_sub(state->balls[0].position, state->center));
}

static f32 ball_speed(const orbit_state *state) {
    return rb_vec2_length(state->balls[0].velocity);
}

/* Steps of STEP until an event of `type`, at most `seconds`: its step's events. */
static orbit_events run_until(orbit_state *state, const orbit_controls *controls,
                              orbit_event_type type, f32 seconds) {
    orbit_events events = {0};
    for (f32 t = 0.0f; t < seconds; t += STEP) {
        events = step(state, NULL, 0, controls, STEP);
        if (has(&events, type)) {
            break;
        }
    }
    return events;
}

/* The player who always has the arc's middle where the next ball will arrive. */
static orbit_controls aim_at_next(const orbit_state *state) {
    f32 angle = 0.0f;
    f32 seconds = 0.0f;
    return orbit_next_contact(state, &angle, &seconds) ? aim_at(angle) : STILL;
}

/* ============================================================================
 * Title, READY, launch
 * ========================================================================== */

RB_TEST(orbit_rules, a_session_starts_on_the_title) {
    orbit_state state;
    orbit_start(&state, &ORBIT_DEFAULT_TUNING, 1, NULL);
    RB_EXPECT(state.phase == ORBIT_PHASE_TITLE);
    RB_EXPECT(!state.paused);
    RB_EXPECT_NEAR(state.center.x, 8.0f, 0.0f);
    RB_EXPECT_NEAR(state.center.y, 4.5f, 0.0f);
    RB_EXPECT_NEAR(state.ring_radius, ORBIT_DEFAULT_TUNING.ring_radius, 0.0f);
    RB_EXPECT_NEAR(state.arc_angle, -RB_PI * 0.5f, 0.0f);
    /* Time passes without a game: the ring keeps its size. */
    RB_EXPECT_EQ_UINT(wait(&state, 10.0f).count, 0);
    RB_EXPECT(state.phase == ORBIT_PHASE_TITLE);
    RB_EXPECT_NEAR(state.ring_radius, ORBIT_DEFAULT_TUNING.ring_radius, 0.0f);
    RB_EXPECT_NEAR(state.phase_time, 10.0f, 1e-5f);
}

RB_TEST(orbit_rules, a_start_leaves_the_title_for_ready) {
    orbit_state state;
    orbit_start(&state, &ORBIT_DEFAULT_TUNING, 1, NULL);
    /* A click beside the buttons is nothing, however long the title has shown. */
    wait(&state, 2.0f * ORBIT_DEFAULT_TUNING.restart_delay);
    RB_EXPECT_EQ_UINT(act(&state, ORBIT_ACTION_CLICK).count, 0);
    RB_EXPECT(state.phase == ORBIT_PHASE_TITLE);
    orbit_events events = act(&state, ORBIT_ACTION_START);
    RB_REQUIRE_EQ_UINT(events.count, 2);
    RB_EXPECT(events.items[0].type == ORBIT_EVENT_STARTED);
    RB_EXPECT(events.items[1].type == ORBIT_EVENT_READY);
    RB_EXPECT(state.phase == ORBIT_PHASE_READY);
    RB_EXPECT_EQ_UINT(state.lives, ORBIT_DEFAULT_TUNING.lives);
    RB_EXPECT_EQ_UINT(state.score, 0);
    RB_EXPECT_EQ_UINT(state.level, 1);
}

RB_TEST(orbit_rules, the_title_turns_its_pages_and_a_game_over_goes_back_to_it) {
    orbit_tuning tuning = fixed_tuning();
    tuning.lives = 1;
    orbit_state  state;
    orbit_action legend = {.type = ORBIT_ACTION_PAGE, .page = ORBIT_PAGE_LEGEND};
    orbit_action menu = {.type = ORBIT_ACTION_PAGE, .page = ORBIT_PAGE_MENU};
    orbit_start(&state, &tuning, 1, NULL);
    step(&state, &legend, 1, &STILL, 0.0f);
    RB_EXPECT(state.page == ORBIT_PAGE_LEGEND);
    step(&state, &menu, 1, &STILL, 0.0f);
    RB_EXPECT(state.page == ORBIT_PAGE_MENU);
    act(&state, ORBIT_ACTION_START);
    /* Not while a game runs. */
    step(&state, &legend, 1, &STILL, tuning.ready_time);
    RB_EXPECT(state.phase == ORBIT_PHASE_PLAYING && state.page == ORBIT_PAGE_MENU);
    state.phase = ORBIT_PHASE_GAME_OVER;
    step(&state, &menu, 1, &STILL, 0.0f);
    RB_EXPECT(state.phase == ORBIT_PHASE_TITLE);
    RB_EXPECT_EQ_UINT(state.ball_count, 0);
}

/* The settings open over a pause too, and only they; the game waits as it was. */
RB_TEST(orbit_rules, the_settings_open_from_the_title_and_from_the_pause) {
    orbit_state  state;
    orbit_action settings = {.type = ORBIT_ACTION_PAGE, .page = ORBIT_PAGE_SETTINGS};
    orbit_action legend = {.type = ORBIT_ACTION_PAGE, .page = ORBIT_PAGE_LEGEND};
    orbit_action menu = {.type = ORBIT_ACTION_PAGE, .page = ORBIT_PAGE_MENU};
    orbit_start(&state, &ORBIT_DEFAULT_TUNING, 1, NULL);
    step(&state, &settings, 1, &STILL, 0.0f);
    RB_EXPECT(orbit_is_on_settings(&state));
    /* A game begun from there does not find them open in its first pause. */
    act(&state, ORBIT_ACTION_START);
    step(&state, &settings, 1, &STILL, 0.0f);
    RB_EXPECT(!orbit_is_on_settings(&state));
    act(&state, ORBIT_ACTION_PAUSE);
    RB_EXPECT(orbit_is_resumable(&state) && !orbit_is_on_settings(&state));
    step(&state, &legend, 1, &STILL, 0.0f);
    RB_EXPECT(state.page == ORBIT_PAGE_MENU);
    step(&state, &settings, 1, &STILL, 0.0f);
    RB_EXPECT(orbit_is_on_settings(&state) && state.paused);
    step(&state, &menu, 1, &STILL, 0.0f);
    RB_EXPECT(!orbit_is_on_settings(&state) && orbit_is_resumable(&state));
    /* P resumes from them: they are closed, now and in the next pause. */
    step(&state, &settings, 1, &STILL, 0.0f);
    act(&state, ORBIT_ACTION_TOGGLE_PAUSE);
    RB_EXPECT(!orbit_is_on_settings(&state) && !orbit_is_resumable(&state));
    act(&state, ORBIT_ACTION_PAUSE);
    RB_EXPECT(orbit_is_resumable(&state) && !orbit_is_on_settings(&state));
}

RB_TEST(orbit_rules, the_ball_waits_through_ready_then_leaves_toward_the_arc) {
    orbit_state state;
    orbit_start(&state, &ORBIT_DEFAULT_TUNING, 7, NULL);
    act(&state, ORBIT_ACTION_START);
    orbit_events events = wait(&state, ORBIT_DEFAULT_TUNING.ready_time * 0.5f);
    RB_EXPECT_EQ_UINT(events.count, 0);
    RB_EXPECT(state.phase == ORBIT_PHASE_READY);
    RB_EXPECT_NEAR(ball_speed(&state), 0.0f, 0.0f);

    events = wait(&state, ORBIT_DEFAULT_TUNING.ready_time * 0.5f);
    const orbit_event *launched = find(&events, ORBIT_EVENT_LAUNCHED);
    RB_REQUIRE(launched != NULL);
    RB_EXPECT(state.phase == ORBIT_PHASE_PLAYING);
    RB_EXPECT_NEAR(ball_speed(&state), ORBIT_DEFAULT_TUNING.first_speed, 1e-5f);
    RB_EXPECT_NEAR(launched->speed, ORBIT_DEFAULT_TUNING.first_speed, 0.0f);
    RB_EXPECT_NEAR(rb_vec2_angle(state.balls[0].velocity), launched->angle, 1e-5f);
    /* Within the spread of the arc's middle: a player who has not moved can still reach it. */
    f32 off = rb_angle_wrap(launched->angle - state.arc_angle);
    RB_EXPECT(off >= -ORBIT_DEFAULT_TUNING.launch_spread - 1e-6f);
    RB_EXPECT(off <= ORBIT_DEFAULT_TUNING.launch_spread + 1e-6f);
}

/* The launch follows wherever the player turned the arc during READY. */
RB_TEST(orbit_rules, the_arc_turned_during_ready_aims_the_launch) {
    orbit_tuning   tuning = fixed_tuning();
    orbit_state    state;
    orbit_controls right = aim_at(0.0f);
    orbit_start(&state, &tuning, 1, NULL);
    act(&state, ORBIT_ACTION_START);
    /* A quarter turn at 1.25 turns per second: 0.2 s, well within READY's 0.8. */
    for (u32 i = 0; i < 20; ++i) {
        step(&state, NULL, 0, &right, STEP);
    }
    RB_EXPECT_NEAR(state.arc_angle, 0.0f, 1e-5f);
    orbit_events       events = wait(&state, tuning.ready_time);
    const orbit_event *launched = find(&events, ORBIT_EVENT_LAUNCHED);
    RB_REQUIRE(launched != NULL);
    RB_EXPECT_NEAR(launched->angle, 0.0f, 1e-5f);
}

/* ============================================================================
 * Time to the ring
 * ========================================================================== */

/* 0.08 to go at 9 units per second. */
RB_TEST(orbit_rules, time_to_ring_solves_the_contact) {
    RB_EXPECT_NEAR(orbit_time_to_ring((rb_vec2){3.6f, 0.0f}, (rb_vec2){9.0f, 0.0f}, 3.68f),
                   0.08f / 9.0f, 1e-6f);
    /* From the center: the radius over the speed, in any direction. */
    RB_EXPECT_NEAR(orbit_time_to_ring((rb_vec2){0.0f, 0.0f}, (rb_vec2){0.6f, -0.8f}, 2.0f), 2.0f,
                   1e-6f);
    /* Moving inward, the contact is the far side: 1 back to the center, 2 on. */
    RB_EXPECT_NEAR(orbit_time_to_ring((rb_vec2){1.0f, 0.0f}, (rb_vec2){-1.0f, 0.0f}, 2.0f), 3.0f,
                   1e-6f);
    /* Across, along a chord: (1, -sqrt(3)) reaches radius 2 after sqrt(3). */
    RB_EXPECT_NEAR(orbit_time_to_ring((rb_vec2){1.0f, 0.0f}, (rb_vec2){0.0f, -1.0f}, 2.0f),
                   sqrtf(3.0f), 1e-6f);
}

RB_TEST(orbit_rules, time_to_ring_on_or_past_the_circle) {
    /* There and going out: now. */
    RB_EXPECT_NEAR(orbit_time_to_ring((rb_vec2){2.0f, 0.0f}, (rb_vec2){1.0f, 0.0f}, 2.0f), 0.0f,
                   0.0f);
    RB_EXPECT_NEAR(orbit_time_to_ring((rb_vec2){2.1f, 0.0f}, (rb_vec2){1.0f, 1.0f}, 2.0f), 0.0f,
                   0.0f);
    /* Past it and coming back in, or still: never. */
    RB_EXPECT(orbit_time_to_ring((rb_vec2){2.1f, 0.0f}, (rb_vec2){-1.0f, 0.0f}, 2.0f) < 0.0f);
    RB_EXPECT(orbit_time_to_ring((rb_vec2){2.0f, 0.0f}, (rb_vec2){0.0f, 0.0f}, 2.0f) < 0.0f);
    /* Inside and still: never. */
    RB_EXPECT(orbit_time_to_ring((rb_vec2){1.0f, 0.0f}, (rb_vec2){0.0f, 0.0f}, 2.0f) < 0.0f);
}

/* A ten-thousandth from the wall, at top speed and at a slant: the time puts it on the circle. */
RB_TEST(orbit_rules, time_to_ring_near_the_wall_lands_on_the_circle) {
    rb_vec2 offset = {2.6f, 2.6042f};
    rb_vec2 velocity = rb_vec2_scale(rb_vec2_normalize((rb_vec2){1.0f, 0.3f}), 9.0f);
    f32     t = orbit_time_to_ring(offset, velocity, 3.68f);
    RB_REQUIRE(t >= 0.0f);
    RB_EXPECT(t < 1e-3f);
    RB_EXPECT_NEAR(rb_vec2_length(rb_vec2_add(offset, rb_vec2_scale(velocity, t))), 3.68f, 1e-6f);
}

/* ============================================================================
 * Bounces
 * ========================================================================== */

/* Off the arc's middle the ball goes straight back through the center, a little faster. */
RB_TEST(orbit_rules, a_bounce_at_the_middle_sends_the_ball_back_through_the_center) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    orbit_events       events = run_until(&state, &STILL, ORBIT_EVENT_BOUNCED, 2.0f);
    const orbit_event *bounce = find(&events, ORBIT_EVENT_BOUNCED);
    RB_REQUIRE(bounce != NULL);
    RB_EXPECT_NEAR(bounce->offset, 0.0f, 1e-5f);
    RB_EXPECT_NEAR(bounce->angle, -RB_PI * 0.5f, 1e-5f);
    RB_EXPECT_NEAR(bounce->speed, tuning.first_speed * tuning.speed_factor, 1e-5f);
    RB_EXPECT_EQ_UINT(state.score, 1);
    /* Heading down now, straight at the center. */
    RB_EXPECT_NEAR(state.balls[0].velocity.x, 0.0f, 1e-4f);
    RB_EXPECT(state.balls[0].velocity.y > 0.0f);
    RB_EXPECT_NEAR(ball_speed(&state), bounce->speed, 1e-4f);
}

/*
 * The contact is computed, not sampled at the step's end: the event's point
 * is on the contact circle, and the ball never ends a step past it.
 */
RB_TEST(orbit_rules, the_contact_is_exact_and_the_ball_never_sinks_into_the_arc) {
    orbit_tuning tuning = fixed_tuning();
    tuning.first_speed = tuning.max_speed; /* 0.11 units a step */
    orbit_state state;
    begin(&state, &tuning, 1);
    f32 contact = tuning.ring_radius - tuning.ball_radius;
    for (u32 i = 0; i < 120; ++i) {
        /* The arc where the ball will arrive: it keeps bouncing. */
        orbit_controls     controls = aim_at_next(&state);
        orbit_events       events = step(&state, NULL, 0, &controls, STEP);
        const orbit_event *bounce = find(&events, ORBIT_EVENT_BOUNCED);
        if (bounce != NULL) {
            RB_EXPECT_NEAR(rb_vec2_length(rb_vec2_sub(bounce->point, state.center)), contact,
                           1e-4f);
        }
        RB_EXPECT(distance_from_center(&state) <= contact + 1e-4f);
    }
    RB_EXPECT(state.score >= 2);
}

/* As off a paddle: the clockwise end sends the ball on clockwise, 180 - 2 * 60 degrees on. */
RB_TEST(orbit_rules, a_bounce_at_the_arcs_end_turns_the_ball_toward_that_side) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    /* The ball flies straight up: put the arc's clockwise end exactly on its path. */
    f32                half = tuning.arc_sweep * 0.5f;
    orbit_controls     aim = aim_at(-RB_PI * 0.5f - half);
    orbit_events       events = run_until(&state, &aim, ORBIT_EVENT_BOUNCED, 2.0f);
    const orbit_event *bounce = find(&events, ORBIT_EVENT_BOUNCED);
    RB_REQUIRE(bounce != NULL);
    RB_EXPECT_NEAR(bounce->offset, 1.0f, 1e-4f);

    f32 next = 0.0f;
    f32 seconds = 0.0f;
    RB_REQUIRE(orbit_next_contact(&state, &next, &seconds));
    f32 expected = RB_PI - 2.0f * tuning.max_deflection;
    RB_EXPECT_NEAR(rb_angle_wrap(next - bounce->angle), expected, 1e-4f);
}

/* Within the arc's reach (its half sweep plus the ball's radius as an angle) counts. */
RB_TEST(orbit_rules, a_ball_grazing_the_arcs_end_is_caught_one_beyond_it_is_not) {
    orbit_tuning tuning = fixed_tuning();
    f32          reach = tuning.arc_sweep * 0.5f + asinf(tuning.ball_radius / tuning.ring_radius);
    f32          margins[] = {-0.002f, 0.002f};
    for (u32 i = 0; i < RB_ARRAY_COUNT(margins); ++i) {
        orbit_state state;
        begin(&state, &tuning, 1);
        orbit_controls aim = aim_at(-RB_PI * 0.5f - (reach + margins[i]));
        orbit_events   events = run_until(
            &state, &aim, margins[i] < 0.0f ? ORBIT_EVENT_BOUNCED : ORBIT_EVENT_MISSED, 2.0f);
        if (margins[i] < 0.0f) {
            RB_EXPECT(has(&events, ORBIT_EVENT_BOUNCED));
            RB_EXPECT(state.phase == ORBIT_PHASE_PLAYING);
        } else {
            const orbit_event *missed = find(&events, ORBIT_EVENT_MISSED);
            RB_REQUIRE(missed != NULL);
            RB_EXPECT_NEAR(missed->offset, margins[i], 1e-4f);
        }
    }
}

/*
 * Arriving at a slant, the end of a step can be more than a degree past the
 * contact: the prediction and the contact still agree to a ten-thousandth.
 */
RB_TEST(orbit_rules, a_slanted_contact_lands_where_it_was_predicted) {
    orbit_tuning tuning = fixed_tuning();
    tuning.first_speed = tuning.max_speed;
    orbit_state state;
    begin(&state, &tuning, 1);
    /* A first bounce near the clockwise end: the path leaves at a slant. */
    orbit_controls aim = aim_at(-RB_PI * 0.5f - tuning.arc_sweep * 0.4f);
    run_until(&state, &aim, ORBIT_EVENT_BOUNCED, 2.0f);
    f32 predicted = 0.0f;
    f32 seconds = 0.0f;
    RB_REQUIRE(orbit_next_contact(&state, &predicted, &seconds));
    /* The arc's middle there: the ball will be caught. */
    aim = aim_at(predicted);
    orbit_events       events = run_until(&state, &aim, ORBIT_EVENT_BOUNCED, 2.0f);
    const orbit_event *bounce = find(&events, ORBIT_EVENT_BOUNCED);
    RB_REQUIRE(bounce != NULL);
    RB_EXPECT_NEAR(rb_angle_wrap(bounce->angle - predicted), 0.0f, 1e-4f);
}

RB_TEST(orbit_rules, bounces_speed_the_ball_up_to_the_most) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    f32 expected = tuning.first_speed;
    for (u32 i = 0; i < 30; ++i) {
        /* Straight bounces: the next contact is always on the other side, where the arc goes. */
        f32 next = 0.0f;
        f32 seconds = 0.0f;
        RB_REQUIRE(orbit_next_contact(&state, &next, &seconds));
        orbit_controls     aim = aim_at(next);
        orbit_events       events = run_until(&state, &aim, ORBIT_EVENT_BOUNCED, 3.0f);
        const orbit_event *bounce = find(&events, ORBIT_EVENT_BOUNCED);
        RB_REQUIRE(bounce != NULL);
        expected = expected * tuning.speed_factor < tuning.max_speed
                       ? expected * tuning.speed_factor
                       : tuning.max_speed;
        RB_EXPECT_NEAR(bounce->speed, expected, 1e-3f);
    }
    RB_EXPECT_NEAR(ball_speed(&state), tuning.max_speed, 1e-3f);
}

/* ============================================================================
 * The ring
 * ========================================================================== */

RB_TEST(orbit_rules, the_ring_shrinks_only_while_the_ball_is_in_play) {
    orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
    tuning.ready_time = 1.0f;
    orbit_state state;
    orbit_start(&state, &tuning, 1, NULL);
    act(&state, ORBIT_ACTION_START);
    wait(&state, 0.5f); /* READY */
    RB_EXPECT_NEAR(state.ring_radius, tuning.ring_radius, 0.0f);
    wait(&state, 0.5f); /* the launch */
    RB_REQUIRE(state.phase == ORBIT_PHASE_PLAYING);
    step(&state, NULL, 0, &STILL, 0.5f);
    RB_EXPECT_NEAR(state.ring_radius, tuning.ring_radius - tuning.shrink_speed * 0.5f, 1e-5f);
}

RB_TEST(orbit_rules, the_ring_stops_at_its_smallest) {
    orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
    tuning.shrink_speed = 100.0f; /* gone in one step, but for the floor */
    orbit_state state;
    begin(&state, &tuning, 1);
    step(&state, NULL, 0, &STILL, STEP);
    RB_EXPECT_NEAR(state.ring_radius, tuning.min_ring_radius, 0.0f);
}

/*
 * A player who always aims at the next contact never misses, whatever the
 * level: past the smallest ring and the top speed, around the bumpers. The
 * game can always be played, and the ball never ends a step outside the ring.
 */
RB_TEST(orbit_rules, an_aiming_player_never_misses) {
    for (u32 level = 1; level <= 12; ++level) {
        orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
        tuning.start_level = level;
        /* One ball, at its own pace, for as long as it takes to reach the hardest of the level. */
        tuning.star_wait = 1e9f;
        orbit_state state;
        begin(&state, &tuning, 42 + level);
        for (u32 i = 0; i < 90 * 60; ++i) {
            orbit_controls controls = aim_at_next(&state);
            orbit_events   events = step(&state, NULL, 0, &controls, STEP);
            RB_REQUIRE(!has(&events, ORBIT_EVENT_MISSED));
            RB_REQUIRE(distance_from_center(&state) <=
                       state.ring_radius - tuning.ball_radius + 1e-4f);
        }
        RB_EXPECT_NEAR(state.ring_radius, tuning.min_ring_radius, 0.0f);
        f32 top = tuning.max_speed + tuning.level_speed * (f32)(level - 1);
        RB_EXPECT_NEAR(ball_speed(&state), top < tuning.top_speed ? top : tuning.top_speed, 1e-3f);
        RB_EXPECT(state.score > 100);
    }
}

/* ============================================================================
 * Misses, lives, game over
 * ========================================================================== */

/* The arc turned away from where the ball will reach the ring: it gets past and flies on. */
static orbit_events miss(orbit_state *state) {
    f32 next = 0.0f;
    f32 seconds = 0.0f;
    RB_EXPECT(orbit_next_contact(state, &next, &seconds));
    orbit_controls away = aim_at(rb_angle_wrap(next + RB_PI));
    return run_until(state, &away, ORBIT_EVENT_MISSED, 3.0f);
}

RB_TEST(orbit_rules, a_miss_costs_a_life_and_the_ball_flies_on) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    orbit_events       events = miss(&state);
    const orbit_event *missed = find(&events, ORBIT_EVENT_MISSED);
    RB_REQUIRE(missed != NULL);
    RB_EXPECT_NEAR(missed->angle, -RB_PI * 0.5f, 1e-4f);
    /* The arc's middle half a turn away: beyond its reach by about 180 - 35 - 2 degrees. */
    RB_EXPECT(missed->offset > 2.4f);
    RB_EXPECT_EQ_UINT(state.lives, tuning.lives - 1);
    RB_EXPECT(state.phase == ORBIT_PHASE_MISSED);
    f32 before = distance_from_center(&state);
    wait(&state, 0.1f);
    RB_EXPECT(distance_from_center(&state) > before);
    RB_EXPECT(state.phase == ORBIT_PHASE_MISSED);
}

RB_TEST(orbit_rules, after_a_miss_the_next_ball_waits_at_the_center) {
    orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
    tuning.launch_spread = 0.0f;
    orbit_state state;
    begin(&state, &tuning, 1);
    miss(&state);
    f32          ring = state.ring_radius;
    orbit_events events = wait(&state, tuning.miss_time);
    RB_EXPECT(has(&events, ORBIT_EVENT_READY));
    RB_EXPECT(state.phase == ORBIT_PHASE_READY);
    RB_EXPECT_NEAR(state.balls[0].position.x, state.center.x, 0.0f);
    RB_EXPECT_NEAR(state.balls[0].position.y, state.center.y, 0.0f);
    RB_EXPECT_NEAR(ball_speed(&state), 0.0f, 0.0f);
    /* The ring carries over; the ball starts again as slow as the level's first. */
    RB_EXPECT_NEAR(state.ring_radius, ring, 0.0f);
    wait(&state, tuning.ready_time);
    RB_EXPECT_NEAR(ball_speed(&state), tuning.first_speed, 1e-5f);
}

RB_TEST(orbit_rules, the_last_miss_ends_the_game) {
    orbit_tuning tuning = fixed_tuning();
    tuning.lives = 1;
    orbit_state state;
    begin(&state, &tuning, 1);
    orbit_controls aim = aim_at(-RB_PI * 0.5f);
    run_until(&state, &aim, ORBIT_EVENT_BOUNCED, 2.0f); /* one point */
    miss(&state);
    RB_EXPECT_EQ_UINT(state.lives, 0);
    orbit_events events = wait(&state, tuning.miss_time);
    RB_EXPECT(has(&events, ORBIT_EVENT_GAME_OVER));
    RB_EXPECT(!has(&events, ORBIT_EVENT_READY));
    RB_EXPECT(state.phase == ORBIT_PHASE_GAME_OVER);
    RB_EXPECT_EQ_UINT(state.progress.best, 1);
}

static void game_over(orbit_state *state, const orbit_tuning *tuning) {
    begin(state, tuning, 1);
    miss(state);
    wait(state, tuning->miss_time);
}

RB_TEST(orbit_rules, a_click_restarts_only_after_the_delay_a_start_at_once) {
    orbit_tuning tuning = fixed_tuning();
    tuning.lives = 1;
    orbit_state state;
    game_over(&state, &tuning);
    RB_REQUIRE(state.phase == ORBIT_PHASE_GAME_OVER);
    RB_EXPECT_EQ_UINT(act(&state, ORBIT_ACTION_CLICK).count, 0);
    wait(&state, tuning.restart_delay);
    orbit_events events = act(&state, ORBIT_ACTION_CLICK);
    RB_EXPECT(has(&events, ORBIT_EVENT_STARTED));
    RB_EXPECT(state.phase == ORBIT_PHASE_READY);

    game_over(&state, &tuning);
    RB_REQUIRE(state.phase == ORBIT_PHASE_GAME_OVER);
    events = act(&state, ORBIT_ACTION_START);
    RB_EXPECT(has(&events, ORBIT_EVENT_STARTED));
}

/* A new game starts from the beginning: lives, score and the ring. */
RB_TEST(orbit_rules, a_new_game_resets_the_ring) {
    orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
    tuning.lives = 1;
    tuning.launch_spread = 0.0f;
    orbit_state state;
    begin(&state, &tuning, 1);
    orbit_controls aim = aim_at(-RB_PI * 0.5f);
    run_until(&state, &aim, ORBIT_EVENT_BOUNCED, 2.0f);
    miss(&state);
    wait(&state, tuning.miss_time);
    RB_REQUIRE(state.phase == ORBIT_PHASE_GAME_OVER);
    RB_EXPECT(state.ring_radius < tuning.ring_radius);
    act(&state, ORBIT_ACTION_START);
    RB_EXPECT_EQ_UINT(state.score, 0);
    RB_EXPECT_EQ_UINT(state.lives, 1);
    RB_EXPECT_EQ_UINT(state.progress.best, 1);
    RB_EXPECT_NEAR(state.ring_radius, tuning.ring_radius, 0.0f);
}

/* ============================================================================
 * The arc and the controls
 * ========================================================================== */

RB_TEST(orbit_rules, keys_turn_the_arc_at_its_top_speed) {
    orbit_state state;
    orbit_start(&state, &ORBIT_DEFAULT_TUNING, 1, NULL);
    orbit_controls clockwise = {.turn = 1.0f};
    step(&state, NULL, 0, &clockwise, 0.1f);
    RB_EXPECT_NEAR(state.arc_angle, -RB_PI * 0.5f + ORBIT_DEFAULT_TUNING.turn_speed * 0.1f, 1e-5f);
    /* Beyond 1 is still the top speed. */
    orbit_controls back = {.turn = -5.0f};
    step(&state, NULL, 0, &back, 0.1f);
    RB_EXPECT_NEAR(state.arc_angle, -RB_PI * 0.5f, 1e-5f);
}

/* The aim is reached the shorter way, never overshot, across +-pi too. */
RB_TEST(orbit_rules, aiming_turns_the_shorter_way_and_stops_on_the_aim) {
    orbit_state state;
    orbit_start(&state, &ORBIT_DEFAULT_TUNING, 1, NULL);
    /* From straight up to almost straight left, counterclockwise: a quarter turn less a bit. */
    orbit_controls aim = aim_at(-RB_PI + 0.1f);
    step(&state, NULL, 0, &aim, STEP);
    RB_EXPECT(state.arc_angle < -RB_PI * 0.5f);
    for (u32 i = 0; i < 60; ++i) {
        step(&state, NULL, 0, &aim, STEP);
    }
    RB_EXPECT_NEAR(state.arc_angle, -RB_PI + 0.1f, 1e-5f);
    /*
     * Across the left side: from -pi + 0.1 to pi - 0.1 is 0.2 counterclockwise,
     * not 6.08 clockwise. The first step crosses -pi and lands just below +pi.
     */
    aim = aim_at(RB_PI - 0.1f);
    step(&state, NULL, 0, &aim, STEP);
    RB_EXPECT(state.arc_angle > RB_PI - 0.1f);
    step(&state, NULL, 0, &aim, STEP);
    RB_EXPECT_NEAR(state.arc_angle, RB_PI - 0.1f, 1e-5f);
}

/* ============================================================================
 * Pause
 * ========================================================================== */

RB_TEST(orbit_rules, paused_nothing_moves) {
    orbit_state state;
    begin(&state, &ORBIT_DEFAULT_TUNING, 1);
    wait(&state, 0.2f);
    orbit_events events = act(&state, ORBIT_ACTION_TOGGLE_PAUSE);
    RB_EXPECT(has(&events, ORBIT_EVENT_PAUSED));
    RB_EXPECT(state.paused);
    orbit_state    before = state;
    orbit_controls turn = {.turn = 1.0f};
    step(&state, NULL, 0, &turn, 1.0f);
    RB_EXPECT_NEAR(state.balls[0].position.x, before.balls[0].position.x, 0.0f);
    RB_EXPECT_NEAR(state.balls[0].position.y, before.balls[0].position.y, 0.0f);
    RB_EXPECT_NEAR(state.ring_radius, before.ring_radius, 0.0f);
    RB_EXPECT_NEAR(state.arc_angle, before.arc_angle, 0.0f);
    RB_EXPECT_NEAR(state.phase_time, before.phase_time, 0.0f);
    /* Starts do nothing while paused. */
    RB_EXPECT_EQ_UINT(act(&state, ORBIT_ACTION_START).count, 0);
    events = act(&state, ORBIT_ACTION_TOGGLE_PAUSE);
    RB_EXPECT(has(&events, ORBIT_EVENT_RESUMED));
    /* Still for READY's time, the player's to find the ball again. */
    RB_EXPECT(state.paused && !orbit_is_resumable(&state));
    wait(&state, ORBIT_DEFAULT_TUNING.ready_time);
    RB_EXPECT(!state.paused);
    RB_EXPECT_NEAR(state.balls[0].position.y, before.balls[0].position.y, 0.0f);
    wait(&state, STEP);
    RB_EXPECT(state.balls[0].position.y != before.balls[0].position.y);
}

/* The button, or the window left: pause, and stay paused until the player resumes. */
RB_TEST(orbit_rules, a_pause_action_never_resumes) {
    orbit_state state;
    begin(&state, &ORBIT_DEFAULT_TUNING, 1);
    orbit_events events = act(&state, ORBIT_ACTION_PAUSE);
    RB_EXPECT(has(&events, ORBIT_EVENT_PAUSED));
    RB_EXPECT(state.paused);
    RB_EXPECT_EQ_UINT(act(&state, ORBIT_ACTION_PAUSE).count, 0);
    RB_EXPECT(state.paused);
}

RB_TEST(orbit_rules, a_pause_while_resuming_pauses_again) {
    orbit_state state;
    begin(&state, &ORBIT_DEFAULT_TUNING, 1);
    act(&state, ORBIT_ACTION_TOGGLE_PAUSE);
    act(&state, ORBIT_ACTION_TOGGLE_PAUSE);
    RB_EXPECT(!orbit_is_resumable(&state));
    orbit_events events = act(&state, ORBIT_ACTION_TOGGLE_PAUSE);
    RB_EXPECT(has(&events, ORBIT_EVENT_PAUSED));
    wait(&state, 10.0f);
    RB_EXPECT(state.paused && orbit_is_resumable(&state));
}

/* The buttons' actions: pressed twice within a step, they do it once. */
RB_TEST(orbit_rules, pause_and_resume_pressed_twice_do_not_undo_themselves) {
    orbit_state state;
    begin(&state, &ORBIT_DEFAULT_TUNING, 1);
    orbit_action resume[] = {{.type = ORBIT_ACTION_RESUME}, {.type = ORBIT_ACTION_RESUME}};
    RB_EXPECT_EQ_UINT(act(&state, ORBIT_ACTION_RESUME).count, 0);
    act(&state, ORBIT_ACTION_PAUSE);
    act(&state, ORBIT_ACTION_PAUSE);
    RB_EXPECT(orbit_is_resumable(&state));
    orbit_events events = step(&state, resume, RB_ARRAY_COUNT(resume), &STILL, STEP);
    RB_EXPECT_EQ_UINT(events.count, 1);
    RB_EXPECT(has(&events, ORBIT_EVENT_RESUMED));
    RB_EXPECT(!orbit_is_resumable(&state));
}

RB_TEST(orbit_rules, there_is_no_pause_outside_a_game) {
    orbit_state state;
    orbit_start(&state, &ORBIT_DEFAULT_TUNING, 1, NULL);
    RB_EXPECT_EQ_UINT(act(&state, ORBIT_ACTION_TOGGLE_PAUSE).count, 0);
    RB_EXPECT_EQ_UINT(act(&state, ORBIT_ACTION_PAUSE).count, 0);
    RB_EXPECT(!state.paused);
}

/* ============================================================================
 * Discs: bumpers and pickups
 * ========================================================================== */

RB_TEST(orbit_rules, time_to_disc_is_the_first_touch_from_outside) {
    /* 3 away, 1 of radius: 2 to go, at 2 a second. */
    RB_EXPECT_NEAR(orbit_time_to_disc((rb_vec2){-3.0f, 0.0f}, (rb_vec2){2.0f, 0.0f}, 1.0f), 1.0f,
                   1e-6f);
    /* Off its middle by 0.6, the touch is at 0.8 from it along the path. */
    RB_EXPECT_NEAR(orbit_time_to_disc((rb_vec2){-3.0f, 0.6f}, (rb_vec2){1.0f, 0.0f}, 1.0f), 2.2f,
                   1e-5f);
    /* Beside it, away from it, or still: never. */
    RB_EXPECT(orbit_time_to_disc((rb_vec2){-3.0f, 1.1f}, (rb_vec2){1.0f, 0.0f}, 1.0f) < 0.0f);
    RB_EXPECT(orbit_time_to_disc((rb_vec2){-3.0f, 0.0f}, (rb_vec2){-1.0f, 0.0f}, 1.0f) < 0.0f);
    RB_EXPECT(orbit_time_to_disc((rb_vec2){-3.0f, 0.0f}, (rb_vec2){0.0f, 0.0f}, 1.0f) < 0.0f);
    /* Already within and going deeper: now; on its way out: never again. */
    RB_EXPECT_NEAR(orbit_time_to_disc((rb_vec2){-0.5f, 0.0f}, (rb_vec2){1.0f, 0.0f}, 1.0f), 0.0f,
                   0.0f);
    RB_EXPECT(orbit_time_to_disc((rb_vec2){0.5f, 0.0f}, (rb_vec2){1.0f, 0.0f}, 1.0f) < 0.0f);
}

/* Straight up from the center, into a bumper: back down, as fast, and no points. */
RB_TEST(orbit_rules, a_bumper_sends_the_ball_back) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    state.bumper_count = 1;
    state.bumpers[0] = rb_vec2_add(state.center, (rb_vec2){0.0f, -tuning.bumper_distance});
    orbit_events       events = run_until(&state, &STILL, ORBIT_EVENT_BUMPED, 2.0f);
    const orbit_event *bumped = find(&events, ORBIT_EVENT_BUMPED);
    RB_REQUIRE(bumped != NULL);
    RB_EXPECT_NEAR(rb_vec2_length(rb_vec2_sub(bumped->point, state.bumpers[0])),
                   tuning.bumper_radius + tuning.ball_radius, 1e-4f);
    RB_EXPECT_NEAR(bumped->angle, RB_PI * 0.5f, 1e-4f);
    RB_EXPECT_NEAR(state.balls[0].velocity.y, tuning.first_speed, 1e-4f);
    RB_EXPECT_EQ_UINT(state.score, 0);
}

RB_TEST(orbit_rules, bumpers_come_with_the_levels_clear_of_center_and_ring) {
    u32 expected[] = {0, 0, 1, 1, 2, 2, 3, 3, 3};
    for (u32 i = 0; i < RB_ARRAY_COUNT(expected); ++i) {
        orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
        tuning.start_level = i + 1;
        orbit_state state;
        begin(&state, &tuning, i);
        RB_REQUIRE_EQ_UINT(state.bumper_count, expected[i]);
        for (u32 b = 0; b < state.bumper_count; ++b) {
            RB_EXPECT_NEAR(rb_vec2_length(rb_vec2_sub(state.bumpers[b], state.center)),
                           tuning.bumper_distance, 1e-4f);
        }
    }
}

/* ============================================================================
 * Stars, the combo, the levels
 * ========================================================================== */

/* A pickup put right above the center, on the path of a ball just launched at the arc. */
static void put_ahead(orbit_state *state, orbit_pickup_kind kind) {
    state->pickups[state->pickup_count++] =
        (orbit_pickup){.id = state->next_id++,
                       .kind = kind,
                       .position = rb_vec2_add(state->center, (rb_vec2){0.0f, -1.5f}),
                       .remaining = 10.0f};
}

RB_TEST(orbit_rules, a_star_comes_stays_its_time_and_goes) {
    const orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
    orbit_state        state;
    begin(&state, &tuning, 3);
    orbit_controls     aim = STILL;
    orbit_events       events = {0};
    const orbit_event *appeared = NULL;
    f32                waited = 0.0f;
    while (appeared == NULL && waited < 2.0f) {
        aim = aim_at_next(&state);
        events = step(&state, NULL, 0, &aim, STEP);
        appeared = find(&events, ORBIT_EVENT_APPEARED);
        waited += STEP;
    }
    RB_REQUIRE(appeared != NULL);
    RB_EXPECT(appeared->kind == ORBIT_PICKUP_STAR);
    RB_EXPECT_NEAR(waited, tuning.star_wait, 2.0f * STEP);
    /* Out of the ball's way, it goes when its time is over. */
    state.pickups[0].position = (rb_vec2){0.0f, 0.0f};
    for (waited = 0.0f; waited < tuning.star_time - 0.1f; waited += STEP) {
        aim = aim_at_next(&state);
        events = step(&state, NULL, 0, &aim, STEP);
        RB_REQUIRE(!has(&events, ORBIT_EVENT_EXPIRED));
    }
    RB_EXPECT_EQ_UINT(state.pickup_count, 1);
    aim = aim_at_next(&state);
    events = step(&state, NULL, 0, &aim, 0.15f);
    RB_EXPECT(has(&events, ORBIT_EVENT_EXPIRED));
    RB_EXPECT_EQ_UINT(state.pickup_count, 0);
}

/* Within a bounce's turn from anywhere on the ring, clear of the bumpers and of the center. */
RB_TEST(orbit_rules, stars_appear_where_a_bounce_can_send_the_ball) {
    for (u32 seed = 0; seed < 200; ++seed) {
        orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
        tuning.start_level = 7;
        tuning.star_wait = 0.0f;
        orbit_state state;
        begin(&state, &tuning, seed);
        state.ring_radius = tuning.min_ring_radius;
        step(&state, NULL, 0, &STILL, STEP);
        RB_REQUIRE_EQ_UINT(state.pickup_count, 1);
        rb_vec2 star = state.pickups[0].position;
        f32     distance = rb_vec2_length(rb_vec2_sub(star, state.center));
        /* Seen from the ring, the farthest off the center a point can be: asin(distance / ring). */
        RB_EXPECT(distance <=
                  (tuning.min_ring_radius - tuning.ball_radius) * sinf(tuning.max_deflection));
        RB_EXPECT(distance >= tuning.pickup_center);
        for (u32 i = 0; i < state.bumper_count; ++i) {
            RB_EXPECT(rb_vec2_length(rb_vec2_sub(star, state.bumpers[i])) >
                      tuning.bumper_radius + tuning.pickup_radius);
        }
    }
}

/* Over a star's whole time, at any level, with a ball that never takes it. */
RB_TEST(orbit_rules, the_shrinking_ring_never_reaches_a_star) {
    for (u32 level = 1; level <= 20; ++level) {
        for (u32 seed = 0; seed < 10; ++seed) {
            orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
            tuning.start_level = level;
            tuning.star_wait = 0.0f;
            orbit_state state;
            begin(&state, &tuning, seed);
            state.balls[0].velocity = (rb_vec2){0};
            step(&state, NULL, 0, &STILL, STEP);
            RB_REQUIRE_EQ_UINT(state.pickup_count, 1);
            f32 distance = rb_vec2_length(rb_vec2_sub(state.pickups[0].position, state.center));
            orbit_events events = run_until(&state, &STILL, ORBIT_EVENT_EXPIRED, 11.0f);
            RB_REQUIRE(has(&events, ORBIT_EVENT_EXPIRED));
            RB_EXPECT(distance + tuning.pickup_radius < state.ring_radius);
        }
    }
}

RB_TEST(orbit_rules, a_star_gives_points_and_feeds_the_combo) {
    orbit_tuning tuning = fixed_tuning();
    tuning.no_power_weight = 1000000; /* nothing after it */
    orbit_state state;
    begin(&state, &tuning, 1);
    put_ahead(&state, ORBIT_PICKUP_STAR);
    orbit_events       events = run_until(&state, &STILL, ORBIT_EVENT_TAKEN, 1.0f);
    const orbit_event *taken = find(&events, ORBIT_EVENT_TAKEN);
    RB_REQUIRE(taken != NULL);
    RB_EXPECT(taken->kind == ORBIT_PICKUP_STAR);
    RB_EXPECT_EQ_UINT(taken->points, tuning.star_points);
    RB_EXPECT_EQ_UINT(state.score, tuning.star_points);
    RB_EXPECT_EQ_UINT(state.stars, 1);
    RB_EXPECT_EQ_UINT(state.combo, 1);
    RB_EXPECT_EQ_UINT(state.pickup_count, 0);
    /* The ball goes on as it was: still straight up. */
    RB_EXPECT_NEAR(state.balls[0].velocity.y, -tuning.first_speed, 1e-4f);
}

/* And the multiplier with it; a bounce stays a point: the stars cash it in. */
RB_TEST(orbit_rules, bounces_on_the_middle_raise_the_combo) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    for (u32 i = 0; i < 10; ++i) {
        orbit_controls     aim = aim_at_next(&state);
        orbit_events       events = run_until(&state, &aim, ORBIT_EVENT_BOUNCED, 3.0f);
        const orbit_event *bounce = find(&events, ORBIT_EVENT_BOUNCED);
        RB_REQUIRE(bounce != NULL);
        RB_EXPECT(bounce->middle);
        RB_EXPECT_EQ_UINT(bounce->points, tuning.bounce_points);
        const orbit_event *combo = find(&events, ORBIT_EVENT_COMBO);
        RB_EXPECT((combo != NULL) ==
                  (state.combo == tuning.combo[0] || state.combo == tuning.combo[1]));
        if (combo != NULL) {
            RB_EXPECT_EQ_UINT(combo->value, orbit_multiplier(&state));
        }
    }
    RB_EXPECT_EQ_UINT(state.combo, 10);
    RB_EXPECT_EQ_UINT(orbit_multiplier(&state), 3);
    RB_EXPECT_EQ_UINT(state.score, 10 * tuning.bounce_points);
}

/* 20 points as it appears, 5 as it goes, times the multiplier of the combo before it. */
RB_TEST(orbit_rules, a_stars_points_run_down_with_its_time_and_grow_with_the_combo) {
    const struct {
        f32 left; /* of its time */
        u32 combo;
        u32 points;
    } cases[] = {{1.0f, 0, 20}, {0.6f, 0, 14}, {0.01f, 0, 5},
                 {1.0f, 4, 40}, {1.0f, 7, 40}, {1.0f, 8, 60}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        orbit_tuning tuning = fixed_tuning();
        tuning.star_points = 20;
        tuning.star_points_least = 5;
        tuning.combo[0] = 4;
        tuning.combo[1] = 8;
        orbit_state state;
        begin(&state, &tuning, 1);
        put_ahead(&state, ORBIT_PICKUP_STAR);
        /* A hair beyond the ball's reach, on its way up: taken within the step. */
        f32 reach = tuning.ball_radius + tuning.pickup_radius + 0.01f;
        state.pickups[0].position = rb_vec2_add(state.balls[0].position, (rb_vec2){0.0f, -reach});
        state.pickups[0].remaining = tuning.star_time * cases[i].left;
        state.combo = cases[i].combo;
        orbit_events       events = step(&state, NULL, 0, &STILL, STEP);
        const orbit_event *taken = find(&events, ORBIT_EVENT_TAKEN);
        RB_REQUIRE(taken != NULL);
        RB_EXPECT_EQ_UINT(taken->points, cases[i].points);
    }
}

/* One bounce away from the middle is for aiming; the next without a star is a flight wasted. */
RB_TEST(orbit_rules, a_flight_that_took_nothing_breaks_the_combo) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    state.combo = tuning.combo[0];
    f32 off_middle = tuning.arc_sweep * 0.25f;
    for (u32 i = 0; i < 2; ++i) {
        f32 angle = 0.0f;
        f32 seconds = 0.0f;
        RB_REQUIRE(orbit_next_contact(&state, &angle, &seconds));
        orbit_controls aim = aim_at(rb_angle_wrap(angle + off_middle));
        orbit_events   events = run_until(&state, &aim, ORBIT_EVENT_BOUNCED, 3.0f);
        RB_REQUIRE(has(&events, ORBIT_EVENT_BOUNCED));
        const orbit_event *lost = find(&events, ORBIT_EVENT_COMBO_LOST);
        RB_EXPECT((lost != NULL) == (i == 1));
        if (lost != NULL) {
            RB_EXPECT_EQ_UINT(lost->value, 2);
        }
    }
    RB_EXPECT_EQ_UINT(state.combo, 0);
}

RB_TEST(orbit_rules, the_last_star_brings_the_next_level) {
    orbit_tuning tuning = fixed_tuning();
    tuning.level_stars = 1;
    orbit_state state;
    begin(&state, &tuning, 1);
    state.ring_radius = tuning.min_ring_radius;
    put_ahead(&state, ORBIT_PICKUP_STAR);
    orbit_events       events = run_until(&state, &STILL, ORBIT_EVENT_LEVEL, 1.0f);
    const orbit_event *level = find(&events, ORBIT_EVENT_LEVEL);
    RB_REQUIRE(level != NULL);
    RB_EXPECT_EQ_UINT(level->value, 2);
    RB_EXPECT(state.phase == ORBIT_PHASE_LEVEL);
    RB_EXPECT_EQ_UINT(state.ball_count, 0);
    RB_EXPECT_EQ_UINT(state.stars, 0);
    /* The ring grows back, then a ball faster than the first level's. */
    events = run_until(&state, &STILL, ORBIT_EVENT_READY, 3.0f);
    RB_REQUIRE(has(&events, ORBIT_EVENT_READY));
    RB_EXPECT_NEAR(state.ring_radius, tuning.ring_radius, 0.0f);
    wait(&state, tuning.ready_time);
    RB_EXPECT_NEAR(ball_speed(&state), tuning.first_speed + tuning.level_speed, 1e-4f);
}

RB_TEST(orbit_rules, the_arc_narrows_with_the_levels_down_to_its_least) {
    orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
    orbit_state  state;
    tuning.start_level = 3;
    begin(&state, &tuning, 1);
    RB_EXPECT_NEAR(state.arc_sweep, tuning.arc_sweep - 2.0f * tuning.level_sweep, 1e-5f);
    tuning.start_level = 100;
    begin(&state, &tuning, 1);
    RB_EXPECT_NEAR(state.arc_sweep, tuning.min_arc_sweep, 1e-5f);
}

/* ============================================================================
 * Power-ups
 * ========================================================================== */

RB_TEST(orbit_rules, wide_widens_the_arc_smoothly_for_its_time) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    put_ahead(&state, ORBIT_PICKUP_WIDE);
    run_until(&state, &STILL, ORBIT_EVENT_TAKEN, 1.0f);
    RB_EXPECT_NEAR(state.wide_left, tuning.wide_time, 0.0f);
    f32 before = state.arc_sweep;
    step(&state, NULL, 0, &STILL, STEP);
    RB_EXPECT_NEAR(state.arc_sweep, before + tuning.sweep_speed * STEP, 1e-5f);
    bool ended = false;
    for (f32 t = 0.0f; t < tuning.wide_time + 2.0f; t += STEP) {
        orbit_controls     aim = aim_at_next(&state);
        orbit_events       events = step(&state, NULL, 0, &aim, STEP);
        const orbit_event *end = find(&events, ORBIT_EVENT_POWER_ENDED);
        if (end != NULL) {
            RB_EXPECT(end->kind == ORBIT_PICKUP_WIDE);
            RB_EXPECT_NEAR(state.arc_sweep, tuning.arc_sweep * tuning.wide_factor, 0.02f);
            ended = true;
        }
    }
    RB_EXPECT(ended);
    RB_EXPECT_NEAR(state.arc_sweep, tuning.arc_sweep, 1e-5f);
}

/* The balls' time slows, not their speed: what SLOW gives, its end takes back. */
RB_TEST(orbit_rules, slow_slows_the_balls_for_its_time) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    put_ahead(&state, ORBIT_PICKUP_SLOW);
    run_until(&state, &STILL, ORBIT_EVENT_TAKEN, 1.0f);
    f32 before = state.balls[0].position.y;
    step(&state, NULL, 0, &STILL, STEP);
    RB_EXPECT_NEAR(before - state.balls[0].position.y,
                   tuning.first_speed * tuning.slow_factor * STEP, 1e-4f);
    RB_EXPECT_NEAR(ball_speed(&state), tuning.first_speed, 1e-4f);
    /* The next contact is told in real seconds, the slow ones. */
    f32 angle = 0.0f;
    f32 seconds = 0.0f;
    RB_REQUIRE(orbit_next_contact(&state, &angle, &seconds));
    f32  waited = 0.0f;
    bool bounced = false;
    while (!bounced && waited < 3.0f) {
        orbit_events events = step(&state, NULL, 0, &STILL, STEP);
        bounced = has(&events, ORBIT_EVENT_BOUNCED);
        waited += STEP;
    }
    RB_REQUIRE(bounced);
    RB_EXPECT_NEAR(waited, seconds, 1.5f * STEP);
}

RB_TEST(orbit_rules, the_shield_saves_one_ball) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    put_ahead(&state, ORBIT_PICKUP_SHIELD);
    run_until(&state, &STILL, ORBIT_EVENT_TAKEN, 1.0f);
    RB_EXPECT(state.shield);
    orbit_controls     away = aim_at(RB_PI * 0.5f);
    orbit_events       events = run_until(&state, &away, ORBIT_EVENT_SHIELDED, 3.0f);
    const orbit_event *shielded = find(&events, ORBIT_EVENT_SHIELDED);
    RB_REQUIRE(shielded != NULL);
    RB_EXPECT_NEAR(shielded->angle, -RB_PI * 0.5f, 1e-4f);
    RB_EXPECT(!state.shield);
    RB_EXPECT(state.phase == ORBIT_PHASE_PLAYING);
    RB_EXPECT_EQ_UINT(state.lives, tuning.lives);
    RB_EXPECT_EQ_UINT(state.score, 0);
    /* Straight back down, where the arc is. */
    events = run_until(&state, &away, ORBIT_EVENT_BOUNCED, 3.0f);
    RB_EXPECT(has(&events, ORBIT_EVENT_BOUNCED));
}

RB_TEST(orbit_rules, split_makes_three_balls_and_only_the_last_costs_a_life) {
    orbit_tuning tuning = fixed_tuning();
    orbit_state  state;
    begin(&state, &tuning, 1);
    u32 first = state.balls[0].id;
    put_ahead(&state, ORBIT_PICKUP_SPLIT);
    run_until(&state, &STILL, ORBIT_EVENT_TAKEN, 1.0f);
    RB_REQUIRE_EQ_UINT(state.ball_count, 3);
    RB_EXPECT_EQ_UINT(state.balls[0].id, first);
    RB_EXPECT(state.balls[1].id != first && state.balls[2].id != state.balls[1].id);
    for (u32 i = 0; i < 3; ++i) {
        RB_EXPECT_NEAR(rb_vec2_length(state.balls[i].velocity), tuning.first_speed, 1e-4f);
    }
    f32 turned = rb_angle_wrap(rb_vec2_angle(state.balls[1].velocity) + RB_PI * 0.5f);
    RB_EXPECT_NEAR(turned, -tuning.split_angle, 1e-4f);
    /* The two start from where the power-up was touched, below it: they move from the next step. */
    f32 touched = state.center.y - 1.5f + tuning.pickup_radius + tuning.ball_radius;
    for (u32 i = 1; i < 3; ++i) {
        RB_EXPECT_NEAR(state.balls[i].position.x, state.center.x, 1e-4f);
        RB_EXPECT_NEAR(state.balls[i].position.y, touched, 1e-4f);
    }

    /* The arc away from all three: two leave for free, the last is the miss. */
    orbit_controls away = aim_at(RB_PI * 0.5f);
    u32            lost = 0;
    bool           missed = false;
    for (f32 t = 0.0f; t < 3.0f && !missed; t += STEP) {
        orbit_events events = step(&state, NULL, 0, &away, STEP);
        for (u32 i = 0; i < events.count; ++i) {
            lost += events.items[i].type == ORBIT_EVENT_BALL_LOST ? 1u : 0u;
            missed = missed || events.items[i].type == ORBIT_EVENT_MISSED;
        }
        RB_EXPECT_EQ_UINT(state.lives, missed ? tuning.lives - 1 : tuning.lives);
    }
    RB_EXPECT_EQ_UINT(lost, 2);
    RB_EXPECT(missed);
}

/* Each kind comes, from its level on and by its weight, and a second of a kind in use does not. */
RB_TEST(orbit_rules, power_ups_follow_their_levels_and_what_is_of_use) {
    for (u32 level = 1; level <= 2; ++level) {
        u32 seen[ORBIT_PICKUP_COUNT] = {0};
        for (u32 seed = 0; seed < 300; ++seed) {
            orbit_tuning tuning = fixed_tuning();
            tuning.start_level = level;
            orbit_state state;
            begin(&state, &tuning, seed);
            state.shield = seed >= 150;
            put_ahead(&state, ORBIT_PICKUP_STAR);
            orbit_events       events = run_until(&state, &STILL, ORBIT_EVENT_TAKEN, 1.0f);
            const orbit_event *appeared = find(&events, ORBIT_EVENT_APPEARED);
            if (appeared != NULL) {
                ++seen[appeared->kind];
                RB_EXPECT(!(state.shield && appeared->kind == ORBIT_PICKUP_SHIELD));
            }
        }
        RB_EXPECT_EQ_UINT(seen[ORBIT_PICKUP_STAR], 0);
        RB_EXPECT(seen[ORBIT_PICKUP_WIDE] > 30 && seen[ORBIT_PICKUP_SLOW] > 30);
        RB_EXPECT((seen[ORBIT_PICKUP_SHIELD] > 0) == (level == 2));
        RB_EXPECT((seen[ORBIT_PICKUP_SPLIT] > 0) == (level == 2));
    }
}

/* ============================================================================
 * The best score
 * ========================================================================== */

/* A game's last ball lost with `score` points. */
static orbit_events end_with(orbit_state *state, u32 score) {
    act(state, ORBIT_ACTION_START);
    wait(state, state->tuning.ready_time);
    state->score = score;
    state->lives = 1;
    miss(state);
    return wait(state, state->tuning.miss_time);
}

RB_TEST(orbit_rules, the_best_score_is_kept_from_the_last_run_and_raised_by_a_better_one) {
    orbit_tuning   tuning = fixed_tuning();
    orbit_progress kept = {.best = 50};
    orbit_state    state;
    orbit_start(&state, &tuning, 1, &kept);
    RB_EXPECT_EQ_UINT(state.progress.best, 50);
    orbit_events events = end_with(&state, 50);
    RB_REQUIRE(has(&events, ORBIT_EVENT_GAME_OVER));
    RB_EXPECT(!find(&events, ORBIT_EVENT_GAME_OVER)->new_best && !state.new_best);
    events = end_with(&state, 51);
    RB_REQUIRE(has(&events, ORBIT_EVENT_GAME_OVER));
    RB_EXPECT(find(&events, ORBIT_EVENT_GAME_OVER)->new_best && state.new_best);
    RB_EXPECT_EQ_UINT(state.progress.best, 51);
}

RB_TEST(orbit_rules, a_practice_game_never_sets_the_best_score) {
    orbit_tuning tuning = fixed_tuning();
    tuning.start_level = 2;
    orbit_state state;
    orbit_start(&state, &tuning, 1, NULL);
    end_with(&state, 1000);
    RB_EXPECT(state.phase == ORBIT_PHASE_GAME_OVER);
    RB_EXPECT_EQ_UINT(state.progress.best, 0);
    RB_EXPECT(!state.new_best);
}

/* ============================================================================
 * A whole game
 * ========================================================================== */

/*
 * A player who catches every ball and turns each bounce toward the star, or a
 * power-up: the arc where the bounce's turn is the one that goes there.
 */
static orbit_controls aim_for_stars(const orbit_state *state) {
    f32 angle = 0.0f;
    f32 seconds = 0.0f;
    if (!orbit_next_contact(state, &angle, &seconds)) {
        return STILL;
    }
    if (state->pickup_count == 0) {
        return aim_at(angle);
    }
    rb_vec2 from =
        rb_vec2_add(state->center, rb_vec2_scale(rb_vec2_from_angle(angle),
                                                 state->ring_radius - state->tuning.ball_radius));
    f32 to_pickup = rb_vec2_angle(rb_vec2_sub(state->pickups[0].position, from));
    f32 turn = rb_angle_wrap(to_pickup - (angle + RB_PI));
    f32 along = rb_clamp(-turn / state->tuning.max_deflection, -0.9f, 0.9f);
    return aim_at(rb_angle_wrap(angle - along * state->arc_sweep * 0.5f));
}

/* Levels go by, every kind of thing happens, and what must always hold does. */
RB_TEST(orbit_rules, a_good_player_takes_the_stars_level_after_level) {
    u32 seen[ORBIT_EVENT_COUNT] = {0};
    for (u32 seed = 1; seed <= 4; ++seed) {
        orbit_state state;
        begin(&state, &ORBIT_DEFAULT_TUNING, seed);
        for (u32 i = 0; i < 5 * 60 * 60; ++i) {
            orbit_controls controls = aim_for_stars(&state);
            orbit_events   events = step(&state, NULL, 0, &controls, STEP);
            for (u32 e = 0; e < events.count; ++e) {
                ++seen[events.items[e].type];
            }
            RB_REQUIRE(state.ring_radius >= state.tuning.min_ring_radius);
            RB_REQUIRE(state.phase != ORBIT_PHASE_PLAYING || orbit_balls_in_play(&state) > 0);
            for (u32 b = 0; b < state.ball_count; ++b) {
                f32 distance = rb_vec2_length(rb_vec2_sub(state.balls[b].position, state.center));
                RB_REQUIRE(state.balls[b].out ||
                           distance <= state.ring_radius - state.tuning.ball_radius + 1e-3f);
            }
            if (state.phase == ORBIT_PHASE_GAME_OVER) {
                break;
            }
        }
        RB_EXPECT(state.level >= 5);
    }
    RB_EXPECT(seen[ORBIT_EVENT_TAKEN] > 100);
    RB_EXPECT(seen[ORBIT_EVENT_BUMPED] > 0);
    RB_EXPECT(seen[ORBIT_EVENT_COMBO] > 0);
    RB_EXPECT(seen[ORBIT_EVENT_POWER_ENDED] > 0);
    RB_EXPECT(seen[ORBIT_EVENT_BALL_LOST] > 0);
}

/* ============================================================================
 * Determinism and limits
 * ========================================================================== */

/* One seed, the same controls: the same session, bit for bit. */
RB_TEST(orbit_rules, the_same_seed_plays_the_same_game) {
    orbit_state a;
    orbit_state b;
    orbit_start(&a, &ORBIT_DEFAULT_TUNING, 99, NULL);
    orbit_start(&b, &ORBIT_DEFAULT_TUNING, 99, NULL);
    act(&a, ORBIT_ACTION_START);
    act(&b, ORBIT_ACTION_START);
    for (u32 i = 0; i < 30 * 60; ++i) {
        /* A clumsy player: turning one way, then the other, every second. */
        orbit_controls controls = {.turn = (i / 60) % 2 == 0 ? 1.0f : -1.0f};
        orbit_action   start = {.type = ORBIT_ACTION_START};
        step(&a, &start, 1, &controls, STEP);
        step(&b, &start, 1, &controls, STEP);
        RB_REQUIRE(a.balls[0].position.x == b.balls[0].position.x &&
                   a.balls[0].position.y == b.balls[0].position.y);
        RB_REQUIRE(a.arc_angle == b.arc_angle && a.score == b.score && a.lives == b.lives);
    }
}

/* The most actions a step accepts, each a start or a pause, fit in the events. */
RB_TEST(orbit_rules, a_full_step_of_actions_fits_in_the_events) {
    orbit_state  state;
    orbit_action actions[ORBIT_MAX_ACTIONS];
    for (u32 i = 0; i < ORBIT_MAX_ACTIONS; ++i) {
        actions[i] =
            (orbit_action){.type = i % 2 == 0 ? ORBIT_ACTION_START : ORBIT_ACTION_TOGGLE_PAUSE};
    }
    orbit_tuning tuning = ORBIT_DEFAULT_TUNING;
    tuning.ready_time = 0.0f;
    orbit_start(&state, &tuning, 1, NULL);
    orbit_events events = step(&state, actions, ORBIT_MAX_ACTIONS, &STILL, STEP);
    RB_EXPECT(events.count <= ORBIT_MAX_EVENTS);
    RB_EXPECT(has(&events, ORBIT_EVENT_STARTED));
}

RB_TEST(orbit_rules, no_contact_is_predicted_outside_play) {
    orbit_state state;
    orbit_start(&state, &ORBIT_DEFAULT_TUNING, 1, NULL);
    f32 angle = 0.0f;
    f32 seconds = 0.0f;
    RB_EXPECT(!orbit_next_contact(&state, &angle, &seconds));
    act(&state, ORBIT_ACTION_START);
    RB_EXPECT(!orbit_next_contact(&state, &angle, &seconds));
    wait(&state, ORBIT_DEFAULT_TUNING.ready_time);
    RB_EXPECT(orbit_next_contact(&state, &angle, &seconds));
    RB_EXPECT_NEAR(seconds,
                   (ORBIT_DEFAULT_TUNING.ring_radius - ORBIT_DEFAULT_TUNING.ball_radius) /
                       ORBIT_DEFAULT_TUNING.first_speed,
                   1e-4f);
}
