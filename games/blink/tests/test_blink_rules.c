/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Blink's rules: actions in, state and events out, no window. Time is fed in
 * whole steps chosen by the test, so every case is exact.
 */
#include <math.h>

#include "rb_test.h"

#include "blink_rules.h"

#define EXPECT_F32_NEAR(a, b) RB_EXPECT_NEAR(a, b, 1e-5)

static blink_action click_at(rb_vec2 point) {
    return (blink_action){.type = BLINK_ACTION_CLICK, .point = point};
}

static blink_events step(blink_state *state, const blink_action *actions, u32 count, f32 dt) {
    blink_events events;
    blink_step(state, actions, count, dt, &events);
    return events;
}

static blink_events wait(blink_state *state, f32 seconds) {
    return step(state, NULL, 0, seconds);
}

static blink_events click(blink_state *state, rb_vec2 point) {
    blink_action action = click_at(point);
    return step(state, &action, 1, 0.0f);
}

/* Exactly one event, of this type. */
static bool only(const blink_events *events, blink_event_type type) {
    return events->count == 1 && events->items[0].type == type;
}

static u32 count_of(const blink_events *events, blink_event_type type) {
    u32 count = 0;
    for (u32 i = 0; i < events->count; ++i) {
        count += events->items[i].type == type;
    }
    return count;
}

static u32 targets_of(const blink_state *state, blink_kind kind) {
    u32 count = 0;
    for (u32 i = 0; i < state->target_count; ++i) {
        count += state->targets[i].kind == kind;
    }
    return count;
}

/* A session past its title and READY: the first square on the field. */
static void begin(blink_state *state, const blink_tuning *tuning, u64 seed) {
    blink_start(state, tuning, seed, NULL);
    blink_action start = {.type = BLINK_ACTION_START};
    step(state, &start, 1, 0.0f);
    wait(state, tuning->ready_time);
}

static const blink_target *chain(const blink_state *state) {
    const blink_target *target = blink_chain(state);
    RB_ASSERT(target != NULL);
    return target;
}

/* A click on the chain's square: a hit while playing, when no other target covers it. */
static blink_events hit(blink_state *state) {
    return click(state, chain(state)->center);
}

/*
 * A target put on the field by hand, on top of the others, with 5 s to live:
 * the cases that need targets in chosen places. The chain's square goes to the
 * top left corner first (move_chain_away), out of their way, with a minute to
 * live.
 */
static void place(blink_state *state, blink_kind kind, rb_vec2 center) {
    RB_ASSERT(state->target_count < BLINK_MAX_TARGETS);
    state->targets[state->target_count++] = (blink_target){
        .id = ++state->last_id,
        .kind = kind,
        .center = center,
        .side = state->tuning.kinds[kind].side,
        .lifetime = 5.0f,
        .remaining = 5.0f,
    };
}

static void move_chain_away(blink_state *state) {
    blink_target *target = (blink_target *)chain(state);
    target->center = (rb_vec2){1.0f, 1.0f};
    target->remaining = target->lifetime = 60.0f;
}

/*
 * One move of a tireless player: the chain's square hit, a little time
 * (bonuses come and go), past the pauses, a new game after the game over.
 */
static void play(blink_state *state) {
    blink_action start = {.type = BLINK_ACTION_START};
    switch (state->phase) {
    case BLINK_PHASE_PLAYING:
        click(state, blink_next_square(state)->center);
        wait(state, 0.3f);
        break;
    case BLINK_PHASE_READY:
        wait(state, state->tuning.ready_time);
        break;
    case BLINK_PHASE_LEVEL:
        wait(state, state->tuning.level_time);
        break;
    case BLINK_PHASE_TITLE:
    case BLINK_PHASE_GAME_OVER:
        step(state, &start, 1, 0.0f);
        break;
    }
}

/* Within a rounding: a target clamped against an edge can end a millionth past it. */
static bool inside_field(const blink_state *state, const blink_target *target) {
    const f32 e = 1e-4f;
    rb_rect   r = blink_target_rect(state, target);
    return r.x >= -e && r.y >= -e && r.x + r.width <= state->tuning.field.x + e &&
           r.y + r.height <= state->tuning.field.y + e;
}

/* The default numbers without bonuses, swarms or levels: the chain's square alone. */
static blink_tuning plain(void) {
    blink_tuning tuning = BLINK_DEFAULT_TUNING;
    for (u32 kind = 0; kind < BLINK_KIND_COUNT; ++kind) {
        tuning.kinds[kind].weight = 0;
        tuning.kinds[kind].early_weight = 0;
        tuning.kinds[kind].from_level = 0;
    }
    tuning.level_hits = 1000;
    tuning.swarm_level = 1000;
    return tuning;
}

/* The same, without graces or margin: what the screen shows is exactly what counts. */
static blink_tuning exact(void) {
    blink_tuning tuning = plain();
    tuning.hit_grace = 0.0f;
    tuning.late_grace = 0.0f;
    tuning.hit_margin = 0.0f;
    return tuning;
}

/* How long a square lives, from the default numbers written out: `crowd` targets around it. */
static f32 expected_lifetime(f32 margin, f32 travel, u32 crowd) {
    return margin * (0.25f + 0.2f + 0.12f * log2f(travel / 1.5f + 1.0f) + 0.5f * (f32)crowd);
}

/* ============================================================================
 * Pause
 * ========================================================================== */

static const blink_action PAUSE_ACTION = {.type = BLINK_ACTION_PAUSE};
static const blink_action RESUME_ACTION = {.type = BLINK_ACTION_RESUME};

/* Paused, time stands still: the square keeps its time, clicks do nothing. */
RB_TEST(blink_rules, a_pause_stops_the_time) {
    blink_state state;
    begin(&state, &BLINK_DEFAULT_TUNING, 1);
    f32          remaining = chain(&state)->remaining;
    blink_events events = step(&state, &PAUSE_ACTION, 1, 0.0f);
    RB_EXPECT(only(&events, BLINK_EVENT_PAUSED));
    RB_EXPECT(blink_is_resumable(&state) && !blink_is_pausable(&state));
    RB_EXPECT_EQ_UINT(wait(&state, 30.0f).count, 0);
    RB_EXPECT_EQ_UINT(click(&state, chain(&state)->center).count, 0);
    EXPECT_F32_NEAR(chain(&state)->remaining, remaining);
    RB_EXPECT(state.phase == BLINK_PHASE_PLAYING && state.lives == 3);
}

/* A resume shows READY for its time, then the square's time runs again from where it stopped. */
RB_TEST(blink_rules, a_resume_waits_for_ready) {
    blink_state state;
    begin(&state, &BLINK_DEFAULT_TUNING, 1);
    f32 remaining = chain(&state)->remaining;
    step(&state, &PAUSE_ACTION, 1, 0.0f);
    blink_events events = step(&state, &RESUME_ACTION, 1, 0.0f);
    RB_EXPECT(only(&events, BLINK_EVENT_RESUMED));
    RB_EXPECT(state.paused);
    wait(&state, BLINK_DEFAULT_TUNING.ready_time * 0.5f);
    RB_EXPECT(state.paused);
    EXPECT_F32_NEAR(chain(&state)->remaining, remaining);
    /* A pause during the READY: paused again, waiting for a resume. */
    step(&state, &PAUSE_ACTION, 1, 0.0f);
    wait(&state, 10.0f);
    RB_EXPECT(state.paused && state.resume_wait == 0.0f);
    step(&state, &RESUME_ACTION, 1, 0.0f);
    wait(&state, BLINK_DEFAULT_TUNING.ready_time);
    RB_EXPECT(!state.paused);
    wait(&state, 0.1f);
    EXPECT_F32_NEAR(chain(&state)->remaining, remaining - 0.1f);
}

/* Only a game under way pauses: not the title, not a game over; a resume needs a pause. */
RB_TEST(blink_rules, only_a_game_under_way_pauses) {
    blink_state state;
    blink_start(&state, &BLINK_DEFAULT_TUNING, 1, NULL);
    RB_EXPECT_EQ_UINT(step(&state, &PAUSE_ACTION, 1, 0.0f).count, 0);
    RB_EXPECT(!state.paused);
    RB_EXPECT_EQ_UINT(step(&state, &RESUME_ACTION, 1, 0.0f).count, 0);
    blink_action start = {.type = BLINK_ACTION_START};
    step(&state, &start, 1, 0.0f);
    RB_EXPECT(blink_is_pausable(&state));
    blink_events events = step(&state, &PAUSE_ACTION, 1, 0.0f);
    RB_EXPECT(only(&events, BLINK_EVENT_PAUSED));
}

/* The keep-out corner stays empty however the targets spawn. */
RB_TEST(blink_rules, targets_keep_out_of_the_corner) {
    blink_tuning tuning = BLINK_DEFAULT_TUNING;
    rb_rect      k = tuning.keep_out;
    for (u64 seed = 1; seed <= 40; ++seed) {
        blink_state state;
        begin(&state, &tuning, seed);
        for (u32 n = 0; n < 60 && state.phase != BLINK_PHASE_GAME_OVER; ++n) {
            /* Edges may touch: apart on one axis at least. */
            for (u32 i = 0; i < state.target_count; ++i) {
                const blink_target *t = &state.targets[i];
                f32                 half = t->side * 0.5f;
                const f32           e = 1e-4f;
                bool                apart =
                    t->center.x + half <= k.x + e || t->center.x - half >= k.x + k.width - e ||
                    t->center.y + half <= k.y + e || t->center.y - half >= k.y + k.height - e;
                RB_EXPECT(apart);
            }
            play(&state);
        }
    }
}

/* ============================================================================
 * Title and READY
 * ========================================================================== */

RB_TEST(blink_rules, a_session_starts_on_the_title) {
    blink_state state;
    blink_start(&state, &BLINK_DEFAULT_TUNING, 1, NULL);
    RB_EXPECT(state.phase == BLINK_PHASE_TITLE);
    RB_EXPECT_EQ_UINT(state.progress.best, 0);
    RB_EXPECT(blink_chain(&state) == NULL);
    /* Time passes without a game starting: the view blinks with it. */
    RB_EXPECT_EQ_UINT(wait(&state, 10.0f).count, 0);
    RB_EXPECT(state.phase == BLINK_PHASE_TITLE);
    EXPECT_F32_NEAR(state.phase_time, 10.0f);
}

/* The title's pages: shown by their action, on the title only, and they start nothing. */
RB_TEST(blink_rules, pages_show_on_the_title_only) {
    blink_state  state;
    blink_action legend = {.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_LEGEND};
    blink_action menu = {.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_MENU};
    blink_action start = {.type = BLINK_ACTION_START};
    blink_start(&state, &BLINK_DEFAULT_TUNING, 1, NULL);
    RB_EXPECT(state.page == BLINK_PAGE_MENU);
    RB_EXPECT_EQ_UINT(step(&state, &legend, 1, 0.0f).count, 0);
    RB_EXPECT(state.page == BLINK_PAGE_LEGEND && state.phase == BLINK_PHASE_TITLE);
    step(&state, &menu, 1, 0.0f);
    RB_EXPECT(state.page == BLINK_PAGE_MENU);
    step(&state, &start, 1, 0.0f);
    RB_EXPECT_EQ_UINT(step(&state, &legend, 1, 0.0f).count, 0);
    RB_EXPECT(state.page == BLINK_PAGE_MENU && state.phase == BLINK_PHASE_READY);
}

/* The settings open over a pause too, and only they; the game waits as it was. */
RB_TEST(blink_rules, the_settings_open_from_the_title_and_from_the_pause) {
    blink_state  state;
    blink_action settings = {.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_SETTINGS};
    blink_action shop = {.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_SHOP};
    blink_action menu = {.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_MENU};
    blink_action start = {.type = BLINK_ACTION_START};
    blink_action pause = {.type = BLINK_ACTION_PAUSE};
    blink_action resume = {.type = BLINK_ACTION_RESUME};
    blink_start(&state, &BLINK_DEFAULT_TUNING, 1, NULL);
    step(&state, &settings, 1, 0.0f);
    RB_EXPECT(blink_is_on_settings(&state));
    /* A game begun from there does not find them open in its first pause. */
    step(&state, &start, 1, 0.0f);
    step(&state, &settings, 1, 0.0f);
    RB_EXPECT(!blink_is_on_settings(&state));
    step(&state, &pause, 1, 0.0f);
    RB_EXPECT(blink_is_resumable(&state) && !blink_is_on_settings(&state));
    step(&state, &shop, 1, 0.0f);
    RB_EXPECT(state.page == BLINK_PAGE_MENU);
    step(&state, &settings, 1, 0.0f);
    RB_EXPECT(blink_is_on_settings(&state) && state.paused);
    step(&state, &menu, 1, 0.0f);
    RB_EXPECT(!blink_is_on_settings(&state) && blink_is_resumable(&state));
    /* Resumed from them: they are closed, now and in the next pause. */
    step(&state, &settings, 1, 0.0f);
    step(&state, &resume, 1, 0.0f);
    RB_EXPECT(!blink_is_on_settings(&state) && !blink_is_resumable(&state));
    step(&state, &pause, 1, 0.0f);
    RB_EXPECT(blink_is_resumable(&state) && !blink_is_on_settings(&state));
}

/* Only PLAY or Space leaves the title: a click beside a button starts nothing. */
RB_TEST(blink_rules, only_a_start_leaves_the_title) {
    blink_state state;
    blink_start(&state, &BLINK_DEFAULT_TUNING, 1, NULL);
    /* However long it has shown: restart_delay is the game over's. */
    wait(&state, 2.0f * BLINK_DEFAULT_TUNING.restart_delay);
    RB_EXPECT_EQ_UINT(click(&state, (rb_vec2){1.0f, 1.0f}).count, 0);
    RB_EXPECT(state.phase == BLINK_PHASE_TITLE);
    blink_action start = {.type = BLINK_ACTION_START};
    blink_events events = step(&state, &start, 1, 0.0f);
    RB_EXPECT(only(&events, BLINK_EVENT_STARTED));
    RB_EXPECT(state.phase == BLINK_PHASE_READY);
}

/* A later start level: as quick as if the levels before it had been played. */
RB_TEST(blink_rules, a_game_begins_at_the_start_level) {
    blink_tuning tuning = BLINK_DEFAULT_TUNING;
    tuning.start_level = 3;
    blink_state  state;
    blink_action start = {.type = BLINK_ACTION_START};
    blink_start(&state, &tuning, 1, NULL);
    step(&state, &start, 1, 0.0f);
    RB_EXPECT_EQ_UINT(state.level, 3);
    /* 20 chain hits skipped: 2 times 0.98 to the 20th. */
    EXPECT_F32_NEAR(state.margin, 2.0f * powf(0.98f, 20.0f));
    /* Far enough, the margin rests at its floor. */
    tuning.start_level = 100;
    blink_start(&state, &tuning, 1, NULL);
    step(&state, &start, 1, 0.0f);
    EXPECT_F32_NEAR(state.margin, tuning.min_margin);
}

RB_TEST(blink_rules, ready_comes_before_the_first_square) {
    blink_tuning tuning = BLINK_DEFAULT_TUNING;
    tuning.ready_time = 0.5f;
    blink_state  state;
    blink_action start = {.type = BLINK_ACTION_START};
    blink_start(&state, &tuning, 1, NULL);
    step(&state, &start, 1, 0.0f);
    /* Nothing to click yet: clicks and starts do nothing. */
    blink_action actions[] = {click_at((rb_vec2){8.0f, 4.5f}), start};
    RB_EXPECT_EQ_UINT(step(&state, actions, 2, 0.25f).count, 0);
    RB_EXPECT(state.phase == BLINK_PHASE_READY);
    RB_EXPECT_EQ_UINT(state.lives, 3);
    /* Then the first square, with all its time. */
    RB_EXPECT_EQ_UINT(wait(&state, 0.25f).count, 0);
    RB_EXPECT(state.phase == BLINK_PHASE_PLAYING);
    EXPECT_F32_NEAR(state.phase_time, 0.0f);
    EXPECT_F32_NEAR(chain(&state)->remaining, chain(&state)->lifetime);
}

/* ============================================================================
 * Start and the curve
 * ========================================================================== */

/* Timed from the field's center: where a game's first square is measured from. */
RB_TEST(blink_rules, start_places_the_chain_square_alone) {
    blink_state state;
    begin(&state, &BLINK_DEFAULT_TUNING, 1);
    RB_EXPECT(state.phase == BLINK_PHASE_PLAYING);
    RB_EXPECT_EQ_UINT(state.target_count, 1);
    RB_EXPECT_EQ_UINT(state.level, 1);
    RB_EXPECT_EQ_UINT(state.combo, 0);
    const blink_target *square = chain(&state);
    RB_EXPECT_EQ_UINT(square->id, 1);
    RB_EXPECT(square->color < BLINK_COLOR_COUNT);
    RB_EXPECT(inside_field(&state, square));
    f32 travel = rb_vec2_length(rb_vec2_sub(square->center, (rb_vec2){8.0f, 4.5f}));
    EXPECT_F32_NEAR(square->travel, travel);
    EXPECT_F32_NEAR(square->lifetime, expected_lifetime(2.0f, travel, 0));
}

/* The time to reach it from the last click, times the margin: further away, more time. */
RB_TEST(blink_rules, a_square_is_timed_from_the_last_click) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 5);
    for (u32 i = 0; i < 20; ++i) {
        rb_vec2 aim = chain(&state)->center;
        f32     margin = state.margin * 0.98f;
        hit(&state);
        const blink_target *next = chain(&state);
        f32                 travel = rb_vec2_length(rb_vec2_sub(next->center, aim));
        EXPECT_F32_NEAR(state.margin, margin);
        EXPECT_F32_NEAR(next->lifetime, expected_lifetime(margin, travel, 0));
    }
}

/* Every target around worth a click adds its detour: traps do not, the player leaves them. */
RB_TEST(blink_rules, a_crowded_field_gives_the_square_more_time) {
    blink_tuning tuning = plain();
    blink_state  state;
    begin(&state, &tuning, 1);
    move_chain_away(&state);
    place(&state, BLINK_KIND_SWARM, (rb_vec2){8.0f, 2.0f});
    place(&state, BLINK_KIND_GOLD, (rb_vec2){12.0f, 2.0f});
    place(&state, BLINK_KIND_TRAP, (rb_vec2){4.0f, 7.0f});
    f32 margin = state.margin * 0.98f;
    hit(&state);
    const blink_target *next = chain(&state);
    EXPECT_F32_NEAR(
        next->lifetime,
        expected_lifetime(margin, rb_vec2_length(rb_vec2_sub(next->center, (rb_vec2){1.0f, 1.0f})),
                          2));
}

RB_TEST(blink_rules, the_margin_stops_at_the_minimum) {
    blink_tuning tuning = plain();
    tuning.margin_factor = 0.5f;
    blink_state state;
    begin(&state, &tuning, 1);
    hit(&state); /* 1.0 */
    hit(&state); /* 0.5, raised to 1.15 */
    EXPECT_F32_NEAR(state.margin, 1.15f);
    hit(&state);
    EXPECT_F32_NEAR(state.margin, 1.15f);
}

/* The same seed and the same actions give the same game: what makes a replay possible. */
RB_TEST(blink_rules, same_seed_same_targets) {
    blink_state a;
    blink_state b;
    begin(&a, &BLINK_DEFAULT_TUNING, 77);
    begin(&b, &BLINK_DEFAULT_TUNING, 77);
    for (u32 i = 0; i < 200; ++i) {
        RB_REQUIRE_EQ_UINT(a.target_count, b.target_count);
        for (u32 t = 0; t < a.target_count; ++t) {
            RB_EXPECT(a.targets[t].kind == b.targets[t].kind);
            RB_EXPECT(a.targets[t].center.x == b.targets[t].center.x);
            RB_EXPECT(a.targets[t].center.y == b.targets[t].center.y);
            RB_EXPECT(a.targets[t].lifetime == b.targets[t].lifetime);
        }
        play(&a);
        play(&b);
    }
}

/* Bonuses, swarms and levels included: every target fits, always. */
RB_TEST(blink_rules, targets_always_fit_the_field) {
    blink_state state;
    begin(&state, &BLINK_DEFAULT_TUNING, 3);
    bool inside = true;
    for (u32 i = 0; i < 1000; ++i) {
        for (u32 t = 0; t < state.target_count; ++t) {
            inside = inside && inside_field(&state, &state.targets[t]);
        }
        play(&state);
    }
    RB_EXPECT(inside);
    RB_EXPECT(state.level > 3);
}

/* ============================================================================
 * Clicks
 * ========================================================================== */

RB_TEST(blink_rules, a_hit_scores_and_brings_the_next_square) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    blink_target first = *chain(&state);
    rb_rect      square = blink_target_rect(&state, &first);
    wait(&state, 0.25f);
    blink_events events = hit(&state);
    RB_EXPECT(only(&events, BLINK_EVENT_HIT));
    const blink_event *e = &events.items[0];
    /* Where it happened, for the view; how long it took, to tune the curve. */
    RB_EXPECT(e->kind == BLINK_KIND_CHAIN);
    RB_EXPECT_EQ_UINT(e->id, first.id);
    RB_EXPECT(e->point.x == first.center.x && e->point.y == first.center.y);
    RB_EXPECT(e->square.width < square.width);
    RB_EXPECT_EQ_UINT(e->color, first.color);
    RB_EXPECT_EQ_UINT(e->points, 1);
    RB_EXPECT_EQ_UINT(e->multiplier, 1);
    RB_EXPECT(!e->graced && !e->blasted && !e->multiplier_up);
    EXPECT_F32_NEAR(e->elapsed, 0.25f);
    EXPECT_F32_NEAR(e->travel, first.travel);
    RB_EXPECT_EQ_UINT(state.score, 1);
    RB_EXPECT_EQ_UINT(state.combo, 1);
    RB_EXPECT_EQ_UINT(state.target_count, 1);
    RB_EXPECT_EQ_UINT(chain(&state)->id, 2);
}

/* It costs the combo only, and says how far it was: misses measured, not guessed. */
RB_TEST(blink_rules, a_click_outside_resets_the_combo) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    hit(&state);
    hit(&state);
    rb_rect square = blink_target_rect(&state, chain(&state));
    /* 0.3 left of the left edge and 0.4 above the top one: 0.5 from the corner. */
    blink_events events = click(&state, (rb_vec2){square.x - 0.3f, square.y - 0.4f});
    RB_EXPECT(only(&events, BLINK_EVENT_CLICK_OUTSIDE));
    RB_EXPECT_NEAR(events.items[0].distance, 0.5, 1e-4);
    EXPECT_F32_NEAR(events.items[0].square.width, square.width);
    RB_EXPECT_EQ_UINT(state.combo, 0);
    RB_EXPECT_EQ_UINT(state.score, 2);
    RB_EXPECT_EQ_UINT(state.lives, 3);
}

/* Half the time gone: halfway from the full side to end_scale of it, around the same center. */
RB_TEST(blink_rules, a_target_shrinks_to_its_end_size) {
    blink_state  state;
    blink_tuning tuning = exact();
    begin(&state, &tuning, 1);
    const blink_target *square = chain(&state);
    f32                 lifetime = square->lifetime;
    rb_rect             full = blink_target_rect(&state, square);
    wait(&state, lifetime * 0.5f);
    rb_rect half = blink_target_rect(&state, square);
    EXPECT_F32_NEAR(half.width, 1.5f * 0.7f);
    EXPECT_F32_NEAR(half.x + half.width * 0.5f, full.x + full.width * 0.5f);
    /* The full square's corner is now outside. */
    blink_events events = click(&state, (rb_vec2){full.x + 0.1f, full.y + 0.1f});
    RB_EXPECT(only(&events, BLINK_EVENT_CLICK_OUTSIDE));
    /* Just before the end it is still end_scale of the side: a target, not a dot. */
    wait(&state, lifetime * 0.5f - 0.01f);
    EXPECT_F32_NEAR(blink_target_rect(&state, square).width,
                    1.5f * (0.4f + 0.6f * 0.01f / lifetime));
}

/* The screen shows the rules as they were hit_grace ago: the click is tested against that. */
RB_TEST(blink_rules, a_click_is_tested_against_the_target_as_seen) {
    blink_tuning tuning = exact();
    tuning.hit_grace = 0.25f;
    blink_state state;
    begin(&state, &tuning, 1);
    const blink_target *square = chain(&state);
    f32                 lifetime = square->lifetime;
    wait(&state, lifetime * 0.5f);
    /* Now 1.05 wide; 0.25 s ago, a little wider: a click between the two is a hit. */
    f32          seen = 1.5f * (0.4f + 0.6f * (0.5f + 0.25f / lifetime));
    rb_vec2      center = square->center;
    blink_events events = click(&state, (rb_vec2){center.x - (1.05f + seen) * 0.25f, center.y});
    RB_EXPECT(only(&events, BLINK_EVENT_HIT));
    RB_EXPECT(events.items[0].graced);
    EXPECT_F32_NEAR(events.items[0].square.width, seen);
}

/*
 * Its time is up in the rules, not yet on screen (hit_grace), then gone from
 * the screen (late_grace): still a hit at its last size, and only then a life
 * lost.
 */
RB_TEST(blink_rules, a_target_stays_clickable_for_the_graces) {
    blink_tuning tuning = plain();
    blink_state  state;
    begin(&state, &tuning, 1);
    RB_EXPECT_EQ_UINT(wait(&state, chain(&state)->lifetime + 0.13f).count, 0);
    RB_EXPECT_EQ_UINT(state.lives, 3);
    EXPECT_F32_NEAR(blink_target_rect(&state, chain(&state)).width, 0.0f);
    /* On the edge of its last size: 0.3 from the center. */
    rb_vec2      center = chain(&state)->center;
    blink_events events = click(&state, (rb_vec2){center.x + 0.3f, center.y});
    RB_EXPECT(only(&events, BLINK_EVENT_HIT));
    RB_EXPECT(events.items[0].graced);
    EXPECT_F32_NEAR(events.items[0].square.width, 1.5f * 0.4f);

    begin(&state, &tuning, 1);
    wait(&state, chain(&state)->lifetime + 0.13f);
    blink_events expired = wait(&state, 0.01f);
    RB_EXPECT(only(&expired, BLINK_EVENT_EXPIRED));
    RB_EXPECT_EQ_UINT(state.lives, 2);
}

/* A shrinking edge moves while the hand catches up: a click just outside it still counts. */
RB_TEST(blink_rules, a_click_just_outside_the_edge_counts) {
    blink_tuning tuning = plain();
    blink_state  state;
    begin(&state, &tuning, 1);
    rb_rect      seen = blink_target_rect(&state, chain(&state));
    blink_events near = click(&state, (rb_vec2){seen.x - 0.09f, seen.y + 0.5f});
    RB_EXPECT(only(&near, BLINK_EVENT_HIT));
    seen = blink_target_rect(&state, chain(&state));
    blink_events far = click(&state, (rb_vec2){seen.x - 0.11f, seen.y + 0.5f});
    RB_EXPECT(only(&far, BLINK_EVENT_CLICK_OUTSIDE));
}

/* Two targets under the click: the last spawned is drawn on top, and only it is hit. */
RB_TEST(blink_rules, the_topmost_target_takes_the_click) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    move_chain_away(&state);
    place(&state, BLINK_KIND_SWARM, (rb_vec2){8.0f, 4.5f});
    place(&state, BLINK_KIND_GOLD, (rb_vec2){8.2f, 4.5f});
    blink_events events = click(&state, (rb_vec2){8.1f, 4.5f});
    RB_EXPECT(only(&events, BLINK_EVENT_HIT));
    RB_EXPECT(events.items[0].kind == BLINK_KIND_GOLD);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_SWARM), 1);
}

/* Each action gives its event, in order. */
RB_TEST(blink_rules, events_keep_the_order_of_the_actions) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    rb_rect      square = blink_target_rect(&state, chain(&state));
    blink_action actions[] = {click_at((rb_vec2){square.x - 1.0f, square.y}),
                              click_at(chain(&state)->center)};
    blink_events events = step(&state, actions, 2, 0.0f);
    RB_EXPECT_EQ_UINT(events.count, 2);
    RB_EXPECT(events.items[0].type == BLINK_EVENT_CLICK_OUTSIDE);
    RB_EXPECT(events.items[1].type == BLINK_EVENT_HIT);
}

/* ============================================================================
 * Kinds
 * ========================================================================== */

RB_TEST(blink_rules, gold_is_worth_three_and_free_to_lose) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    move_chain_away(&state);
    place(&state, BLINK_KIND_GOLD, (rb_vec2){8.0f, 4.5f});
    blink_events events = click(&state, (rb_vec2){8.0f, 4.5f});
    RB_EXPECT(only(&events, BLINK_EVENT_HIT));
    RB_EXPECT_EQ_UINT(events.items[0].points, 3);
    RB_EXPECT_EQ_UINT(state.score, 3);
    /* A bonus hit does not move the chain on. */
    RB_EXPECT_EQ_UINT(state.chain_hits, 0);

    place(&state, BLINK_KIND_GOLD, (rb_vec2){8.0f, 4.5f});
    blink_events gone = wait(&state, 5.2f);
    RB_EXPECT_EQ_UINT(count_of(&gone, BLINK_EVENT_VANISHED), 1);
    RB_EXPECT_EQ_UINT(gone.items[0].kind, BLINK_KIND_GOLD);
    RB_EXPECT_EQ_UINT(state.lives, 3);
    RB_EXPECT_EQ_UINT(state.combo, 1);
}

/* A small square left to vanish costs the combo, not a life; with no combo, nothing. */
RB_TEST(blink_rules, a_swarm_square_missed_costs_the_combo) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    hit(&state);
    move_chain_away(&state);
    place(&state, BLINK_KIND_SWARM, (rb_vec2){8.0f, 4.5f});
    blink_events gone = wait(&state, 5.2f);
    RB_EXPECT(only(&gone, BLINK_EVENT_VANISHED));
    RB_EXPECT(gone.items[0].combo_lost);
    RB_EXPECT_EQ_UINT(state.combo, 0);
    RB_EXPECT_EQ_UINT(state.lives, 3);

    place(&state, BLINK_KIND_SWARM, (rb_vec2){8.0f, 4.5f});
    gone = wait(&state, 5.2f);
    RB_EXPECT(only(&gone, BLINK_EVENT_VANISHED));
    RB_EXPECT(!gone.items[0].combo_lost);
}

RB_TEST(blink_rules, a_trap_clicked_costs_a_life_and_the_combo) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    hit(&state);
    move_chain_away(&state);
    place(&state, BLINK_KIND_TRAP, (rb_vec2){8.0f, 4.5f});
    blink_events events = click(&state, (rb_vec2){8.0f, 4.5f});
    RB_EXPECT(only(&events, BLINK_EVENT_TRAP));
    RB_EXPECT_EQ_UINT(state.lives, 2);
    RB_EXPECT_EQ_UINT(state.combo, 0);
    RB_EXPECT_EQ_UINT(state.score, 1);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_TRAP), 0);

    /* Left alone, it goes without cost. */
    place(&state, BLINK_KIND_TRAP, (rb_vec2){8.0f, 4.5f});
    blink_events gone = wait(&state, 5.2f);
    RB_EXPECT(only(&gone, BLINK_EVENT_VANISHED));
    RB_EXPECT_EQ_UINT(state.lives, 2);
}

RB_TEST(blink_rules, a_trap_on_the_last_life_ends_the_game) {
    blink_tuning tuning = plain();
    tuning.lives = 1;
    blink_state state;
    begin(&state, &tuning, 1);
    move_chain_away(&state);
    place(&state, BLINK_KIND_TRAP, (rb_vec2){8.0f, 4.5f});
    blink_events events = click(&state, (rb_vec2){8.0f, 4.5f});
    RB_EXPECT_EQ_UINT(events.count, 2);
    RB_EXPECT(events.items[0].type == BLINK_EVENT_TRAP);
    RB_EXPECT(events.items[1].type == BLINK_EVENT_GAME_OVER);
    RB_EXPECT(state.phase == BLINK_PHASE_GAME_OVER);
    RB_EXPECT_EQ_UINT(state.target_count, 0);
}

RB_TEST(blink_rules, a_heart_gives_a_life_up_to_the_maximum) {
    blink_state  state;
    blink_tuning tuning = plain();
    tuning.max_lives = 5;
    begin(&state, &tuning, 1);
    move_chain_away(&state);
    for (u32 i = 0; i < 3; ++i) {
        place(&state, BLINK_KIND_HEART, (rb_vec2){8.0f, 4.5f});
        blink_events events = click(&state, (rb_vec2){8.0f, 4.5f});
        RB_EXPECT(only(&events, BLINK_EVENT_HIT));
        RB_EXPECT_EQ_UINT(events.items[0].kind, BLINK_KIND_HEART);
    }
    RB_EXPECT_EQ_UINT(state.lives, 5);
    RB_EXPECT_EQ_UINT(state.score, 3);
}

/*
 * Within the radius, as seen: the swarm square beside it and the chain's
 * square are hit, the far one is not; a trap is cleared without cost.
 */
RB_TEST(blink_rules, a_bomb_hits_what_lies_within_its_radius) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    blink_target *square = (blink_target *)chain(&state);
    u32           square_id = square->id;
    square->center = (rb_vec2){5.5f, 4.5f};
    place(&state, BLINK_KIND_SWARM, (rb_vec2){10.0f, 4.5f});
    place(&state, BLINK_KIND_TRAP, (rb_vec2){8.0f, 7.0f});
    place(&state, BLINK_KIND_SWARM, (rb_vec2){14.0f, 4.5f});
    place(&state, BLINK_KIND_BOMB, (rb_vec2){8.0f, 4.5f});
    blink_events events = click(&state, (rb_vec2){8.0f, 4.5f});
    RB_EXPECT_EQ_UINT(count_of(&events, BLINK_EVENT_HIT), 4);
    RB_EXPECT(events.items[0].kind == BLINK_KIND_BOMB && !events.items[0].blasted);
    for (u32 i = 1; i < events.count; ++i) {
        RB_EXPECT(events.items[i].blasted);
        /* Where the wave came from. */
        RB_EXPECT(events.items[i].point.x == 8.0f && events.items[i].point.y == 4.5f);
    }
    RB_EXPECT_EQ_UINT(state.lives, 3);
    /* The bomb, the chain's square and the swarm square score; the trap does not. */
    RB_EXPECT_EQ_UINT(state.combo, 3);
    RB_EXPECT_EQ_UINT(state.score, 3);
    /* The far square stays; the chain's square came back as a new one. */
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_SWARM), 1);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_TRAP), 0);
    RB_EXPECT_EQ_UINT(state.chain_hits, 1);
    RB_EXPECT(chain(&state)->id != square_id);
}

/* A bomb caught by a blast explodes in turn: its blast reaches past the first one's. */
RB_TEST(blink_rules, bombs_explode_in_a_chain) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    move_chain_away(&state);
    place(&state, BLINK_KIND_SWARM, (rb_vec2){14.3f, 7.0f});
    place(&state, BLINK_KIND_BOMB, (rb_vec2){11.0f, 7.0f});
    place(&state, BLINK_KIND_BOMB, (rb_vec2){8.0f, 7.0f});
    blink_events events = click(&state, (rb_vec2){8.0f, 7.0f});
    RB_EXPECT_EQ_UINT(count_of(&events, BLINK_EVENT_HIT), 3);
    RB_EXPECT(events.items[2].kind == BLINK_KIND_SWARM);
    RB_EXPECT(events.items[2].point.x == 11.0f);
    RB_EXPECT_EQ_UINT(state.target_count, 1);
}

/* ============================================================================
 * Bonuses
 * ========================================================================== */

static rb_vec2 bomb_center(const blink_state *state) {
    const blink_target *bomb = NULL;
    for (u32 i = 0; i < state->target_count; ++i) {
        bomb = state->targets[i].kind == BLINK_KIND_BOMB ? &state->targets[i] : bomb;
    }
    RB_ASSERT(bomb != NULL);
    return bomb->center;
}

/* Every target of `kind` within group_reach of the bomb: inside its blast. */
static bool group_around_its_bomb(const blink_state *state, blink_kind kind) {
    rb_vec2 bomb = bomb_center(state);
    bool    around = true;
    for (u32 i = 0; around && i < state->target_count; ++i) {
        const blink_target *t = &state->targets[i];
        around = t->kind != kind ||
                 rb_vec2_length(rb_vec2_sub(t->center, bomb)) <= state->tuning.group_reach + 1e-4f;
    }
    return around;
}
/*
 * A bonus bomb brings nothing of its own: it lands where its blast
 * catches the most. Three frames close together: it almost always catches
 * two of them at least (all three only from a few spots, off their squares).
 */
RB_TEST(blink_rules, a_bonus_bomb_comes_alone_where_it_catches_most) {
    blink_tuning tuning = plain();
    tuning.kinds[BLINK_KIND_BOMB].weight = 1000;
    tuning.no_bonus_weight = 1;
    u32 found = 0;
    for (u64 seed = 1; seed <= 20; ++seed) {
        blink_state state;
        begin(&state, &tuning, seed);
        move_chain_away(&state);
        rb_vec2 square = chain(&state)->center;
        place(&state, BLINK_KIND_SWARM, (rb_vec2){12.0f, 6.0f});
        place(&state, BLINK_KIND_SWARM, (rb_vec2){13.5f, 6.0f});
        place(&state, BLINK_KIND_SWARM, (rb_vec2){12.0f, 7.5f});
        click(&state, square);
        RB_REQUIRE_EQ_UINT(targets_of(&state, BLINK_KIND_BOMB), 1u);
        RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_SWARM), 3);
        blink_events events = click(&state, bomb_center(&state));
        u32          frames = 0;
        for (u32 i = 0; i < events.count; ++i) {
            frames +=
                events.items[i].type == BLINK_EVENT_HIT && events.items[i].kind == BLINK_KIND_SWARM;
        }
        found += frames >= 2;
    }
    RB_EXPECT(found >= 18);
}

/* A clear takes every target on the field, the chain's square too; a trap goes without cost. */
RB_TEST(blink_rules, a_clear_hits_every_target) {
    blink_tuning tuning = plain();
    blink_state  state;
    begin(&state, &tuning, 1);
    move_chain_away(&state);
    place(&state, BLINK_KIND_SWARM, (rb_vec2){14.0f, 8.0f});
    place(&state, BLINK_KIND_GOLD, (rb_vec2){2.0f, 8.0f});
    place(&state, BLINK_KIND_TRAP, (rb_vec2){14.0f, 1.0f});
    place(&state, BLINK_KIND_CLEAR, (rb_vec2){8.0f, 4.5f});
    blink_events events = click(&state, (rb_vec2){8.0f, 4.5f});
    RB_EXPECT_EQ_UINT(count_of(&events, BLINK_EVENT_HIT), 5);
    RB_EXPECT(events.items[0].kind == BLINK_KIND_CLEAR && !events.items[0].blasted);
    RB_EXPECT_EQ_UINT(state.lives, 3);
    /* The clear, the chain's square, the swarm square, the gold (3): the trap scores nothing. */
    RB_EXPECT_EQ_UINT(state.score, 6);
    RB_EXPECT_EQ_UINT(state.chain_hits, 1);
    /* An empty field while the wave crosses it: a click there misses nothing. */
    RB_EXPECT_EQ_UINT(state.target_count, 0);
    u32 combo = state.combo;
    events = click(&state, (rb_vec2){8.0f, 4.5f});
    RB_EXPECT_EQ_UINT(events.count, 0);
    RB_EXPECT_EQ_UINT(state.combo, combo);
    wait(&state, tuning.clear_pause * 0.5f);
    RB_EXPECT_EQ_UINT(state.target_count, 0);
    /* Then the next square, with all its time. */
    wait(&state, tuning.clear_pause * 0.5f + 0.02f);
    RB_EXPECT_EQ_UINT(state.target_count, 1);
    RB_EXPECT(chain(&state)->remaining > chain(&state)->lifetime - 0.02f);
}

/* A kind before its level draws its early weight, from it its weight: here none, then some. */
RB_TEST(blink_rules, bonuses_wait_for_their_level) {
    blink_tuning tuning = plain();
    tuning.kinds[BLINK_KIND_TRAP].weight = 1000;
    tuning.kinds[BLINK_KIND_TRAP].from_level = 2;
    tuning.no_bonus_weight = 1;
    tuning.level_hits = 50;
    blink_state state;
    begin(&state, &tuning, 1);
    u32 traps = 0;
    for (u32 i = 0; i < 49; ++i) {
        hit(&state);
        traps += targets_of(&state, BLINK_KIND_TRAP);
    }
    RB_EXPECT_EQ_UINT(traps, 0);
    hit(&state);
    wait(&state, tuning.level_time);
    hit(&state);
    RB_EXPECT_EQ_UINT(state.level, 2);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_TRAP), 1);
}

/* An early weight alone: the kind comes before its level, a surprise, and not from it. */
RB_TEST(blink_rules, an_early_weight_comes_before_the_level) {
    blink_tuning tuning = plain();
    tuning.kinds[BLINK_KIND_GOLD].early_weight = 1000;
    tuning.kinds[BLINK_KIND_GOLD].from_level = 2;
    tuning.no_bonus_weight = 1;
    tuning.level_hits = 2;
    blink_state state;
    begin(&state, &tuning, 1);
    hit(&state);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_GOLD), 1);
    hit(&state);
    wait(&state, tuning.level_time);
    hit(&state);
    RB_EXPECT_EQ_UINT(state.level, 2);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_GOLD), 0);
}

/* Only hearts can be drawn: none while the lives are full, some once one is missing. */
RB_TEST(blink_rules, hearts_never_come_at_full_lives) {
    blink_tuning tuning = plain();
    tuning.kinds[BLINK_KIND_HEART].weight = 1000;
    tuning.no_bonus_weight = 1;
    tuning.lives = 5;
    tuning.max_lives = 5;
    blink_state state;
    begin(&state, &tuning, 1);
    u32 hearts = 0;
    for (u32 i = 0; i < 30; ++i) {
        hit(&state);
        hearts += targets_of(&state, BLINK_KIND_HEART);
    }
    RB_EXPECT_EQ_UINT(hearts, 0);
    wait(&state, chain(&state)->lifetime + 0.2f);
    RB_EXPECT_EQ_UINT(state.lives, 4);
    hit(&state);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_HEART), 1);
}

/* With the default weights a bonus comes now and then: never so often it buries the square. */
RB_TEST(blink_rules, bonuses_come_now_and_then) {
    blink_tuning tuning = BLINK_DEFAULT_TUNING;
    tuning.level_hits = 1000;
    /* Waves have their own test: the chain's square stays the one to hit. */
    tuning.kinds[BLINK_KIND_WAVE].weight = 0;
    blink_state state;
    begin(&state, &tuning, 9);
    u32 bonuses = 0;
    for (u32 i = 0; i < 400; ++i) {
        hit(&state);
        bonuses += state.target_count - 1;
        /* The chain's square alone again: bonuses left on the field would crowd out the next. */
        state.targets[0] = *chain(&state);
        state.target_count = 1;
    }
    RB_EXPECT(bonuses > 40 && bonuses < 160);
}

/* ============================================================================
 * Combo and multiplier
 * ========================================================================== */

RB_TEST(blink_rules, the_multiplier_grows_with_the_combo) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    u32 points[12];
    u32 raised = 0;
    for (u32 i = 0; i < 12; ++i) {
        blink_events events = hit(&state);
        points[i] = events.items[0].points;
        raised += events.items[0].multiplier_up ? 1u << i : 0u;
    }
    /* The 5th hit in a row is the first doubled, the 10th the first tripled. */
    RB_EXPECT_EQ_UINT(points[3], 1);
    RB_EXPECT_EQ_UINT(points[4], 2);
    RB_EXPECT_EQ_UINT(points[8], 2);
    RB_EXPECT_EQ_UINT(points[9], 3);
    RB_EXPECT_EQ_UINT(raised, (1u << 4) | (1u << 9));
    RB_EXPECT_EQ_UINT(state.score, 4 + 5 * 2 + 3 * 3);
    RB_EXPECT_EQ_UINT(blink_multiplier(&state), 3);
}

/* ============================================================================
 * Levels
 * ========================================================================== */

RB_TEST(blink_rules, a_level_ends_after_its_chain_hits) {
    blink_tuning tuning = plain();
    tuning.level_hits = 3;
    blink_state state;
    begin(&state, &tuning, 1);
    hit(&state);
    hit(&state);
    move_chain_away(&state);
    rb_vec2 square = chain(&state)->center;
    place(&state, BLINK_KIND_GOLD, (rb_vec2){8.0f, 4.5f});
    blink_events events = click(&state, square);
    RB_EXPECT_EQ_UINT(events.count, 2);
    RB_EXPECT(events.items[1].type == BLINK_EVENT_LEVEL);
    RB_EXPECT_EQ_UINT(events.items[1].level, 2);
    /* An empty field: the gold left without cost, nothing to click. */
    RB_EXPECT(state.phase == BLINK_PHASE_LEVEL);
    RB_EXPECT_EQ_UINT(state.target_count, 0);
    RB_EXPECT_EQ_UINT(click(&state, (rb_vec2){8.0f, 4.5f}).count, 0);
    RB_EXPECT_EQ_UINT(state.combo, 3);
    /* Then the next level, its first square at once. */
    wait(&state, tuning.level_time);
    RB_EXPECT(state.phase == BLINK_PHASE_PLAYING);
    RB_EXPECT_EQ_UINT(state.level, 2);
    RB_EXPECT_EQ_UINT(state.chain_hits, 0);
    RB_EXPECT_EQ_UINT(state.target_count, 1);
}

/* A level past swarm_level, with only one shape of swarm possible. */
static void swarm_level(blink_state *state, u32 spread, u32 bomb) {
    blink_tuning tuning = plain();
    tuning.level_hits = 1;
    tuning.swarm_level = 2;
    tuning.swarm_spread_weight = spread;
    tuning.swarm_bomb_weight = bomb;
    begin(state, &tuning, 1);
    RB_EXPECT_EQ_UINT(state->target_count, 1);
    hit(state);
    wait(state, tuning.level_time);
    RB_EXPECT_EQ_UINT(targets_of(state, BLINK_KIND_CHAIN), 1);
    RB_EXPECT_EQ_UINT(targets_of(state, BLINK_KIND_SWARM), tuning.swarm_count);
}

RB_TEST(blink_rules, swarms_start_the_levels_from_theirs) {
    blink_state state;
    /* Spread: no bomb, each square its own click. */
    swarm_level(&state, 1, 0);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_BOMB), 0);
    /* Around a bomb, all of it: one click takes the whole swarm. */
    swarm_level(&state, 0, 1);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_BOMB), 1);
    RB_EXPECT(group_around_its_bomb(&state, BLINK_KIND_SWARM));
}

/* ============================================================================
 * Waves
 * ========================================================================== */

/* After the first hit, a wave in place of the next square, spread or around a bomb. */
static void wave_game(blink_state *state, u32 spread, u32 bomb) {
    blink_tuning tuning = plain();
    tuning.kinds[BLINK_KIND_WAVE].weight = 1000;
    tuning.no_bonus_weight = 1;
    tuning.wave_spread_weight = spread;
    tuning.wave_bomb_weight = bomb;
    begin(state, &tuning, 3);
    hit(state);
    /* One wave: the next chain hit brings a square again. */
    state->tuning.kinds[BLINK_KIND_WAVE].weight = 0;
}

/* Its squares stand for the next one: one color, their times growing along the hand's path. */
RB_TEST(blink_rules, a_wave_takes_the_next_squares_place) {
    blink_state state;
    wave_game(&state, 1, 0);
    RB_EXPECT(blink_chain(&state) == NULL);
    RB_REQUIRE_EQ_UINT(targets_of(&state, BLINK_KIND_WAVE), state.tuning.wave_count);
    rb_vec2 from = state.aim;
    f32     last = 0.0f;
    for (u32 n = 0; n < state.tuning.wave_count; ++n) {
        const blink_target *next = blink_next_square(&state);
        RB_EXPECT_EQ_UINT(next->color, state.targets[0].color);
        /* The one running out first is the nearest: the path goes from square to square. */
        for (u32 i = 0; i < state.target_count; ++i) {
            RB_EXPECT(rb_vec2_length(rb_vec2_sub(state.targets[i].center, from)) >=
                      next->travel - 1e-4f);
        }
        RB_EXPECT(next->lifetime > last);
        last = next->lifetime;
        from = next->center;
        blink_events events = click(&state, next->center);
        RB_EXPECT(events.items[0].type == BLINK_EVENT_HIT);
    }
    /* Taken whole: a step of the chain, the next square comes. */
    RB_EXPECT_EQ_UINT(state.chain_hits, 2);
    RB_EXPECT(blink_chain(&state) != NULL);
    RB_EXPECT_EQ_UINT(state.combo, 1 + state.tuning.wave_count);
}

/* One square missed: one life for the whole wave, the rest of it goes, the square comes back. */
RB_TEST(blink_rules, a_wave_missed_costs_one_life) {
    blink_state state;
    wave_game(&state, 1, 0);
    f32          first = blink_next_square(&state)->remaining;
    blink_events gone = wait(&state, first + 0.2f);
    RB_EXPECT_EQ_UINT(count_of(&gone, BLINK_EVENT_EXPIRED), 1);
    RB_EXPECT_EQ_UINT(count_of(&gone, BLINK_EVENT_VANISHED), state.tuning.wave_count - 1);
    RB_EXPECT_EQ_UINT(state.lives, 2);
    RB_EXPECT_EQ_UINT(state.combo, 0);
    RB_EXPECT_EQ_UINT(targets_of(&state, BLINK_KIND_WAVE), 0);
    RB_EXPECT(blink_chain(&state) != NULL);
    RB_EXPECT_EQ_UINT(state.chain_hits, 1);
}

/* Around a bomb, a click on it takes the whole wave: a step of the chain. */
RB_TEST(blink_rules, a_bomb_takes_a_wave_whole) {
    blink_state state;
    wave_game(&state, 0, 1);
    RB_EXPECT(group_around_its_bomb(&state, BLINK_KIND_WAVE));
    blink_events events = click(&state, bomb_center(&state));
    RB_EXPECT_EQ_UINT(count_of(&events, BLINK_EVENT_HIT), 1 + state.tuning.wave_count);
    RB_EXPECT_EQ_UINT(state.chain_hits, 2);
    RB_EXPECT(blink_chain(&state) != NULL);
}

/* ============================================================================
 * Time and lives
 * ========================================================================== */

RB_TEST(blink_rules, a_lost_square_costs_a_life_and_the_combo) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    hit(&state);
    blink_target square = *chain(&state);
    f32          margin = state.margin;
    RB_EXPECT_EQ_UINT(wait(&state, square.lifetime).count, 0);
    /* Time's up, but still clickable for the graces. */
    RB_EXPECT_EQ_UINT(wait(&state, 0.13f).count, 0);
    blink_events events = wait(&state, 0.01f);
    RB_EXPECT(only(&events, BLINK_EVENT_EXPIRED));
    /* Where it vanished, at its last size: for the view's effect. */
    EXPECT_F32_NEAR(events.items[0].square.width, 1.5f * 0.4f);
    EXPECT_F32_NEAR(events.items[0].square.x, square.center.x - 0.3f);
    RB_EXPECT_EQ_UINT(events.items[0].color, square.color);
    RB_EXPECT_EQ_UINT(state.lives, 2);
    RB_EXPECT_EQ_UINT(state.combo, 0);
    RB_EXPECT(state.phase == BLINK_PHASE_PLAYING);
    /* The next square comes at once, the margin as it was: a miss does not speed up. */
    RB_EXPECT_EQ_UINT(chain(&state)->id, square.id + 1);
    EXPECT_F32_NEAR(state.margin, margin);
}

RB_TEST(blink_rules, the_last_life_ends_the_game) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    hit(&state);
    hit(&state);
    wait(&state, 3.0f);
    wait(&state, 3.0f);
    blink_events events = wait(&state, 3.0f);
    RB_EXPECT_EQ_UINT(events.count, 2);
    RB_EXPECT(events.items[0].type == BLINK_EVENT_EXPIRED);
    RB_EXPECT(events.items[1].type == BLINK_EVENT_GAME_OVER);
    RB_EXPECT(state.phase == BLINK_PHASE_GAME_OVER);
    RB_EXPECT_EQ_UINT(state.lives, 0);
    RB_EXPECT_EQ_UINT(state.score, 2);
    /* The first score of all: the best one, to save. */
    RB_EXPECT(events.items[1].new_best);
    RB_EXPECT(state.new_best);
    RB_EXPECT_EQ_UINT(state.progress.best, 2);
    RB_EXPECT(blink_chain(&state) == NULL);
    EXPECT_F32_NEAR(state.phase_time, 0.0f);
    /* Over: time passes without anything else happening. */
    RB_EXPECT_EQ_UINT(wait(&state, 10.0f).count, 0);
}

/*
 * A crowded step: a blast over a full field, then every other action missing.
 * Its events fit, as BLINK_MAX_EVENTS promises (the rules assert it).
 */
RB_TEST(blink_rules, a_crowded_step_fits_its_events) {
    blink_tuning tuning = plain();
    tuning.blast_radius = 100.0f;
    blink_state state;
    begin(&state, &tuning, 1);
    while (state.target_count < BLINK_MAX_TARGETS - 1) {
        place(&state, BLINK_KIND_SWARM, (rb_vec2){8.0f, 2.0f});
    }
    place(&state, BLINK_KIND_BOMB, (rb_vec2){8.0f, 6.0f});
    blink_action actions[BLINK_MAX_ACTIONS];
    actions[0] = click_at((rb_vec2){8.0f, 6.0f});
    for (u32 i = 1; i < BLINK_MAX_ACTIONS; ++i) {
        actions[i] = click_at((rb_vec2){0.01f, 8.99f});
    }
    blink_events events = step(&state, actions, BLINK_MAX_ACTIONS, 0.0f);
    RB_EXPECT_EQ_UINT(count_of(&events, BLINK_EVENT_HIT), BLINK_MAX_TARGETS);
    RB_EXPECT(events.count <= BLINK_MAX_EVENTS);
}

/* ============================================================================
 * Restart
 * ========================================================================== */

/* Lets the squares run out until the game is over: the events of the last step, its GAME_OVER. */
static blink_events play_until_over(blink_state *state) {
    blink_events events = {0};
    while (state->phase == BLINK_PHASE_PLAYING) {
        events = wait(state, 3.0f);
    }
    return events;
}

RB_TEST(blink_rules, a_click_restarts_only_after_the_delay) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    play_until_over(&state);
    blink_action action = click_at((rb_vec2){1.0f, 1.0f});
    RB_EXPECT_EQ_UINT(step(&state, &action, 1, 0.5f).count, 0);
    RB_EXPECT(state.phase == BLINK_PHASE_GAME_OVER);
    wait(&state, 0.5f);
    blink_events events = step(&state, &action, 1, 0.0f);
    RB_EXPECT(only(&events, BLINK_EVENT_STARTED));
    RB_EXPECT(state.phase == BLINK_PHASE_READY);
}

RB_TEST(blink_rules, restart_starts_a_fresh_game_and_keeps_the_best) {
    blink_tuning tuning = plain();
    tuning.level_hits = 2;
    blink_state state;
    begin(&state, &tuning, 1);
    hit(&state);
    hit(&state);
    wait(&state, tuning.level_time);
    hit(&state);
    play_until_over(&state);
    blink_action restart = {.type = BLINK_ACTION_START};
    blink_events events = step(&state, &restart, 1, 0.0f);
    RB_EXPECT(only(&events, BLINK_EVENT_STARTED));
    RB_EXPECT_EQ_UINT(state.score, 0);
    RB_EXPECT_EQ_UINT(state.lives, 3);
    RB_EXPECT_EQ_UINT(state.level, 1);
    RB_EXPECT_EQ_UINT(state.combo, 0);
    RB_EXPECT_EQ_UINT(state.progress.best, 3);
    RB_EXPECT(!state.new_best);
    EXPECT_F32_NEAR(state.margin, 2.0f);
    wait(&state, tuning.ready_time);
    RB_EXPECT(state.phase == BLINK_PHASE_PLAYING);
    RB_EXPECT(inside_field(&state, chain(&state)));
}

/* ============================================================================
 * The best score across runs
 * ========================================================================== */

/* Ends the game begun by `begin` after `hits` squares: the score is `hits`. */
static blink_events score_and_end(blink_state *state, u32 hits) {
    for (u32 i = 0; i < hits; ++i) {
        hit(state);
    }
    return play_until_over(state);
}

/* The GAME_OVER among `events` says the best score was beaten. */
static bool new_best_of(const blink_events *events) {
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type == BLINK_EVENT_GAME_OVER) {
            return events->items[i].new_best;
        }
    }
    return false;
}

RB_TEST(blink_rules, the_best_score_of_earlier_runs_is_the_one_to_beat) {
    blink_tuning   tuning = plain();
    blink_progress kept = {.best = 2};
    blink_state    state;
    blink_start(&state, &tuning, 1, &kept);
    RB_EXPECT_EQ_UINT(state.progress.best, 2);
    blink_action start = {.type = BLINK_ACTION_START};
    step(&state, &start, 1, 0.0f);
    wait(&state, tuning.ready_time);
    /* Equal is not beaten. */
    blink_events events = score_and_end(&state, 2);
    RB_EXPECT(!new_best_of(&events));
    RB_EXPECT(!state.new_best);
    RB_EXPECT_EQ_UINT(state.progress.best, 2);

    wait(&state, tuning.restart_delay);
    step(&state, &start, 1, 0.0f);
    wait(&state, tuning.ready_time);
    events = score_and_end(&state, 3);
    RB_EXPECT(new_best_of(&events));
    RB_EXPECT(state.new_best);
    RB_EXPECT_EQ_UINT(state.progress.best, 3);
}

/* Begun at a later level, a game skipped the ones that count: practice, never a record. */
RB_TEST(blink_rules, a_game_begun_at_a_later_level_sets_no_record) {
    blink_tuning tuning = plain();
    tuning.start_level = 3;
    blink_state state;
    begin(&state, &tuning, 1);
    blink_events events = score_and_end(&state, 2);
    RB_EXPECT_EQ_UINT(state.score, 2);
    RB_EXPECT(!new_best_of(&events));
    RB_EXPECT(!state.new_best);
    RB_EXPECT_EQ_UINT(state.progress.best, 0);
}

RB_TEST(blink_rules, restart_is_ignored_while_playing) {
    blink_state  state;
    blink_tuning tuning = plain();
    begin(&state, &tuning, 1);
    hit(&state);
    blink_action restart = {.type = BLINK_ACTION_START};
    RB_EXPECT_EQ_UINT(step(&state, &restart, 1, 0.0f).count, 0);
    RB_EXPECT_EQ_UINT(state.score, 1);
}

/* ============================================================================
 * Coins and the shop
 * ========================================================================== */

/* The coins a game's GAME_OVER says it earned. */
static u32 coins_of(const blink_events *events) {
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type == BLINK_EVENT_GAME_OVER) {
            return events->items[i].coins;
        }
    }
    return 0;
}

RB_TEST(blink_rules, a_game_earns_a_coin_every_ten_points) {
    blink_tuning   tuning = plain();
    blink_progress kept = {.coins = 5};
    blink_state    state;
    blink_start(&state, &tuning, 1, &kept);
    blink_action start = {.type = BLINK_ACTION_START};
    step(&state, &start, 1, 0.0f);
    wait(&state, tuning.ready_time);
    /* 4 hits, 5 doubled, 20 tripled: 74 points, 7 coins; the 4 left over are lost. */
    blink_events events = score_and_end(&state, 29);
    RB_EXPECT_EQ_UINT(state.score, 74);
    RB_EXPECT_EQ_UINT(coins_of(&events), 7);
    RB_EXPECT_EQ_UINT(state.earned, 7);
    RB_EXPECT_EQ_UINT(state.progress.coins, 12);
    /* The next game starts with nothing earned yet; the coins stay. */
    step(&state, &start, 1, 0.0f);
    RB_EXPECT_EQ_UINT(state.earned, 0);
    RB_EXPECT_EQ_UINT(state.progress.coins, 12);
}

/* Practice earns nothing, as it sets no record: a late level would be a cheaper mine. */
RB_TEST(blink_rules, a_game_begun_at_a_later_level_earns_no_coins) {
    blink_tuning tuning = plain();
    tuning.start_level = 3;
    blink_state state;
    begin(&state, &tuning, 1);
    blink_events events = score_and_end(&state, 25);
    RB_EXPECT_EQ_UINT(coins_of(&events), 0);
    RB_EXPECT_EQ_UINT(state.progress.coins, 0);
}

/* A page action at game over leads back to the title, on that page: where the shop is. */
RB_TEST(blink_rules, a_page_at_game_over_goes_back_to_the_title) {
    blink_tuning tuning = plain();
    blink_state  state;
    begin(&state, &tuning, 1);
    play_until_over(&state);
    blink_action shop_page = {.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_SHOP};
    step(&state, &shop_page, 1, 0.0f);
    RB_EXPECT(state.phase == BLINK_PHASE_TITLE);
    RB_EXPECT(state.page == BLINK_PAGE_SHOP);
    /* While playing, a page does nothing. */
    blink_action start = {.type = BLINK_ACTION_START};
    step(&state, &start, 1, 0.0f);
    wait(&state, tuning.ready_time);
    step(&state, &shop_page, 1, 0.0f);
    RB_EXPECT(state.phase == BLINK_PHASE_PLAYING);
}

/* A session on the shop's page with `coins`. */
static void in_shop(blink_state *state, const blink_tuning *tuning, u32 coins) {
    blink_progress kept = {.coins = coins};
    blink_start(state, tuning, 1, &kept);
    blink_action page = {.type = BLINK_ACTION_PAGE, .page = BLINK_PAGE_SHOP};
    step(state, &page, 1, 0.0f);
}

static blink_events press_item(blink_state *state, blink_item item) {
    blink_action action = {.type = BLINK_ACTION_SHOP, .item = item};
    return step(state, &action, 1, 0.0f);
}

RB_TEST(blink_rules, an_item_is_bought_with_enough_coins) {
    blink_tuning tuning = plain();
    blink_state  state;
    in_shop(&state, &tuning, 30);
    RB_EXPECT(blink_get_item_status(&state, BLINK_ITEM_HOURGLASS) == BLINK_ITEM_STATUS_TOO_DEAR);
    /* 40 for the hourglass: too dear, nothing happens. */
    RB_EXPECT_EQ_UINT(press_item(&state, BLINK_ITEM_HOURGLASS).count, 0);
    RB_EXPECT_EQ_UINT(state.progress.coins, 30);
    blink_events events = press_item(&state, BLINK_ITEM_LIFE);
    RB_REQUIRE(only(&events, BLINK_EVENT_BOUGHT));
    RB_EXPECT_EQ_UINT(events.items[0].item, BLINK_ITEM_LIFE);
    RB_EXPECT_EQ_UINT(events.items[0].coins, 20);
    RB_EXPECT_EQ_UINT(state.progress.coins, 10);
    RB_EXPECT(state.progress.owned[BLINK_ITEM_LIFE]);
    RB_EXPECT(blink_get_item_status(&state, BLINK_ITEM_LIFE) == BLINK_ITEM_STATUS_ON);
}

/* The second life waits for the first: locked, it is not sold whatever the coins. */
RB_TEST(blink_rules, an_item_waits_for_its_prerequisite) {
    blink_tuning tuning = plain();
    blink_state  state;
    in_shop(&state, &tuning, 1000);
    RB_EXPECT(blink_get_item_status(&state, BLINK_ITEM_LIFE_2) == BLINK_ITEM_STATUS_LOCKED);
    RB_EXPECT_EQ_UINT(press_item(&state, BLINK_ITEM_LIFE_2).count, 0);
    press_item(&state, BLINK_ITEM_LIFE);
    RB_EXPECT(blink_get_item_status(&state, BLINK_ITEM_LIFE_2) == BLINK_ITEM_STATUS_FOR_SALE);
    blink_events events = press_item(&state, BLINK_ITEM_LIFE_2);
    RB_EXPECT(only(&events, BLINK_EVENT_BOUGHT));
    RB_EXPECT_EQ_UINT(state.progress.coins, 1000 - 20 - 60);
}

/* Owned, a press switches it off and on again: nothing paid. */
RB_TEST(blink_rules, an_item_owned_switches_on_and_off) {
    blink_tuning tuning = plain();
    blink_state  state;
    in_shop(&state, &tuning, 40);
    press_item(&state, BLINK_ITEM_HOURGLASS);
    blink_events events = press_item(&state, BLINK_ITEM_HOURGLASS);
    RB_REQUIRE(only(&events, BLINK_EVENT_SWITCHED));
    RB_EXPECT(!events.items[0].on);
    RB_EXPECT(blink_get_item_status(&state, BLINK_ITEM_HOURGLASS) == BLINK_ITEM_STATUS_OFF);
    events = press_item(&state, BLINK_ITEM_HOURGLASS);
    RB_EXPECT(events.items[0].on);
    RB_EXPECT(blink_get_item_status(&state, BLINK_ITEM_HOURGLASS) == BLINK_ITEM_STATUS_ON);
    RB_EXPECT_EQ_UINT(state.progress.coins, 0);
}

/* Only on the shop's page: on the menu, or in a game, a shop action does nothing. */
RB_TEST(blink_rules, the_shop_sells_only_on_its_page) {
    blink_tuning   tuning = plain();
    blink_progress kept = {.coins = 100};
    blink_state    state;
    blink_start(&state, &tuning, 1, &kept);
    RB_EXPECT_EQ_UINT(press_item(&state, BLINK_ITEM_LIFE).count, 0);
    blink_action start = {.type = BLINK_ACTION_START};
    step(&state, &start, 1, 0.0f);
    wait(&state, tuning.ready_time);
    RB_EXPECT_EQ_UINT(press_item(&state, BLINK_ITEM_LIFE).count, 0);
    RB_EXPECT_EQ_UINT(state.progress.coins, 100);
    RB_EXPECT(!state.progress.owned[BLINK_ITEM_LIFE]);
}

/* Three lives at most, one more for each extra life owned and on. */
RB_TEST(blink_rules, extra_lives_make_room_for_hearts) {
    blink_tuning   tuning = plain();
    blink_progress kept = {0};
    blink_state    state;
    blink_start(&state, &tuning, 1, &kept);
    RB_EXPECT_EQ_UINT(blink_max_lives(&state), 3);
    kept.owned[BLINK_ITEM_LIFE] = true;
    kept.owned[BLINK_ITEM_LIFE_2] = true;
    blink_start(&state, &tuning, 1, &kept);
    RB_EXPECT_EQ_UINT(blink_max_lives(&state), 5);
    kept.off[BLINK_ITEM_LIFE] = true;
    blink_start(&state, &tuning, 1, &kept);
    RB_EXPECT_EQ_UINT(blink_max_lives(&state), 4);
    /* A game still starts with three; a heart fills the room. */
    blink_action start = {.type = BLINK_ACTION_START};
    step(&state, &start, 1, 0.0f);
    wait(&state, tuning.ready_time);
    RB_EXPECT_EQ_UINT(state.lives, 3);
    move_chain_away(&state);
    for (u32 i = 0; i < 2; ++i) {
        place(&state, BLINK_KIND_HEART, (rb_vec2){8.0f, 4.5f});
        click(&state, (rb_vec2){8.0f, 4.5f});
    }
    RB_EXPECT_EQ_UINT(state.lives, 4);
}

/* Hourglasses on the field after `hits` chain hits, when only they can be drawn. */
static u32 hourglasses_drawn(const blink_progress *kept, u32 hits) {
    blink_tuning tuning = plain();
    tuning.kinds[BLINK_KIND_HOURGLASS].weight = 1000;
    tuning.no_bonus_weight = 1;
    blink_state state;
    blink_start(&state, &tuning, 1, kept);
    blink_action start = {.type = BLINK_ACTION_START};
    step(&state, &start, 1, 0.0f);
    wait(&state, tuning.ready_time);
    u32 drawn = 0;
    for (u32 i = 0; i < hits; ++i) {
        hit(&state);
        drawn += targets_of(&state, BLINK_KIND_HOURGLASS);
    }
    return drawn;
}

RB_TEST(blink_rules, the_hourglass_comes_only_once_bought_and_on) {
    blink_progress kept = {0};
    RB_EXPECT_EQ_UINT(hourglasses_drawn(&kept, 10), 0);
    kept.owned[BLINK_ITEM_HOURGLASS] = true;
    RB_EXPECT(hourglasses_drawn(&kept, 10) > 0);
    kept.off[BLINK_ITEM_HOURGLASS] = true;
    RB_EXPECT_EQ_UINT(hourglasses_drawn(&kept, 10), 0);
}

/* Hit, the targets' time runs at half speed for 4 s of the player's; then at full speed. */
RB_TEST(blink_rules, an_hourglass_slows_the_targets_time) {
    blink_tuning tuning = plain();
    blink_state  state;
    begin(&state, &tuning, 1);
    move_chain_away(&state);
    place(&state, BLINK_KIND_HOURGLASS, (rb_vec2){8.0f, 4.5f});
    blink_events events = click(&state, (rb_vec2){8.0f, 4.5f});
    RB_REQUIRE(only(&events, BLINK_EVENT_HIT));
    RB_EXPECT_EQ_UINT(events.items[0].kind, BLINK_KIND_HOURGLASS);
    EXPECT_F32_NEAR(state.slow_left, 4.0f);
    f32 before = chain(&state)->remaining;
    wait(&state, 2.0f);
    EXPECT_F32_NEAR(chain(&state)->remaining, before - 1.0f);
    EXPECT_F32_NEAR(state.slow_left, 2.0f);
    wait(&state, 2.0f);
    EXPECT_F32_NEAR(state.slow_left, 0.0f);
    before = chain(&state)->remaining;
    wait(&state, 1.0f);
    EXPECT_F32_NEAR(chain(&state)->remaining, before - 1.0f);
}

/* Another hourglass starts the slow time over; a level ends it, as a new game does. */
RB_TEST(blink_rules, the_slow_time_restarts_and_ends_with_the_level) {
    blink_tuning tuning = plain();
    tuning.level_hits = 2;
    blink_state state;
    begin(&state, &tuning, 1);
    move_chain_away(&state);
    place(&state, BLINK_KIND_HOURGLASS, (rb_vec2){8.0f, 4.5f});
    click(&state, (rb_vec2){8.0f, 4.5f});
    wait(&state, 3.0f);
    place(&state, BLINK_KIND_HOURGLASS, (rb_vec2){8.0f, 4.5f});
    click(&state, (rb_vec2){8.0f, 4.5f});
    EXPECT_F32_NEAR(state.slow_left, 4.0f);
    hit(&state);
    hit(&state);
    RB_EXPECT(state.phase == BLINK_PHASE_LEVEL);
    EXPECT_F32_NEAR(state.slow_left, 0.0f);
}
