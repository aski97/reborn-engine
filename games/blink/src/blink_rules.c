/*
 * Blink's rules (ADR 0014, 0041): pure, deterministic for a seed and a
 * sequence of actions and steps.
 */
#include "blink_rules.h"

#include <math.h>
#include <string.h>

#include <reborn/assert.h>

const blink_tuning blink_default_tuning = {
    .field = {16.0f, 9.0f},
    .keep_out = {14.9f, 0.0f, 1.1f, 1.1f},
    .kinds =
        {
            [BLINK_KIND_CHAIN] = {.side = 1.5f, .points = 1},
            [BLINK_KIND_SWARM] = {.side = 0.8f, .lifetime = 4.0f, .points = 1},
            /*
             * Weights against no_bonus_weight's 900: gold about one hit in 9,
             * a clear one in 60. The bomb and the clear come at their level,
             * rarely before it: a surprise; a trap never before.
             */
            [BLINK_KIND_GOLD] = {.side = 0.9f, .lifetime = 1.3f, .points = 3, .weight = 120},
            [BLINK_KIND_TRAP] = {.side = 1.5f, .lifetime = 3.0f, .weight = 100, .from_level = 2},
            [BLINK_KIND_BOMB] = {.side = 1.2f,
                                 .lifetime = 3.0f,
                                 .points = 1,
                                 .weight = 60,
                                 .early_weight = 8,
                                 .from_level = 3},
            [BLINK_KIND_HEART] = {.side = 1.1f, .lifetime = 2.5f, .points = 1, .weight = 30},
            [BLINK_KIND_CLEAR] = {.side = 1.2f,
                                  .lifetime = 2.5f,
                                  .points = 1,
                                  .weight = 20,
                                  .early_weight = 3,
                                  .from_level = 5},
        },
    .end_scale = 0.4f,
    /*
     * Fitts's constants fitted on a real session's logged hit times: about
     * 0.45 s plus 0.12 s per bit, from 0.5 s at 1 bit to 0.85 s at 3.
     */
    .reaction = 0.25f,
    .reach_base = 0.2f,
    .reach_per_bit = 0.12f,
    .crowd_time = 0.5f,
    .first_margin = 2.0f,
    .margin_factor = 0.98f,
    .min_margin = 1.15f,
    /*
     * What the frame takes to reach the screen: the queued image, the compositor and the monitor,
     * the input read after the frame's waits (ADR 0037).
     */
    .hit_grace = 0.035f,
    .late_grace = 0.1f,
    /* About 10 pixels: a session's clicks on a shrinking edge missed by 1 to 4. */
    .hit_margin = 0.1f,
    .ready_time = 0.6f,
    .lives = 3,
    .max_lives = 5,
    .restart_delay = 1.0f,
    .level_hits = 10,
    .start_level = 1,
    .level_time = 1.2f,
    .no_bonus_weight = 900,
    .heart_boost = 3,
    .clear_pause = 1.0f,
    .swarm_level = 3,
    .swarm_count = 5,
    /* Mostly a test of speed; now and then a gift. */
    .swarm_spread_weight = 2,
    .swarm_bomb_weight = 1,
    .blast_radius = 3.0f,
    .bomb_cargo = 3,
    /* Inside the blast with room to spare: the cargo's edges stay well within it. */
    .cargo_reach = 2.4f,
    .combo_steps = {5, 10},
};

void blink_start(blink_state *state, const blink_tuning *tuning, u64 seed) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(tuning != NULL);
    for (u32 kind = 0; kind < BLINK_KIND_COUNT; ++kind) {
        const blink_kind_tuning *k = &tuning->kinds[kind];
        /* A field too small for a target would make rb_rng_range_f32 assert on a reversed range. */
        RB_ASSERT(k->side > 0.0f && tuning->field.x >= k->side && tuning->field.y >= k->side);
        RB_ASSERT(kind == BLINK_KIND_CHAIN || k->lifetime > 0.0f);
    }
    /* Only bonuses are drawn after a chain hit. */
    RB_ASSERT(tuning->kinds[BLINK_KIND_CHAIN].weight == 0 &&
              tuning->kinds[BLINK_KIND_SWARM].weight == 0 &&
              tuning->kinds[BLINK_KIND_CHAIN].early_weight == 0 &&
              tuning->kinds[BLINK_KIND_SWARM].early_weight == 0);
    RB_ASSERT(tuning->no_bonus_weight > 0);
    RB_ASSERT(tuning->end_scale >= 0.0f && tuning->end_scale <= 1.0f);
    RB_ASSERT(tuning->first_margin > 0.0f && tuning->min_margin > 0.0f);
    RB_ASSERT(tuning->hit_grace >= 0.0f && tuning->late_grace >= 0.0f);
    RB_ASSERT(tuning->hit_margin >= 0.0f && tuning->ready_time >= 0.0f);
    RB_ASSERT(tuning->lives > 0 && tuning->lives <= tuning->max_lives);
    RB_ASSERT(tuning->level_hits > 0 && tuning->start_level > 0);
    /* The swarm, its bomb and the chain's square fit, with room for a bomb and its cargo. */
    RB_ASSERT(tuning->swarm_count + tuning->bomb_cargo + 3 <= BLINK_MAX_TARGETS);
    /* BLINK_MAX_EVENTS counts on it. */
    RB_ASSERT(tuning->bomb_cargo <= BLINK_MAX_CARGO);
    RB_ASSERT(tuning->swarm_spread_weight + tuning->swarm_bomb_weight > 0);
    RB_ASSERT(tuning->cargo_reach >= 0.0f && tuning->cargo_reach <= tuning->blast_radius);
    RB_ASSERT(tuning->combo_steps[0] <= tuning->combo_steps[1]);
    *state =
        (blink_state){.tuning = *tuning, .rng = rb_rng_create(seed), .phase = BLINK_PHASE_TITLE};
}

/* ============================================================================
 * Geometry
 * ========================================================================== */

static rb_rect rect_around(rb_vec2 center, f32 side) {
    return (rb_rect){center.x - side * 0.5f, center.y - side * 0.5f, side, side};
}

/* Full side with all its time left, end_scale of it just before the end, nothing after. */
static rb_rect target_rect_at(const blink_state *state, const blink_target *target, f32 remaining) {
    f32 side = 0.0f;
    if (remaining > 0.0f) {
        f32 left = remaining < target->lifetime ? remaining / target->lifetime : 1.0f;
        f32 end = state->tuning.end_scale;
        side = target->side * (end + (1.0f - end) * left);
    }
    return rect_around(target->center, side);
}

rb_rect blink_target_rect(const blink_state *state, const blink_target *target) {
    RB_ASSERT(state != NULL && target != NULL);
    return target_rect_at(state, target, target->remaining);
}

/*
 * As the player saw it: hit_grace earlier. Capped at the full side, since a
 * target younger than the grace was not on screen yet; at its last size once
 * gone, for the late_grace it stays.
 */
static rb_rect target_rect_seen(const blink_state *state, const blink_target *target) {
    f32 seen = target->remaining + state->tuning.hit_grace;
    if (seen > 0.0f) {
        return target_rect_at(state, target, seen);
    }
    return rect_around(target->center, target->side * state->tuning.end_scale);
}

/* Edges included: a click on the border counts, as the eye expects. An empty one has none. */
static bool rect_contains(rb_rect rect, rb_vec2 point) {
    return rect.width > 0.0f && point.x >= rect.x && point.x <= rect.x + rect.width &&
           point.y >= rect.y && point.y <= rect.y + rect.height;
}

/* `rect` and hit_margin around it; an empty one stays empty. */
static rb_rect widened(const blink_state *state, rb_rect rect) {
    if (rect.width <= 0.0f) {
        return rect;
    }
    f32 m = state->tuning.hit_margin;
    return (rb_rect){rect.x - m, rect.y - m, rect.width + 2.0f * m, rect.height + 2.0f * m};
}

/* How far `value` lies outside [lo, hi]: 0 within. */
static f32 outside_by(f32 value, f32 lo, f32 hi) {
    return value < lo ? lo - value : value > hi ? value - hi : 0.0f;
}

/* From the nearest point of the rectangle: 0 inside. */
static f32 rect_distance(rb_rect rect, rb_vec2 point) {
    rb_vec2 gap = {outside_by(point.x, rect.x, rect.x + rect.width),
                   outside_by(point.y, rect.y, rect.y + rect.height)};
    return rb_vec2_length(gap);
}

/* ============================================================================
 * Targets
 * ========================================================================== */

const blink_target *blink_chain(const blink_state *state) {
    RB_ASSERT(state != NULL);
    for (u32 i = 0; i < state->target_count; ++i) {
        if (state->targets[i].kind == BLINK_KIND_CHAIN) {
            return &state->targets[i];
        }
    }
    return NULL;
}

/* World units between two targets' edges: closer, they would read as one. */
#define BLINK_TARGET_GAP 0.2f

static bool overlaps_a_target(const blink_state *state, rb_vec2 center, f32 side) {
    for (u32 i = 0; i < state->target_count; ++i) {
        const blink_target *other = &state->targets[i];
        f32                 reach = (side + other->side) * 0.5f + BLINK_TARGET_GAP;
        if (fabsf(center.x - other->center.x) < reach &&
            fabsf(center.y - other->center.y) < reach) {
            return true;
        }
    }
    return false;
}

/*
 * The time to reach a target `distance` away (Fitts's law), plus the detours
 * for the targets around it worth a click, times the margin. log2f is the only
 * libm call in the rules: libms may differ by an ulp, which no step at 60 per
 * second can see.
 */
static f32 chain_lifetime(const blink_state *state, f32 distance, f32 side) {
    const blink_tuning *t = &state->tuning;
    u32                 crowd = 0;
    for (u32 i = 0; i < state->target_count; ++i) {
        crowd += state->targets[i].kind != BLINK_KIND_TRAP;
    }
    f32 reach = t->reaction + t->reach_base + t->reach_per_bit * log2f(distance / side + 1.0f);
    return state->margin * (reach + t->crowd_time * (f32)crowd);
}

/*
 * `center` moved out of the keep-out rectangle the shortest way that keeps a
 * square `half` wide in the field; edges may touch. Where none would, as it
 * was: a keep-out that big is the tuning's mistake.
 */
static rb_vec2 keep_clear(const blink_state *state, rb_vec2 center, f32 half) {
    rb_rect k = state->tuning.keep_out;
    if (k.width <= 0.0f || k.height <= 0.0f || center.x + half <= k.x ||
        center.x - half >= k.x + k.width || center.y + half <= k.y ||
        center.y - half >= k.y + k.height) {
        return center;
    }
    rb_vec2       field = state->tuning.field;
    const rb_vec2 out[] = {
        {k.x - half, center.y},
        {k.x + k.width + half, center.y},
        {center.x, k.y - half},
        {center.x, k.y + k.height + half},
    };
    rb_vec2 best = center;
    f32     nearest = INFINITY;
    for (u32 i = 0; i < RB_ARRAY_COUNT(out); ++i) {
        bool fits = out[i].x >= half && out[i].x <= field.x - half && out[i].y >= half &&
                    out[i].y <= field.y - half;
        f32  distance = rb_vec2_length(rb_vec2_sub(out[i], center));
        if (fits && distance < nearest) {
            best = out[i];
            nearest = distance;
        }
    }
    return best;
}

/*
 * Where a target `side` wide goes: anywhere it fits inside the field, or with
 * `around`, from `near` to `reach` from it. Away from the others when a few
 * tries find room, then the last try: a crowded field still gets it.
 */
static rb_vec2 find_spot(blink_state *state, f32 side, const rb_vec2 *around, f32 near, f32 reach) {
    const blink_tuning *t = &state->tuning;
    f32                 half = side * 0.5f;
    rb_vec2             center = {0};
    for (u32 attempt = 0; attempt < 8; ++attempt) {
        if (around == NULL) {
            center.x = rb_rng_range_f32(&state->rng, half, t->field.x - half);
            center.y = rb_rng_range_f32(&state->rng, half, t->field.y - half);
        } else {
            /*
             * Clamped into the field: `around` lies inside it too, so the
             * clamp only brings the spot nearer. cosf and sinf, like log2f,
             * may differ by an ulp between libms: no step can see it.
             */
            f32 angle = rb_rng_range_f32(&state->rng, 0.0f, 2.0f * RB_PI);
            f32 distance = rb_rng_range_f32(&state->rng, near, reach);
            center = rb_vec2_add(*around, rb_vec2_scale(rb_vec2_from_angle(angle), distance));
            center.x = rb_clamp(center.x, half, t->field.x - half);
            center.y = rb_clamp(center.y, half, t->field.y - half);
        }
        center = keep_clear(state, center, half);
        if (!overlaps_a_target(state, center, side)) {
            break;
        }
    }
    return center;
}

/*
 * Room for one more of `kind`: the last place is the chain's square's, which
 * spawns after bonuses and cargo and must always find one.
 */
static bool has_room(const blink_state *state, blink_kind kind) {
    u32 room = kind == BLINK_KIND_CHAIN ? BLINK_MAX_TARGETS : BLINK_MAX_TARGETS - 1;
    return state->target_count < room;
}

/* A new target at `center`, on top of the others; has_room said yes. */
static void add_target(blink_state *state, blink_kind kind, rb_vec2 center) {
    const blink_tuning *t = &state->tuning;
    blink_target        target = {
        .id = ++state->last_id,
        .kind = kind,
        .center = center,
        .side = t->kinds[kind].side,
        .lifetime = t->kinds[kind].lifetime,
        .color = rb_rng_range_u32(&state->rng, 0, BLINK_COLOR_COUNT),
    };
    if (kind == BLINK_KIND_CHAIN) {
        target.travel = rb_vec2_length(rb_vec2_sub(center, state->aim));
        target.lifetime = chain_lifetime(state, target.travel, target.side);
    }
    target.remaining = target.lifetime;
    state->targets[state->target_count++] = target;
}

/* Anywhere on the field. False when there is no room. */
static bool spawn(blink_state *state, blink_kind kind) {
    if (!has_room(state, kind)) {
        return false;
    }
    add_target(state, kind, find_spot(state, state->tuning.kinds[kind].side, NULL, 0.0f, 0.0f));
    return true;
}

/*
 * A bomb with `cargo` small squares around it, inside its blast. Its spot
 * first, the cargo clear of it, then the bomb on top: a click on it always
 * takes the bomb. Less cargo on a crowded field.
 */
static void spawn_bomb(blink_state *state, u32 cargo) {
    const blink_tuning *t = &state->tuning;
    if (!has_room(state, BLINK_KIND_BOMB)) {
        return;
    }
    f32     side = t->kinds[BLINK_KIND_BOMB].side;
    f32     small = t->kinds[BLINK_KIND_SWARM].side;
    rb_vec2 bomb = find_spot(state, side, NULL, 0.0f, 0.0f);
    f32     near = fminf((side + small) * 0.5f + BLINK_TARGET_GAP, t->cargo_reach);
    /* Places kept for the bomb and the chain's square. */
    for (u32 i = 0; i < cargo && state->target_count + 2 < BLINK_MAX_TARGETS; ++i) {
        add_target(state, BLINK_KIND_SWARM, find_spot(state, small, &bomb, near, t->cargo_reach));
    }
    add_target(state, BLINK_KIND_BOMB, bomb);
}

/* Keeps the order of the others: the topmost stays on top. */
static void remove_at(blink_state *state, u32 index) {
    memmove(&state->targets[index], &state->targets[index + 1],
            (state->target_count - index - 1) * sizeof(state->targets[0]));
    --state->target_count;
}

/*
 * A level's targets: from swarm_level a swarm, spread or around a bomb (drawn
 * by weight, ADR 0042), then the chain's square, last so its time counts them
 * and it is drawn on top.
 */
static void begin_level(blink_state *state) {
    const blink_tuning *t = &state->tuning;
    state->phase = BLINK_PHASE_PLAYING;
    state->phase_time = 0.0f;
    if (state->level >= t->swarm_level) {
        const u32 weights[] = {t->swarm_spread_weight, t->swarm_bomb_weight};
        if (rb_rng_pick_weighted(&state->rng, weights, RB_ARRAY_COUNT(weights)) == 1) {
            spawn_bomb(state, t->swarm_count);
        } else {
            for (u32 i = 0; i < t->swarm_count; ++i) {
                spawn(state, BLINK_KIND_SWARM);
            }
        }
    }
    spawn(state, BLINK_KIND_CHAIN);
}

/* After a chain hit: no bonus, or one kind, drawn by weight (ADR 0042). */
static void maybe_spawn_bonus(blink_state *state) {
    const blink_tuning *t = &state->tuning;
    /* Index 0 is no bonus, then one per kind, in the enum's order: a seed draws the same. */
    u32 weights[1 + BLINK_KIND_COUNT];
    weights[0] = t->no_bonus_weight;
    for (u32 kind = 0; kind < BLINK_KIND_COUNT; ++kind) {
        const blink_kind_tuning *k = &t->kinds[kind];
        weights[1 + kind] = state->level >= k->from_level ? k->weight : k->early_weight;
    }
    if (state->lives >= t->max_lives) {
        weights[1 + BLINK_KIND_HEART] = 0;
    } else if (state->lives < t->lives) {
        weights[1 + BLINK_KIND_HEART] *= t->heart_boost;
    }
    u32 pick = rb_rng_pick_weighted(&state->rng, weights, RB_ARRAY_COUNT(weights));
    if (pick == 1 + BLINK_KIND_BOMB) {
        spawn_bomb(state, t->bomb_cargo);
    } else if (pick > 0) {
        spawn(state, (blink_kind)(pick - 1));
    }
}

/* ============================================================================
 * Step
 * ========================================================================== */

/* BLINK_MAX_EVENTS covers every step blink_step accepts: running out means a bug here. */
static void emit(blink_events *events, blink_event event) {
    RB_ASSERT(events->count < BLINK_MAX_EVENTS);
    events->items[events->count++] = event;
}

u32 blink_multiplier(const blink_state *state) {
    RB_ASSERT(state != NULL);
    const u32 *steps = state->tuning.combo_steps;
    return state->combo >= steps[1] ? 3u : state->combo >= steps[0] ? 2u : 1u;
}

/* The first square comes after READY: advance spawns it. */
static void new_game(blink_state *state) {
    state->phase = BLINK_PHASE_READY;
    state->phase_time = 0.0f;
    state->target_count = 0;
    state->chain_wait = 0.0f;
    state->paused = false;
    state->resume_wait = 0.0f;
    state->aim = rb_vec2_scale(state->tuning.field, 0.5f);
    /* The chain hits of the levels skipped, each shrinking the margin as in hit_target. */
    const blink_tuning *t = &state->tuning;
    f32                 skipped = (f32)((t->start_level - 1u) * t->level_hits);
    state->margin = fmaxf(t->first_margin * powf(t->margin_factor, skipped), t->min_margin);
    state->level = t->start_level;
    state->chain_hits = 0;
    state->combo = 0;
    state->score = 0;
    state->lives = state->tuning.lives;
}

/* A trap or a lost square: false when it was the last life. */
static bool lose_life(blink_state *state, blink_events *events) {
    state->combo = 0;
    --state->lives;
    if (state->lives > 0) {
        return true;
    }
    state->phase = BLINK_PHASE_GAME_OVER;
    state->phase_time = 0.0f;
    state->target_count = 0;
    state->best = state->score > state->best ? state->score : state->best;
    emit(events, (blink_event){.type = BLINK_EVENT_GAME_OVER});
    return false;
}

/*
 * Scores one target: a trap caught by a blast is cleared without cost and
 * without points; every other hit adds to the combo first, so the hit that
 * reaches a step is already multiplied.
 */
static void score_target(blink_state *state, const blink_target *target, blink_event *hit) {
    const blink_tuning *t = &state->tuning;
    if (target->kind == BLINK_KIND_TRAP) {
        hit->multiplier = blink_multiplier(state);
        return;
    }
    u32 before = blink_multiplier(state);
    ++state->combo;
    hit->multiplier = blink_multiplier(state);
    hit->multiplier_up = hit->multiplier > before;
    hit->points = t->kinds[target->kind].points * hit->multiplier;
    state->score += hit->points;
    if (target->kind == BLINK_KIND_HEART && state->lives < t->max_lives) {
        ++state->lives;
    }
    if (target->kind == BLINK_KIND_CHAIN) {
        hit->elapsed = target->lifetime - target->remaining;
        hit->travel = target->travel;
        f32 next = state->margin * t->margin_factor;
        state->margin = next > t->min_margin ? next : t->min_margin;
    }
}

/*
 * What a target's hit takes with it: a bomb what has a part inside its
 * radius, as seen (the wave starts from the bomb); a clear everything.
 */
static bool catches(const blink_state *state, const blink_target *by, const blink_target *other) {
    switch (by->kind) {
    case BLINK_KIND_BOMB:
        return rect_distance(target_rect_seen(state, other), by->center) <=
               state->tuning.blast_radius;
    case BLINK_KIND_CLEAR:
        return true;
    case BLINK_KIND_CHAIN:
    case BLINK_KIND_SWARM:
    case BLINK_KIND_GOLD:
    case BLINK_KIND_TRAP:
    case BLINK_KIND_HEART:
    case BLINK_KIND_COUNT:
        break;
    }
    return false;
}

/*
 * The clicked target, then what it catches, and what those catch: a queue of
 * indices, each target taken once, with where its hit came from (the click,
 * or the bomb or clear that caught it). Removed together at the end, so the
 * indices hold while the blasts spread.
 */
static void hit_targets(blink_state *state, u32 clicked, rb_vec2 point, blink_events *events) {
    bool    taken[BLINK_MAX_TARGETS] = {0};
    u32     queue[BLINK_MAX_TARGETS];
    rb_vec2 from[BLINK_MAX_TARGETS];
    u32     queued = 0;
    bool    chain_hit = false;
    bool    cleared = false;
    queue[queued] = clicked;
    from[queued++] = point;
    taken[clicked] = true;
    for (u32 next = 0; next < queued; ++next) {
        const blink_target *target = &state->targets[queue[next]];
        rb_rect             seen = target_rect_seen(state, target);
        blink_event         hit = {
            .type = BLINK_EVENT_HIT,
            .kind = target->kind,
            .id = target->id,
            .color = target->color,
            .point = from[next],
            .square = seen,
            .blasted = next > 0,
        };
        if (next == 0) {
            hit.graced = !rect_contains(widened(state, blink_target_rect(state, target)), point);
        }
        score_target(state, target, &hit);
        emit(events, hit);
        chain_hit = chain_hit || target->kind == BLINK_KIND_CHAIN;
        cleared = cleared || target->kind == BLINK_KIND_CLEAR;
        for (u32 i = 0; i < state->target_count; ++i) {
            if (!taken[i] && catches(state, target, &state->targets[i])) {
                taken[i] = true;
                queue[queued] = i;
                from[queued++] = target->center;
            }
        }
    }
    for (u32 i = state->target_count; i-- > 0;) {
        if (taken[i]) {
            remove_at(state, i);
        }
    }
    if (!chain_hit) {
        return;
    }
    if (++state->chain_hits >= state->tuning.level_hits) {
        ++state->level;
        state->chain_hits = 0;
        /* The bonuses still alive go without cost: the next level starts clean. */
        state->target_count = 0;
        state->phase = BLINK_PHASE_LEVEL;
        state->phase_time = 0.0f;
        emit(events, (blink_event){.type = BLINK_EVENT_LEVEL, .level = state->level});
        return;
    }
    /*
     * After a clear, a breath: the field stays empty while its wave crosses
     * it, the eye on the wave, not on a square already running out.
     */
    if (cleared) {
        state->chain_wait = state->tuning.clear_pause;
        return;
    }
    /* The bonus first: the square's time counts it. */
    maybe_spawn_bonus(state);
    spawn(state, BLINK_KIND_CHAIN);
}

static void click(blink_state *state, rb_vec2 point, blink_events *events) {
    state->aim = point;
    /* The pause after a clear: nothing to miss, the combo holds. */
    if (state->chain_wait > 0.0f) {
        return;
    }
    /* The topmost under the click, as seen: the last spawned is drawn over the others. */
    for (u32 i = state->target_count; i-- > 0;) {
        const blink_target *target = &state->targets[i];
        rb_rect             seen = target_rect_seen(state, target);
        if (!rect_contains(widened(state, seen), point)) {
            continue;
        }
        if (target->kind != BLINK_KIND_TRAP) {
            hit_targets(state, i, point, events);
            return;
        }
        emit(events, (blink_event){.type = BLINK_EVENT_TRAP,
                                   .kind = target->kind,
                                   .id = target->id,
                                   .color = target->color,
                                   .point = point,
                                   .square = seen});
        remove_at(state, i);
        lose_life(state, events);
        return;
    }
    blink_event outside = {.type = BLINK_EVENT_CLICK_OUTSIDE, .point = point, .distance = INFINITY};
    for (u32 i = 0; i < state->target_count; ++i) {
        rb_rect seen = target_rect_seen(state, &state->targets[i]);
        f32     distance = rect_distance(seen, point);
        if (distance < outside.distance) {
            outside.distance = distance;
            outside.square = seen;
        }
    }
    state->combo = 0;
    emit(events, outside);
}

bool blink_resumable(const blink_state *state) {
    RB_ASSERT(state != NULL);
    return state->paused && state->resume_wait <= 0.0f;
}

bool blink_pausable(const blink_state *state) {
    RB_ASSERT(state != NULL);
    bool under_way = state->phase == BLINK_PHASE_READY || state->phase == BLINK_PHASE_PLAYING ||
                     state->phase == BLINK_PHASE_LEVEL;
    return under_way && !blink_resumable(state);
}

static void apply(blink_state *state, const blink_action *action, blink_events *events) {
    switch (action->type) {
    case BLINK_ACTION_PAGE:
        if (state->phase == BLINK_PHASE_TITLE) {
            state->page = action->page;
        }
        return;
    case BLINK_ACTION_PAUSE:
        /* While resuming too: the READY stops, paused again. */
        if (blink_pausable(state)) {
            state->paused = true;
            state->resume_wait = 0.0f;
            emit(events, (blink_event){.type = BLINK_EVENT_PAUSED});
        }
        return;
    case BLINK_ACTION_RESUME:
        if (blink_resumable(state)) {
            state->resume_wait = state->tuning.ready_time;
            state->paused = state->resume_wait > 0.0f;
            emit(events, (blink_event){.type = BLINK_EVENT_RESUMED});
        }
        return;
    case BLINK_ACTION_CLICK:
    case BLINK_ACTION_START:
        break;
    }
    if (state->paused || state->phase == BLINK_PHASE_READY || state->phase == BLINK_PHASE_LEVEL) {
        return;
    }
    if (state->phase == BLINK_PHASE_PLAYING) {
        if (action->type == BLINK_ACTION_CLICK) {
            click(state, action->point, events);
        }
        return;
    }
    /*
     * After a game over, the delay keeps the clicks a player was still firing
     * at the last square from starting the next game unseen; Space is
     * deliberate. On the title only PLAY or Space: a click beside a button
     * must not start a game.
     */
    bool start =
        action->type == BLINK_ACTION_START ||
        (state->phase == BLINK_PHASE_GAME_OVER && state->phase_time >= state->tuning.restart_delay);
    if (start) {
        new_game(state);
        emit(events, (blink_event){.type = BLINK_EVENT_STARTED});
    }
}

/* Targets whose graces are over leave, in order; the chain's square costs a life and comes back. */
static void expire(blink_state *state, blink_events *events) {
    bool chain_lost = false;
    for (u32 i = 0; i < state->target_count;) {
        const blink_target *target = &state->targets[i];
        /*
         * Gone from the rules' now, still on the player's screen for hit_grace,
         * then still taking the click a hand fired as it vanished.
         */
        if (target->remaining > -(state->tuning.hit_grace + state->tuning.late_grace)) {
            ++i;
            continue;
        }
        bool chain = target->kind == BLINK_KIND_CHAIN;
        /* At the size it vanished at, its last on screen. */
        emit(events, (blink_event){.type = chain ? BLINK_EVENT_EXPIRED : BLINK_EVENT_VANISHED,
                                   .kind = target->kind,
                                   .id = target->id,
                                   .color = target->color,
                                   .square = rect_around(target->center,
                                                         target->side * state->tuning.end_scale)});
        chain_lost = chain_lost || chain;
        remove_at(state, i);
    }
    if (chain_lost && lose_life(state, events)) {
        spawn(state, BLINK_KIND_CHAIN);
    }
}

static void advance(blink_state *state, f32 dt, blink_events *events) {
    /* Time stands still; after a resume, the READY counts down first. */
    if (state->paused) {
        if (state->resume_wait > 0.0f) {
            state->resume_wait -= dt;
            if (state->resume_wait <= 0.0f) {
                state->resume_wait = 0.0f;
                state->paused = false;
            }
        }
        return;
    }
    state->phase_time += dt;
    /* At full time even if the step ran past the wait: less than a step at 60 per second. */
    if (state->phase == BLINK_PHASE_READY && state->phase_time >= state->tuning.ready_time) {
        begin_level(state);
        return;
    }
    if (state->phase == BLINK_PHASE_LEVEL && state->phase_time >= state->tuning.level_time) {
        begin_level(state);
        return;
    }
    if (state->phase != BLINK_PHASE_PLAYING) {
        return;
    }
    for (u32 i = 0; i < state->target_count; ++i) {
        state->targets[i].remaining -= dt;
    }
    expire(state, events);
    if (state->chain_wait > 0.0f) {
        state->chain_wait -= dt;
        if (state->chain_wait <= 0.0f) {
            state->chain_wait = 0.0f;
            spawn(state, BLINK_KIND_CHAIN);
        }
    }
}

void blink_step(blink_state *state, const blink_action *actions, u32 count, f32 dt,
                blink_events *events) {
    RB_ASSERT(state != NULL);
    RB_ASSERT(actions != NULL || count == 0);
    RB_ASSERT(count <= BLINK_MAX_ACTIONS);
    RB_ASSERT(events != NULL);
    events->count = 0;
    for (u32 i = 0; i < count; ++i) {
        apply(state, &actions[i], events);
    }
    advance(state, dt, events);
}
