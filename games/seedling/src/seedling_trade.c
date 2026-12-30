/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The orders: what each needs, what it costs, what it changes. */
#include "seedling_trade.h"

#include <reborn/core/assert.h>

#include "seedling_names.h"

static u32 trade_shelf_left(const seedling_state *state) {
    u32 room = seedling_shelf_room(state);
    u32 there = seedling_count_shelved(state);
    return there < room ? room - there : 0; /* other numbers may have made them smaller */
}

static bool trade_has_harvest(const seedling_state *state) {
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        if (state->harvest[plant] > 0) {
            return true;
        }
    }
    return false;
}

bool seedling_is_for_sale(const seedling_state *state, seedling_order order) {
    RB_ASSERT(state != NULL);
    switch (order.type) {
    case SEEDLING_ORDER_UNLOCK:
        return seedling_is_plant(order.plant) && !state->unlocked[order.plant];
    case SEEDLING_ORDER_SEEDS:
        return seedling_is_plant(order.plant) && state->unlocked[order.plant] && order.count > 0;
    case SEEDLING_ORDER_ENLARGE:
        return state->stall_level + 1 < SEEDLING_STALL_LEVELS;
    case SEEDLING_ORDER_TOOL:
        return state->tools[order.tool] < seedling_tool_top_level(order.tool);
    case SEEDLING_ORDER_BUILDING:
        return seedling_is_building(order.building);
    case SEEDLING_ORDER_PUT:
    case SEEDLING_ORDER_TAKE:
    case SEEDLING_ORDER_FILL:
    case SEEDLING_ORDER_OPEN:
    case SEEDLING_ORDER_CLOSE:
        break;
    }
    return false;
}

u32 seedling_order_price(const seedling_state *state, seedling_order order) {
    if (!seedling_is_for_sale(state, order)) {
        return 0;
    }
    const seedling_tuning *tuning = &state->tuning;
    switch (order.type) {
    case SEEDLING_ORDER_UNLOCK:
        return tuning->plants[order.plant].unlock_price;
    case SEEDLING_ORDER_SEEDS: {
        /* Of many seeds more than a u32 can count: it must not start again from 0. */
        u64 price = (u64)tuning->plants[order.plant].seed_price * order.count;
        return price < UINT32_MAX ? (u32)price : UINT32_MAX;
    }
    case SEEDLING_ORDER_ENLARGE:
        return tuning->stall[state->stall_level + 1].price;
    case SEEDLING_ORDER_TOOL:
        return tuning->tool_price[order.tool][state->tools[order.tool]];
    case SEEDLING_ORDER_BUILDING:
        return tuning->building_price[order.building];
    case SEEDLING_ORDER_PUT:
    case SEEDLING_ORDER_TAKE:
    case SEEDLING_ORDER_FILL:
    case SEEDLING_ORDER_OPEN:
    case SEEDLING_ORDER_CLOSE:
        break;
    }
    return 0;
}

bool seedling_can_order(const seedling_state *state, seedling_order order) {
    RB_ASSERT(state != NULL);
    switch (order.type) {
    case SEEDLING_ORDER_PUT:
        return seedling_is_plant(order.plant) && order.count > 0 &&
               state->harvest[order.plant] >= order.count && trade_shelf_left(state) >= order.count;
    case SEEDLING_ORDER_TAKE:
        return seedling_is_plant(order.plant) && order.count > 0 &&
               state->shelves[order.plant] >= order.count &&
               state->harvest[order.plant] <= SEEDLING_MOST - order.count;
    case SEEDLING_ORDER_FILL:
        return trade_has_harvest(state) && trade_shelf_left(state) > 0;
    case SEEDLING_ORDER_OPEN:
        return !state->stall_open && seedling_count_shelved(state) > 0;
    case SEEDLING_ORDER_CLOSE:
        return state->stall_open;
    case SEEDLING_ORDER_SEEDS:
        if (!seedling_is_plant(order.plant) || order.count > SEEDLING_MOST ||
            state->seeds[order.plant] > SEEDLING_MOST - order.count) {
            return false;
        }
        break;
    case SEEDLING_ORDER_BUILDING:
        if (!seedling_is_building(order.building) ||
            state->buildings[order.building] >= SEEDLING_MOST) {
            return false;
        }
        break;
    case SEEDLING_ORDER_UNLOCK:
    case SEEDLING_ORDER_ENLARGE:
    case SEEDLING_ORDER_TOOL:
        break;
    }
    return seedling_is_for_sale(state, order) && seedling_order_price(state, order) <= state->money;
}

/* A piece of each kind in turn, so that there is some of everything when not all fits. */
static void trade_fill(seedling_state *state) {
    u32 left = trade_shelf_left(state);
    while (left > 0 && trade_has_harvest(state)) {
        for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
            if (state->harvest[plant] > 0 && left > 0) {
                state->harvest[plant] -= 1;
                state->shelves[plant] += 1;
                --left;
            }
        }
    }
}

bool seedling_run_order(seedling_state *state, seedling_order order) {
    if (!seedling_can_order(state, order)) {
        return false;
    }
    /* Before what is bought: that changes the price of the next. */
    state->money -= seedling_order_price(state, order);
    switch (order.type) {
    case SEEDLING_ORDER_PUT:
        state->harvest[order.plant] -= order.count;
        state->shelves[order.plant] += order.count;
        break;
    case SEEDLING_ORDER_TAKE:
        state->shelves[order.plant] -= order.count;
        state->harvest[order.plant] += order.count;
        if (seedling_count_shelved(state) == 0) {
            state->stall_open = false; /* as when all is sold */
        }
        break;
    case SEEDLING_ORDER_FILL:
        trade_fill(state);
        break;
    case SEEDLING_ORDER_OPEN:
        state->stall_open = true;
        break;
    case SEEDLING_ORDER_CLOSE:
        state->stall_open = false;
        break;
    case SEEDLING_ORDER_UNLOCK:
        state->unlocked[order.plant] = true;
        break;
    case SEEDLING_ORDER_SEEDS:
        state->seeds[order.plant] += order.count;
        break;
    case SEEDLING_ORDER_ENLARGE:
        state->stall_level += 1;
        break;
    case SEEDLING_ORDER_TOOL:
        seedling_set_tool(state, order.tool, state->tools[order.tool] + 1);
        break;
    case SEEDLING_ORDER_BUILDING:
        state->buildings[order.building] += 1;
        break;
    }
    return true;
}

rb_string seedling_order_name(seedling_order_type type) {
    switch (type) {
    case SEEDLING_ORDER_PUT:
        return RB_STRING("put");
    case SEEDLING_ORDER_TAKE:
        return RB_STRING("take");
    case SEEDLING_ORDER_FILL:
        return RB_STRING("fill");
    case SEEDLING_ORDER_OPEN:
        return RB_STRING("open");
    case SEEDLING_ORDER_CLOSE:
        return RB_STRING("close");
    case SEEDLING_ORDER_UNLOCK:
        return RB_STRING("unlock");
    case SEEDLING_ORDER_SEEDS:
        return RB_STRING("seeds");
    case SEEDLING_ORDER_ENLARGE:
        return RB_STRING("enlarge");
    case SEEDLING_ORDER_TOOL:
        return RB_STRING("tool");
    case SEEDLING_ORDER_BUILDING:
        return RB_STRING("building");
    }
    return RB_STRING("unknown");
}

rb_string seedling_order_subject(seedling_order order) {
    switch (order.type) {
    case SEEDLING_ORDER_PUT:
    case SEEDLING_ORDER_TAKE:
    case SEEDLING_ORDER_UNLOCK:
    case SEEDLING_ORDER_SEEDS:
        return seedling_plant_name(order.plant);
    case SEEDLING_ORDER_TOOL:
        return seedling_tool_name(order.tool);
    case SEEDLING_ORDER_BUILDING:
        return seedling_building_name(order.building);
    case SEEDLING_ORDER_FILL:
    case SEEDLING_ORDER_OPEN:
    case SEEDLING_ORDER_CLOSE:
    case SEEDLING_ORDER_ENLARGE:
        break;
    }
    return RB_STRING("stall");
}
