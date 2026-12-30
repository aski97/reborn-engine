/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The scene a new game begins with: a stall shut for years, an elder who still slows down for it,
 * the farmer who stops there to stay. It is a list of steps, one after the other or together: who
 * walks where, what is said, how long it lasts. The rules stand still meanwhile and know nothing of
 * it: it ends with the farmer where they have it, so who skips it plays the same game.
 */
#ifndef SEEDLING_SCENE_H
#define SEEDLING_SCENE_H

#include "seedling_rules.h"
#include "seedling_texts.h"
#include "seedling_view.h"

/* What the scene tells, in its order. */
typedef enum seedling_line {
    SEEDLING_LINE_CLOSED,
    SEEDLING_LINE_SLOW,
    SEEDLING_LINE_STAY,
    SEEDLING_LINE_START,
    SEEDLING_LINE_COUNT, /* none */
} seedling_line;

typedef enum seedling_actor_id {
    SEEDLING_ACTOR_FARMER,
    SEEDLING_ACTOR_ELDER,
    SEEDLING_ACTOR_COUNT,
} seedling_actor_id;

/* Who plays in it. */
typedef struct seedling_actor {
    rb_vec2         mark; /* the point its places in the steps are counted from, world units */
    rb_vec2         position;
    rb_vec2         from; /* where the walk under way began */
    seedling_facing facing;
    f32             walk_time; /* seconds since then; 0: it stands */
} seedling_actor;

typedef struct seedling_scene {
    u32            step;      /* the first of those under way */
    f32            step_time; /* seconds since they began */
    f32            time;      /* since the scene did */
    seedling_actor actors[SEEDLING_ACTOR_COUNT];
    bool           bent;      /* the farmer, over the weeds */
    f32            stall_age; /* seedling_view's */
    rb_vec2        camera;    /* what it looks at, world units */
    seedling_line  line;      /* the one to read now */
} seedling_scene;

/* From its beginning, before the garden of `state`: a new one, the farmer at its start. */
void seedling_scene_start(seedling_scene *scene, const seedling_state *state);

/* Once per step: false when it is over, everything as the garden has it. */
bool seedling_scene_update(seedling_scene *scene, f32 dt);

/* Who is on the road, for seedling_view_draw. */
seedling_people seedling_scene_people(const seedling_scene *scene);

/* How much black covers the garden, from 1 to 0: it opens on it. */
f32 seedling_scene_darkness(const seedling_scene *scene);

/* A line as the player reads it, there and on the story's page; not COUNT. */
rb_string seedling_scene_words(seedling_line line, const seedling_tuning *tuning,
                               const seedling_texts *texts);

#endif /* SEEDLING_SCENE_H */
