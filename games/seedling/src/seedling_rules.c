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
           cell->building == SEEDLING_BUILDING_WELL ||
           (cell->obstacle != SEEDLING_OBSTACLE_NONE && cell->obstacle != SEEDLING_OBSTACLE_WEEDS);
}

/* Rounded down for what is above or at the left too. */
static i32 lot_divide(i32 cells, i32 size) {
    return cells >= 0 ? cells / size : -((size - 1 - cells) / size);
}

seedling_spot seedling_lot_at(const seedling_ground *ground, seedling_spot spot) {
    RB_ASSERT(ground != NULL && ground->land.width > 0 && ground->land.height > 0);
    return (seedling_spot){lot_divide(spot.x - ground->land.first.x, ground->land.width),
                           lot_divide(spot.y - ground->land.first.y, ground->land.height)};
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

/* When a condition begins and ends, in seconds since the watering; false for one that does not
 * pass. */
static bool condition_span(const seedling_tuning *tuning, seedling_condition condition, f32 *from,
                           f32 *to) {
    const f32 thirsty = tuning->watered_seconds;
    const f32 dying = thirsty + tuning->thirsty_seconds;
    switch (condition) {
    case SEEDLING_CONDITION_GROWING:
        *from = 0.0f;
        *to = thirsty;
        return true;
    case SEEDLING_CONDITION_THIRSTY:
        *from = thirsty;
        *to = dying;
        return true;
    case SEEDLING_CONDITION_DYING:
        *from = dying;
        *to = dying + tuning->dying_seconds;
        return true;
    case SEEDLING_CONDITION_NONE:
    case SEEDLING_CONDITION_DEAD:
    case SEEDLING_CONDITION_RIPE:
        break;
    }
    return false;
}

f32 seedling_get_condition_part(const seedling_tuning *tuning, const seedling_cell *cell) {
    f32 from;
    f32 to;
    if (!condition_span(tuning, seedling_get_condition(tuning, cell), &from, &to) || to <= from) {
        return 0.0f;
    }
    return rb_clamp((cell->dry - from) / (to - from), 0.0f, 1.0f);
}

void seedling_set_condition(const seedling_tuning *tuning, seedling_cell *cell,
                            seedling_condition condition, f32 part) {
    RB_ASSERT(tuning != NULL && cell != NULL && cell->plant != SEEDLING_PLANT_NONE);
    RB_ASSERT(condition != SEEDLING_CONDITION_NONE);
    f32 from;
    f32 to;
    cell->dead = condition == SEEDLING_CONDITION_DEAD;
    if (condition == SEEDLING_CONDITION_RIPE) {
        cell->grown = 1.0f;
    }
    if (condition_span(tuning, condition, &from, &to)) {
        /* Just before the end at the most: there the next condition has begun. */
        f32 dry = rb_lerp(from, to, rb_clamp(part, 0.0f, 1.0f));
        cell->dry = fmaxf(fminf(dry, nextafterf(to, 0.0f)), from);
    }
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
    static const u32 LEVELS[SEEDLING_TOOL_COUNT] = {[SEEDLING_TOOL_CAN] = 3,
                                                    [SEEDLING_TOOL_AXE] = 2,
                                                    [SEEDLING_TOOL_PICKAXE] = 2,
                                                    [SEEDLING_TOOL_SCYTHE] = 1};
    RB_ASSERT(tool >= SEEDLING_TOOL_HANDS && tool < SEEDLING_TOOL_COUNT);
    RB_ASSERT(LEVELS[tool] <= SEEDLING_TOOL_LEVEL_MAX);
    return LEVELS[tool];
}

/* ============================================================================
 * Buildings
 * ========================================================================== */

/* Where the can is filled, and what a sprinkler takes its water from. */
static bool building_is_water(const seedling_cell *cell) {
    return cell->place == SEEDLING_PLACE_WELL || cell->building == SEEDLING_BUILDING_WELL;
}

bool seedling_has_water_near(const seedling_state *state, seedling_spot spot) {
    RB_ASSERT(state != NULL);
    const i32 reach = (i32)state->tuning.sprinkler_reach;
    for (i32 y = spot.y - reach; y <= spot.y + reach; ++y) {
        for (i32 x = spot.x - reach; x <= spot.x + reach; ++x) {
            const seedling_cell *cell = seedling_get_cell(&state->ground, (seedling_spot){x, y});
            if (cell != NULL && !cell->closed && building_is_water(cell)) {
                return true;
            }
        }
    }
    return false;
}

u32 seedling_get_sprinkled(const seedling_ground *ground, seedling_spot spot,
                           seedling_spot out[SEEDLING_MAX_SPRINKLED]) {
    RB_ASSERT(ground != NULL && out != NULL);
    u32 count = 0;
    for (i32 y = spot.y - 1; y <= spot.y + 1; ++y) {
        for (i32 x = spot.x - 1; x <= spot.x + 1; ++x) {
            const seedling_cell *cell = seedling_get_cell(ground, (seedling_spot){x, y});
            if (cell != NULL && !cell->closed && (x != spot.x || y != spot.y)) {
                out[count++] = (seedling_spot){x, y};
            }
        }
    }
    return count;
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

static seedling_spot front_ahead(const seedling_farmer *farmer) {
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

/* What is gone to, to use it: the stall, the shop, a well. */
static bool front_is_used(const seedling_cell *cell) {
    return cell != NULL && !cell->closed &&
           (cell->place == SEEDLING_PLACE_STALL || cell->place == SEEDLING_PLACE_SHOP ||
            building_is_water(cell));
}

/* Whether there is, or could be, something to do there. */
static bool front_is_worked(const seedling_cell *cell) {
    return cell != NULL && (cell->closed || cell->wild || cell->place == SEEDLING_PLACE_LAND ||
                            cell->obstacle != SEEDLING_OBSTACLE_NONE ||
                            cell->building != SEEDLING_BUILDING_NONE || front_is_used(cell));
}

/* Nearer than this to a cell's edge, in units, the feet touch it. */
#define FRONT_TOUCH 1.0f

/* From the feet to the edge of the cell ahead. */
static f32 front_gap(const seedling_farmer *farmer, seedling_spot ahead) {
    const rb_vec2 at = farmer->position;
    const rb_vec2 half = rb_vec2_scale(SEEDLING_FEET, 0.5f);
    switch (farmer->facing) {
    case SEEDLING_FACING_DOWN:
        return (f32)ahead.y * SEEDLING_CELL - (at.y + half.y);
    case SEEDLING_FACING_UP:
        return at.y - half.y - (f32)(ahead.y + 1) * SEEDLING_CELL;
    case SEEDLING_FACING_LEFT:
        return at.x - half.x - (f32)(ahead.x + 1) * SEEDLING_CELL;
    case SEEDLING_FACING_RIGHT:
        break;
    }
    return (f32)ahead.x * SEEDLING_CELL - (at.x + half.x);
}

/* The cell beside the one ahead that a side of the feet is before too; `ahead` when none is. */
static seedling_spot front_beside(const seedling_farmer *farmer, seedling_spot ahead) {
    const bool upright =
        farmer->facing == SEEDLING_FACING_LEFT || farmer->facing == SEEDLING_FACING_RIGHT;
    const f32 center = upright ? farmer->position.y : farmer->position.x;
    const f32 half = (upright ? SEEDLING_FEET.y : SEEDLING_FEET.x) * 0.5f;
    const i32 cell = (i32)floorf(center / SEEDLING_CELL);
    i32       side = 0; /* one at the most: the feet are narrower than a cell */
    if ((i32)floorf((center - half) / SEEDLING_CELL) < cell) {
        side = -1;
    } else if ((i32)ceilf((center + half) / SEEDLING_CELL) - 1 > cell) {
        side = 1;
    }
    return (seedling_spot){ahead.x + (upright ? 0 : side), ahead.y + (upright ? side : 0)};
}

seedling_spot seedling_front_spot(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    const seedling_spot ahead = front_ahead(&state->farmer);
    if (front_is_worked(seedling_get_cell(&state->ground, ahead)) ||
        front_gap(&state->farmer, ahead) > FRONT_TOUCH) {
        return ahead;
    }
    const seedling_spot beside = front_beside(&state->farmer, ahead);
    return front_is_used(seedling_get_cell(&state->ground, beside)) ? beside : ahead;
}

static const seedling_cell *action_front_cell(const seedling_state *state) {
    return seedling_get_cell(&state->ground, seedling_front_spot(state));
}

/* What more there is, never over the most: what is over is lost. */
static void count_add(u32 *count, u32 more) {
    *count = more < SEEDLING_MOST - *count ? *count + more : SEEDLING_MOST;
}

bool seedling_is_plant(seedling_plant plant) {
    return plant > SEEDLING_PLANT_NONE && plant < SEEDLING_PLANT_COUNT;
}

bool seedling_is_building(seedling_building building) {
    return building > SEEDLING_BUILDING_NONE && building < SEEDLING_BUILDING_COUNT;
}

/* Hoed soil with nothing in it, not even a dead plant. */
static bool action_is_free(const seedling_cell *cell) {
    return cell->hoed && cell->plant == SEEDLING_PLANT_NONE &&
           cell->building == SEEDLING_BUILDING_NONE;
}

/* It stands still until it is watered: a drop is over it. */
static bool action_is_thirsty(const seedling_tuning *tuning, const seedling_cell *cell) {
    seedling_condition condition = seedling_get_condition(tuning, cell);
    return condition == SEEDLING_CONDITION_THIRSTY || condition == SEEDLING_CONDITION_DYING;
}

/*
 * A living plant that is not ripe. A sprinkler starts its time again even while it is wet, the can
 * only when it is thirsty.
 */
static bool action_drinks(const seedling_tuning *tuning, const seedling_cell *cell) {
    return action_is_thirsty(tuning, cell) ||
           seedling_get_condition(tuning, cell) == SEEDLING_CONDITION_GROWING;
}

bool seedling_is_place_for(const seedling_state *state, seedling_action action) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell = action_front_cell(state);
    if (cell == NULL) {
        return false;
    }
    if (cell->closed) {
        return action.type == SEEDLING_ACTION_BUY; /* whatever stands behind the fence */
    }
    if (cell->obstacle != SEEDLING_OBSTACLE_NONE) {
        return action.type == CLEARINGS[cell->obstacle].action;
    }
    seedling_condition condition = seedling_get_condition(&state->tuning, cell);
    switch (action.type) {
    case SEEDLING_ACTION_HOE:
        return cell->place == SEEDLING_PLACE_LAND && !cell->solid && !cell->hoed;
    case SEEDLING_ACTION_WATER:
        return action_drinks(&state->tuning, cell);
    case SEEDLING_ACTION_FILL:
        return building_is_water(cell);
    case SEEDLING_ACTION_GATHER:
        return cell->wild || condition == SEEDLING_CONDITION_RIPE ||
               condition == SEEDLING_CONDITION_DEAD;
    case SEEDLING_ACTION_PLANT:
        return action_is_free(cell) && seedling_is_plant(action.plant);
    case SEEDLING_ACTION_BUILD:
        return action_is_free(cell) && seedling_is_building(action.building) &&
               state->buildings[action.building] > 0;
    case SEEDLING_ACTION_TAKE:
        return cell->building != SEEDLING_BUILDING_NONE;
    case SEEDLING_ACTION_BUY:
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_CHOP:
    case SEEDLING_ACTION_BREAK:
    case SEEDLING_ACTION_MOW:
        break; /* no lot for sale, no obstacle to clear */
    }
    return false;
}

seedling_place seedling_front_place(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell = action_front_cell(state);
    return cell != NULL ? cell->place : SEEDLING_PLACE_NONE;
}

seedling_obstacle seedling_front_obstacle(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell = action_front_cell(state);
    return cell != NULL ? cell->obstacle : SEEDLING_OBSTACLE_NONE;
}

u32 seedling_next_tool_level(const seedling_state *state, seedling_obstacle obstacle) {
    RB_ASSERT(state != NULL && obstacle > SEEDLING_OBSTACLE_NONE &&
              obstacle < SEEDLING_OBSTACLE_COUNT);
    const seedling_clearing *clearing = &CLEARINGS[obstacle];
    const u32                next = state->tools[clearing->tool] + 1;
    return next < clearing->level ? next : clearing->level;
}

u32 seedling_count_plants(const u32 counts[SEEDLING_PLANT_COUNT]) {
    RB_ASSERT(counts != NULL);
    u32 sum = 0;
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        sum += counts[plant];
    }
    return sum;
}

u32 seedling_count_shelved(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    return seedling_count_plants(state->shelves);
}

u32 seedling_shelf_room(const seedling_state *state) {
    RB_ASSERT(state != NULL && state->stall_level < SEEDLING_STALL_LEVELS);
    return state->tuning.stall[state->stall_level].shelf_room;
}

u32 seedling_can_room(const seedling_state *state) {
    RB_ASSERT(state != NULL && state->tools[SEEDLING_TOOL_CAN] > 0);
    return state->tuning.can_doses[state->tools[SEEDLING_TOOL_CAN] - 1];
}

u32 seedling_can_width(u32 level) {
    RB_ASSERT(level > 0 && level <= SEEDLING_TOOL_LEVEL_MAX);
    return 2 * level - 1; /* one more on each side */
}

/* The thirsty ones a watering reaches, `most` of them at the most, whatever is in the can. */
static u32 action_find_thirsty(const seedling_state *state, u32 most,
                               seedling_spot out[SEEDLING_MAX_WATERED]) {
    const seedling_spot  front = seedling_front_spot(state);
    const seedling_cell *ahead = seedling_get_cell(&state->ground, front);
    if (ahead == NULL || ahead->closed || !action_drinks(&state->tuning, ahead)) {
        return 0;
    }
    const bool upright = state->farmer.facing == SEEDLING_FACING_LEFT ||
                         state->farmer.facing == SEEDLING_FACING_RIGHT;
    const i32  width = (i32)seedling_can_width(state->tools[SEEDLING_TOOL_CAN]);
    u32        count = 0;
    for (i32 i = 0; i < width && count < most; ++i) {
        /* 0, then 1 on each side, then 2: when the water ends, the farthest go without. */
        i32                  off = i % 2 == 0 ? -(i / 2) : (i + 1) / 2;
        seedling_spot        spot = {front.x + (upright ? 0 : off), front.y + (upright ? off : 0)};
        const seedling_cell *cell = seedling_get_cell(&state->ground, spot);
        if (cell != NULL && !cell->closed && action_is_thirsty(&state->tuning, cell)) {
            out[count++] = spot;
        }
    }
    return count;
}

u32 seedling_get_watered(const seedling_state *state, seedling_spot out[SEEDLING_MAX_WATERED]) {
    RB_ASSERT(state != NULL && out != NULL && state->tools[SEEDLING_TOOL_CAN] > 0);
    return action_find_thirsty(state, state->water, out);
}

u32 seedling_lot_price(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    f64 price = (f64)state->tuning.lot_price;
    for (u32 i = 0; i < state->lots_bought && price < (f64)SEEDLING_MOST; ++i) {
        price *= (f64)state->tuning.lot_times;
    }
    /* Never more than the farmer can have. */
    return price < (f64)SEEDLING_MOST ? (u32)(price + 0.5) : SEEDLING_MOST;
}

/* Ground, or trees, that would be worked if it were the farmer's: not a wall, not the stall. */
static bool action_is_on_others_land(const seedling_cell *cell) {
    bool ground = !cell->solid &&
                  (cell->place == SEEDLING_PLACE_NONE || cell->place == SEEDLING_PLACE_MEADOW);
    return ground || cell->place == SEEDLING_PLACE_WOOD;
}

seedling_refusal seedling_get_refusal(const seedling_state *state, seedling_action action) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell = action_front_cell(state);
    if (cell == NULL) {
        return SEEDLING_REFUSAL_NONE;
    }
    if (action.type == SEEDLING_ACTION_HOE && !cell->closed && action_is_on_others_land(cell)) {
        return SEEDLING_REFUSAL_LAND;
    }
    if (!seedling_is_place_for(state, action)) {
        return SEEDLING_REFUSAL_NONE;
    }
    switch (action.type) {
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_CHOP:
    case SEEDLING_ACTION_BREAK:
    case SEEDLING_ACTION_MOW: {
        const seedling_clearing *clearing = &CLEARINGS[cell->obstacle];
        return state->tools[clearing->tool] < clearing->level ? SEEDLING_REFUSAL_TOOL
                                                              : SEEDLING_REFUSAL_NONE;
    }
    case SEEDLING_ACTION_WATER: {
        seedling_spot thirsty[SEEDLING_MAX_WATERED];
        if (action_find_thirsty(state, 1, thirsty) == 0) {
            return SEEDLING_REFUSAL_WATERED;
        }
        return state->water == 0 ? SEEDLING_REFUSAL_WATER : SEEDLING_REFUSAL_NONE;
    }
    case SEEDLING_ACTION_PLANT:
        return state->seeds[action.plant] == 0 ? SEEDLING_REFUSAL_SEEDS : SEEDLING_REFUSAL_NONE;
    case SEEDLING_ACTION_BUY:
        return state->money < seedling_lot_price(state) ? SEEDLING_REFUSAL_MONEY
                                                        : SEEDLING_REFUSAL_NONE;
    case SEEDLING_ACTION_FILL:
        return state->water >= seedling_can_room(state) ? SEEDLING_REFUSAL_FULL_CAN
                                                        : SEEDLING_REFUSAL_NONE;
    case SEEDLING_ACTION_BUILD:
        /* Where it would do nothing it is not built: whoever bought it would not know why. */
        return action.building == SEEDLING_BUILDING_SPRINKLER &&
                       !seedling_has_water_near(state, seedling_front_spot(state))
                   ? SEEDLING_REFUSAL_FAR_FROM_WATER
                   : SEEDLING_REFUSAL_NONE;
    case SEEDLING_ACTION_HOE:
    case SEEDLING_ACTION_GATHER:
    case SEEDLING_ACTION_TAKE:
        break;
    }
    return SEEDLING_REFUSAL_NONE;
}

bool seedling_refusal_is_lack(seedling_refusal refusal) {
    return refusal >= SEEDLING_REFUSAL_TOOL && refusal <= SEEDLING_REFUSAL_FAR_FROM_WATER;
}

bool seedling_can_act(const seedling_state *state, seedling_action action) {
    return seedling_is_place_for(state, action) &&
           seedling_get_refusal(state, action) == SEEDLING_REFUSAL_NONE;
}

/* What is taken leaves the soil hoed, ready for another seed. */
static void action_gather(seedling_state *state, seedling_cell *cell, seedling_spot spot,
                          seedling_events *events) {
    if (cell->wild) {
        cell->wild = false;
        count_add(&state->seeds[SEEDLING_PLANT_CARROT], 1);
        event_add(events, SEEDLING_EVENT_FOUND, spot, SEEDLING_PLANT_CARROT);
        return;
    }
    if (cell->dead) {
        event_add(events, SEEDLING_EVENT_REMOVED, spot, cell->plant);
    } else {
        u32 pieces = state->tuning.plants[cell->plant].yield;
        count_add(&state->harvest[cell->plant], pieces);
        count_add(&state->gathered[cell->plant], pieces);
        event_put(events, (seedling_event){.type = SEEDLING_EVENT_HARVESTED,
                                           .spot = spot,
                                           .plant = cell->plant,
                                           .count = pieces});
    }
    cell->plant = SEEDLING_PLANT_NONE;
    cell->dead = false;
    cell->grown = 0.0f;
    cell->dry = 0.0f;
}

/* One event, however many plants: it is one job. */
static void action_water(seedling_state *state, seedling_spot front, seedling_events *events) {
    seedling_spot spots[SEEDLING_MAX_WATERED];
    u32           count = seedling_get_watered(state, spots);
    for (u32 i = 0; i < count; ++i) {
        state->ground.cells[garden_index(&state->ground, spots[i])].dry = 0.0f;
    }
    state->water -= count;
    event_add(events, SEEDLING_EVENT_WATERED, front,
              state->ground.cells[garden_index(&state->ground, front)].plant);
}

bool seedling_open_lot(seedling_state *state, seedling_spot lot) {
    RB_ASSERT(state != NULL);
    seedling_ground *ground = &state->ground;
    bool             opened = false;
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        seedling_spot in = seedling_lot_at(ground, garden_spot(ground, i));
        if (ground->cells[i].closed && in.x == lot.x && in.y == lot.y) {
            ground->cells[i].closed = false;
            opened = true;
        }
    }
    state->lots_bought += opened ? 1u : 0u;
    return opened;
}

static void action_buy(seedling_state *state, seedling_spot spot, seedling_events *events) {
    state->money -= seedling_lot_price(state); /* before it is bought: then the next costs more */
    seedling_open_lot(state, seedling_lot_at(&state->ground, spot));
    event_add(events, SEEDLING_EVENT_BOUGHT, spot, SEEDLING_PLANT_NONE);
}

/*
 * Off the cell in front, where the feet may already be: walking looks only at the cells they enter,
 * and would go through what has become solid under them.
 */
static void farmer_step_back(seedling_farmer *farmer) {
    const seedling_spot front = front_ahead(farmer);
    const rb_vec2       half = rb_vec2_scale(SEEDLING_FEET, 0.5f);
    rb_vec2            *at = &farmer->position;
    switch (farmer->facing) {
    case SEEDLING_FACING_DOWN:
        at->y = fminf(at->y, (f32)front.y * SEEDLING_CELL - half.y);
        break;
    case SEEDLING_FACING_UP:
        at->y = fmaxf(at->y, (f32)(front.y + 1) * SEEDLING_CELL + half.y);
        break;
    case SEEDLING_FACING_LEFT:
        at->x = fmaxf(at->x, (f32)(front.x + 1) * SEEDLING_CELL + half.x);
        break;
    case SEEDLING_FACING_RIGHT:
        at->x = fminf(at->x, (f32)front.x * SEEDLING_CELL - half.x);
        break;
    }
}

static void action_build(seedling_state *state, seedling_cell *cell, seedling_spot spot,
                         seedling_building building, seedling_events *events) {
    state->buildings[building] -= 1;
    cell->building = building;
    cell->sprays = false;
    if (building == SEEDLING_BUILDING_WELL) {
        farmer_step_back(&state->farmer);
    }
    event_put(events,
              (seedling_event){.type = SEEDLING_EVENT_BUILT, .spot = spot, .building = building});
}

/* The soil under it is still hoed. */
static void action_take(seedling_state *state, seedling_cell *cell, seedling_spot spot,
                        seedling_events *events) {
    event_put(events, (seedling_event){
                          .type = SEEDLING_EVENT_TAKEN, .spot = spot, .building = cell->building});
    count_add(&state->buildings[cell->building], 1);
    cell->building = SEEDLING_BUILDING_NONE;
}

/* What the action does, to a cell that takes it. */
static void action_run(seedling_state *state, seedling_action action, seedling_events *events) {
    seedling_ground *ground = &state->ground;
    seedling_spot    spot = seedling_front_spot(state);
    seedling_cell   *cell = &ground->cells[garden_index(ground, spot)];
    switch (action.type) {
    case SEEDLING_ACTION_HOE:
        cell->hoed = true;
        event_add(events, SEEDLING_EVENT_HOED, spot, SEEDLING_PLANT_NONE);
        break;
    case SEEDLING_ACTION_WATER:
        action_water(state, spot, events);
        break;
    case SEEDLING_ACTION_FILL:
        state->water = seedling_can_room(state);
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
    case SEEDLING_ACTION_BUY:
        action_buy(state, spot, events);
        break;
    case SEEDLING_ACTION_BUILD:
        action_build(state, cell, spot, action.building, events);
        break;
    case SEEDLING_ACTION_TAKE:
        action_take(state, cell, spot, events);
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
    seedling_obstacle        obstacle = seedling_front_obstacle(state);
    const seedling_clearing *clearing = &CLEARINGS[obstacle];
    /* A lot is bought whatever stands behind its fence. */
    if (obstacle == SEEDLING_OBSTACLE_NONE || state->job.action.type != clearing->action) {
        return state->tuning.job_seconds[state->job.action.type];
    }
    bool better = clearing->level > 0 && state->tools[clearing->tool] > clearing->level;
    return state->tuning.clear_seconds[obstacle] *
           (better ? state->tuning.better_tool_times : 1.0f);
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
    seedling_refusal refusal = seedling_get_refusal(state, action);
    if (refusal != SEEDLING_REFUSAL_NONE) {
        event_put(events, (seedling_event){.type = SEEDLING_EVENT_REFUSED,
                                           .spot = seedling_front_spot(state),
                                           .plant = action.plant,
                                           .obstacle = seedling_front_obstacle(state),
                                           .refusal = refusal});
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

/* All the sprinklers at once: a new one waits for the others, and the garden has one rhythm. */
static void time_sprinkle(seedling_state *state, f32 dt, seedling_events *events) {
    seedling_ground *ground = &state->ground;
    state->sprinkler_time += dt;
    if (state->sprinkler_time < state->tuning.sprinkler_seconds) {
        return;
    }
    state->sprinkler_time = 0.0f;
    u32 watered = 0;
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        seedling_spot spot = garden_spot(ground, i);
        if (ground->cells[i].building != SEEDLING_BUILDING_SPRINKLER) {
            continue;
        }
        ground->cells[i].sprays = seedling_has_water_near(state, spot);
        if (!ground->cells[i].sprays) {
            continue;
        }
        seedling_spot spots[SEEDLING_MAX_SPRINKLED];
        for (u32 j = seedling_get_sprinkled(ground, spot, spots); j-- > 0;) {
            seedling_cell *cell = &ground->cells[garden_index(ground, spots[j])];
            if (action_drinks(&state->tuning, cell)) {
                cell->dry = 0.0f;
                ++watered;
            }
        }
    }
    if (watered > 0) {
        event_put(events, (seedling_event){.type = SEEDLING_EVENT_SPRINKLED, .count = watered});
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

u32 seedling_get_wanted(const seedling_state *state, seedling_plant plant) {
    RB_ASSERT(state != NULL && seedling_is_plant(plant));
    const seedling_plant_tuning *is = &state->tuning.plants[plant];
    const u32                    gathered = state->gathered[plant];
    if (!state->unlocked[plant]) {
        return 0;
    }
    if (gathered >= is->wanted_full_after) {
        return is->wanted;
    }
    if (gathered == 0) {
        return 0;
    }
    const f32 part = (f32)gathered / (f32)is->wanted_full_after;
    return (u32)(rb_lerp((f32)is->wanted_first, (f32)is->wanted, part) + 0.5f);
}

/* One more, now and then, who wants some pieces of a plant among those asked for. */
static void customer_come(seedling_state *state, f32 dt) {
    const seedling_road *road = &state->ground.road;
    if (road->to_x <= road->from_x) {
        return;
    }
    state->customer_time += dt;
    if (state->customer_time < (state->stall_open
                                    ? state->tuning.stall[state->stall_level].customer_seconds
                                    : state->tuning.customer_closed_seconds)) {
        return;
    }
    state->customer_time = 0.0f;
    u32 wanted[SEEDLING_PLANT_COUNT] = {0};
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        wanted[plant] = seedling_get_wanted(state, (seedling_plant)plant);
    }
    if (state->customer_count == SEEDLING_MAX_CUSTOMERS || seedling_count_plants(wanted) == 0) {
        return;
    }
    /* Not in the initializer, where C leaves open which would be drawn first. */
    seedling_plant wants =
        (seedling_plant)rb_rng_pick_weighted(&state->customer_rng, wanted, SEEDLING_PLANT_COUNT);
    u32 count = rb_rng_range_u32(&state->customer_rng, 1,
                                 state->tuning.stall[state->stall_level].customer_most + 1);
    state->customers[state->customer_count++] = (seedling_customer){
        .id = state->next_customer_id++, .wants = wants, .count = count, .x = road->from_x};
}

/*
 * The pieces wanted, or those there are, for their price; or nothing: no others will do. With
 * the last on the shelves, the stall closes.
 */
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
    u32 *shelf = &state->shelves[customer->wants];
    u32  pieces = customer->count < *shelf ? customer->count : *shelf;
    *shelf -= pieces;
    customer->bought = pieces;
    customer->paid = pieces * state->tuning.plants[customer->wants].price;
    count_add(&state->money, customer->paid);
    event_put(events, (seedling_event){.type = SEEDLING_EVENT_SOLD,
                                       .spot = spot,
                                       .plant = customer->wants,
                                       .count = pieces,
                                       .coins = customer->paid});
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

/* So much of a side of the feet, or less, goes round the corner of what the farmer may use. */
#define WALK_BARELY 0.5f

/*
 * How far to go across to pass the solid cell that stops one side of the feet only: 0 when their
 * middle is stopped too. More than barely before the stall, the shop or a well, the farmer has come
 * to use it, and stays.
 */
static f32 walk_aside(const seedling_ground *ground, bool horizontal, walk_span along,
                      walk_span across, bool forward) {
    const i32 line = forward ? (i32)lroundf((along.center + along.half) / SEEDLING_CELL)
                             : (i32)lroundf((along.center - along.half) / SEEDLING_CELL) - 1;
    const i32 middle = (i32)floorf(across.center / SEEDLING_CELL);
    const f32 before = (f32)middle * SEEDLING_CELL - (across.center - across.half);
    const f32 after = across.center + across.half - (f32)(middle + 1) * SEEDLING_CELL;
    const i32 other = before > 0.0f ? middle - 1 : middle + 1;
    const f32 over = fmaxf(before, after);
    const seedling_spot ahead =
        horizontal ? (seedling_spot){line, middle} : (seedling_spot){middle, line};
    const seedling_spot corner =
        horizontal ? (seedling_spot){line, other} : (seedling_spot){other, line};
    if (over <= 0.0f || seedling_is_solid(ground, ahead)) {
        return 0.0f;
    }
    if (over > across.half * WALK_BARELY && front_is_used(seedling_get_cell(ground, corner))) {
        return 0.0f;
    }
    return before > 0.0f ? over : -over;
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

/* Turns to where `walk` goes; how much of `dt` is left to walk. */
static f32 walk_turn(seedling_farmer *farmer, rb_vec2 walk, f32 turn_seconds, f32 dt) {
    const seedling_facing facing = walk_facing(farmer->facing, walk);
    if (walk.x == 0.0f && walk.y == 0.0f) {
        farmer->turn_wait = 0.0f;
        farmer->going = false;
        return 0.0f;
    }
    if (facing != farmer->facing && !farmer->going) {
        farmer->turn_wait = turn_seconds;
    }
    farmer->facing = facing;
    const f32 waited = fminf(farmer->turn_wait, dt);
    farmer->turn_wait -= waited;
    farmer->going = farmer->turn_wait <= 0.0f;
    return dt - waited;
}

/* An axis at a time: what stops one leaves the other, and the farmer slides along a wall. */
static rb_vec2 walk_both(const seedling_ground *ground, rb_vec2 at, rb_vec2 way) {
    const rb_vec2 half = rb_vec2_scale(SEEDLING_FEET, 0.5f);
    at.x = walk_axis(ground, true, (walk_span){at.x, half.x}, (walk_span){at.y, half.y}, way.x);
    at.y = walk_axis(ground, false, (walk_span){at.y, half.y}, (walk_span){at.x, half.x}, way.y);
    return at;
}

/* Along one axis; what a corner stops of the way is walked across, to pass it, then ahead. */
static rb_vec2 walk_straight(const seedling_ground *ground, rb_vec2 at, rb_vec2 way) {
    const rb_vec2 half = rb_vec2_scale(SEEDLING_FEET, 0.5f);
    const bool    horizontal = way.x != 0.0f;
    const f32     distance = horizontal ? way.x : way.y;
    walk_span     along = horizontal ? (walk_span){at.x, half.x} : (walk_span){at.y, half.y};
    walk_span     across = horizontal ? (walk_span){at.y, half.y} : (walk_span){at.x, half.x};
    const f32     reached = walk_axis(ground, horizontal, along, across, distance);
    if (reached != along.center + distance) { /* the same sum when nothing stopped it */
        f32 left = fabsf(distance) - fabsf(reached - along.center);
        along.center = reached;
        const f32 aside = walk_aside(ground, horizontal, along, across, distance > 0.0f);
        const f32 walked = fminf(fabsf(aside), left);
        across.center = walk_axis(ground, !horizontal, across, along, copysignf(walked, aside));
        left = aside != 0.0f ? left - walked : 0.0f;
        along.center = walk_axis(ground, horizontal, along, across, copysignf(left, distance));
    } else {
        along.center = reached;
    }
    return horizontal ? (rb_vec2){along.center, across.center}
                      : (rb_vec2){across.center, along.center};
}

static void walk_step(seedling_state *state, const seedling_controls *controls, f32 dt) {
    seedling_farmer *farmer = &state->farmer;
    rb_vec2          walk = controls->walk;
    if (rb_vec2_length(walk) > 1.0f) {
        walk = rb_vec2_normalize(walk);
    }
    const f32 left = walk_turn(farmer, walk, state->tuning.turn_seconds, dt);

    rb_vec2 way = rb_vec2_scale(walk, state->tuning.walk_speed * left);
    rb_vec2 before = farmer->position;
    if (way.x != 0.0f && way.y != 0.0f) {
        farmer->position = walk_both(&state->ground, before, way);
    } else {
        farmer->position = walk_straight(&state->ground, before, way);
    }
    bool moved = farmer->position.x != before.x || farmer->position.y != before.y;
    farmer->walk_time = moved ? farmer->walk_time + left : 0.0f;
}

static void farmer_stand(seedling_farmer *farmer) {
    farmer->walk_time = 0.0f;
    farmer->turn_wait = 0.0f;
    farmer->going = false;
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
        .water = tuning->can_doses[0],
        .tools = {[SEEDLING_TOOL_CAN] = 1},
        .rng = rb_rng_make(seed),
        .customer_rng = rb_rng_make(~seed), /* the same seed would draw the same numbers */
        /* The first passes in half the time: the player learns early that people do. */
        .customer_time = tuning->customer_closed_seconds * 0.5f,
    };
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        state->seeds[plant] = tuning->plants[plant].start_seeds;
        state->unlocked[plant] = tuning->plants[plant].unlock_price == 0 || state->seeds[plant] > 0;
    }
}

static void can_spill(seedling_state *state) {
    if (state->water > seedling_can_room(state)) {
        state->water = seedling_can_room(state);
    }
}

void seedling_settle(seedling_state *state) {
    RB_ASSERT(state != NULL);
    state->job = (seedling_job){0};
    farmer_stand(&state->farmer);
    state->customer_count = 0;
}

void seedling_retune(seedling_state *state, const seedling_tuning *tuning) {
    RB_ASSERT(state != NULL && tuning != NULL);
    /* The seconds since a watering would mean another condition: a longer one would water plants.
     */
    seedling_ground *ground = &state->ground;
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        seedling_cell     *cell = &ground->cells[i];
        seedling_condition condition = seedling_get_condition(&state->tuning, cell);
        if (condition != SEEDLING_CONDITION_NONE) {
            seedling_set_condition(tuning, cell, condition,
                                   seedling_get_condition_part(&state->tuning, cell));
        }
    }
    state->tuning = *tuning;
    can_spill(state);
}

bool seedling_set_tool(seedling_state *state, seedling_tool tool, u32 level) {
    RB_ASSERT(state != NULL && tool > SEEDLING_TOOL_HANDS && tool < SEEDLING_TOOL_COUNT);
    if (level > seedling_tool_top_level(tool) || (tool == SEEDLING_TOOL_CAN && level == 0)) {
        return false;
    }
    state->tools[tool] = level;
    can_spill(state);
    return true;
}

bool seedling_give(seedling_state *state, seedling_plant plant, u32 seeds, u32 harvest) {
    RB_ASSERT(state != NULL && seedling_is_plant(plant));
    if (seeds > SEEDLING_MOST - state->seeds[plant] ||
        harvest > SEEDLING_MOST - state->harvest[plant]) {
        return false;
    }
    state->seeds[plant] += seeds;
    state->harvest[plant] += harvest;
    count_add(&state->gathered[plant], harvest);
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
    time_sprinkle(state, dt, events);
    seedling_ground *ground = &state->ground;
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        time_grow(&state->tuning, &ground->cells[i], garden_spot(ground, i), dt, events);
    }
    time_wild(state, dt, events);
    customers_step(state, dt, events);
    if (state->job.active) {
        farmer_stand(&state->farmer);
    } else {
        walk_step(state, controls, dt);
    }
}
