/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the player does at the stall and in the shop: the harvest put on the shelves and
 * taken back, the stall opened and closed, what the money buys. Rules, as those of
 * seedling_rules.h: no window, no clock.
 *
 *   seedling_order fill = {.type = SEEDLING_ORDER_FILL};
 *   if (seedling_run_order(&state, fill)) ...
 *
 * Time stands still meanwhile, so an order is no action of the farmer's: it takes no step
 * and no time, and where the farmer is does not matter.
 */
#ifndef SEEDLING_TRADE_H
#define SEEDLING_TRADE_H

#include "seedling_rules.h"

typedef enum seedling_order_type {
    SEEDLING_ORDER_PUT,  /* `count` pieces of `plant` on the shelves, from the harvest */
    SEEDLING_ORDER_TAKE, /* and back; with the last piece the stall closes */
    SEEDLING_ORDER_FILL, /* the shelves, with a piece of each kind in turn */
    SEEDLING_ORDER_OPEN, /* the stall, with something on its shelves */
    SEEDLING_ORDER_CLOSE,
    /* These cost money, seedling_order_price: */
    SEEDLING_ORDER_UNLOCK,   /* `plant`: from then on its seeds are for sale */
    SEEDLING_ORDER_SEEDS,    /* `count` of `plant` */
    SEEDLING_ORDER_ENLARGE,  /* the stall, by a level */
    SEEDLING_ORDER_TOOL,     /* `tool`, or the next better one */
    SEEDLING_ORDER_BUILDING, /* one `building`, carried until it is built */
} seedling_order_type;

typedef struct seedling_order {
    seedling_order_type type;
    seedling_plant      plant;
    seedling_tool       tool;
    seedling_building   building;
    u32                 count; /* PUT, TAKE, SEEDS */
} seedling_order;

/*
 * Whether there is something to buy for a price: false when the plant is unlocked
 * already, or its seeds are not for sale yet, when the stall or the tool can be no better,
 * and for the orders that cost nothing.
 */
bool seedling_is_for_sale(const seedling_state *state, seedling_order order);

/* What the order costs; 0 when seedling_is_for_sale says no. */
u32 seedling_order_price(const seedling_state *state, seedling_order order);

/* Whether the order can be run: all of `count` is there, and has room, and the money is enough. */
bool seedling_can_order(const seedling_state *state, seedling_order order);

/* Runs it. False, with nothing changed, when seedling_can_order says no. */
bool seedling_run_order(seedling_state *state, seedling_order order);

/* "put", "unlock"... */
rb_string seedling_order_name(seedling_order_type type);

/* What the order is about, whatever level it is at: "tulip", "can", "sprinkler", "stall". */
rb_string seedling_order_subject(seedling_order order);

#endif /* SEEDLING_TRADE_H */
