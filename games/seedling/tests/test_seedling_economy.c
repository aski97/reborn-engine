/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The whole game played on its own map, with its own numbers, by a player that is never
 * distracted: how long until all is bought, whether it is ever stuck, whether what is dear pays
 * back. Each purchase is in the log, to read when a number of tuning.json changes; what is
 * expected here is wide, so that it fails when the game breaks and not when it is tuned.
 */
#include "rb_test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <reborn/core/log.h>
#include <reborn/core/math.h>

#include "assets_fixture.h"
#include "seedling_map.h"
#include "seedling_names.h"
#include "seedling_trade.h"
#include "seedling_tuning.h"

/* Each step costs a look at the whole garden: as long as the garden's own times allow. */
#define LONGEST_STEP 0.5f

/* Between one thing and the next: the player looks, and turns. */
#define THINK_SECONDS 0.2f

/* A game that takes longer is stuck. */
#define PLAY_SECONDS (4.0f * 3600.0f)

/* When two games are compared: all is bought, and has had the time to give something. */
#define COMPARED_SECONDS (90.0 * 60.0)

/* ============================================================================
 * What it buys
 * ========================================================================== */

typedef struct goal {
    seedling_order order;
    bool           is_lot; /* bought at its fence, not in the shop */
} goal;

#define UNLOCK(kind)                                                                               \
    {                                                                                              \
        .order = {.type = SEEDLING_ORDER_UNLOCK, .plant = (kind)}                                  \
    }
#define TOOL(which)                                                                                \
    {                                                                                              \
        .order = {.type = SEEDLING_ORDER_TOOL, .tool = (which)}                                    \
    }
#define ENLARGE                                                                                    \
    {                                                                                              \
        .order = {.type = SEEDLING_ORDER_ENLARGE}                                                  \
    }
#define LOT {.is_lot = true}

/* What is bought once, what helps the most for its price first; next_building has the rest. */
static const goal GOALS[] = {
    UNLOCK(SEEDLING_PLANT_TULIP),
    TOOL(SEEDLING_TOOL_CAN),
    ENLARGE,
    TOOL(SEEDLING_TOOL_AXE),
    TOOL(SEEDLING_TOOL_PICKAXE),
    UNLOCK(SEEDLING_PLANT_PUMPKIN),
    TOOL(SEEDLING_TOOL_CAN),
    LOT,
    ENLARGE,
    LOT,
    TOOL(SEEDLING_TOOL_AXE),
    TOOL(SEEDLING_TOOL_PICKAXE),
    TOOL(SEEDLING_TOOL_SCYTHE),
    LOT,
};

/* ============================================================================
 * The player
 * ========================================================================== */

typedef enum task_type {
    TASK_NONE,
    TASK_ACT,
    TASK_STALL,
    TASK_SHOP,
} task_type;

/* Something to do from the cell `stand`, facing a cell beside it. */
typedef struct task {
    task_type       type;
    seedling_action action; /* ACT */
    seedling_spot   stand;
    rb_vec2         face;
} task;

/* What is known of the garden when the next thing to do is chosen. */
typedef struct plan {
    f32 share[SEEDLING_PLANT_COUNT];   /* how much of what will be asked for there is */
    u32 lacking[SEEDLING_PLANT_COUNT]; /* cells to sow so that nobody goes without */
    u32 lacking_all;
    u32 free;  /* cells hoed and empty that can be sown */
    u32 hands; /* how many more can be watered by hand */
    u32 clean; /* to be hoed */
    u32 thirsty;
    u32 planted;
} plan;

typedef struct player {
    seedling_state  state;
    seedling_events events;
    bool            without_buildings;
    bool            without_lots;
    u32             next_goal;
    f64             time;
    f64             purchase_time; /* of the last */
    f64             longest_wait;  /* between two purchases */
    f64             done_time;     /* all was bought */
    u64             earned;
    u32             sold;
    u32             missed;
    u32             died;
    u32             watered; /* times, by hand */
    u32             most_planted;
    seedling_spot   well_spot;
    u32             steps[SEEDLING_MAX_CELLS]; /* from the farmer; U32_MAX: not reached */
    u32             from[SEEDLING_MAX_CELLS];  /* the cell before on the way there */
    bool            sprinkled[SEEDLING_MAX_CELLS];
} player;

static u32 u32_least(u32 a, u32 b) {
    return a < b ? a : b;
}

static const seedling_spot WAYS[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

static u32 index_of(const player *me, seedling_spot spot) {
    return (u32)spot.y * me->state.ground.width + (u32)spot.x;
}

static seedling_spot spot_of(const player *me, u32 index) {
    return (seedling_spot){(i32)(index % me->state.ground.width),
                           (i32)(index / me->state.ground.width)};
}

static seedling_spot stands_at(const player *me) {
    return (seedling_spot){(i32)(me->state.farmer.position.x / SEEDLING_CELL),
                           (i32)(me->state.farmer.position.y / SEEDLING_CELL)};
}

static void find_ways(player *me) {
    static u32 queue[SEEDLING_MAX_CELLS];
    u32        count = 0;
    for (u32 i = 0; i < SEEDLING_MAX_CELLS; ++i) {
        me->steps[i] = UINT32_MAX;
    }
    queue[count++] = index_of(me, stands_at(me));
    me->steps[queue[0]] = 0;
    for (u32 i = 0; i < count; ++i) {
        const seedling_spot at = spot_of(me, queue[i]);
        for (u32 way = 0; way < RB_ARRAY_COUNT(WAYS); ++way) {
            const seedling_spot next = {at.x + WAYS[way].x, at.y + WAYS[way].y};
            if (seedling_is_solid(&me->state.ground, next)) {
                continue; /* or out of the garden */
            }
            const u32 to = index_of(me, next);
            if (me->steps[to] == UINT32_MAX) {
                me->steps[to] = me->steps[queue[i]] + 1;
                me->from[to] = queue[i];
                queue[count++] = to;
            }
        }
    }
}

static void take_step(player *me, const seedling_action *action, rb_vec2 walk, f32 dt) {
    const seedling_controls controls = {.walk = walk};
    seedling_step(&me->state, action, action != NULL ? 1u : 0u, &controls, dt, &me->events);
    me->time += (f64)dt;
    for (u32 i = 0; i < me->events.count; ++i) {
        const seedling_event *event = &me->events.items[i];
        if (event->type == SEEDLING_EVENT_SOLD) {
            me->sold += event->count;
            me->earned += (u64)event->count * me->state.tuning.plants[event->plant].price;
        }
        me->missed += event->type == SEEDLING_EVENT_MISSED ? 1u : 0u;
        me->died += event->type == SEEDLING_EVENT_DIED ? 1u : 0u;
        me->watered += event->type == SEEDLING_EVENT_WATERED ? 1u : 0u;
    }
}

/* ============================================================================
 * The garden as it is
 * ========================================================================== */

static bool is_mine(const seedling_cell *cell) {
    return cell != NULL && cell->place == SEEDLING_PLACE_LAND && !cell->closed;
}

/* Without anything on it, or with what the tools there are can clear. */
static bool is_clearable(const player *me, const seedling_cell *cell) {
    if (cell->obstacle == SEEDLING_OBSTACLE_NONE) {
        return true;
    }
    seedling_clearing clearing = seedling_obstacle_clearing(cell->obstacle);
    return clearing.tool == SEEDLING_TOOL_HANDS || me->state.tools[clearing.tool] >= clearing.level;
}

/* Three cells apart from the next: each cell between them is watered by one. */
static bool is_on_grid(i32 cell, i32 first) {
    const i32 before = 3 * SEEDLING_MAX_CELLS; /* what is before `first` counts from 0 too */
    return (cell - first + before) % 3 == 1;
}

/* A sprinkler with fewer cells to water is not worth its price. */
#define LEAST_SPRINKLED 6u

static bool is_site(const player *me, seedling_spot spot) {
    const seedling_ground *ground = &me->state.ground;
    const seedling_cell   *cell = seedling_get_cell(ground, spot);
    if (!is_mine(cell) || cell->obstacle != SEEDLING_OBSTACLE_NONE ||
        cell->building != SEEDLING_BUILDING_NONE || !is_on_grid(spot.x, ground->land.first.x) ||
        !is_on_grid(spot.y, ground->land.first.y)) {
        return false;
    }
    seedling_spot around[SEEDLING_MAX_SPRINKLED];
    u32           clean = 0;
    for (u32 i = seedling_get_sprinkled(ground, spot, around); i-- > 0;) {
        const seedling_cell *beside = seedling_get_cell(ground, around[i]);
        clean += is_mine(beside) && is_clearable(me, beside) &&
                         beside->building == SEEDLING_BUILDING_NONE
                     ? 1u
                     : 0u;
    }
    return clean >= LEAST_SPRINKLED;
}

static bool is_near(seedling_spot a, seedling_spot b, u32 reach) {
    return (u32)abs(a.x - b.x) <= reach && (u32)abs(a.y - b.y) <= reach;
}

/* The places for a sprinkler with water, or those that wait for a well: how many are in `out`. */
static u32 find_sites(const player *me, bool with_water, seedling_spot out[SEEDLING_MAX_CELLS]) {
    u32 count = 0;
    for (u32 i = 0; i < me->state.ground.width * me->state.ground.height; ++i) {
        seedling_spot spot = spot_of(me, i);
        if (is_site(me, spot) && seedling_has_water_near(&me->state, spot) == with_water) {
            out[count++] = spot;
        }
    }
    return count;
}

/* Where a well gives water to the most sites that have none; false when it is not worth one. */
static bool find_well_spot(const player *me, seedling_spot *out) {
    static seedling_spot sites[SEEDLING_MAX_CELLS];
    const u32            count = find_sites(me, false, sites);
    u32                  most = 1;
    bool                 found = false;
    for (u32 i = 0; i < me->state.ground.width * me->state.ground.height; ++i) {
        seedling_spot        spot = spot_of(me, i);
        const seedling_cell *cell = &me->state.ground.cells[i];
        if (!is_mine(cell) || cell->obstacle != SEEDLING_OBSTACLE_NONE || is_site(me, spot) ||
            cell->building != SEEDLING_BUILDING_NONE || me->steps[i] == UINT32_MAX) {
            continue;
        }
        u32 served = 0;
        for (u32 j = 0; j < count; ++j) {
            served += is_near(sites[j], spot, me->state.tuning.sprinkler_reach) ? 1u : 0u;
        }
        if (served > most) {
            most = served;
            *out = spot;
            found = true;
        }
    }
    return found;
}

static bool is_sprinkled(const player *me, seedling_spot spot) {
    return me->sprinkled[index_of(me, spot)];
}

/* Looked for once before each choice, since it is asked of every cell. */
static void find_sprinkled(player *me) {
    const seedling_ground *ground = &me->state.ground;
    memset(me->sprinkled, 0, sizeof(me->sprinkled));
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        if (ground->cells[i].building != SEEDLING_BUILDING_SPRINKLER ||
            !seedling_has_water_near(&me->state, spot_of(me, i))) {
            continue;
        }
        seedling_spot around[SEEDLING_MAX_SPRINKLED];
        for (u32 j = seedling_get_sprinkled(ground, spot_of(me, i), around); j-- > 0;) {
            me->sprinkled[index_of(me, around[j])] = true;
        }
    }
}

static bool is_well_spot(const player *me, seedling_spot spot) {
    return me->state.buildings[SEEDLING_BUILDING_WELL] > 0 && spot.x == me->well_spot.x &&
           spot.y == me->well_spot.y;
}

/* Kept free of plants for what is about to be built there. */
static bool is_kept(const player *me, seedling_spot spot) {
    const seedling_state *state = &me->state;
    return (state->buildings[SEEDLING_BUILDING_SPRINKLER] > 0 && is_site(me, spot) &&
            seedling_has_water_near(state, spot)) ||
           is_well_spot(me, spot);
}

/* Plants a player keeps watered by hand, with each can. */
static const u32 HAND_CELLS[SEEDLING_TOOL_LEVEL_MAX] = {12, 30, 55};

/* How much longer than its time a plant takes, waiting for water, and how long its harvest waits.
 */
#define GROW_TIMES    1.3f
#define CARRY_SECONDS 90.0f

/* How much it is asked for, soon: who grows it knows that more will ask for it. */
#define SOON_TIMES 1.25f

static f32 wanted_soon(const seedling_state *state, u32 plant) {
    const seedling_plant_tuning *is = &state->tuning.plants[plant];
    if (!state->unlocked[plant]) {
        return 0.0f;
    }
    f32 now = fmaxf((f32)seedling_get_wanted(state, (seedling_plant)plant), (f32)is->wanted_first);
    return fminf(now * SOON_TIMES, (f32)is->wanted);
}

static plan make_plan(const player *me) {
    const seedling_state        *state = &me->state;
    const seedling_stall_tuning *stall = &state->tuning.stall[state->stall_level];
    plan                         made = {0};
    u32                          dry = 0;     /* hoed, empty, where no sprinkler reaches */
    u32                          by_hand = 0; /* planted there */
    u32                          pieces[SEEDLING_PLANT_COUNT] = {0};
    for (u32 i = 0; i < state->ground.width * state->ground.height; ++i) {
        const seedling_cell *cell = &state->ground.cells[i];
        if (!is_mine(cell) || cell->obstacle != SEEDLING_OBSTACLE_NONE ||
            cell->building != SEEDLING_BUILDING_NONE) {
            continue;
        }
        if (cell->plant != SEEDLING_PLANT_NONE) {
            seedling_condition condition = seedling_get_condition(&state->tuning, cell);
            pieces[cell->plant] += state->tuning.plants[cell->plant].yield;
            made.thirsty +=
                condition == SEEDLING_CONDITION_THIRSTY || condition == SEEDLING_CONDITION_DYING
                    ? 1u
                    : 0u;
            ++made.planted;
            by_hand += is_sprinkled(me, spot_of(me, i)) ? 0u : 1u;
        } else if (cell->hoed) {
            bool sprinkled = is_sprinkled(me, spot_of(me, i));
            made.free += sprinkled && !is_kept(me, spot_of(me, i)) ? 1u : 0u;
            dry += sprinkled || is_kept(me, spot_of(me, i)) ? 0u : 1u;
        } else {
            ++made.clean;
        }
    }
    /* No more than can be watered in time. */
    const u32 most = HAND_CELLS[state->tools[SEEDLING_TOOL_CAN] - 1];
    made.hands = most - u32_least(most, by_hand);
    made.free += u32_least(dry, made.hands);
    f32 wanted = 0.0f;
    for (u32 plant = 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        wanted += wanted_soon(state, plant);
    }
    for (u32 plant = 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        const seedling_plant_tuning *is = &state->tuning.plants[plant];
        if (!state->unlocked[plant]) {
            made.share[plant] = 1.0f;
            continue;
        }
        /* What is asked for while one grows, some of it thirsty, and is brought to the stall. */
        f32 asked = wanted_soon(state, plant) / wanted * (1.0f + (f32)stall->customer_most) * 0.5f /
                    stall->customer_seconds * (is->grow_seconds * GROW_TIMES + CARRY_SECONDS);
        f32 there = (f32)(pieces[plant] + state->harvest[plant] + state->shelves[plant]);
        made.share[plant] = there / asked;
        made.lacking[plant] = there < asked ? (u32)ceilf((asked - there) / (f32)is->yield) : 0u;
        made.lacking_all += made.lacking[plant];
    }
    return made;
}

/* ============================================================================
 * The shop and the stall
 * ========================================================================== */

static u32 count_built(const player *me, seedling_building building) {
    u32 count = 0;
    for (u32 i = 0; i < me->state.ground.width * me->state.ground.height; ++i) {
        count += me->state.ground.cells[i].building == building ? 1u : 0u;
    }
    return count;
}

static void reach_goal(player *me) {
    do {
        ++me->next_goal;
    } while (me->without_lots && me->next_goal < RB_ARRAY_COUNT(GOALS) &&
             GOALS[me->next_goal].is_lot);
}

/* NULL when all is bought. */
static const goal *get_goal(const player *me) {
    return me->next_goal < RB_ARRAY_COUNT(GOALS) ? &GOALS[me->next_goal] : NULL;
}

static u32 spent_on_buildings(const player *me) {
    u32 spent = 0;
    for (u32 i = SEEDLING_BUILDING_NONE + 1; i < SEEDLING_BUILDING_COUNT; ++i) {
        spent += (count_built(me, (seedling_building)i) + me->state.buildings[i]) *
                 me->state.tuning.building_price[i];
    }
    return spent;
}

/*
 * What is built is bought beside the goals, when there is a place for it, and half of the money
 * is left: a sprinkler where there is water, a well where there is none.
 */
static bool next_building(player *me, seedling_order *out) {
    static seedling_spot sites[SEEDLING_MAX_CELLS];
    const u32           *carried = me->state.buildings;
    const u32           *prices = me->state.tuning.building_price;
    if (me->without_buildings || !me->state.unlocked[SEEDLING_PLANT_PUMPKIN]) {
        return false;
    }
    *out = (seedling_order){.type = SEEDLING_ORDER_BUILDING};
    if (me->state.money >= 2 * prices[SEEDLING_BUILDING_SPRINKLER] &&
        find_sites(me, true, sites) > carried[SEEDLING_BUILDING_SPRINKLER]) {
        out->building = SEEDLING_BUILDING_SPRINKLER;
        return true;
    }
    if (me->state.money >= 2 * prices[SEEDLING_BUILDING_WELL] &&
        carried[SEEDLING_BUILDING_WELL] == 0 && find_well_spot(me, &me->well_spot)) {
        out->building = SEEDLING_BUILDING_WELL;
        return true;
    }
    return false;
}

static void bought(player *me, rb_string what, u32 price) {
    const plan now = make_plan(me);
    me->longest_wait = fmax(me->longest_wait, me->time - me->purchase_time);
    RB_LOG_INFO("%3d:%02d (+%4.1f) " RB_STRING_FMT " for %u; %llu earned, %u planted, %u to hoe",
                (int)(me->time / 60.0), (int)me->time % 60, (me->time - me->purchase_time) / 60.0,
                RB_STRING_ARG(what), price, (unsigned long long)me->earned, now.planted, now.clean);
    me->purchase_time = me->time;
}

/* Seeds of what is lacking the most, one at a time, for the cells there are. */
static u32 buy_seeds(player *me, bool really) {
    plan now = make_plan(me);
    u32  room = now.free + u32_least(now.clean, u32_least(16u, now.hands));
    u32  money = me->state.money;
    u32  count = 0;
    u32  carried[SEEDLING_PLANT_COUNT];
    for (u32 plant = 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        carried[plant] = me->state.seeds[plant];
        room -= u32_least(room, carried[plant]);
    }
    while (count < room) {
        u32 best = 0;
        for (u32 plant = 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
            if (now.lacking[plant] > carried[plant] &&
                me->state.tuning.plants[plant].seed_price <= money &&
                (best == 0 ||
                 now.lacking[plant] - carried[plant] > now.lacking[best] - carried[best])) {
                best = plant;
            }
        }
        if (best == 0) {
            break;
        }
        ++carried[best];
        ++count;
        money -= me->state.tuning.plants[best].seed_price;
        if (really) {
            const seedling_order seed = {
                .type = SEEDLING_ORDER_SEEDS, .plant = (seedling_plant)best, .count = 1};
            RB_EXPECT(seedling_run_order(&me->state, seed));
        }
    }
    return count;
}

static void visit_shop(player *me) {
    for (const goal *next = get_goal(me);
         next != NULL && !next->is_lot && seedling_can_order(&me->state, next->order);
         next = get_goal(me)) {
        const seedling_order order = next->order;
        const u32            price = seedling_order_price(&me->state, order);
        RB_EXPECT(seedling_run_order(&me->state, order));
        reach_goal(me);
        bought(me, seedling_order_subject(order), price);
    }
    seedling_order building;
    while (next_building(me, &building)) {
        RB_EXPECT(seedling_run_order(&me->state, building));
        bought(me, seedling_building_name(building.building),
               me->state.tuning.building_price[building.building]);
    }
    buy_seeds(me, true);
}

/* All back and on the shelves again, a piece of each in turn: none is left out. */
static void visit_stall(player *me) {
    seedling_state *state = &me->state;
    for (u32 plant = 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        if (state->shelves[plant] > 0) {
            seedling_run_order(state, (seedling_order){.type = SEEDLING_ORDER_TAKE,
                                                       .plant = (seedling_plant)plant,
                                                       .count = state->shelves[plant]});
        }
    }
    seedling_run_order(state, (seedling_order){.type = SEEDLING_ORDER_FILL});
    seedling_run_order(state, (seedling_order){.type = SEEDLING_ORDER_OPEN});
}

/* ============================================================================
 * What to do next
 * ========================================================================== */

/* The lots around the first land, two at the most on each side. */
#define LOTS_ASIDE 2
#define LOTS_ALONG (2 * LOTS_ASIDE + 1)

/* The lot with the most to hoe at once. */
static seedling_spot choose_lot(const player *me) {
    const seedling_ground *ground = &me->state.ground;
    u32                    clean[LOTS_ALONG][LOTS_ALONG] = {{0}};
    seedling_spot          best = {0, 0};
    for (u32 i = 0; i < ground->width * ground->height; ++i) {
        const seedling_cell *cell = &ground->cells[i];
        if (cell->closed && cell->place == SEEDLING_PLACE_LAND &&
            cell->obstacle == SEEDLING_OBSTACLE_NONE) {
            seedling_spot lot = seedling_lot_at(ground, spot_of(me, i));
            u32          *count = &clean[lot.y + LOTS_ASIDE][lot.x + LOTS_ASIDE];
            ++*count;
            if (*count > clean[best.y + LOTS_ASIDE][best.x + LOTS_ASIDE]) {
                best = lot;
            }
        }
    }
    return best;
}

/*
 * What the cell asks for, and what it costs beside the steps to get there, in steps: below 0 it is
 * worth going farther for it.
 */
static bool wants(const player *me, const plan *now, u32 index, task *out, f32 *cost) {
    const seedling_state *state = &me->state;
    const seedling_cell  *cell = &state->ground.cells[index];
    const seedling_spot   spot = spot_of(me, index);
    out->type = TASK_ACT;
    if (cell->wild) {
        out->action.type = SEEDLING_ACTION_GATHER;
        *cost = state->money < 5 ? 0.0f : 25.0f;
        return now->lacking[SEEDLING_PLANT_CARROT] > state->seeds[SEEDLING_PLANT_CARROT];
    }
    if (cell->place == SEEDLING_PLACE_WELL || cell->building == SEEDLING_BUILDING_WELL) {
        out->action.type = SEEDLING_ACTION_FILL;
        *cost = state->water == 0 ? -4.0f : 12.0f;
        return !cell->closed && state->water * 2 < seedling_can_room(state) &&
               (now->thirsty > 0 || state->water == 0);
    }
    if (!is_mine(cell)) {
        return false;
    }
    if (cell->obstacle != SEEDLING_OBSTACLE_NONE) {
        seedling_clearing clearing = seedling_obstacle_clearing(cell->obstacle);
        out->action.type = clearing.action;
        *cost = (is_sprinkled(me, spot) ? 0.0f : 8.0f) +
                4.0f * state->tuning.clear_seconds[cell->obstacle];
        return is_clearable(me, cell) &&
               (is_sprinkled(me, spot) ? now->lacking_all > now->free
                                       : now->lacking_all > now->free + now->clean);
    }
    if (cell->building != SEEDLING_BUILDING_NONE) {
        return false;
    }
    if (cell->plant != SEEDLING_PLANT_NONE) {
        seedling_condition condition = seedling_get_condition(&state->tuning, cell);
        bool ripe = condition == SEEDLING_CONDITION_RIPE || condition == SEEDLING_CONDITION_DEAD;
        out->action.type = ripe ? SEEDLING_ACTION_GATHER : SEEDLING_ACTION_WATER;
        *cost = ripe ? -2.0f : condition == SEEDLING_CONDITION_DYING ? -15.0f : -3.0f;
        return ripe || (condition != SEEDLING_CONDITION_GROWING && state->water > 0 &&
                        (condition == SEEDLING_CONDITION_DYING || !is_sprinkled(me, spot)));
    }
    if (!cell->hoed) {
        out->action.type = SEEDLING_ACTION_HOE;
        *cost = is_kept(me, spot) ? -20.0f : is_sprinkled(me, spot) ? 0.0f : 8.0f;
        return is_kept(me, spot) || (now->free < 6 && now->lacking_all > now->free &&
                                     (now->hands > now->free || is_sprinkled(me, spot)));
    }
    if (is_kept(me, spot)) {
        out->action.type = SEEDLING_ACTION_BUILD;
        out->action.building =
            is_well_spot(me, spot) ? SEEDLING_BUILDING_WELL : SEEDLING_BUILDING_SPRINKLER;
        *cost = -20.0f;
        return true;
    }
    out->action.type = SEEDLING_ACTION_PLANT;
    *cost = is_sprinkled(me, spot) ? -8.0f : 4.0f;
    for (u32 plant = 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        if (state->seeds[plant] > 0 && (out->action.plant == SEEDLING_PLANT_NONE ||
                                        now->share[plant] < now->share[out->action.plant])) {
            out->action.plant = (seedling_plant)plant;
        }
    }
    return out->action.plant != SEEDLING_PLANT_NONE && (now->hands > 0 || is_sprinkled(me, spot));
}

static task choose_task(player *me) {
    const seedling_state *state = &me->state;
    find_sprinkled(me);
    const plan now = make_plan(me);
    me->most_planted = now.planted > me->most_planted ? now.planted : me->most_planted;
    find_ways(me);

    const goal *next = get_goal(me);
    bool buys_lot = next != NULL && next->is_lot && state->money >= seedling_lot_price(state);
    seedling_spot lot = buys_lot ? choose_lot(me) : (seedling_spot){0, 0};
    u32           seeds = 0;
    u32           harvest = 0;
    bool          left_out = false; /* a kind there is, and not on the shelves */
    for (u32 plant = 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        seeds += state->seeds[plant];
        harvest += state->harvest[plant];
        left_out = left_out || (state->harvest[plant] > 0 && state->shelves[plant] == 0);
    }
    seedling_order building;
    bool shops = next_building(me, &building) ||
                 (next != NULL && !next->is_lot && seedling_can_order(state, next->order)) ||
                 (seeds < 3 && buy_seeds(me, false) >= (state->money < 50 ? 1u : 6u));
    u32  shelved = seedling_count_shelved(state);
    bool sells =
        harvest > 0 && (!state->stall_open || left_out || shelved * 2 < seedling_shelf_room(state));

    task best = {0};
    f32  least = 0.0f;
    for (u32 i = 0; i < state->ground.width * state->ground.height; ++i) {
        const seedling_cell *cell = &state->ground.cells[i];
        if (cell->place == SEEDLING_PLACE_NONE && !cell->wild) {
            continue; /* most of the map */
        }
        task found = {0};
        f32  cost = 0.0f;
        bool any;
        if (cell->place == SEEDLING_PLACE_STALL) {
            found.type = TASK_STALL;
            cost = state->stall_open ? 4.0f : -6.0f;
            any = sells;
        } else if (cell->place == SEEDLING_PLACE_SHOP) {
            found.type = TASK_SHOP;
            any = shops;
        } else if (cell->closed) {
            seedling_spot in = seedling_lot_at(&state->ground, spot_of(me, i));
            found = (task){.type = TASK_ACT, .action = {.type = SEEDLING_ACTION_BUY}};
            any = buys_lot && in.x == lot.x && in.y == lot.y;
        } else {
            any = wants(me, &now, i, &found, &cost);
        }
        for (u32 way = 0; any && way < RB_ARRAY_COUNT(WAYS); ++way) {
            seedling_spot at = spot_of(me, i);
            seedling_spot stand = {at.x - WAYS[way].x, at.y - WAYS[way].y};
            if (seedling_get_cell(&state->ground, stand) == NULL ||
                me->steps[index_of(me, stand)] == UINT32_MAX) {
                continue;
            }
            f32 far = cost + (f32)me->steps[index_of(me, stand)];
            if (best.type == TASK_NONE || far < least) {
                best = found;
                best.stand = stand;
                best.face = (rb_vec2){(f32)WAYS[way].x, (f32)WAYS[way].y};
                least = far;
            }
        }
    }
    return best;
}

static void walk_to(player *me, seedling_spot stand) {
    static u32 path[SEEDLING_MAX_CELLS];
    u32        count = 0;
    for (u32 at = index_of(me, stand); me->steps[at] > 0; at = me->from[at]) {
        path[count++] = at;
    }
    /* A cell a step: from middle to middle nothing is in the way, find_ways made sure. */
    const f32 dt = SEEDLING_CELL / me->state.tuning.walk_speed;
    while (count > 0) {
        seedling_spot next = spot_of(me, path[--count]);
        rb_vec2 to = {((f32)next.x + 0.5f) * SEEDLING_CELL, ((f32)next.y + 0.5f) * SEEDLING_CELL};
        for (u32 i = 0; i < 100; ++i) {
            rb_vec2 way = rb_vec2_sub(to, me->state.farmer.position);
            if (rb_vec2_length(way) < 0.1f) {
                break;
            }
            take_step(me, NULL, rb_vec2_scale(way, 1.0f / SEEDLING_CELL), dt);
        }
    }
}

static void do_task(player *me, const task *what) {
    walk_to(me, what->stand);
    /* Too short to move, long enough to turn. */
    take_step(me, NULL, rb_vec2_scale(what->face, 0.001f), THINK_SECONDS);
    if (what->type == TASK_SHOP) {
        visit_shop(me);
    } else if (what->type == TASK_STALL) {
        visit_stall(me);
    } else {
        const u32              price = seedling_lot_price(&me->state);
        const u32              lots = me->state.lots_bought;
        const seedling_action *begins = &what->action;
        do {
            const f32 left = me->state.job.active ? seedling_job_seconds(&me->state) *
                                                        (1.0f - seedling_job_progress(&me->state))
                                                  : 0.0f;
            take_step(me, begins, (rb_vec2){0}, fminf(left + 0.001f, LONGEST_STEP));
            begins = NULL;
        } while (me->state.job.active);
        if (me->state.lots_bought > lots) {
            reach_goal(me);
            bought(me, RB_STRING("a lot"), price);
        }
    }
}

static void play_a_task(player *me) {
    task next = choose_task(me);
    if (next.type == TASK_NONE) {
        take_step(me, NULL, (rb_vec2){0}, LONGEST_STEP);
    } else {
        do_task(me, &next);
    }
    if (me->done_time <= 0.0 && get_goal(me) == NULL) {
        me->done_time = me->time;
        RB_LOG_INFO("All bought in %.1f minutes, at the most %.1f between two purchases",
                    me->done_time / 60.0, me->longest_wait / 60.0);
    }
}

static void log_play(const player *me) {
    RB_LOG_INFO("After %.1f minutes: %llu earned, %u sold, %u missed, %u died; %u watered by hand, "
                "%u sprinklers, %u wells, at the most %u planted",
                me->time / 60.0, (unsigned long long)me->earned, me->sold, me->missed, me->died,
                me->watered, count_built(me, SEEDLING_BUILDING_SPRINKLER),
                count_built(me, SEEDLING_BUILDING_WELL), me->most_planted);
}

static void play_until_all_is_bought(player *me) {
    while (me->done_time <= 0.0 && me->time < (f64)PLAY_SECONDS) {
        play_a_task(me);
    }
    log_play(me);
}

static void play_for(player *me, f64 seconds) {
    while (me->time < seconds) {
        play_a_task(me);
    }
    log_play(me);
}

/* The game's own map and numbers; false when they are not read. */
static bool sit_down(player *me) {
    static seedling_ground ground; /* too large for the stack */
    rb_test_assets         test;
    seedling_tuning        tuning;
    seedling_map           map;
    if (!seedling_tuning_load(&tuning) || !rb_test_assets_open(&test, rb_heap_allocator())) {
        return false;
    }
    bool ok = seedling_map_load(&map, test.assets, test.window.renderer, &ground);
    if (ok) {
        *me = (player){0};
        seedling_start(&me->state, &tuning, &ground, map.start, 1);
        seedling_map_unload(&map);
    }
    rb_test_assets_close(&test);
    return ok;
}

/* ============================================================================
 * What is expected
 * ========================================================================== */

/* A person takes longer: it looks around, and reads the pages. */
RB_TEST(seedling_economy, everything_is_bought_without_long_waits) {
    static player me; /* too large for the stack */
    RB_REQUIRE(sit_down(&me));
    play_until_all_is_bought(&me);
    RB_EXPECT(me.done_time > 45.0 * 60.0 && me.done_time < 110.0 * 60.0);
    RB_EXPECT(me.longest_wait < 12.0 * 60.0);
    /* More than the first land is ever sown with: the lots are of use. */
    RB_EXPECT(me.most_planted > 120);
}

/* More grows than hands can water: what is sold more pays for them, and leaves some. */
RB_TEST(seedling_economy, sprinklers_pay_back) {
    static player with;
    static player without;
    RB_REQUIRE(sit_down(&with));
    /* The same game until something can be built: played once. */
    while (!with.state.unlocked[SEEDLING_PLANT_PUMPKIN] && with.time < COMPARED_SECONDS) {
        play_a_task(&with);
    }
    without = with;
    without.without_buildings = true;
    play_for(&with, COMPARED_SECONDS);
    play_for(&without, COMPARED_SECONDS);
    RB_EXPECT(count_built(&with, SEEDLING_BUILDING_SPRINKLER) >= 8);
    const u64 left = with.earned - spent_on_buildings(&with);
    RB_EXPECT((f64)left > 1.15 * (f64)without.earned);
    RB_EXPECT(with.watered < without.watered);
}

/* The customers ask for more than the first land can grow: that is what a lot is for. */
RB_TEST(seedling_economy, without_lots_the_land_runs_out) {
    static player me;
    RB_REQUIRE(sit_down(&me));
    me.without_lots = true;
    play_until_all_is_bought(&me);
    const plan now = make_plan(&me);
    RB_EXPECT(now.clean < 15 && now.lacking_all > 50);
}
