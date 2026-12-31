/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Seedling's rules: the garden, what grows in it, the farmer who works it and the
 * customers who buy what it gives. No window, no GPU, no clock: actions and the
 * controls come in, the state and the step's events come out, so the rules run the
 * same in the game, in tests and in a replay.
 *
 *   seedling_start(&state, &tuning, &ground, start, seed);
 *   seedling_events events;
 *   seedling_step(&state, actions, count, &controls, dt, &events);   // once per fixed step
 *
 * What is done while time stands still, at the stall and in the shop, is in seedling_trade.h.
 *
 * The world's units are the pixels of the art, y down; a cell of the garden is
 * SEEDLING_CELL of them wide and high.
 */
#ifndef SEEDLING_RULES_H
#define SEEDLING_RULES_H

#include <reborn/core/defines.h>
#include <reborn/core/math.h>
#include <reborn/core/random.h>
#include <reborn/core/string.h>

#define SEEDLING_CELL 16.0f

/* Room for a garden of 64x48, as large as the map in assets/. */
#define SEEDLING_MAX_CELLS 3072u

/* Actions in one step: far more than a player can press in 1/60 s. */
#define SEEDLING_MAX_ACTIONS 16u

/* The most the farmer has of anything, money too: six digits. What is over is lost. */
#define SEEDLING_MOST 999999u

/* On the road at once: with so many there, the next one does not come. */
#define SEEDLING_MAX_CUSTOMERS 16u

/*
 * One an action (its job done, or refused), one a cell (a plant ripens or dies),
 * one a customer, one for wild seeds, one for the stall sold out, one for the sprinklers:
 * always enough.
 */
#define SEEDLING_MAX_EVENTS                                                                        \
    (SEEDLING_MAX_ACTIONS + SEEDLING_MAX_CELLS + SEEDLING_MAX_CUSTOMERS + 3u)

/*
 * The box that meets what is solid: the feet, not the whole figure, so the head
 * passes in front of a fence and a gap of one cell is easy to enter. Even whole
 * numbers: half of them is exact, and where the feet stop against a cell they
 * are exactly at its edge, not a rounding inside it.
 */
extern const rb_vec2 SEEDLING_FEET;

/* ============================================================================
 * Data
 * ========================================================================== */

typedef enum seedling_plant {
    SEEDLING_PLANT_NONE,
    SEEDLING_PLANT_CARROT,
    SEEDLING_PLANT_TULIP,
    SEEDLING_PLANT_PUMPKIN,
    SEEDLING_PLANT_COUNT,
} seedling_plant;

/* What covers a cell until it is cleared, each kind with its tool: seedling_obstacle_clearing. */
typedef enum seedling_obstacle {
    SEEDLING_OBSTACLE_NONE,
    SEEDLING_OBSTACLE_WEEDS, /* walked through; the others stop the farmer */
    SEEDLING_OBSTACLE_TREE,
    SEEDLING_OBSTACLE_STONE,
    SEEDLING_OBSTACLE_TRUNK,
    SEEDLING_OBSTACLE_BOULDER,
    SEEDLING_OBSTACLE_BRAMBLES,
    SEEDLING_OBSTACLE_COUNT,
} seedling_obstacle;

/* What the player builds in hoed soil, and can take back. */
typedef enum seedling_building {
    SEEDLING_BUILDING_NONE,
    SEEDLING_BUILDING_SPRINKLER, /* waters the cells around it, with water near; walked over */
    SEEDLING_BUILDING_WELL,      /* as the map's: it fills the can, and stops the farmer */
    SEEDLING_BUILDING_COUNT,
} seedling_building;

/* What the farmer works with, each at a level: 0 without it, 1 the first, then the better ones. */
typedef enum seedling_tool {
    SEEDLING_TOOL_HANDS, /* always there, without levels */
    SEEDLING_TOOL_CAN,   /* never without one */
    SEEDLING_TOOL_AXE,
    SEEDLING_TOOL_PICKAXE,
    SEEDLING_TOOL_SCYTHE,
    SEEDLING_TOOL_COUNT,
} seedling_tool;

/* The highest level of any tool; seedling_tool_top_level has each one's. */
#define SEEDLING_TOOL_LEVEL_MAX 3u

/* What the map makes of a cell. */
typedef enum seedling_place {
    SEEDLING_PLACE_NONE,
    SEEDLING_PLACE_LAND,   /* the player's, or in a lot for sale: it can be hoed */
    SEEDLING_PLACE_MEADOW, /* wild seeds appear in it */
    SEEDLING_PLACE_WELL,   /* the can is filled at it: the well, a pond */
    SEEDLING_PLACE_WOOD,   /* trees that stay, not the farmer's to chop */
    SEEDLING_PLACE_STALL,  /* the harvest is put on its shelves */
    SEEDLING_PLACE_SHOP,   /* all is bought there, but for the lots */
} seedling_place;

/* A cell of the garden: what the map says of it, then what the game made of it. */
typedef struct seedling_cell {
    seedling_place place;
    bool           solid;  /* stops the farmer */
    bool           closed; /* in a lot not bought yet: it stops the farmer, nothing is done in it */
    bool           hoed;
    bool           wild;        /* wild seeds to gather */
    bool           dead;        /* kept, not worked out from `dry`: new numbers revive no plant */
    seedling_obstacle obstacle; /* nothing else is done in the cell until it is cleared */
    seedling_building building; /* in hoed soil, in place of a plant */
    bool              sprays;   /* a sprinkler: it had water when they last watered */
    seedling_plant    plant;
    /*
     * How far the plant is, from 0 to 1, ripe: a part and not seconds, so that new
     * numbers change how fast it goes on, never how far it already is.
     */
    f32 grown;
    /*
     * Seconds since it was watered, until it is ripe or dead. A seed just planted
     * begins where a watering ends: thirsty at once.
     */
    f32 dry;
} seedling_cell;

/*
 * Where the customers walk, in world units: a straight line from one end to the
 * other, a stop at the stall. All zero, there is no road and nobody comes.
 */
typedef struct seedling_road {
    f32 y;
    f32 from_x;
    f32 stall_x;
    f32 to_x; /* right of the others */
} seedling_road;

/* A cell's column and row, from the map's top left; what is outside has one too. */
typedef struct seedling_spot {
    i32 x;
    i32 y;
} seedling_spot;

/* The farmer's first land. The lots are as large, on a grid that starts from it. */
typedef struct seedling_land {
    seedling_spot first;
    i32           width; /* in cells */
    i32           height;
} seedling_land;

/*
 * The garden, cell by cell: made from the map at the start, then the game's own.
 * Read through seedling_get_cell: how the cells are kept is not for the others
 * to know, since the garden will grow by pieces, on any side.
 */
typedef struct seedling_ground {
    u32           width; /* in cells */
    u32           height;
    seedling_land land;
    seedling_road road;
    seedling_cell cells[SEEDLING_MAX_CELLS]; /* row by row, `width` a row */
} seedling_ground;

/* How a plant is, worked out from its cell and the numbers. */
typedef enum seedling_condition {
    SEEDLING_CONDITION_NONE,    /* no plant */
    SEEDLING_CONDITION_GROWING, /* watered: the only one in which it grows */
    SEEDLING_CONDITION_THIRSTY, /* it stands still, and so when dying */
    SEEDLING_CONDITION_DYING,
    SEEDLING_CONDITION_DEAD, /* the seed is lost, the cell taken until it is removed */
    SEEDLING_CONDITION_RIPE, /* it needs nothing more and waits */
} seedling_condition;

typedef enum seedling_facing {
    SEEDLING_FACING_DOWN,
    SEEDLING_FACING_UP,
    SEEDLING_FACING_LEFT,
    SEEDLING_FACING_RIGHT,
} seedling_facing;

typedef enum seedling_action_type {
    SEEDLING_ACTION_HOE,
    SEEDLING_ACTION_WATER,
    SEEDLING_ACTION_FILL,   /* the can, at the well */
    SEEDLING_ACTION_GATHER, /* what is ripe, what is dead, wild seeds */
    SEEDLING_ACTION_PULL,   /* these four clear an obstacle: weeds, by hand */
    SEEDLING_ACTION_CHOP,   /* with the axe */
    SEEDLING_ACTION_BREAK,  /* with the pickaxe */
    SEEDLING_ACTION_MOW,    /* with the scythe */
    SEEDLING_ACTION_BUY,    /* the lot whose fence is in front */
    SEEDLING_ACTION_TAKE,   /* what was built there, back with the farmer */
    /* The last two: where all are listed, one for each plant and each building. */
    SEEDLING_ACTION_PLANT,
    SEEDLING_ACTION_BUILD,
} seedling_action_type;

#define SEEDLING_ACTION_COUNT (SEEDLING_ACTION_BUILD + 1u)

/* Something done to the cell in front of the farmer. */
typedef struct seedling_action {
    seedling_action_type type;
    seedling_plant       plant;    /* PLANT */
    seedling_building    building; /* BUILD */
} seedling_action;

/* What an obstacle takes to be cleared. */
typedef struct seedling_clearing {
    seedling_action_type action;
    seedling_tool        tool;
    u32                  level; /* of the tool, at least */
} seedling_clearing;

/* Why an action is refused. */
typedef enum seedling_refusal {
    SEEDLING_REFUSAL_NONE,
    /* Something can be got for it, seedling_refusal_is_lack: */
    SEEDLING_REFUSAL_TOOL, /* the tool, or a better one */
    SEEDLING_REFUSAL_WATER,
    SEEDLING_REFUSAL_SEEDS,
    SEEDLING_REFUSAL_MONEY,
    SEEDLING_REFUSAL_FAR_FROM_WATER, /* no water near enough for a sprinkler: a well */
    /* Nothing is missing: */
    SEEDLING_REFUSAL_FULL_CAN,
    SEEDLING_REFUSAL_WATERED, /* no plant that a watering reaches is thirsty */
    SEEDLING_REFUSAL_LAND,    /* the cell is not the farmer's to hoe */
    SEEDLING_REFUSAL_COUNT,
} seedling_refusal;

/* Balance numbers, kept out of the logic: the game's from its file, the tests' their own. */
typedef struct seedling_plant_tuning {
    f32 grow_seconds; /* watered all the time */
    u32 yield;        /* the pieces a ripe plant gives */
    u32 start_seeds;  /* what a new garden's farmer carries */
    u32 unlock_price; /* paid once, before its seeds are for sale; 0: they are from the start */
    u32 seed_price;   /* for one, a packet for a cell */
    u32 price;        /* what a customer pays for a piece */
    /*
     * How often customers ask for it, beside the others': 0 not at all. They begin with the
     * first piece gathered, by `wanted_first`, and ask more with each one until
     * `wanted_full_after`; with that at 0, by `wanted` from the start.
     */
    u32 wanted;
    u32 wanted_first;
    u32 wanted_full_after; /* pieces */
} seedling_plant_tuning;

/* As the stall is when a game starts, and each time it is enlarged. */
#define SEEDLING_STALL_LEVELS 3u

typedef struct seedling_stall_tuning {
    u32 shelf_room;       /* pieces on its shelves, of all kinds together */
    f32 customer_seconds; /* one comes this often while it is open */
    u32 customer_most;    /* pieces one may want; at least 1 */
    u32 price;            /* of making it so; the first's is not read */
} seedling_stall_tuning;

typedef struct seedling_tuning {
    f32 walk_speed; /* world units per second, the same in every direction */
    /*
     * Who stands and is told another direction turns at once and walks only after this: a short
     * press chooses the cell to work without leaving the place. 0: it walks at once.
     */
    f32 turn_seconds;
    /* How long each action takes; 0: done at once, as buying always is. */
    f32 job_seconds[SEEDLING_ACTION_COUNT];
    /*
     * The same for the actions that clear, whose `job_seconds` are not read: by what is
     * cleared, as a trunk takes longer than a tree, both chopped.
     */
    f32 clear_seconds[SEEDLING_OBSTACLE_COUNT];
    f32 better_tool_times; /* they are multiplied by it with a tool better than needed */
    u32 can_doses[SEEDLING_TOOL_LEVEL_MAX]; /* what each can holds: a dose waters a plant */
    /* How long each condition of a plant lasts, one after the other from a watering. */
    f32 watered_seconds;
    f32 thirsty_seconds;
    f32 dying_seconds;
    f32 sprinkler_seconds; /* the sprinklers water this often, all together */
    u32 sprinkler_reach;   /* cells from one to its water, at the most, on both axes */
    /* Wild carrot seeds: one appears this often, unless there are already `wild_most`. */
    f32                   wild_seconds;
    u32                   wild_most;
    seedling_stall_tuning stall[SEEDLING_STALL_LEVELS];
    f32                   customer_closed_seconds; /* one comes this often to a closed stall */
    f32                   customer_speed;          /* world units per second */
    f32                   customer_look_seconds;   /* at the stall, before buying or going */
    u32 tool_price[SEEDLING_TOOL_COUNT][SEEDLING_TOOL_LEVEL_MAX]; /* by level, from the first */
    u32 building_price[SEEDLING_BUILDING_COUNT];                  /* for one; NONE's is not read */
    u32 lot_price;                                                /* the first bought */
    f32 lot_times; /* each one after costs the last one's price by it; at least 1 */
    seedling_plant_tuning plants[SEEDLING_PLANT_COUNT]; /* NONE's is not read */
} seedling_tuning;

typedef struct seedling_farmer {
    rb_vec2         position; /* the middle of the feet */
    seedling_facing facing;
    f32             walk_time; /* seconds since the walk began; 0: not moving, or held by a wall */
    f32             turn_wait; /* seconds left to stand, turned, before walking */
    bool            going;     /* a direction is held and nothing is waited for: turning is free */
} seedling_farmer;

/*
 * An action under way, or the last one: the farmer stands still, and its effect
 * comes at the end. Left before, it did nothing and took nothing.
 */
typedef struct seedling_job {
    bool            active;
    bool            done; /* it had its effect; false when it was left */
    seedling_action action;
    f32             time; /* seconds since it began */
} seedling_job;

typedef enum seedling_customer_phase {
    SEEDLING_CUSTOMER_PHASE_COMING,
    SEEDLING_CUSTOMER_PHASE_LOOKING, /* at the stall */
    SEEDLING_CUSTOMER_PHASE_LEAVING, /* on along the road */
} seedling_customer_phase;

/* How it went at the stall. */
typedef enum seedling_outcome {
    SEEDLING_OUTCOME_NONE,   /* not known yet */
    SEEDLING_OUTCOME_SERVED, /* with what there was of it, paid for */
    SEEDLING_OUTCOME_MISSED, /* what it wanted was not on the shelves */
    SEEDLING_OUTCOME_CLOSED, /* the stall was */
} seedling_outcome;

/*
 * Who wants some pieces of one kind, or as many as there are: nothing else will do, and
 * going without costs nothing.
 */
typedef struct seedling_customer {
    seedling_customer_phase phase;
    u32                     id; /* how many came before: its own for the whole game */
    seedling_plant          wants;
    u32                     count;   /* so many of it, at least 1 */
    seedling_outcome        outcome; /* once LEAVING */
    u32                     bought;  /* pieces it carries away; fewer than `count` when the shelves
                                        had no more */
    u32 paid;                        /* coins, for those */
    f32 x;                           /* along the road */
    f32 time;                        /* seconds in this phase */
} seedling_customer;

typedef struct seedling_state {
    seedling_tuning tuning;
    seedling_ground ground;
    seedling_farmer farmer;
    seedling_job    job;
    u32             water;                              /* doses in the can */
    u32             seeds[SEEDLING_PLANT_COUNT];        /* carried, by plant */
    u32             harvest[SEEDLING_PLANT_COUNT];      /* carried, by plant */
    u32             gathered[SEEDLING_PLANT_COUNT];     /* pieces since the garden began */
    u32             tools[SEEDLING_TOOL_COUNT];         /* the level of each; HANDS' is not read */
    u32             buildings[SEEDLING_BUILDING_COUNT]; /* carried, to be built */
    f32             sprinkler_time; /* seconds since the sprinklers watered, or could have */
    u32             lots_bought;
    u32             shelves[SEEDLING_PLANT_COUNT]; /* on the stall, by plant */
    u32             stall_level;                   /* below SEEDLING_STALL_LEVELS: the first is 0 */
    bool            stall_open; /* customers buy, and there is something on the shelves */
    u32             money;
    bool            unlocked[SEEDLING_PLANT_COUNT]; /* its seeds are for sale */
    rb_rng          rng;                            /* where wild seeds appear */
    f32             wild_time;                      /* seconds since the last did, or could have */
    /* The first to come first. Their own generator: other customers move no wild seed. */
    seedling_customer customers[SEEDLING_MAX_CUSTOMERS];
    u32               customer_count;
    u32               next_customer_id;
    rb_rng            customer_rng;
    f32               customer_time; /* seconds since the last came, or could have */
} seedling_state;

/* What is held during a step. */
typedef struct seedling_controls {
    rb_vec2 walk;    /* the direction; longer than 1 it counts as 1, so diagonals are no faster */
    bool    pressed; /* a direction was pressed since the last step: it interrupts a job */
} seedling_controls;

/* What happened in a step: the view logs it, sounds will follow it. */
typedef enum seedling_event_type {
    SEEDLING_EVENT_HOED,
    SEEDLING_EVENT_PLANTED,
    SEEDLING_EVENT_WATERED,
    SEEDLING_EVENT_FILLED,    /* the can, at the well */
    SEEDLING_EVENT_HARVESTED, /* a ripe plant */
    SEEDLING_EVENT_REMOVED,   /* a dead one */
    SEEDLING_EVENT_CLEARED,   /* an obstacle, gone */
    SEEDLING_EVENT_REFUSED,   /* an action, for a reason: seedling_get_refusal */
    SEEDLING_EVENT_FOUND,     /* wild seeds gathered */
    SEEDLING_EVENT_RIPENED,
    SEEDLING_EVENT_DIED,
    SEEDLING_EVENT_APPEARED, /* wild seeds, in the meadow */
    SEEDLING_EVENT_BOUGHT,   /* a lot */
    SEEDLING_EVENT_BUILT,
    SEEDLING_EVENT_TAKEN,     /* what was built, back with the farmer */
    SEEDLING_EVENT_SPRINKLED, /* one, however many the sprinklers and the plants */
    SEEDLING_EVENT_CLOSED,    /* the stall, with the last piece sold */
    SEEDLING_EVENT_SOLD,      /* some pieces, to a customer who wanted them */
    SEEDLING_EVENT_MISSED,    /* a customer wanted what is not on the shelves */
    SEEDLING_EVENT_PASSED,    /* a customer found the stall closed */
} seedling_event_type;

typedef struct seedling_event {
    seedling_event_type type;
    seedling_spot       spot;
    seedling_plant      plant;    /* NONE where there is none */
    u32                 count;    /* HARVESTED, SOLD: pieces; SPRINKLED: plants */
    u32                 coins;    /* SOLD: what was paid */
    seedling_obstacle   obstacle; /* CLEARED, and REFUSED if there is one */
    seedling_building   building; /* BUILT, TAKEN */
    seedling_refusal    refusal;  /* REFUSED */
} seedling_event;

/* A step's events in the order they happened: the jobs first, then the time. */
typedef struct seedling_events {
    seedling_event items[SEEDLING_MAX_EVENTS];
    u32            count;
} seedling_events;

/* ============================================================================
 * Rules
 * ========================================================================== */

/*
 * A new garden, the farmer standing with the feet at `start`, facing down, the first
 * can full, no other tools, no money, the stall closed. The plants with no unlock price,
 * and those it has seeds of, are unlocked. The same `seed` and the same input play the
 * same game.
 */
void seedling_start(seedling_state *state, const seedling_tuning *tuning,
                    const seedling_ground *ground, rb_vec2 start, u64 seed);

/*
 * One step of `dt` seconds: the actions in order (at most SEEDLING_MAX_ACTIONS),
 * where the last step left the farmer. Each begins a job; one that comes during
 * another's, or cannot be done, does nothing. When there is a reason to tell, an
 * event says it. The job goes on: it ends with its effect, or without when a
 * direction is pressed after the step it began in, or when it can no longer be done.
 * Then the sprinklers water, the plants grow and thirst, wild seeds may appear, the customers
 * come, buy and go, and the farmer, with no job, walks as far as what is solid allows, sliding
 * along it and round a corner that only a side of the feet meets. Standing inside a solid cell, it
 * can walk out.
 */
void seedling_step(seedling_state *state, const seedling_action *actions, u32 count,
                   const seedling_controls *controls, f32 dt, seedling_events *events);

/*
 * Other numbers from now on, the garden left as it is: a plant is as far as it
 * was, in its growth and in its condition, so none is watered nor dies of it. A can
 * that became smaller loses what it does not hold, while shelves keep what they
 * have and take no more until there is room.
 */
void seedling_retune(seedling_state *state, const seedling_tuning *tuning);

/*
 * As a save keeps the garden, for who leaves it and may come back: the job under way is not
 * done, the farmer stands still, nobody is on the road.
 */
void seedling_settle(seedling_state *state);

/*
 * So many seeds and so many pieces of the harvest more, as if gathered, of a plant that is
 * unlocked from then on. False, with nothing changed, when they would be more than SEEDLING_MOST.
 */
bool seedling_give(seedling_state *state, seedling_plant plant, u32 seeds, u32 harvest);

/*
 * The tool at `level`; the water a smaller can does not hold is lost. False, with nothing
 * changed, when the tool has no such level, or for the farmer to be without a can.
 */
bool seedling_set_tool(seedling_state *state, seedling_tool tool, u32 level);

/*
 * Whether the cell in front of the farmer is one for the action, even if what it
 * takes is missing: the tool, the seeds, the water, the money, room in the can, a
 * plant that is thirsty. Not for a building the farmer does not carry: nobody misses
 * what was never bought.
 */
bool seedling_is_place_for(const seedling_state *state, seedling_action action);

/*
 * Why the action would be refused: what is missing for it, the can is full, the plants
 * there are still wet, or the cell to work is not the farmer's. NONE when it can be done, and where
 * there is nothing to tell: soil hoed already, a building with nothing to do.
 */
seedling_refusal seedling_get_refusal(const seedling_state *state, seedling_action action);

/* Whether it is one of them: neither NONE nor a value out of the list. */
bool seedling_is_plant(seedling_plant plant);
bool seedling_is_building(seedling_building building);

/* Whether something can be got for it: a tool, water, seeds, money, a well. */
bool seedling_refusal_is_lack(seedling_refusal refusal);

/*
 * Whether the action would do something: the cell is one for it, and nothing is
 * missing. A job under way is not looked at.
 */
bool seedling_can_act(const seedling_state *state, seedling_action action);

/* How long the job under way takes, or 0 without one. */
f32 seedling_job_seconds(const seedling_state *state);

/* How much of the job is done, from 0 to 1; 0 without one. */
f32 seedling_job_progress(const seedling_state *state);

/*
 * The cell the farmer works: the next one, the way it faces, from the one its feet are in. Where
 * that has nothing to work and the feet touch a well, the stall or the shop beside it, that one.
 */
seedling_spot seedling_front_spot(const seedling_state *state);

/* What the map makes of that cell; NONE outside the garden too. */
seedling_place seedling_front_place(const seedling_state *state);

/* What covers it; NONE outside the garden too. */
seedling_obstacle seedling_front_obstacle(const seedling_state *state);

/*
 * The level of the tool to get next to clear `obstacle`: the first, for who has none, though a
 * better one will be needed after it.
 */
u32 seedling_next_tool_level(const seedling_state *state, seedling_obstacle obstacle);

/*
 * How often customers ask for the plant now, beside the others: 0 for one not unlocked, or of which
 * nothing was gathered yet when its `wanted_full_after` is not 0.
 */
u32 seedling_get_wanted(const seedling_state *state, seedling_plant plant);

/* The cell there; NULL outside the garden. */
const seedling_cell *seedling_get_cell(const seedling_ground *ground, seedling_spot spot);

/* Whether the cell stops the farmer: all do outside the garden. */
bool seedling_is_solid(const seedling_ground *ground, seedling_spot spot);

/* How the cell's plant is, by the numbers of `tuning`. */
seedling_condition seedling_get_condition(const seedling_tuning *tuning, const seedling_cell *cell);

/*
 * How much of its condition has passed, from 0 to 1: a thirsty plant at 0.5 is half way to
 * dying. With the condition it says how a plant is whatever the numbers; 0 for those that do
 * not pass (NONE, DEAD, RIPE).
 */
f32 seedling_get_condition_part(const seedling_tuning *tuning, const seedling_cell *cell);

/* The way back: the cell's plant, which must be there, in `condition`, not NONE, for `part` of it.
 */
void seedling_set_condition(const seedling_tuning *tuning, seedling_cell *cell,
                            seedling_condition condition, f32 part);

/* All of them, whatever the plant: of the seeds, of the harvest. */
u32 seedling_count_plants(const u32 counts[SEEDLING_PLANT_COUNT]);

/* The pieces on the stall's shelves, of all kinds. */
u32 seedling_count_shelved(const seedling_state *state);

/* How many the shelves hold, by the stall's level. */
u32 seedling_shelf_room(const seedling_state *state);

/* How many doses the can holds, by its level. */
u32 seedling_can_room(const seedling_state *state);

/* How many cells a can of `level` waters, side by side: at the most SEEDLING_MAX_WATERED. */
u32 seedling_can_width(u32 level);

#define SEEDLING_MAX_WATERED 5u

/*
 * The thirsty plants a watering reaches now, as many as there are doses: the one in front first,
 * then those beside it, along the line across the way the farmer faces. So who walks along a
 * bed with a wide can waters the rows beside it too, none twice. How many are in `out`; 0 when
 * the cell in front has no living plant still to ripen, whatever is beside it.
 */
u32 seedling_get_watered(const seedling_state *state, seedling_spot out[SEEDLING_MAX_WATERED]);

/*
 * Whether there is water for a sprinkler at `spot`: a well, the map's or built, or a pond, within
 * the sprinklers' reach. What is in a lot not bought yet does not count.
 */
bool seedling_has_water_near(const seedling_state *state, seedling_spot spot);

#define SEEDLING_MAX_SPRINKLED 8u

/*
 * The cells a sprinkler at `spot` waters, the eight around it inside the garden and not in a
 * closed lot: how many are in `out`, whatever is in them.
 */
u32 seedling_get_sprinkled(const seedling_ground *ground, seedling_spot spot,
                           seedling_spot out[SEEDLING_MAX_SPRINKLED]);

/*
 * The lot the cell is in, by column and row of lots: 0, 0 is the farmer's first land,
 * -1, 0 what is at its left.
 */
seedling_spot seedling_lot_at(const seedling_ground *ground, seedling_spot spot);

/*
 * The fence of the lot goes, for nothing: its cells are the farmer's, with all that covers them.
 * It counts for the price of the next. False, with nothing changed, when none of it is closed.
 */
bool seedling_open_lot(seedling_state *state, seedling_spot lot);

/* What the next lot costs, whichever it is. */
u32 seedling_lot_price(const seedling_state *state);

/* What clears `obstacle`, which is not NONE. */
seedling_clearing seedling_obstacle_clearing(seedling_obstacle obstacle);

/* How many levels the tool has; 0 for the hands. */
u32 seedling_tool_top_level(seedling_tool tool);

#endif /* SEEDLING_RULES_H */
