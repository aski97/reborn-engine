/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The garden step by step: what is done to a cell, how plants live, who buys, who walks where. */
#include "seedling_rules.h"

#include <math.h>

#include <reborn/core/assert.h>

const rb_vec2 SEEDLING_FEET = {10.0f, 6.0f};

/* ============================================================================
 * The garden's cells
 * ========================================================================== */

/* Where in the array the cell at `spot` is, inside the garden; garden_spot is the way back. */
static u32 garden_index(const seedling_ground *ground, seedling_spot spot) {
    return (u32)spot.y * ground->width + (u32)spot.x;
}

static seedling_spot garden_spot(const seedling_ground *ground, u32 index) {
    return (seedling_spot){(i32)(index % ground->width), (i32)(index / ground->width)};
}

const seedling_cell *seedling_get_cell(const seedling_ground *ground, seedling_spot spot) {
    RB_ASSERT(ground != NULL);
    if (spot.x < 0 || spot.y < 0 || (u32)spot.x >= ground->width || (u32)spot.y >= ground->height) {
        return NULL;
    }
    return &ground->cells[garden_index(ground, spot)];
}

bool seedling_is_solid(const seedling_ground *ground, seedling_spot spot) {
    const seedling_cell *cell = seedling_get_cell(ground, spot);
    return cell == NULL || cell->solid || cell->closed ||
           (cell->obstacle != SEEDLING_OBSTACLE_NONE && cell->obstacle != SEEDLING_OBSTACLE_WEEDS);
}

seedling_condition seedling_get_condition(const seedling_tuning *tuning,
                                          const seedling_cell   *cell) {
    RB_ASSERT(tuning != NULL && cell != NULL);
    if (cell->plant == SEEDLING_PLANT_NONE) {
        return SEEDLING_CONDITION_NONE;
    }
    if (cell->dead) {
        return SEEDLING_CONDITION_DEAD;
    }
    if (cell->grown >= 1.0f) {
        return SEEDLING_CONDITION_RIPE;
    }
    if (cell->dry < tuning->watered_seconds) {
        return SEEDLING_CONDITION_GROWING;
    }
    return cell->dry < tuning->watered_seconds + tuning->thirsty_seconds
               ? SEEDLING_CONDITION_THIRSTY
               : SEEDLING_CONDITION_DYING;
}

/* ============================================================================
 * Obstacles and tools
 * ========================================================================== */

static const seedling_clearing CLEARINGS[SEEDLING_OBSTACLE_COUNT] = {
    [SEEDLING_OBSTACLE_WEEDS] = {SEEDLING_ACTION_PULL, SEEDLING_TOOL_HANDS, 0},
    [SEEDLING_OBSTACLE_TREE] = {SEEDLING_ACTION_CHOP, SEEDLING_TOOL_AXE, 1},
    [SEEDLING_OBSTACLE_STONE] = {SEEDLING_ACTION_BREAK, SEEDLING_TOOL_PICKAXE, 1},
    [SEEDLING_OBSTACLE_TRUNK] = {SEEDLING_ACTION_CHOP, SEEDLING_TOOL_AXE, 2},
    [SEEDLING_OBSTACLE_BOULDER] = {SEEDLING_ACTION_BREAK, SEEDLING_TOOL_PICKAXE, 2},
    [SEEDLING_OBSTACLE_BRAMBLES] = {SEEDLING_ACTION_MOW, SEEDLING_TOOL_SCYTHE, 1},
};

seedling_clearing seedling_obstacle_clearing(seedling_obstacle obstacle) {
    RB_ASSERT(obstacle > SEEDLING_OBSTACLE_NONE && obstacle < SEEDLING_OBSTACLE_COUNT);
    return CLEARINGS[obstacle];
}

u32 seedling_tool_top_level(seedling_tool tool) {
    static const u32 LEVELS[SEEDLING_TOOL_COUNT] = {
        [SEEDLING_TOOL_AXE] = 2, [SEEDLING_TOOL_PICKAXE] = 2, [SEEDLING_TOOL_SCYTHE] = 1};
    RB_ASSERT(tool >= SEEDLING_TOOL_HANDS && tool < SEEDLING_TOOL_COUNT);
    RB_ASSERT(LEVELS[tool] <= SEEDLING_TOOL_LEVEL_MAX);
    return LEVELS[tool];
}

/* ============================================================================
 * Names
 * ========================================================================== */

rb_string seedling_facing_name(seedling_facing facing) {
    switch (facing) {
    case SEEDLING_FACING_DOWN:
        return RB_STRING("down");
    case SEEDLING_FACING_UP:
        return RB_STRING("up");
    case SEEDLING_FACING_LEFT:
        return RB_STRING("left");
    case SEEDLING_FACING_RIGHT:
        return RB_STRING("right");
    }
    return RB_STRING("unknown");
}

rb_string seedling_plant_name(seedling_plant plant) {
    switch (plant) {
    case SEEDLING_PLANT_NONE:
        return RB_STRING("none");
    case SEEDLING_PLANT_CARROT:
        return RB_STRING("carrot");
    case SEEDLING_PLANT_TULIP:
        return RB_STRING("tulip");
    case SEEDLING_PLANT_PUMPKIN:
        return RB_STRING("pumpkin");
    case SEEDLING_PLANT_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

rb_string seedling_condition_name(seedling_condition condition) {
    switch (condition) {
    case SEEDLING_CONDITION_NONE:
        return RB_STRING("none");
    case SEEDLING_CONDITION_GROWING:
        return RB_STRING("growing");
    case SEEDLING_CONDITION_THIRSTY:
        return RB_STRING("thirsty");
    case SEEDLING_CONDITION_DYING:
        return RB_STRING("dying");
    case SEEDLING_CONDITION_DEAD:
        return RB_STRING("dead");
    case SEEDLING_CONDITION_RIPE:
        return RB_STRING("ripe");
    }
    return RB_STRING("unknown");
}

rb_string seedling_action_name(seedling_action_type type) {
    switch (type) {
    case SEEDLING_ACTION_HOE:
        return RB_STRING("hoe");
    case SEEDLING_ACTION_WATER:
        return RB_STRING("water");
    case SEEDLING_ACTION_FILL:
        return RB_STRING("fill");
    case SEEDLING_ACTION_GATHER:
        return RB_STRING("gather");
    case SEEDLING_ACTION_PULL:
        return RB_STRING("pull");
    case SEEDLING_ACTION_CHOP:
        return RB_STRING("chop");
    case SEEDLING_ACTION_BREAK:
        return RB_STRING("break");
    case SEEDLING_ACTION_MOW:
        return RB_STRING("mow");
    case SEEDLING_ACTION_STOCK:
        return RB_STRING("stock");
    case SEEDLING_ACTION_OPEN:
        return RB_STRING("open");
    case SEEDLING_ACTION_CLOSE:
        return RB_STRING("close");
    case SEEDLING_ACTION_PLANT:
        return RB_STRING("plant");
    }
    return RB_STRING("unknown");
}

rb_string seedling_obstacle_name(seedling_obstacle obstacle) {
    switch (obstacle) {
    case SEEDLING_OBSTACLE_NONE:
        return RB_STRING("none");
    case SEEDLING_OBSTACLE_WEEDS:
        return RB_STRING("weeds");
    case SEEDLING_OBSTACLE_TREE:
        return RB_STRING("tree");
    case SEEDLING_OBSTACLE_STONE:
        return RB_STRING("stone");
    case SEEDLING_OBSTACLE_TRUNK:
        return RB_STRING("trunk");
    case SEEDLING_OBSTACLE_BOULDER:
        return RB_STRING("boulder");
    case SEEDLING_OBSTACLE_BRAMBLES:
        return RB_STRING("brambles");
    case SEEDLING_OBSTACLE_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

rb_string seedling_tool_name(seedling_tool tool) {
    switch (tool) {
    case SEEDLING_TOOL_HANDS:
        return RB_STRING("hands");
    case SEEDLING_TOOL_AXE:
        return RB_STRING("axe");
    case SEEDLING_TOOL_PICKAXE:
        return RB_STRING("pickaxe");
    case SEEDLING_TOOL_SCYTHE:
        return RB_STRING("scythe");
    case SEEDLING_TOOL_COUNT:
        break;
    }
    return RB_STRING("unknown");
}

rb_string seedling_lack_name(seedling_lack lack) {
    switch (lack) {
    case SEEDLING_LACK_NONE:
        return RB_STRING("none");
    case SEEDLING_LACK_TOOL:
        return RB_STRING("tool");
    case SEEDLING_LACK_WATER:
        return RB_STRING("water");
    case SEEDLING_LACK_SEEDS:
        return RB_STRING("seeds");
    case SEEDLING_LACK_ROOM:
        return RB_STRING("room");
    case SEEDLING_LACK_LAND:
        return RB_STRING("land");
    case SEEDLING_LACK_LOT:
        return RB_STRING("lot");
    case SEEDLING_LACK_HARVEST:
        return RB_STRING("harvest");
    case SEEDLING_LACK_SHELVES:
        return RB_STRING("shelves");
    }
    return RB_STRING("unknown");
}

rb_string seedling_customer_phase_name(seedling_customer_phase phase) {
    switch (phase) {
    case SEEDLING_CUSTOMER_PHASE_COMING:
        return RB_STRING("coming");
    case SEEDLING_CUSTOMER_PHASE_LOOKING:
        return RB_STRING("looking");
    case SEEDLING_CUSTOMER_PHASE_LEAVING:
        return RB_STRING("leaving");
    }
    return RB_STRING("unknown");
}

rb_string seedling_outcome_name(seedling_outcome outcome) {
    switch (outcome) {
    case SEEDLING_OUTCOME_NONE:
        return RB_STRING("none");
    case SEEDLING_OUTCOME_SERVED:
        return RB_STRING("served");
    case SEEDLING_OUTCOME_MISSED:
        return RB_STRING("missed");
    case SEEDLING_OUTCOME_CLOSED:
        return RB_STRING("closed");
    }
    return RB_STRING("unknown");
}

/* ============================================================================
 * Actions
 * ========================================================================== */

static void event_put(seedling_events *events, seedling_event event) {
    RB_ASSERT(events->count < SEEDLING_MAX_EVENTS);
    events->items[events->count++] = event;
}

static void event_add(seedling_events *events, seedling_event_type type, seedling_spot spot,
                      seedling_plant plant) {
    event_put(events, (seedling_event){.type = type, .spot = spot, .plant = plant});
}

seedling_spot seedling_front_spot(const seedling_farmer *farmer) {
    RB_ASSERT(farmer != NULL);
    seedling_spot spot = {(i32)floorf(farmer->position.x / SEEDLING_CELL),
                          (i32)floorf(farmer->position.y / SEEDLING_CELL)};
    switch (farmer->facing) {
    case SEEDLING_FACING_DOWN:
        spot.y += 1;
        break;
    case SEEDLING_FACING_UP:
        spot.y -= 1;
        break;
    case SEEDLING_FACING_LEFT:
        spot.x -= 1;
        break;
    case SEEDLING_FACING_RIGHT:
        spot.x += 1;
        break;
    }
    return spot;
}

static bool action_is_plant(seedling_plant plant) {
    return plant > SEEDLING_PLANT_NONE && plant < SEEDLING_PLANT_COUNT;
}

bool seedling_is_place_for(const seedling_state *state, seedling_action action) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell =
        seedling_get_cell(&state->ground, seedling_front_spot(&state->farmer));
    if (cell == NULL || cell->closed) {
        return false;
    }
    if (cell->obstacle != SEEDLING_OBSTACLE_NONE) {
        return action.type == CLEARINGS[cell->obstacle].action;
    }
    seedling_condition condition = seedling_get_condition(&state->tuning, cell);
    switch (action.type) {
    case SEEDLING_ACTION_HOE:
        return cell->place == SEEDLING_PLACE_LAND && !cell->solid && !cell->hoed;
    case SEEDLING_ACTION_WATER:
        return condition == SEEDLING_CONDITION_GROWING || condition == SEEDLING_CONDITION_THIRSTY ||
               condition == SEEDLING_CONDITION_DYING;
    case SEEDLING_ACTION_FILL:
        return cell->place == SEEDLING_PLACE_WELL;
    case SEEDLING_ACTION_GATHER:
        return cell->wild || condition == SEEDLING_CONDITION_RIPE ||
               condition == SEEDLING_CONDITION_DEAD;
    case SEEDLING_ACTION_PLANT:
        return cell->hoed && condition == SEEDLING_CONDITION_NONE && action_is_plant(action.plant);
    case SEEDLING_ACTION_STOCK:
        return cell->place == SEEDLING_PLACE_STALL;
    case SEEDLING_ACTION_OPEN:
        return cell->place == SEEDLING_PLACE_STALL && !state->stall_open;
    case SEEDLING_ACTION_CLOSE:
        return cell->place == SEEDLING_PLACE_STALL && state->stall_open;
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_CHOP:
    case SEEDLING_ACTION_BREAK:
    case SEEDLING_ACTION_MOW:
        break; /* no obstacle to clear */
    }
    return false;
}

seedling_obstacle seedling_front_obstacle(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell =
        seedling_get_cell(&state->ground, seedling_front_spot(&state->farmer));
    return cell != NULL ? cell->obstacle : SEEDLING_OBSTACLE_NONE;
}

static u32 plants_sum(const u32 counts[SEEDLING_PLANT_COUNT]) {
    u32 sum = 0;
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        sum += counts[plant];
    }
    return sum;
}

u32 seedling_count_shelved(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    return plants_sum(state->shelves);
}

seedling_lack seedling_get_lack(const seedling_state *state, seedling_action action) {
    if (!seedling_is_place_for(state, action)) {
        return SEEDLING_LACK_NONE;
    }
    seedling_obstacle obstacle = seedling_front_obstacle(state);
    if (obstacle != SEEDLING_OBSTACLE_NONE) {
        const seedling_clearing *clearing = &CLEARINGS[obstacle];
        return state->tools[clearing->tool] < clearing->level ? SEEDLING_LACK_TOOL
                                                              : SEEDLING_LACK_NONE;
    }
    if (action.type == SEEDLING_ACTION_WATER && state->water == 0) {
        return SEEDLING_LACK_WATER;
    }
    if (action.type == SEEDLING_ACTION_PLANT && state->seeds[action.plant] == 0) {
        return SEEDLING_LACK_SEEDS;
    }
    if (action.type == SEEDLING_ACTION_STOCK && plants_sum(state->harvest) == 0) {
        return SEEDLING_LACK_HARVEST;
    }
    if (action.type == SEEDLING_ACTION_OPEN && seedling_count_shelved(state) == 0) {
        return SEEDLING_LACK_HARVEST;
    }
    return SEEDLING_LACK_NONE;
}

/* Ground, or trees, that would be worked if it were the farmer's: not a wall, not the stall. */
static bool action_is_on_others_land(const seedling_cell *cell) {
    bool ground = !cell->solid &&
                  (cell->place == SEEDLING_PLACE_NONE || cell->place == SEEDLING_PLACE_MEADOW);
    return ground || cell->place == SEEDLING_PLACE_WOOD;
}

seedling_lack seedling_get_refusal(const seedling_state *state, seedling_action action) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell =
        seedling_get_cell(&state->ground, seedling_front_spot(&state->farmer));
    if (cell == NULL) {
        return SEEDLING_LACK_NONE;
    }
    if (cell->closed) {
        return SEEDLING_LACK_LOT;
    }
    if (action.type == SEEDLING_ACTION_HOE && action_is_on_others_land(cell)) {
        return SEEDLING_LACK_LAND;
    }
    if (action.type == SEEDLING_ACTION_FILL && seedling_is_place_for(state, action) &&
        state->water >= state->tuning.can_doses) {
        return SEEDLING_LACK_ROOM;
    }
    if (action.type == SEEDLING_ACTION_STOCK && seedling_is_place_for(state, action) &&
        seedling_count_shelved(state) >= state->tuning.shelf_room) {
        return SEEDLING_LACK_SHELVES;
    }
    return seedling_get_lack(state, action);
}

bool seedling_can_act(const seedling_state *state, seedling_action action) {
    return seedling_is_place_for(state, action) &&
           seedling_get_refusal(state, action) == SEEDLING_LACK_NONE;
}

/* What is taken leaves the soil hoed, ready for another seed. */
static void action_gather(seedling_state *state, seedling_cell *cell, seedling_spot spot,
                          seedling_events *events) {
    if (cell->wild) {
        cell->wild = false;
        state->seeds[SEEDLING_PLANT_CARROT] += 1;
        event_add(events, SEEDLING_EVENT_FOUND, spot, SEEDLING_PLANT_CARROT);
        return;
    }
    if (!cell->dead) {
        state->harvest[cell->plant] += 1;
    }
    event_add(events, cell->dead ? SEEDLING_EVENT_REMOVED : SEEDLING_EVENT_HARVESTED, spot,
              cell->plant);
    cell->plant = SEEDLING_PLANT_NONE;
    cell->dead = false;
    cell->grown = 0.0f;
    cell->dry = 0.0f;
}

/* A piece of each kind in turn, so that there is some of everything when not all fits. */
static void action_stock(seedling_state *state) {
    u32  shelved = seedling_count_shelved(state);
    bool moved = true;
    while (moved) {
        moved = false;
        for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
            if (state->harvest[plant] > 0 && shelved < state->tuning.shelf_room) {
                state->harvest[plant] -= 1;
                state->shelves[plant] += 1;
                ++shelved;
                moved = true;
            }
        }
    }
}

/* What the action does, to a cell that takes it. */
static void action_run(seedling_state *state, seedling_action action, seedling_events *events) {
    seedling_ground *ground = &state->ground;
    seedling_spot    spot = seedling_front_spot(&state->farmer);
    seedling_cell   *cell = &ground->cells[garden_index(ground, spot)];
    switch (action.type) {
    case SEEDLING_ACTION_HOE:
        cell->hoed = true;
        event_add(events, SEEDLING_EVENT_HOED, spot, SEEDLING_PLANT_NONE);
        break;
    case SEEDLING_ACTION_WATER:
        state->water -= 1;
        cell->dry = 0.0f;
        event_add(events, SEEDLING_EVENT_WATERED, spot, cell->plant);
        break;
    case SEEDLING_ACTION_FILL:
        state->water = state->tuning.can_doses;
        event_add(events, SEEDLING_EVENT_FILLED, spot, SEEDLING_PLANT_NONE);
        break;
    case SEEDLING_ACTION_GATHER:
        action_gather(state, cell, spot, events);
        break;
    case SEEDLING_ACTION_PLANT:
        state->seeds[action.plant] -= 1;
        cell->plant = action.plant;
        cell->grown = 0.0f;
        cell->dry = state->tuning.watered_seconds; /* in dry soil: thirsty at once */
        event_add(events, SEEDLING_EVENT_PLANTED, spot, action.plant);
        break;
    case SEEDLING_ACTION_STOCK:
        action_stock(state);
        event_add(events, SEEDLING_EVENT_STOCKED, spot, SEEDLING_PLANT_NONE);
        break;
    case SEEDLING_ACTION_OPEN:
        state->stall_open = true;
        event_add(events, SEEDLING_EVENT_OPENED, spot, SEEDLING_PLANT_NONE);
        break;
    case SEEDLING_ACTION_CLOSE:
        state->stall_open = false;
        event_add(events, SEEDLING_EVENT_CLOSED, spot, SEEDLING_PLANT_NONE);
        break;
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_CHOP:
    case SEEDLING_ACTION_BREAK:
    case SEEDLING_ACTION_MOW:
        event_put(events, (seedling_event){.type = SEEDLING_EVENT_CLEARED,
                                           .spot = spot,
                                           .obstacle = cell->obstacle});
        cell->obstacle = SEEDLING_OBSTACLE_NONE;
        break;
    }
}

/* ============================================================================
 * Jobs
 * ========================================================================== */

f32 seedling_job_seconds(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    if (!state->job.active) {
        return 0.0f;
    }
    /* The job's cell stays in front of the farmer until the end. */
    seedling_obstacle obstacle = seedling_front_obstacle(state);
    return obstacle != SEEDLING_OBSTACLE_NONE ? state->tuning.clear_seconds[obstacle]
                                              : state->tuning.job_seconds[state->job.action.type];
}

f32 seedling_job_progress(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    f32 seconds = seedling_job_seconds(state);
    return seconds > 0.0f ? rb_clamp(state->job.time / seconds, 0.0f, 1.0f) : 0.0f;
}

static void job_advance(seedling_state *state, f32 dt, seedling_events *events) {
    seedling_job *job = &state->job;
    job->time += dt;
    if (job->time >= seedling_job_seconds(state)) {
        job->active = false;
        job->done = true;
        action_run(state, job->action, events);
    }
}

/* One that takes no time is done here, so another of the same step can follow it. */
static void job_begin(seedling_state *state, seedling_action action, seedling_events *events) {
    if (state->job.active) {
        return;
    }
    seedling_lack lack = seedling_get_refusal(state, action);
    if (lack != SEEDLING_LACK_NONE) {
        event_put(events, (seedling_event){.type = SEEDLING_EVENT_REFUSED,
                                           .spot = seedling_front_spot(&state->farmer),
                                           .plant = action.plant,
                                           .obstacle = seedling_front_obstacle(state),
                                           .lack = lack});
        return;
    }
    if (!seedling_can_act(state, action)) {
        return;
    }
    state->job = (seedling_job){.active = true, .action = action};
    job_advance(state, 0.0f, events);
}

static void job_step(seedling_state *state, f32 dt, seedling_events *events) {
    seedling_job *job = &state->job;
    if (!job->active) {
        return;
    }
    /* The garden goes on meanwhile: a plant may ripen or die under the water. */
    if (!seedling_can_act(state, job->action)) {
        job->active = false;
        return;
    }
    job_advance(state, dt, events);
}

/* ============================================================================
 * Time
 * ========================================================================== */

static void time_grow(const seedling_tuning *tuning, seedling_cell *cell, seedling_spot spot,
                      f32 dt, seedling_events *events) {
    seedling_condition condition = seedling_get_condition(tuning, cell);
    if (condition == SEEDLING_CONDITION_NONE || condition == SEEDLING_CONDITION_DEAD ||
        condition == SEEDLING_CONDITION_RIPE) {
        return;
    }
    if (condition == SEEDLING_CONDITION_GROWING) {
        /* The part of the step in which the water lasts, however long the step. */
        f32 left = tuning->watered_seconds - cell->dry;
        cell->grown += (dt < left ? dt : left) / tuning->plants[cell->plant].grow_seconds;
    }
    cell->dry += dt;
    if (cell->grown >= 1.0f) {
        cell->grown = 1.0f;
        event_add(events, SEEDLING_EVENT_RIPENED, spot, cell->plant);
    } else if (cell->dry >=
               tuning->watered_seconds + tuning->thirsty_seconds + tuning->dying_seconds) {
        cell->dead = true;
        event_add(events, SEEDLING_EVENT_DIED, spot, cell->plant);
    }
}

/* Where wild seeds could be. */
static bool time_is_wild_place(const seedling_cell *cell) {
    return cell->place == SEEDLING_PLACE_MEADOW && !cell->solid && !cell->wild &&
           cell->obstacle == SEEDLING_OBSTACLE_NONE;
}

/* One more seed in the meadow, on any of its free cells with the same chance. */
static void time_wild(seedling_state *state, f32 dt, seedling_events *events) {
    seedling_ground *ground = &state->ground;
    u32              cells = ground->width * ground->height;
    state->wild_time += dt;
    if (state->wild_time < state->tuning.wild_seconds) {
        return;
    }
    state->wild_time = 0.0f;
    u32 there = 0;
    u32 room = 0;
    for (u32 i = 0; i < cells; ++i) {
        there += ground->cells[i].wild ? 1u : 0u;
        room += time_is_wild_place(&ground->cells[i]) ? 1u : 0u;
    }
    if (there >= state->tuning.wild_most || room == 0) {
        return;
    }
    u32 chosen = rb_rng_range_u32(&state->rng, 0, room);
    for (u32 i = 0; i < cells; ++i) {
        if (time_is_wild_place(&ground->cells[i]) && chosen-- == 0) {
            ground->cells[i].wild = true;
            event_add(events, SEEDLING_EVENT_APPEARED, garden_spot(ground, i),
                      SEEDLING_PLANT_CARROT);
            return;
        }
    }
}

/* ============================================================================
 * Customers
 * ========================================================================== */

/* One more, now and then, who wants a plant among those unlocked. */
static void customer_come(seedling_state *state, f32 dt) {
    const seedling_road *road = &state->ground.road;
    if (road->to_x <= road->from_x) {
        return;
    }
    state->customer_time += dt;
    if (state->customer_time < (state->stall_open ? state->tuning.customer_seconds
                                                  : state->tuning.customer_closed_seconds)) {
        return;
    }
    state->customer_time = 0.0f;
    u32 wanted[SEEDLING_PLANT_COUNT] = {0};
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        wanted[plant] = state->unlocked[plant] ? state->tuning.plants[plant].wanted : 0;
    }
    if (state->customer_count == SEEDLING_MAX_CUSTOMERS || plants_sum(wanted) == 0) {
        return;
    }
    state->customers[state->customer_count++] =
        (seedling_customer){.id = state->next_customer_id++,
                            .wants = (seedling_plant)rb_rng_pick_weighted(
                                &state->customer_rng, wanted, SEEDLING_PLANT_COUNT),
                            .x = road->from_x};
}

/* The piece wanted for its price, or nothing: no other will do. With the last, the stall closes. */
static void customer_buy(seedling_state *state, seedling_customer *customer,
                         seedling_events *events) {
    seedling_spot spot = {(i32)floorf(customer->x / SEEDLING_CELL),
                          (i32)floorf(state->ground.road.y / SEEDLING_CELL)};
    if (!state->stall_open) {
        customer->outcome = SEEDLING_OUTCOME_CLOSED;
        event_add(events, SEEDLING_EVENT_PASSED, spot, SEEDLING_PLANT_NONE);
        return;
    }
    if (state->shelves[customer->wants] == 0) {
        customer->outcome = SEEDLING_OUTCOME_MISSED;
        event_add(events, SEEDLING_EVENT_MISSED, spot, customer->wants);
        return;
    }
    customer->outcome = SEEDLING_OUTCOME_SERVED;
    state->shelves[customer->wants] -= 1;
    state->money += state->tuning.plants[customer->wants].price;
    event_add(events, SEEDLING_EVENT_SOLD, spot, customer->wants);
    if (seedling_count_shelved(state) == 0) {
        state->stall_open = false;
        event_add(events, SEEDLING_EVENT_CLOSED, spot, SEEDLING_PLANT_NONE);
    }
}

/* False when the customer is gone, at the end of the road. */
static bool customer_step(seedling_state *state, seedling_customer *customer, f32 dt,
                          seedling_events *events) {
    const seedling_road *road = &state->ground.road;
    f32                  way = state->tuning.customer_speed * dt;
    customer->time += dt;
    switch (customer->phase) {
    case SEEDLING_CUSTOMER_PHASE_COMING:
        customer->x += way;
        if (customer->x >= road->stall_x) {
            customer->x = road->stall_x;
            customer->phase = SEEDLING_CUSTOMER_PHASE_LOOKING;
            customer->time = 0.0f;
        }
        break;
    case SEEDLING_CUSTOMER_PHASE_LOOKING:
        if (customer->time >= state->tuning.customer_look_seconds) {
            customer_buy(state, customer, events);
            customer->phase = SEEDLING_CUSTOMER_PHASE_LEAVING;
            customer->time = 0.0f;
        }
        break;
    case SEEDLING_CUSTOMER_PHASE_LEAVING:
        customer->x += way;
        break;
    }
    return customer->x < road->to_x;
}

static void customers_step(seedling_state *state, f32 dt, seedling_events *events) {
    customer_come(state, dt);
    u32 kept = 0;
    for (u32 i = 0; i < state->customer_count; ++i) {
        seedling_customer customer = state->customers[i];
        if (customer_step(state, &customer, dt, events)) {
            state->customers[kept++] = customer;
        }
    }
    state->customer_count = kept;
}

/* ============================================================================
 * Walking
 * ========================================================================== */

/* The feet's box along one axis: its middle and half its size. */
typedef struct walk_span {
    f32 center;
    f32 half;
} walk_span;

/* Whether something is solid in line `line` where the feet are on the other axis. */
static bool walk_is_blocked(const seedling_ground *ground, bool horizontal, i32 line,
                            walk_span across) {
    i32 first = (i32)floorf((across.center - across.half) / SEEDLING_CELL);
    i32 last = (i32)ceilf((across.center + across.half) / SEEDLING_CELL) - 1;
    for (i32 other = first; other <= last; ++other) {
        seedling_spot spot =
            horizontal ? (seedling_spot){line, other} : (seedling_spot){other, line};
        if (seedling_is_solid(ground, spot)) {
            return true;
        }
    }
    return false;
}

/*
 * Where the middle of `along` gets with a step of `distance`: up to the edge of
 * the first solid cell. Only the lines of cells the feet enter are looked at,
 * each of them: a long step does not jump over a fence, and who stands inside
 * something solid can leave it.
 */
static f32 walk_axis(const seedling_ground *ground, bool horizontal, walk_span along,
                     walk_span across, f32 distance) {
    if (distance > 0.0f) {
        f32 edge = along.center + along.half;
        for (i32 line = (i32)ceilf(edge / SEEDLING_CELL);
             (f32)line * SEEDLING_CELL < edge + distance; ++line) {
            if (walk_is_blocked(ground, horizontal, line, across)) {
                return (f32)line * SEEDLING_CELL - along.half;
            }
        }
    } else if (distance < 0.0f) {
        f32 edge = along.center - along.half;
        for (i32 line = (i32)floorf(edge / SEEDLING_CELL) - 1;
             (f32)(line + 1) * SEEDLING_CELL > edge + distance; --line) {
            if (walk_is_blocked(ground, horizontal, line, across)) {
                return (f32)(line + 1) * SEEDLING_CELL + along.half;
            }
        }
    }
    return along.center + distance;
}

/*
 * Turning to a diagonal keeps the way the farmer already faces, when it is one
 * of the two: walking right, adding up does not turn it.
 */
static seedling_facing walk_facing(seedling_facing facing, rb_vec2 walk) {
    bool kept = (facing == SEEDLING_FACING_RIGHT && walk.x > 0.0f) ||
                (facing == SEEDLING_FACING_LEFT && walk.x < 0.0f) ||
                (facing == SEEDLING_FACING_DOWN && walk.y > 0.0f) ||
                (facing == SEEDLING_FACING_UP && walk.y < 0.0f);
    if (kept) {
        return facing;
    }
    if (walk.x != 0.0f) {
        return walk.x > 0.0f ? SEEDLING_FACING_RIGHT : SEEDLING_FACING_LEFT;
    }
    if (walk.y != 0.0f) {
        return walk.y > 0.0f ? SEEDLING_FACING_DOWN : SEEDLING_FACING_UP;
    }
    return facing;
}

static void walk_step(seedling_state *state, const seedling_controls *controls, f32 dt) {
    seedling_farmer *farmer = &state->farmer;
    rb_vec2          walk = controls->walk;
    if (rb_vec2_length(walk) > 1.0f) {
        walk = rb_vec2_normalize(walk);
    }
    farmer->facing = walk_facing(farmer->facing, walk);

    /* An axis at a time: what stops one leaves the other, and the farmer slides along a wall. */
    rb_vec2 way = rb_vec2_scale(walk, state->tuning.walk_speed * dt);
    rb_vec2 before = farmer->position;
    rb_vec2 half = rb_vec2_scale(SEEDLING_FEET, 0.5f);
    farmer->position.x = walk_axis(&state->ground, true, (walk_span){before.x, half.x},
                                   (walk_span){before.y, half.y}, way.x);
    farmer->position.y = walk_axis(&state->ground, false, (walk_span){before.y, half.y},
                                   (walk_span){farmer->position.x, half.x}, way.y);
    bool moved = farmer->position.x != before.x || farmer->position.y != before.y;
    farmer->walk_time = moved ? farmer->walk_time + dt : 0.0f;
}

/* ============================================================================
 * The game
 * ========================================================================== */

void seedling_start(seedling_state *state, const seedling_tuning *tuning,
                    const seedling_ground *ground, rb_vec2 start, u64 seed) {
    RB_ASSERT(state != NULL && tuning != NULL && ground != NULL);
    RB_ASSERT(ground->width * ground->height <= SEEDLING_MAX_CELLS);
    *state = (seedling_state){
        .tuning = *tuning,
        .ground = *ground,
        .farmer = {.position = start, .facing = SEEDLING_FACING_DOWN},
        .water = tuning->can_doses,
        .rng = rb_rng_make(seed),
        .customer_rng = rb_rng_make(~seed), /* the same seed would draw the same numbers */
        /* The first passes in half the time: the player learns early that people do. */
        .customer_time = tuning->customer_closed_seconds * 0.5f,
    };
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        state->seeds[plant] = tuning->plants[plant].start_seeds;
        state->unlocked[plant] = plant == SEEDLING_PLANT_CARROT || state->seeds[plant] > 0;
    }
}

void seedling_retune(seedling_state *state, const seedling_tuning *tuning) {
    RB_ASSERT(state != NULL && tuning != NULL);
    /* Water that lasts longer would reach plants whose water was over: none is given for free. */
    seedling_ground *ground = &state->ground;
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        seedling_cell     *cell = &ground->cells[i];
        seedling_condition condition = seedling_get_condition(&state->tuning, cell);
        bool               needs_water =
            condition == SEEDLING_CONDITION_THIRSTY || condition == SEEDLING_CONDITION_DYING;
        if (needs_water && cell->dry < tuning->watered_seconds) {
            cell->dry = tuning->watered_seconds;
        }
    }
    state->tuning = *tuning;
    if (state->water > tuning->can_doses) {
        state->water = tuning->can_doses;
    }
}

bool seedling_give(seedling_state *state, seedling_plant plant, u32 seeds, u32 harvest) {
    RB_ASSERT(state != NULL && action_is_plant(plant));
    /* All kinds together: they are summed to know whether there is anything to sell. */
    if (seeds > UINT32_MAX - plants_sum(state->seeds) ||
        harvest > UINT32_MAX - plants_sum(state->harvest)) {
        return false;
    }
    state->seeds[plant] += seeds;
    state->harvest[plant] += harvest;
    state->unlocked[plant] = true;
    return true;
}

void seedling_step(seedling_state *state, const seedling_action *actions, u32 count,
                   const seedling_controls *controls, f32 dt, seedling_events *events) {
    RB_ASSERT(state != NULL && controls != NULL && events != NULL);
    RB_ASSERT(count <= SEEDLING_MAX_ACTIONS && (actions != NULL || count == 0));
    events->count = 0;
    if (controls->pressed) {
        /* Before the actions: a job that begins with the press is not left for it. */
        state->job.active = false;
    }
    for (u32 i = 0; i < count; ++i) {
        job_begin(state, actions[i], events);
    }
    job_step(state, dt, events);
    seedling_ground *ground = &state->ground;
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        time_grow(&state->tuning, &ground->cells[i], garden_spot(ground, i), dt, events);
    }
    time_wild(state, dt, events);
    customers_step(state, dt, events);
    if (state->job.active) {
        state->farmer.walk_time = 0.0f;
    } else {
        walk_step(state, controls, dt);
    }
}
