/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The steps of the opening scene, and how they go on. */
#include "seedling_scene.h"

#include <math.h>

#include <reborn/core/assert.h>

/* ============================================================================
 * The steps
 * ========================================================================== */

typedef enum scene_step_type {
    SCENE_STEP_SAY,     /* `line`, which stays until the next one */
    SCENE_STEP_WALK,    /* `who` goes to `to`: as long as the way takes */
    SCENE_STEP_TURN,    /* `who` faces `facing` */
    SCENE_STEP_WORK,    /* the farmer pulls the weeds */
    SCENE_STEP_RESTORE, /* the stall has its colors back */
    SCENE_STEP_LOOK,    /* the camera leaves for `to` */
} scene_step_type;

typedef struct scene_step {
    scene_step_type   type;
    bool              together; /* it begins with the one before it, not after it */
    f32               seconds;
    seedling_line     line;
    seedling_actor_id who;
    rb_vec2           to; /* from the actor's mark; the camera's is the farmer's */
    seedling_facing   facing;
} scene_step;

/* World units: out of sight, beside the widest windows too. */
#define SCENE_AWAY 235.0f
/* The camera is a little over the farmer: the stall's sign stays under the words. */
#define SCENE_CAMERA_ABOVE 16.0f

static const scene_step SCENE_STEPS[] = {
    {SCENE_STEP_SAY, .line = SEEDLING_LINE_CLOSED, .seconds = 3.5f},
    {SCENE_STEP_WALK, .together = true, .who = SEEDLING_ACTOR_ELDER, .to = {0.0f, 0.0f}},

    {SCENE_STEP_TURN, .who = SEEDLING_ACTOR_ELDER, .facing = SEEDLING_FACING_UP},
    {SCENE_STEP_SAY, .together = true, .line = SEEDLING_LINE_SLOW, .seconds = 3.5f},

    {SCENE_STEP_WALK, .who = SEEDLING_ACTOR_ELDER, .to = {SCENE_AWAY, 0.0f}},
    {SCENE_STEP_WALK, .together = true, .who = SEEDLING_ACTOR_FARMER, .to = {0.0f, 0.0f}},
    {SCENE_STEP_SAY, .together = true, .line = SEEDLING_LINE_STAY, .seconds = 3.5f},

    {SCENE_STEP_WALK, .who = SEEDLING_ACTOR_FARMER, .to = {0.0f, -10.0f}},
    {SCENE_STEP_WORK, .seconds = 1.2f},
    {SCENE_STEP_RESTORE, .seconds = 0.8f},

    {SCENE_STEP_WALK, .who = SEEDLING_ACTOR_FARMER, .to = {0.0f, 0.0f}},
    {SCENE_STEP_LOOK, .to = {0.0f, 0.0f}},
    {SCENE_STEP_SAY, .together = true, .line = SEEDLING_LINE_START, .seconds = 4.0f},
};

#define SCENE_STEP_COUNT ((u32)RB_ARRAY_COUNT(SCENE_STEPS))

/* World units per second: whatever the game is tuned to. */
static const f32 SCENE_SPEEDS[SEEDLING_ACTOR_COUNT] = {
    [SEEDLING_ACTOR_FARMER] = 62.0f,
    [SEEDLING_ACTOR_ELDER] = 56.0f,
};

/* ============================================================================
 * How they go on
 * ========================================================================== */

static rb_vec2 scene_target(const seedling_scene *scene, const scene_step *step) {
    return rb_vec2_add(scene->actors[step->who].mark, step->to);
}

static f32 scene_step_seconds(const seedling_scene *scene, const scene_step *step) {
    if (step->type != SCENE_STEP_WALK) {
        return step->seconds;
    }
    rb_vec2 way = rb_vec2_sub(scene_target(scene, step), scene->actors[step->who].from);
    return hypotf(way.x, way.y) / SCENE_SPEEDS[step->who];
}

/* The first step after those that go on with `first`. */
static u32 scene_group_end(u32 first) {
    u32 end = first + 1;
    while (end < SCENE_STEP_COUNT && SCENE_STEPS[end].together) {
        ++end;
    }
    return end;
}

static void scene_begin_step(seedling_scene *scene, const scene_step *step) {
    seedling_actor *actor = &scene->actors[step->who];
    switch (step->type) {
    case SCENE_STEP_SAY:
        scene->line = step->line;
        break;
    case SCENE_STEP_WALK: {
        actor->from = actor->position;
        rb_vec2 way = rb_vec2_sub(scene_target(scene, step), actor->from);
        if (fabsf(way.x) > fabsf(way.y)) {
            actor->facing = way.x < 0.0f ? SEEDLING_FACING_LEFT : SEEDLING_FACING_RIGHT;
        } else {
            actor->facing = way.y < 0.0f ? SEEDLING_FACING_UP : SEEDLING_FACING_DOWN;
        }
        break;
    }
    case SCENE_STEP_TURN:
        actor->facing = step->facing;
        break;
    case SCENE_STEP_WORK:
        scene->bent = true;
        break;
    case SCENE_STEP_RESTORE:
        break;
    case SCENE_STEP_LOOK:
        scene->camera = scene_target(scene, step);
        break;
    }
}

/* `step` as it is `time` seconds after it began, which may be past its end. */
static void scene_run_step(seedling_scene *scene, const scene_step *step, f32 time) {
    const f32       seconds = scene_step_seconds(scene, step);
    const bool      over = time >= seconds;
    const f32       part = over ? 1.0f : time / seconds;
    seedling_actor *actor = &scene->actors[step->who];
    if (step->type == SCENE_STEP_WALK) {
        actor->position = over ? scene_target(scene, step)
                               : rb_vec2_lerp(actor->from, scene_target(scene, step), part);
        actor->walk_time = over ? 0.0f : time;
    } else if (step->type == SCENE_STEP_WORK) {
        scene->bent = !over;
    } else if (step->type == SCENE_STEP_RESTORE) {
        scene->stall_age = 1.0f - part;
    }
}

static void scene_begin_group(seedling_scene *scene) {
    scene->step_time = 0.0f;
    if (scene->step < SCENE_STEP_COUNT) {
        const u32 end = scene_group_end(scene->step);
        for (u32 i = scene->step; i < end; ++i) {
            scene_begin_step(scene, &SCENE_STEPS[i]);
        }
    }
}

void seedling_scene_start(seedling_scene *scene, const seedling_state *state) {
    RB_ASSERT(scene != NULL && state != NULL);
    const seedling_road *road = &state->ground.road;
    const rb_vec2        start = state->farmer.position;
    /* Without a road, as in a garden of the tests, the elder passes where the farmer is. */
    const rb_vec2 stop = road->to_x > road->from_x ? (rb_vec2){road->stall_x, road->y} : start;
    *scene = (seedling_scene){.stall_age = 1.0f,
                              .camera = {start.x, start.y - SCENE_CAMERA_ABOVE},
                              .line = SEEDLING_LINE_COUNT};
    scene->actors[SEEDLING_ACTOR_FARMER] = (seedling_actor){
        .mark = start, .position = {start.x + SCENE_AWAY, start.y}, .facing = SEEDLING_FACING_LEFT};
    scene->actors[SEEDLING_ACTOR_ELDER] = (seedling_actor){
        .mark = stop, .position = {stop.x - SCENE_AWAY, stop.y}, .facing = SEEDLING_FACING_RIGHT};
    scene_begin_group(scene);
}

bool seedling_scene_update(seedling_scene *scene, f32 dt) {
    RB_ASSERT(scene != NULL);
    if (scene->step >= SCENE_STEP_COUNT) {
        return false;
    }
    scene->time += dt;
    scene->step_time += dt;
    const u32 end = scene_group_end(scene->step);
    bool      over = true;
    for (u32 i = scene->step; i < end; ++i) {
        over = over && scene->step_time >= scene_step_seconds(scene, &SCENE_STEPS[i]);
        scene_run_step(scene, &SCENE_STEPS[i], scene->step_time);
    }
    if (over) {
        scene->step = end;
        scene_begin_group(scene);
    }
    return scene->step < SCENE_STEP_COUNT;
}

/* ============================================================================
 * What is seen of it
 * ========================================================================== */

seedling_people seedling_scene_people(const seedling_scene *scene) {
    RB_ASSERT(scene != NULL);
    const seedling_actor *farmer = &scene->actors[SEEDLING_ACTOR_FARMER];
    const seedling_actor *elder = &scene->actors[SEEDLING_ACTOR_ELDER];
    seedling_people       people = {.farmer = {.position = farmer->position,
                                               .facing = farmer->facing,
                                               .walk_time = farmer->walk_time},
                                    .swing = {.working = scene->bent},
                                    .customer_count = 1};
    /* The first customer of all looks like the elder: seedling_view_customer_pose. */
    people.customers[0] = (seedling_customer){.phase = elder->facing == SEEDLING_FACING_UP
                                                           ? SEEDLING_CUSTOMER_PHASE_LOOKING
                                                           : SEEDLING_CUSTOMER_PHASE_COMING,
                                              .wants = SEEDLING_PLANT_CARROT,
                                              .count = 1,
                                              .x = elder->position.x,
                                              .time = elder->walk_time};
    return people;
}

#define SCENE_DARK_SECONDS 0.9f

f32 seedling_scene_darkness(const seedling_scene *scene) {
    RB_ASSERT(scene != NULL);
    return rb_clamp(1.0f - scene->time / SCENE_DARK_SECONDS, 0.0f, 1.0f);
}

rb_string seedling_scene_words(seedling_line line, const seedling_tuning *tuning,
                               const seedling_texts *texts) {
    static const rb_string KEYS[SEEDLING_LINE_COUNT] = {
        [SEEDLING_LINE_CLOSED] = RB_STRING("story.closed"),
        [SEEDLING_LINE_SLOW] = RB_STRING("story.slow"),
        [SEEDLING_LINE_STAY] = RB_STRING("story.stay"),
        [SEEDLING_LINE_START] = RB_STRING("story.start"),
    };
    RB_ASSERT(line < SEEDLING_LINE_COUNT && tuning != NULL && texts != NULL);
    if (line == SEEDLING_LINE_START) {
        return seedling_text_number(texts, KEYS[line], RB_STRING("count"),
                                    tuning->plants[SEEDLING_PLANT_CARROT].start_seeds);
    }
    return seedling_text(texts, KEYS[line]);
}
