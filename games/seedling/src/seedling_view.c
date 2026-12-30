/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The camera that follows the farmer, what each thing looks like, the garden drawn in its order. */
#include "seedling_view.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>
#include <reborn/renderer/animation.h>
#include <reborn/renderer/sprite_sheet.h>
#include <reborn/text/text.h>
#include <reborn/ui/ui.h>

/* The props are not in cells: SEEDLING_PROPS. */
static const rb_sprite_sheet VIEW_SHEETS[SEEDLING_SHEET_COUNT] = {
    [SEEDLING_SHEET_TILES] = {.columns = SEEDLING_TILE_COLUMNS,
                              .cell_width = SEEDLING_CELL,
                              .cell_height = SEEDLING_CELL},
    [SEEDLING_SHEET_FARMER] = {.columns = SEEDLING_FARMER_COLUMNS,
                               .cell_width = SEEDLING_CELL,
                               .cell_height = SEEDLING_PERSON_HEIGHT},
    [SEEDLING_SHEET_CUSTOMERS] = {.columns = SEEDLING_CUSTOMER_COLUMNS,
                                  .cell_width = SEEDLING_CELL,
                                  .cell_height = SEEDLING_PERSON_HEIGHT},
};

/* ============================================================================
 * Camera
 * ========================================================================== */

/* The least of the garden a window shows, world units: x4 at 1280x720, x6 at 1920x1080. */
#define VIEW_WIDTH  320.0f
#define VIEW_HEIGHT 180.0f

/* How ready the camera is, per second: behind a farmer who walks by the speed divided by this. */
#define VIEW_FOLLOW_RATE 8.0f

/*
 * Window pixels per world unit: whole, so that every pixel of the art is as
 * large as the others. In a window smaller than the least, 1: less is shown.
 */
static f32 view_scale(rb_vec2 window) {
    f32 fit_x = window.x / VIEW_WIDTH;
    f32 fit_y = window.y / VIEW_HEIGHT;
    f32 scale = floorf(fit_x < fit_y ? fit_x : fit_y);
    return scale > 1.0f ? scale : 1.0f;
}

/* A camera there, or as near as the garden's edges allow. */
static rb_camera2d view_camera_at(rb_vec2 center, const seedling_state *state, rb_vec2 window) {
    /* A window can shrink to no pixels while the steps go on: any size will do. */
    rb_vec2 size = {window.x >= 1.0f ? window.x : VIEW_WIDTH,
                    window.y >= 1.0f ? window.y : VIEW_HEIGHT};
    size = rb_vec2_scale(size, 1.0f / view_scale(window));
    rb_camera2d camera = rb_camera2d_make(center, size);
    rb_rect     garden = {0.0f, 0.0f, (f32)state->ground.width * SEEDLING_CELL,
                          (f32)state->ground.height * SEEDLING_CELL};
    return rb_camera2d_keep_inside(&camera, window, garden);
}

void seedling_view_start(seedling_view *view, const seedling_state *state, rb_vec2 window) {
    RB_ASSERT(view != NULL && state != NULL);
    view->center = view_camera_at(state->farmer.position, state, window).center;
    view->center_previous = view->center;
    view->bubble = (seedling_bubble){0};
    view->time = 0.0;
}

void seedling_view_update(seedling_view *view, const seedling_state *state, rb_vec2 window,
                          f32 dt) {
    RB_ASSERT(view != NULL && state != NULL);
    view->center_previous = view->center;
    rb_vec2 center = rb_vec2_damp(view->center, state->farmer.position, VIEW_FOLLOW_RATE, dt);
    view->center = view_camera_at(center, state, window).center;
    view->bubble.time_left = fmaxf(view->bubble.time_left - dt, 0.0f);
    view->time += (f64)dt;
}

void seedling_view_hold(seedling_view *view) {
    RB_ASSERT(view != NULL);
    view->center_previous = view->center;
    /* A menu is open: the bubble would come back as it closes, as if to answer that. */
    view->bubble.time_left = 0.0f;
}

rb_camera2d seedling_view_camera(const seedling_view *view, const seedling_state *state,
                                 rb_vec2 window, f32 alpha) {
    RB_ASSERT(view != NULL && state != NULL);
    rb_vec2 center = rb_vec2_lerp(view->center_previous, view->center, alpha);
    /* Kept inside again: the window may have changed size since the step. */
    rb_camera2d camera = view_camera_at(center, state, window);
    /*
     * The corner on a whole pixel of the window, so every pixel of the art is:
     * in between, two tiles side by side could each round their edge its own way.
     */
    f32     scale = view_scale(window);
    rb_vec2 half = rb_vec2_scale(camera.size, 0.5f);
    rb_vec2 corner = rb_vec2_sub(camera.center, half);
    corner = (rb_vec2){roundf(corner.x * scale) / scale, roundf(corner.y * scale) / scale};
    camera.center = rb_vec2_add(corner, half);
    return camera;
}

/* ============================================================================
 * Farmer
 * ========================================================================== */

/* What to add to the standing cell, which its two steps follow: one first, to show at once. */
static const u32          VIEW_WALK_CELLS[] = {1, 0, 2, 0};
static const rb_animation VIEW_WALK = {
    .cells = VIEW_WALK_CELLS, .cell_count = RB_ARRAY_COUNT(VIEW_WALK_CELLS), .cell_time = 0.13f};

/* How often a tool falls, about: the job's time is cut in a whole number of blows. */
#define VIEW_BLOW_SECONDS 0.5f
/* Of each blow: the tool is up until here, and what it hits shakes until there. */
#define VIEW_BLOW_FALLS 0.55f
#define VIEW_BLOW_STILL 0.75f

seedling_swing seedling_view_swing(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    if (!state->job.active) {
        return (seedling_swing){0};
    }
    switch (state->job.action.type) {
    case SEEDLING_ACTION_HOE:
    case SEEDLING_ACTION_CHOP:
    case SEEDLING_ACTION_BREAK:
    case SEEDLING_ACTION_MOW:
        break;
    case SEEDLING_ACTION_WATER:
    case SEEDLING_ACTION_FILL:
    case SEEDLING_ACTION_GATHER:
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_STOCK:
    case SEEDLING_ACTION_OPEN:
    case SEEDLING_ACTION_CLOSE:
    case SEEDLING_ACTION_PLANT:
        return (seedling_swing){.working = true};
    }
    f32 blows = fmaxf(roundf(seedling_job_seconds(state) / VIEW_BLOW_SECONDS), 1.0f);
    f32 at = seedling_job_progress(state) * blows;
    f32 part = at - floorf(at);
    return (seedling_swing){.working = true,
                            .raised = part < VIEW_BLOW_FALLS,
                            .landed = part >= VIEW_BLOW_FALLS && part < VIEW_BLOW_STILL};
}

/* What to add to the standing cell for a farmer who works. */
#define VIEW_RAISED_CELL ((u32)(SEEDLING_FARMER_CELL_DOWN_RAISED - SEEDLING_FARMER_CELL_DOWN))
#define VIEW_STRUCK_CELL ((u32)(SEEDLING_FARMER_CELL_DOWN_STRUCK - SEEDLING_FARMER_CELL_DOWN))

seedling_pose seedling_view_pose(const seedling_farmer *farmer, seedling_swing swing) {
    RB_ASSERT(farmer != NULL);
    /* Facing left is facing right, mirrored. */
    u32 standing = farmer->facing == SEEDLING_FACING_DOWN ? SEEDLING_FARMER_CELL_DOWN
                   : farmer->facing == SEEDLING_FACING_UP ? SEEDLING_FARMER_CELL_UP
                                                          : SEEDLING_FARMER_CELL_RIGHT;
    u32 step = swing.working              ? (swing.raised ? VIEW_RAISED_CELL : VIEW_STRUCK_CELL)
               : farmer->walk_time > 0.0f ? rb_animation_cell_at(&VIEW_WALK, farmer->walk_time)
                                          : 0u;
    return (seedling_pose){.cell = standing + step,
                           .flip_x = farmer->facing == SEEDLING_FACING_LEFT};
}

/* ============================================================================
 * Customers
 * ========================================================================== */

seedling_people seedling_view_people(const seedling_state *state) {
    RB_ASSERT(state != NULL);
    seedling_people people = {.farmer = state->farmer, .customer_count = state->customer_count};
    for (u32 i = 0; i < state->customer_count; ++i) {
        people.customers[i] = state->customers[i];
    }
    return people;
}

rb_vec2 seedling_view_customer_feet(const seedling_people *previous, const seedling_state *state,
                                    const seedling_customer *customer, f32 alpha) {
    RB_ASSERT(previous != NULL && state != NULL && customer != NULL);
    f32 from = customer->x;
    for (u32 i = 0; i < previous->customer_count; ++i) {
        if (previous->customers[i].id == customer->id) {
            from = previous->customers[i].x;
        }
    }
    return (rb_vec2){rb_lerp(from, customer->x, alpha), state->ground.road.y};
}

#define VIEW_CUSTOMER_LOOKS ((u32)SEEDLING_CUSTOMER_CELL_COUNT / SEEDLING_CUSTOMER_COLUMNS)
/* What to add to the first cell for one seen from the back. */
#define VIEW_BACK_CELL ((u32)(SEEDLING_CUSTOMER_CELL_ELDER_BACK - SEEDLING_CUSTOMER_CELL_ELDER))

/*
 * Each id falls 0.618 of a turn after the one before: in no order that shows, all of
 * them as often, and never the same twice in a row.
 */
static u32 view_customer_look(u32 id) {
    u32 turn = id * 2654435769u; /* 0.618 * 2^32: a whole turn is where it wraps */
    return (u32)(((u64)turn * VIEW_CUSTOMER_LOOKS) >> 32);
}

seedling_pose seedling_view_customer_pose(const seedling_customer *customer) {
    RB_ASSERT(customer != NULL);
    u32 step = customer->phase == SEEDLING_CUSTOMER_PHASE_LOOKING
                   ? VIEW_BACK_CELL
                   : rb_animation_cell_at(&VIEW_WALK, customer->time);
    return (seedling_pose){.cell =
                               view_customer_look(customer->id) * SEEDLING_CUSTOMER_COLUMNS + step};
}

/* How long the bubble lasts once the customer goes: a picture to recognize takes longer. */
#define VIEW_PAYS_SECONDS  1.0f
#define VIEW_WANTS_SECONDS 2.0f
/* Words, begun while it looks at the stall. */
#define VIEW_CLOSED_SECONDS 2.0f

seedling_say seedling_view_customer_say(const seedling_customer *customer, bool open) {
    RB_ASSERT(customer != NULL);
    switch (customer->phase) {
    case SEEDLING_CUSTOMER_PHASE_COMING:
        break;
    case SEEDLING_CUSTOMER_PHASE_LOOKING:
        return open ? SEEDLING_SAY_WANTS : SEEDLING_SAY_CLOSED;
    case SEEDLING_CUSTOMER_PHASE_LEAVING:
        if (customer->outcome == SEEDLING_OUTCOME_SERVED && customer->time < VIEW_PAYS_SECONDS) {
            return SEEDLING_SAY_PAYS;
        }
        if (customer->outcome == SEEDLING_OUTCOME_MISSED && customer->time < VIEW_WANTS_SECONDS) {
            return SEEDLING_SAY_WANTS;
        }
        if (customer->outcome == SEEDLING_OUTCOME_CLOSED && customer->time < VIEW_CLOSED_SECONDS) {
            return SEEDLING_SAY_CLOSED;
        }
        break;
    }
    return SEEDLING_SAY_NOTHING;
}

rb_string seedling_view_customer_words(const seedling_customer *customer) {
    /* The plainest first: it is what a new player reads. No "tomorrow": there are no days. */
    static const rb_string WORDS[] = {
        RB_STRING("Closed?\nAnother time, then."), RB_STRING("Shut...\nI'll try again."),
        RB_STRING("I'll come by again!"),          RB_STRING("Still closed?\nI'll be back."),
        RB_STRING("Not open.\nNext time, maybe."),
    };
    RB_ASSERT(customer != NULL);
    return WORDS[customer->id % RB_ARRAY_COUNT(WORDS)];
}

/* ============================================================================
 * Garden
 * ========================================================================== */

static seedling_picture view_tile(u32 tile) {
    return (seedling_picture){SEEDLING_SHEET_TILES, tile};
}

static seedling_picture view_prop(seedling_prop prop) {
    return (seedling_picture){SEEDLING_SHEET_PROPS, prop};
}

typedef struct view_plant_tiles {
    seedling_tile sprout; /* until half way */
    seedling_tile half;
    seedling_tile ripe;
    seedling_tile dead;
    seedling_tile seeds;
    seedling_tile piece; /* small, on the stall's shelves */
} view_plant_tiles;

static const view_plant_tiles VIEW_PLANTS[SEEDLING_PLANT_COUNT] = {
    [SEEDLING_PLANT_CARROT] = {SEEDLING_TILE_CARROT_SPROUT, SEEDLING_TILE_CARROT_HALF,
                               SEEDLING_TILE_CARROT_RIPE, SEEDLING_TILE_CARROT_DEAD,
                               SEEDLING_TILE_CARROT_SEEDS, SEEDLING_TILE_CARROT_PIECE},
    [SEEDLING_PLANT_TULIP] = {SEEDLING_TILE_TULIP_SPROUT, SEEDLING_TILE_TULIP_HALF,
                              SEEDLING_TILE_TULIP_RIPE, SEEDLING_TILE_TULIP_DEAD,
                              SEEDLING_TILE_TULIP_SEEDS, SEEDLING_TILE_TULIP_PIECE},
    [SEEDLING_PLANT_PUMPKIN] = {SEEDLING_TILE_PUMPKIN_SPROUT, SEEDLING_TILE_PUMPKIN_HALF,
                                SEEDLING_TILE_PUMPKIN_RIPE, SEEDLING_TILE_PUMPKIN_DEAD,
                                SEEDLING_TILE_PUMPKIN_SEEDS, SEEDLING_TILE_PUMPKIN_PIECE},
};

/* By level, from the first: a better one looks better. */
static const seedling_tile VIEW_TOOLS[SEEDLING_TOOL_COUNT][SEEDLING_TOOL_LEVEL_MAX] = {
    [SEEDLING_TOOL_AXE] = {SEEDLING_TILE_AXE, SEEDLING_TILE_AXE_BETTER},
    [SEEDLING_TOOL_PICKAXE] = {SEEDLING_TILE_PICKAXE, SEEDLING_TILE_PICKAXE_BETTER},
    [SEEDLING_TOOL_SCYTHE] = {SEEDLING_TILE_SCYTHE},
};

/* All but the trees, larger than a cell. */
static const seedling_tile VIEW_OBSTACLES[SEEDLING_OBSTACLE_COUNT] = {
    [SEEDLING_OBSTACLE_WEEDS] = SEEDLING_TILE_WEEDS,
    [SEEDLING_OBSTACLE_STONE] = SEEDLING_TILE_STONE,
    [SEEDLING_OBSTACLE_TRUNK] = SEEDLING_TILE_TRUNK,
    [SEEDLING_OBSTACLE_BOULDER] = SEEDLING_TILE_BOULDER,
    [SEEDLING_OBSTACLE_BRAMBLES] = SEEDLING_TILE_BRAMBLES,
};

static bool view_is_hoed(const seedling_ground *ground, i32 x, i32 y) {
    const seedling_cell *cell = seedling_get_cell(ground, (seedling_spot){x, y});
    return cell != NULL && cell->hoed;
}

seedling_picture seedling_view_soil(const seedling_state *state, seedling_spot spot) {
    RB_ASSERT(state != NULL);
    const seedling_cell *cell = seedling_get_cell(&state->ground, spot);
    RB_ASSERT(cell != NULL && cell->hoed);
    bool left = view_is_hoed(&state->ground, spot.x - 1, spot.y);
    bool right = view_is_hoed(&state->ground, spot.x + 1, spot.y);
    bool up = view_is_hoed(&state->ground, spot.x, spot.y - 1);
    bool down = view_is_hoed(&state->ground, spot.x, spot.y + 1);
    u32  joined = (up ? 1u : 0u) | (right ? 2u : 0u) | (down ? 4u : 0u) | (left ? 8u : 0u);
    bool wet = seedling_get_condition(&state->tuning, cell) == SEEDLING_CONDITION_GROWING;
    return view_tile((wet ? SEEDLING_TILE_SOIL_WET : SEEDLING_TILE_SOIL_DRY) + joined);
}

/* Outside the garden is not closed either: a lot at its edge has its fence there too. */
static bool view_is_closed(const seedling_ground *ground, i32 x, i32 y) {
    const seedling_cell *cell = seedling_get_cell(ground, (seedling_spot){x, y});
    return cell != NULL && cell->closed;
}

bool seedling_view_fence(const seedling_ground *ground, seedling_spot spot, seedling_picture *out) {
    RB_ASSERT(ground != NULL && out != NULL);
    if (!view_is_closed(ground, spot.x, spot.y)) {
        return false;
    }
    bool          top = !view_is_closed(ground, spot.x, spot.y - 1);
    bool          bottom = !view_is_closed(ground, spot.x, spot.y + 1);
    bool          left = !view_is_closed(ground, spot.x - 1, spot.y);
    bool          right = !view_is_closed(ground, spot.x + 1, spot.y);
    seedling_tile tile;
    if (top) {
        tile = left    ? SEEDLING_TILE_FENCE_TOP_LEFT
               : right ? SEEDLING_TILE_FENCE_TOP_RIGHT
                       : SEEDLING_TILE_FENCE_TOP;
    } else if (bottom) {
        tile = left    ? SEEDLING_TILE_FENCE_BOTTOM_LEFT
               : right ? SEEDLING_TILE_FENCE_BOTTOM_RIGHT
                       : SEEDLING_TILE_FENCE_BOTTOM;
    } else {
        tile = left ? SEEDLING_TILE_FENCE_LEFT : SEEDLING_TILE_FENCE_RIGHT;
    }
    *out = view_tile(tile);
    return top || bottom || left || right;
}

seedling_picture seedling_view_plant(const seedling_cell *cell) {
    RB_ASSERT(cell != NULL && cell->plant != SEEDLING_PLANT_NONE);
    const view_plant_tiles *tiles = &VIEW_PLANTS[cell->plant];
    if (cell->dead) {
        /* Dead before half way: whatever it was going to be. */
        return view_tile(cell->grown < 0.5f ? SEEDLING_TILE_SPROUT_DEAD : tiles->dead);
    }
    return view_tile(cell->grown < 0.5f   ? tiles->sprout
                     : cell->grown < 1.0f ? tiles->half
                                          : tiles->ripe);
}

/* A wave of the wind, from a gust to the next at the same cell. */
#define VIEW_WIND_SECONDS 2.0
/* How much of a wave there is from a cell to the next, on the right and below. */
#define VIEW_WIND_COLUMN 0.11f
#define VIEW_WIND_ROW    0.27f

bool seedling_view_leans(const seedling_tuning *tuning, const seedling_cell *cell,
                         seedling_spot spot, f64 time) {
    seedling_condition condition = seedling_get_condition(tuning, cell);
    if (cell->obstacle != SEEDLING_OBSTACLE_WEEDS && condition != SEEDLING_CONDITION_GROWING &&
        condition != SEEDLING_CONDITION_RIPE) {
        return false;
    }
    /* From left to right: a cell farther that way is behind in the wave. */
    f32 wind = (f32)fmod(time / VIEW_WIND_SECONDS, 1.0);
    f32 at = wind - (f32)spot.x * VIEW_WIND_COLUMN - (f32)spot.y * VIEW_WIND_ROW;
    return at - floorf(at) < 0.5f;
}

seedling_picture seedling_view_obstacle(seedling_obstacle obstacle, seedling_spot spot) {
    RB_ASSERT(obstacle > SEEDLING_OBSTACLE_NONE && obstacle < SEEDLING_OBSTACLE_COUNT);
    if (obstacle == SEEDLING_OBSTACLE_TREE) {
        /* Mixed, with no pattern to be seen. */
        bool first = (spot.x * 7 + spot.y * 13) % 5 < 3;
        return view_prop(first ? SEEDLING_PROP_TREE_1 : SEEDLING_PROP_TREE_2);
    }
    return view_tile(VIEW_OBSTACLES[obstacle]);
}

/* The tool at `level`; a hand at 0, for who has none. */
static seedling_picture view_tool_picture(seedling_tool tool, u32 level) {
    RB_ASSERT(level <= seedling_tool_top_level(tool));
    return view_tile(level == 0 ? SEEDLING_TILE_HAND : VIEW_TOOLS[tool][level - 1]);
}

/* What the action is done with. */
static seedling_picture view_action_picture(const seedling_state *state, seedling_action action) {
    if (action.type == SEEDLING_ACTION_PLANT) {
        return view_tile(VIEW_PLANTS[action.plant].seeds);
    }
    switch (action.type) {
    case SEEDLING_ACTION_HOE:
        return view_tile(SEEDLING_TILE_HOE);
    case SEEDLING_ACTION_WATER:
    case SEEDLING_ACTION_FILL:
        return view_tile(SEEDLING_TILE_CAN);
    case SEEDLING_ACTION_CHOP:
        return view_tool_picture(SEEDLING_TOOL_AXE, state->tools[SEEDLING_TOOL_AXE]);
    case SEEDLING_ACTION_BREAK:
        return view_tool_picture(SEEDLING_TOOL_PICKAXE, state->tools[SEEDLING_TOOL_PICKAXE]);
    case SEEDLING_ACTION_MOW:
        return view_tool_picture(SEEDLING_TOOL_SCYTHE, state->tools[SEEDLING_TOOL_SCYTHE]);
    case SEEDLING_ACTION_OPEN:
    case SEEDLING_ACTION_CLOSE:
        return view_tile(SEEDLING_TILE_SIGN);
    case SEEDLING_ACTION_GATHER:
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_STOCK:
    case SEEDLING_ACTION_PLANT:
        break;
    }
    return view_tile(SEEDLING_TILE_HAND);
}

seedling_picture seedling_view_lack(seedling_lack lack, seedling_obstacle obstacle,
                                    seedling_plant plant) {
    RB_ASSERT(lack != SEEDLING_LACK_NONE);
    switch (lack) {
    case SEEDLING_LACK_TOOL: {
        seedling_clearing clearing = seedling_obstacle_clearing(obstacle);
        return view_tool_picture(clearing.tool, clearing.level);
    }
    case SEEDLING_LACK_WATER:
        return view_tile(SEEDLING_TILE_CAN_EMPTY);
    case SEEDLING_LACK_ROOM:
        return view_tile(SEEDLING_TILE_CAN);
    case SEEDLING_LACK_LAND:
        return view_tile(SEEDLING_TILE_HOE_CROSSED);
    case SEEDLING_LACK_LOT:
        return view_tile(SEEDLING_TILE_SIGN);
    case SEEDLING_LACK_HARVEST:
        return view_tile(SEEDLING_TILE_HAND);
    case SEEDLING_LACK_SHELVES:
        return view_tile(SEEDLING_TILE_PUMPKIN_RIPE);
    case SEEDLING_LACK_SEEDS:
    case SEEDLING_LACK_NONE:
        break;
    }
    return view_tile(VIEW_PLANTS[plant].seeds);
}

/* Enough to be seen, not to be in the way of the next cells. */
#define VIEW_BUBBLE_SECONDS 1.0f

void seedling_view_show(seedling_view *view, const seedling_state *state,
                        const seedling_events *events) {
    RB_ASSERT(view != NULL && state != NULL && events != NULL);
    for (u32 i = 0; i < events->count; ++i) {
        const seedling_event *event = &events->items[i];
        if (event->type == SEEDLING_EVENT_REFUSED) {
            view->bubble = (seedling_bubble){
                .time_left = VIEW_BUBBLE_SECONDS,
                .spot = event->spot,
                .below = state->farmer.facing == SEEDLING_FACING_DOWN,
                .picture = seedling_view_lack(event->lack, event->obstacle, event->plant),
                .says = seedling_input_lack_label(event->lack, event->obstacle)};
        }
    }
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/* A picture with its top left at (x, y), a pixel of the art `scale` units of the space large. */
static void view_draw_picture(const seedling_art *art, seedling_picture picture, f32 x, f32 y,
                              f32 scale, rb_color color, rb_renderer *renderer) {
    const rb_rect source =
        picture.sheet == SEEDLING_SHEET_PROPS
            ? SEEDLING_PROPS[picture.cell].source
            : rb_sprite_sheet_cell_region(&VIEW_SHEETS[picture.sheet], picture.cell);
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {x, y, source.width * scale, source.height * scale},
                               .texture = art->sheets[picture.sheet],
                               .source = source,
                               .color = color});
}

static rb_color view_white(f32 alpha) {
    return rb_color_srgb(1.0f, 1.0f, 1.0f, alpha);
}

/*
 * A piece of the interface as large as `rect`. `scale` is for one cut in nine: how large a
 * pixel of its corners is, in units of the space.
 */
static void view_draw_piece(const seedling_art *art, seedling_piece piece, rb_rect rect, f32 scale,
                            rb_renderer *renderer) {
    const seedling_piece_region *region = &SEEDLING_PIECES[piece];
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = rect,
                                                   .texture = art->pieces,
                                                   .source = region->source,
                                                   .slice = region->slice,
                                                   .slice_scale = scale,
                                                   .color = view_white(1.0f)});
}

/* A pixel of the art `scale` units of the space large. */
static void view_draw_coin(const seedling_art *art, rb_vec2 middle, f32 scale,
                           rb_renderer *renderer) {
    const rb_rect source = SEEDLING_PIECES[SEEDLING_PIECE_COIN].source;
    rb_vec2       size = {source.width * scale, source.height * scale};
    view_draw_piece(art, SEEDLING_PIECE_COIN,
                    (rb_rect){middle.x - size.x * 0.5f, middle.y - size.y * 0.5f, size.x, size.y},
                    1.0f, renderer);
}

/*
 * A picture that stands on a cell, in its middle: what is larger rises over those
 * behind. `shift` moves it sideways, in units.
 */
static void view_draw_shaken(const seedling_art *art, seedling_picture picture, seedling_spot spot,
                             f32 shift, rb_color color, rb_renderer *renderer) {
    f32 x = (f32)spot.x * SEEDLING_CELL + shift;
    f32 y = (f32)spot.y * SEEDLING_CELL;
    if (picture.sheet == SEEDLING_SHEET_PROPS) {
        const rb_vec2 foot = SEEDLING_PROPS[picture.cell].foot;
        x += SEEDLING_CELL * 0.5f - foot.x;
        y += SEEDLING_CELL - foot.y;
    }
    view_draw_picture(art, picture, x, y, 1.0f, color, renderer);
}

static void view_draw_at(const seedling_art *art, seedling_picture picture, seedling_spot spot,
                         rb_color color, rb_renderer *renderer) {
    view_draw_shaken(art, picture, spot, 0.0f, color, renderer);
}

/* A blow just fell on that cell. */
static bool view_is_hit(const seedling_state *state, seedling_spot spot) {
    seedling_spot front = seedling_front_spot(&state->farmer);
    return spot.x == front.x && spot.y == front.y && seedling_view_swing(state).landed;
}

/* Something of the map stands in front of the cell: a pine there hides it whole. */
static bool view_is_behind_prop(const seedling_map *map, seedling_spot spot) {
    return seedling_map_get_prop(map, (seedling_spot){spot.x, spot.y + 1}) != SEEDLING_PROP_COUNT;
}

/* The picture after a living plant's or the weeds' is the same, leaning. */
static seedling_picture view_lean(seedling_picture picture, bool leans) {
    picture.cell += leans ? 1u : 0u;
    return picture;
}

u32 seedling_view_shelves(const seedling_state *state,
                          seedling_picture      out[SEEDLING_MAX_SHOWN_PIECES]) {
    RB_ASSERT(state != NULL && out != NULL);
    if (!state->stall_open) {
        return 0;
    }
    u32 count = 0;
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        for (u32 i = 0; i < state->shelves[plant] && count < SEEDLING_MAX_SHOWN_PIECES; ++i) {
            out[count++] = view_tile(VIEW_PLANTS[plant].piece);
        }
    }
    return count;
}

/* Where the pieces are, in units from the top left of the cell the stall stands on. */
#define VIEW_SHELF_LEFT    (-17.0f)
#define VIEW_SHELF_STEP    7.0f
#define VIEW_SHELF_ROW     6u
#define VIEW_SHELF_COUNTER (-13.0f)
#define VIEW_SHELF_BEHIND  (-18.0f)

/* The stall and what is on it: the shelf behind first, which the counter's pieces cover. */
static void view_draw_stall(const seedling_art *art, const seedling_state *state,
                            seedling_spot spot, rb_renderer *renderer) {
    seedling_picture pieces[SEEDLING_MAX_SHOWN_PIECES];
    view_draw_at(art,
                 view_prop(state->stall_open ? SEEDLING_PROP_STALL : SEEDLING_PROP_STALL_CLOSED),
                 spot, view_white(1.0f), renderer);
    for (u32 i = seedling_view_shelves(state, pieces); i-- > 0;) {
        f32 x = VIEW_SHELF_LEFT + VIEW_SHELF_STEP * (f32)(i % VIEW_SHELF_ROW);
        f32 y = i < VIEW_SHELF_ROW ? VIEW_SHELF_COUNTER : VIEW_SHELF_BEHIND;
        view_draw_picture(art, pieces[i], (f32)spot.x * SEEDLING_CELL + x,
                          (f32)spot.y * SEEDLING_CELL + y, 1.0f, view_white(1.0f), renderer);
    }
}

/* What stands on a cell. */
static void view_draw_cell(const seedling_art *art, const seedling_map *map,
                           const seedling_state *state, seedling_spot spot,
                           const seedling_cell *cell, f64 time, rb_renderer *renderer) {
    const bool       leans = seedling_view_leans(&state->tuning, cell, spot, time);
    const rb_color   white = view_white(1.0f);
    seedling_prop    prop = seedling_map_get_prop(map, spot);
    seedling_picture fence;
    if (prop == SEEDLING_PROP_STALL) {
        view_draw_stall(art, state, spot, renderer);
    } else if (prop != SEEDLING_PROP_COUNT) {
        view_draw_at(art, view_prop(prop), spot, white, renderer);
    }
    if (seedling_view_fence(&state->ground, spot, &fence)) {
        view_draw_at(art, fence, spot, white, renderer);
    }
    if (cell->obstacle != SEEDLING_OBSTACLE_NONE) {
        view_draw_shaken(art, view_lean(seedling_view_obstacle(cell->obstacle, spot), leans), spot,
                         view_is_hit(state, spot) ? 1.0f : 0.0f, white, renderer);
    }
    if (cell->wild && !view_is_behind_prop(map, spot)) {
        view_draw_at(art, view_tile(SEEDLING_TILE_WILD_SEEDS), spot, white, renderer);
    }
    if (cell->plant != SEEDLING_PLANT_NONE) {
        bool dying = seedling_get_condition(&state->tuning, cell) == SEEDLING_CONDITION_DYING;
        view_draw_at(art, view_lean(seedling_view_plant(cell), leans), spot,
                     dying ? rb_color_srgb(1.0f, 0.7f, 0.35f, 1.0f) : white, renderer);
    }
}

/* The figure stands on the bottom of the feet's box. */
static f32 view_person_bottom(rb_vec2 feet) {
    return feet.y + SEEDLING_FEET.y * 0.5f;
}

i32 seedling_view_row(rb_vec2 feet) {
    /* Against what is solid below, the bottom is on the edge between two rows: still the upper. */
    return (i32)ceilf(view_person_bottom(feet) / SEEDLING_CELL) - 1;
}

static void view_draw_person(const seedling_art *art, seedling_sheet sheet, seedling_pose pose,
                             rb_vec2 feet, rb_color color, rb_renderer *renderer) {
    rb_renderer_draw_sprite(
        renderer,
        &(rb_sprite){.rect = {feet.x - SEEDLING_CELL * 0.5f,
                              view_person_bottom(feet) - SEEDLING_PERSON_HEIGHT, SEEDLING_CELL,
                              SEEDLING_PERSON_HEIGHT},
                     .texture = art->sheets[sheet],
                     .source = rb_sprite_sheet_cell_region(&VIEW_SHEETS[sheet], pose.cell),
                     .flip_x = pose.flip_x,
                     .color = color});
}

static void view_draw_customers(const seedling_art *art, const seedling_people *previous,
                                const seedling_state *state, f32 alpha, rb_renderer *renderer) {
    const seedling_road *road = &state->ground.road;
    for (u32 i = 0; i < state->customer_count; ++i) {
        const seedling_customer *customer = &state->customers[i];
        rb_vec2 feet = seedling_view_customer_feet(previous, state, customer, alpha);
        /* The road ends at the wood, inside the garden: they fade in and out there, in a cell. */
        f32 inside = fminf(feet.x - road->from_x, road->to_x - feet.x);
        view_draw_person(art, SEEDLING_SHEET_CUSTOMERS, seedling_view_customer_pose(customer), feet,
                         view_white(rb_clamp(inside / SEEDLING_CELL, 0.0f, 1.0f)), renderer);
    }
}

/*
 * Where a tool's picture is from the farmer's, both from their top left, so that its
 * handle is in the hands; facing left is facing right, mirrored.
 */
static const rb_vec2 VIEW_TOOL_RAISED = {11.0f, 2.0f};
static const rb_vec2 VIEW_TOOL_STRUCK[] = {[SEEDLING_FACING_DOWN] = {3.0f, 25.0f},
                                           [SEEDLING_FACING_UP] = {3.0f, -3.0f},
                                           [SEEDLING_FACING_LEFT] = {10.0f, 20.0f},
                                           [SEEDLING_FACING_RIGHT] = {10.0f, 20.0f}};
/* What is carried in both hands: the can, a packet of seeds. */
static const rb_vec2 VIEW_LOAD[] = {[SEEDLING_FACING_DOWN] = {1.0f, 20.0f},
                                    [SEEDLING_FACING_UP] = {5.0f, -1.0f},
                                    [SEEDLING_FACING_LEFT] = {12.0f, 14.0f},
                                    [SEEDLING_FACING_RIGHT] = {12.0f, 14.0f}};

/* The can is level at first, then pours until the end; at the well it is dipped this often. */
#define VIEW_POUR_FROM   0.25f
#define VIEW_DIP_SECONDS 0.6f
#define VIEW_DIP_DEPTH   3.0f

static const u32          VIEW_POUR_CELLS[] = {SEEDLING_TILE_POURING_1, SEEDLING_TILE_POURING_2};
static const rb_animation VIEW_POUR = {
    .cells = VIEW_POUR_CELLS, .cell_count = RB_ARRAY_COUNT(VIEW_POUR_CELLS), .cell_time = 0.1f};

/* How the farmer holds what it works with. */
typedef struct view_held {
    seedling_picture picture;
    rb_vec2          offset; /* from the farmer's picture, facing right */
    f32              rotation;
    bool             flip_x;
    bool             pours; /* water falls on the cell */
} view_held;

static view_held view_hold_can(const seedling_state *state) {
    const seedling_job *job = &state->job;
    view_held           held = {.picture = view_tile(SEEDLING_TILE_CAN),
                                .offset = VIEW_LOAD[state->farmer.facing],
                                .flip_x = true}; /* its picture pours to the left */
    if (job->action.type == SEEDLING_ACTION_FILL) {
        bool down = fmodf(job->time, VIEW_DIP_SECONDS) >= VIEW_DIP_SECONDS * 0.5f;
        held.offset.y += down ? VIEW_DIP_DEPTH : 0.0f;
    } else if (seedling_job_progress(state) >= VIEW_POUR_FROM) {
        held.picture = view_tile(SEEDLING_TILE_CAN_TILTED);
        held.pours = true;
    }
    return held;
}

static view_held view_hold_tool(const seedling_state *state) {
    view_held held = {.picture = view_action_picture(state, state->job.action),
                      .offset = VIEW_TOOL_RAISED};
    if (!seedling_view_swing(state).raised) {
        held.offset = VIEW_TOOL_STRUCK[state->farmer.facing];
        /* A quarter turn, which keeps the pixels whole; upward the tool is right as it is. */
        held.rotation = state->farmer.facing == SEEDLING_FACING_UP ? 0.0f : RB_PI * 0.5f;
    }
    return held;
}

/* What the farmer works with, in its hands; nothing without a job or with bare ones. */
static void view_draw_held(const seedling_art *art, const seedling_state *state, rb_vec2 feet,
                           rb_renderer *renderer) {
    const seedling_job *job = &state->job;
    if (!job->active) {
        return;
    }
    const bool leftward = state->farmer.facing == SEEDLING_FACING_LEFT;
    view_held  held;
    switch (job->action.type) {
    case SEEDLING_ACTION_GATHER:
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_STOCK:
    case SEEDLING_ACTION_OPEN:
    case SEEDLING_ACTION_CLOSE:
        return;
    case SEEDLING_ACTION_WATER:
    case SEEDLING_ACTION_FILL:
        held = view_hold_can(state);
        break;
    case SEEDLING_ACTION_PLANT:
        /* The packet of the seeds is not mirrored: what is on it would be. */
        held = (view_held){.picture = view_action_picture(state, job->action),
                           .offset = VIEW_LOAD[state->farmer.facing],
                           .flip_x = leftward};
        break;
    case SEEDLING_ACTION_HOE:
    case SEEDLING_ACTION_CHOP:
    case SEEDLING_ACTION_BREAK:
    case SEEDLING_ACTION_MOW:
    default:
        held = view_hold_tool(state);
        break;
    }
    const rb_sprite_sheet *sheet = &VIEW_SHEETS[held.picture.sheet];
    rb_renderer_draw_sprite(
        renderer,
        &(rb_sprite){
            .rect = {feet.x - SEEDLING_CELL * 0.5f + (leftward ? -held.offset.x : held.offset.x),
                     view_person_bottom(feet) - SEEDLING_PERSON_HEIGHT + held.offset.y,
                     SEEDLING_CELL, SEEDLING_CELL},
            .rotation = leftward ? -held.rotation : held.rotation,
            .texture = art->sheets[held.picture.sheet],
            .source = rb_sprite_sheet_cell_region(sheet, held.picture.cell),
            .flip_x = held.flip_x != leftward,
            .color = view_white(1.0f)});
    if (held.pours) {
        view_draw_at(art, view_tile(rb_animation_cell_at(&VIEW_POUR, job->time)),
                     seedling_front_spot(&state->farmer), view_white(1.0f), renderer);
    }
}

/* Cells, the last column and row not included. */
typedef struct view_cells {
    seedling_spot first;
    seedling_spot last;
} view_cells;

static view_cells view_cells_in(rb_rect area) {
    return (view_cells){{(i32)floorf(area.x / SEEDLING_CELL), (i32)floorf(area.y / SEEDLING_CELL)},
                        {(i32)ceilf((area.x + area.width) / SEEDLING_CELL),
                         (i32)ceilf((area.y + area.height) / SEEDLING_CELL)}};
}

/* The hoed soil, flat: under everything that stands, whatever its row. */
static void view_draw_soil(const seedling_art *art, const seedling_state *state, view_cells shown,
                           rb_renderer *renderer) {
    for (i32 y = shown.first.y; y < shown.last.y; ++y) {
        for (i32 x = shown.first.x; x < shown.last.x; ++x) {
            if (view_is_hoed(&state->ground, x, y)) {
                seedling_spot spot = {x, y};
                view_draw_at(art, seedling_view_soil(state, spot), spot, view_white(1.0f),
                             renderer);
            }
        }
    }
}

/*
 * What stands, from the far row to the near one, the farmer and the customers before the
 * row their feet are in: behind what grows where they are, in front of what is farther.
 * What the farmer works with covers the cell it works, or is behind the farmer who faces up.
 */
static void view_draw_standing(const seedling_art *art, const seedling_map *map,
                               const seedling_people *previous, const seedling_state *state,
                               f64 time, f32 alpha, rb_rect area, rb_renderer *renderer) {
    rb_vec2 feet = rb_vec2_lerp(previous->farmer.position, state->farmer.position, alpha);
    i32     farmer_row = seedling_view_row(feet);
    i32     road_row = seedling_view_row((rb_vec2){0.0f, state->ground.road.y});
    bool    beyond = state->ground.road.y < feet.y; /* on the same row, the nearer is over */
    bool    upward = state->farmer.facing == SEEDLING_FACING_UP;
    i32     held_row = farmer_row + (state->farmer.facing == SEEDLING_FACING_DOWN ? 1 : 0);

    /* Only the cells shown, the garden is several windows large, and those whose props reach in. */
    view_cells cells =
        view_cells_in((rb_rect){area.x - SEEDLING_PROP_ASIDE, area.y - SEEDLING_PROP_BELOW,
                                area.width + 2.0f * SEEDLING_PROP_ASIDE,
                                area.height + SEEDLING_PROP_BELOW + SEEDLING_PROP_ABOVE});
    for (i32 y = cells.first.y; y < cells.last.y; ++y) {
        if (y == road_row && beyond) {
            view_draw_customers(art, previous, state, alpha, renderer);
        }
        if (y == farmer_row) {
            if (upward) {
                view_draw_held(art, state, feet, renderer);
            }
            view_draw_person(art, SEEDLING_SHEET_FARMER,
                             seedling_view_pose(&state->farmer, seedling_view_swing(state)), feet,
                             view_white(1.0f), renderer);
        }
        if (y == road_row && !beyond) {
            view_draw_customers(art, previous, state, alpha, renderer);
        }
        for (i32 x = cells.first.x; x < cells.last.x; ++x) {
            seedling_spot        spot = {x, y};
            const seedling_cell *cell = seedling_get_cell(&state->ground, spot);
            if (cell != NULL) {
                view_draw_cell(art, map, state, spot, cell, time, renderer);
            }
        }
        if (y == held_row && !upward) {
            view_draw_held(art, state, feet, renderer);
        }
    }
}

/*
 * What a tree would hide, over all: a drop on each plant that asks for water, and the
 * wild seeds behind a prop. The others stay in their row, or they would cover the farmer.
 */
static void view_draw_signs(const seedling_art *art, const seedling_map *map,
                            const seedling_state *state, view_cells shown, rb_renderer *renderer) {
    for (i32 y = shown.first.y; y < shown.last.y; ++y) {
        for (i32 x = shown.first.x; x < shown.last.x; ++x) {
            seedling_spot        spot = {x, y};
            const seedling_cell *cell = seedling_get_cell(&state->ground, spot);
            seedling_condition   condition = cell == NULL
                                                 ? SEEDLING_CONDITION_NONE
                                                 : seedling_get_condition(&state->tuning, cell);
            if (cell != NULL && cell->wild && view_is_behind_prop(map, spot)) {
                view_draw_at(art, view_tile(SEEDLING_TILE_WILD_SEEDS), spot, view_white(1.0f),
                             renderer);
            }
            if (condition == SEEDLING_CONDITION_THIRSTY || condition == SEEDLING_CONDITION_DYING) {
                view_draw_at(art, view_tile(SEEDLING_TILE_DROP), spot, view_white(1.0f), renderer);
            }
        }
    }
}

static void view_draw_front(const seedling_state *state, seedling_use use, rb_renderer *renderer) {
    seedling_spot spot = seedling_front_spot(&state->farmer);
    rb_color      color = use == SEEDLING_USE_NOTHING ? view_white(0.25f)
                          : use == SEEDLING_USE_LACK  ? rb_color_srgb(1.0f, 0.55f, 0.15f, 1.0f)
                                                      : view_white(1.0f);
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {(f32)spot.x * SEEDLING_CELL, (f32)spot.y * SEEDLING_CELL,
                                        SEEDLING_CELL, SEEDLING_CELL},
                               .border_width = 1.0f,
                               .border_color = color});
}

/* In units. */
#define VIEW_BAR_MARGIN 1.0f
#define VIEW_BAR_HEIGHT 5.0f
#define VIEW_BAR_BORDER 1.0f

/* The jobs that take less have no bar: the gesture says enough. */
#define VIEW_BAR_FROM_SECONDS 1.0f

/* How far the job is, at the bottom of its cell: it fills by whole pixels of the art. */
static void view_draw_job(const seedling_art *art, const seedling_state *state,
                          rb_renderer *renderer) {
    if (seedling_job_seconds(state) < VIEW_BAR_FROM_SECONDS) {
        return;
    }
    seedling_spot spot = seedling_front_spot(&state->farmer);
    rb_rect       bar = {(f32)spot.x * SEEDLING_CELL + VIEW_BAR_MARGIN,
                         (f32)(spot.y + 1) * SEEDLING_CELL - VIEW_BAR_MARGIN - VIEW_BAR_HEIGHT,
                         SEEDLING_CELL - 2.0f * VIEW_BAR_MARGIN, VIEW_BAR_HEIGHT};
    const f32     inside = bar.width - 2.0f * VIEW_BAR_BORDER;
    rb_rect       done = {bar.x + VIEW_BAR_BORDER, bar.y + VIEW_BAR_BORDER,
                          floorf(inside * seedling_job_progress(state)),
                          bar.height - 2.0f * VIEW_BAR_BORDER};
    view_draw_piece(art, SEEDLING_PIECE_BAR, bar, 1.0f, renderer);
    if (done.width > 0.0f) {
        view_draw_piece(art, SEEDLING_PIECE_BAR_DONE, done, 1.0f, renderer);
    }
}

/* In units; the bubble holds a picture of 16. */
#define VIEW_BUBBLE_SIZE   22.0f
#define VIEW_BUBBLE_BORDER 1.0f
#define VIEW_BUBBLE_GAP    4.0f

/*
 * A speech bubble over `point`, or under it, whose tail points there. Its box, still
 * empty: as large as `size`, a pixel of the art `unit` units of the space large.
 */
static rb_rect view_draw_bubble(const seedling_art *art, rb_vec2 point, bool below, rb_vec2 size,
                                f32 unit, rb_renderer *renderer) {
    const f32 gap = VIEW_BUBBLE_GAP * unit;
    const f32 border = VIEW_BUBBLE_BORDER * unit;
    rb_rect box = {point.x - size.x * 0.5f, below ? point.y + gap : point.y - gap - size.y, size.x,
                   size.y};
    /* The tail's base covers the box's outline there: the two are one shape. */
    seedling_piece piece = below ? SEEDLING_PIECE_BUBBLE_TAIL_UP : SEEDLING_PIECE_BUBBLE_TAIL_DOWN;
    const rb_rect  source = SEEDLING_PIECES[piece].source;
    rb_vec2        tail = {source.width * unit, source.height * unit};
    view_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, unit, renderer);
    view_draw_piece(art, piece,
                    (rb_rect){box.x + floorf((box.width - tail.x) * 0.5f), /* on a whole pixel */
                              below ? box.y + border - tail.y : box.y + box.height - border, tail.x,
                              tail.y},
                    unit, renderer);
    return box;
}

/* The size of one that holds a picture, in the garden. */
static const rb_vec2 VIEW_PICTURE_BUBBLE = {VIEW_BUBBLE_SIZE, VIEW_BUBBLE_SIZE};

static void view_draw_bubble_picture(const seedling_art *art, seedling_picture picture, rb_rect box,
                                     rb_renderer *renderer) {
    const f32 inside = (VIEW_BUBBLE_SIZE - SEEDLING_CELL) * 0.5f;
    view_draw_picture(art, picture, box.x + inside, box.y + inside, 1.0f, view_white(1.0f),
                      renderer);
}

/* Why the last action was refused, beside its cell. */
static void view_draw_refusal(const seedling_art *art, const seedling_bubble *bubble,
                              rb_renderer *renderer) {
    if (bubble->time_left <= 0.0f) {
        return;
    }
    rb_vec2 point = {((f32)bubble->spot.x + 0.5f) * SEEDLING_CELL,
                     (f32)(bubble->spot.y + (bubble->below ? 1 : 0)) * SEEDLING_CELL};
    view_draw_bubble_picture(
        art, bubble->picture,
        view_draw_bubble(art, point, bubble->below, VIEW_PICTURE_BUBBLE, 1.0f, renderer), renderer);
}

/* From the feet to the top of the head, in units: the customers are all about as tall. */
#define VIEW_CUSTOMER_HEAD 21.0f

static void view_draw_customer_bubbles(const seedling_art *art, const seedling_people *previous,
                                       const seedling_state *state, f32 alpha,
                                       rb_renderer *renderer) {
    for (u32 i = 0; i < state->customer_count; ++i) {
        const seedling_customer *customer = &state->customers[i];
        seedling_say             say = seedling_view_customer_say(customer, state->stall_open);
        if (say == SEEDLING_SAY_NOTHING || say == SEEDLING_SAY_CLOSED) {
            continue; /* words are of the interface: view_draw_customer_words */
        }
        rb_vec2 feet = seedling_view_customer_feet(previous, state, customer, alpha);
        rb_rect box = view_draw_bubble(art, (rb_vec2){feet.x, feet.y - VIEW_CUSTOMER_HEAD}, false,
                                       VIEW_PICTURE_BUBBLE, 1.0f, renderer);
        if (say == SEEDLING_SAY_WANTS) {
            view_draw_bubble_picture(art, view_tile(VIEW_PLANTS[customer->wants].ripe), box,
                                     renderer);
        } else {
            view_draw_coin(art, rb_rect_center(box), 1.0f, renderer);
        }
    }
}

/* ============================================================================
 * Interface
 * ========================================================================== */

/* A row, in units: the picture between two spaces, the text, a space. */
#define VIEW_ROW_HEIGHT 20.0f
#define VIEW_ROW_BEFORE 3.0f
#define VIEW_ROW_GAP    5.0f
#define VIEW_ROW_AFTER  6.0f

/* Paper around a row that is alone in its box, in units. */
#define VIEW_BOX_BORDER 2.0f
#define VIEW_BOX_HEIGHT (VIEW_ROW_HEIGHT + 2.0f * VIEW_BOX_BORDER)

/* How much of a picture is seen when what it stands for cannot be had now. */
#define VIEW_FADED 0.6f

static rb_text_style view_text_style(const seedling_art *art, f32 unit, bool faded) {
    /* At its own size: a pixel of the font is a unit. */
    rb_font_metrics metrics = rb_font_get_metrics(art->font);
    return (rb_text_style){.font = art->font,
                           .size = (metrics.ascent + metrics.descent) * unit,
                           .color = faded ? SEEDLING_INK_FADED : SEEDLING_INK,
                           .align_y = RB_TEXT_ALIGN_MIDDLE};
}

/* `picture` in the middle of `slot`, as wide as it is. */
static void view_draw_in_slot(const seedling_art *art, seedling_picture picture, rb_rect slot,
                              f32 unit, bool faded, rb_renderer *renderer) {
    view_draw_picture(art, picture, slot.x, rb_rect_center(slot).y - SEEDLING_CELL * 0.5f * unit,
                      unit, view_white(faded ? VIEW_FADED : 1.0f), renderer);
}

/* A picture and a text in `row`, which the text never leaves. */
static void view_draw_row(const seedling_art *art, const rb_ui_layout *layout, rb_rect row,
                          seedling_picture picture, rb_string text, bool faded,
                          rb_renderer *renderer) {
    rb_text_style style = view_text_style(art, layout->unit, faded);
    rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, VIEW_ROW_BEFORE, 0.0f);
    rb_rect slot = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, SEEDLING_CELL, VIEW_ROW_GAP);
    view_draw_in_slot(art, picture, slot, layout->unit, faded, renderer);
    rb_text_draw(renderer, row.x, rb_rect_center(row).y, &style,
                 rb_text_fit(&style, text, row.width));
}

/* The paper around the words, in units. */
#define VIEW_WORDS_ASIDE 6.0f
#define VIEW_WORDS_ABOVE 4.0f
/* The font's space over its letters is less than the paper's shade under them. */
#define VIEW_WORDS_BELOW 5.0f

/* What the customers say in words, over their heads: as large as the interface, not the garden. */
static void view_draw_customer_words(const seedling_art *art, const seedling_people *previous,
                                     const seedling_state *state, f32 alpha,
                                     const rb_camera2d *camera, const rb_ui_layout *layout,
                                     rb_renderer *renderer) {
    const f32     unit = layout->unit;
    rb_text_style style = view_text_style(art, unit, false);
    style.align_y = RB_TEXT_ALIGN_TOP;
    for (u32 i = 0; i < state->customer_count; ++i) {
        const seedling_customer *customer = &state->customers[i];
        if (seedling_view_customer_say(customer, state->stall_open) != SEEDLING_SAY_CLOSED) {
            continue;
        }
        rb_string words = seedling_view_customer_words(customer);
        rb_vec2   size = rb_text_measure(&style, words);
        size.x += 2.0f * VIEW_WORDS_ASIDE * unit;
        size.y += (VIEW_WORDS_ABOVE + VIEW_WORDS_BELOW) * unit;
        rb_vec2 feet = seedling_view_customer_feet(previous, state, customer, alpha);
        rb_vec2 head = rb_camera2d_world_to_screen(camera, layout->window,
                                                   (rb_vec2){feet.x, feet.y - VIEW_CUSTOMER_HEAD});
        /* The left edge on a whole pixel, for the letters to be sharp. */
        head.x = roundf(head.x - size.x * 0.5f) + size.x * 0.5f;
        rb_rect box =
            view_draw_bubble(art, (rb_vec2){head.x, roundf(head.y)}, false, size, unit, renderer);
        rb_text_draw(renderer, box.x + VIEW_WORDS_ASIDE * unit, box.y + VIEW_WORDS_ABOVE * unit,
                     &style, words);
    }
}

u32 seedling_view_goods(const seedling_state *state, seedling_good out[SEEDLING_MAX_GOODS]) {
    RB_ASSERT(state != NULL && out != NULL);
    u32 count = 0;
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        if (state->unlocked[plant]) {
            out[count++] =
                (seedling_good){view_tile(VIEW_PLANTS[plant].seeds), state->seeds[plant]};
            out[count++] =
                (seedling_good){view_tile(VIEW_PLANTS[plant].ripe), state->harvest[plant]};
        }
    }
    return count;
}

/* A picture and its number, in units; more space after what is not of the same plant. */
#define VIEW_COUNT_GAP   2.0f
#define VIEW_COUNT_AFTER 4.0f
#define VIEW_GOODS_AFTER 8.0f

/* From the window's edges, in units, as the box of what Space does. */
#define VIEW_EDGE 4.0f
/* What that box takes at the most: the goods, on the same line, stay out of it. */
#define VIEW_USE_WIDTH 160.0f

/* In units: at least two digits, so that the box does not change size at every ten. */
static f32 view_count_width(const seedling_art *art, rb_string text) {
    rb_text_style style = view_text_style(art, 1.0f, false);
    return SEEDLING_CELL + VIEW_COUNT_GAP +
           fmaxf(rb_text_measure(&style, text).x, rb_text_measure(&style, RB_STRING("00")).x);
}

/* A picture's place cut from the left of `row`, the number drawn beside it. */
static rb_rect view_draw_count(const seedling_art *art, const rb_ui_layout *layout, rb_rect *row,
                               rb_string text, bool faded, rb_renderer *renderer) {
    rb_text_style style = view_text_style(art, layout->unit, faded);
    rb_rect whole = rb_ui_layout_cut(layout, row, RB_UI_SIDE_LEFT, view_count_width(art, text), 0);
    rb_rect slot = rb_ui_layout_cut(layout, &whole, RB_UI_SIDE_LEFT, SEEDLING_CELL, VIEW_COUNT_GAP);
    rb_text_draw(renderer, whole.x, rb_rect_center(whole).y, &style, text);
    return slot;
}

/* The money and the water, at the top left. */
static void view_draw_purse(const seedling_art *art, const seedling_state *state,
                            const rb_ui_layout *layout, rb_arena *frame, rb_renderer *renderer) {
    rb_string money = rb_string_format(frame, "%u", state->money);
    rb_string water = rb_string_format(frame, "%u/%u", state->water, state->tuning.can_doses);
    f32       width = VIEW_ROW_BEFORE + view_count_width(art, money) + VIEW_GOODS_AFTER +
                      view_count_width(art, water) + VIEW_ROW_AFTER;
    rb_rect   box = rb_ui_layout_rect(layout, RB_UI_ANCHOR_TOP_LEFT, VIEW_EDGE, VIEW_EDGE, width,
                                      VIEW_BOX_HEIGHT);
    view_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    rb_ui_layout_cut(layout, &box, RB_UI_SIDE_LEFT, VIEW_ROW_BEFORE, 0.0f);
    rb_rect coin = view_draw_count(art, layout, &box, money, false, renderer);
    view_draw_coin(art, rb_rect_center(coin), layout->unit, renderer);
    rb_ui_layout_cut(layout, &box, RB_UI_SIDE_LEFT, VIEW_GOODS_AFTER, 0.0f);
    bool    empty = state->water == 0;
    rb_rect can = view_draw_count(art, layout, &box, water, empty, renderer);
    view_draw_in_slot(art, view_tile(empty ? SEEDLING_TILE_CAN_EMPTY : SEEDLING_TILE_CAN), can,
                      layout->unit, false, renderer);
}

/*
 * The seeds and the harvest, in the middle of the bottom, or as near as the box of what
 * Space does allows in a narrow window. What has run out is faded.
 */
static void view_draw_goods(const seedling_art *art, const seedling_state *state,
                            const rb_ui_layout *layout, rb_arena *frame, rb_renderer *renderer) {
    seedling_good goods[SEEDLING_MAX_GOODS];
    rb_string     texts[SEEDLING_MAX_GOODS];
    u32           count = seedling_view_goods(state, goods);
    f32           width = VIEW_ROW_BEFORE + VIEW_ROW_AFTER;
    for (u32 i = 0; i < count; ++i) {
        texts[i] = rb_string_format(frame, "%u", goods[i].count);
        width += view_count_width(art, texts[i]);
        width += i + 1 == count ? 0.0f : i % 2 == 0 ? VIEW_COUNT_AFTER : VIEW_GOODS_AFTER;
    }
    rb_rect box =
        rb_ui_layout_rect(layout, RB_UI_ANCHOR_BOTTOM, 0.0f, VIEW_EDGE, width, VIEW_BOX_HEIGHT);
    box.x = fmaxf(box.x, (VIEW_USE_WIDTH + 2.0f * VIEW_EDGE) * layout->unit);
    box.x = fminf(box.x, layout->window.x - box.width - VIEW_EDGE * layout->unit);
    view_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    rb_ui_layout_cut(layout, &box, RB_UI_SIDE_LEFT, VIEW_ROW_BEFORE, 0.0f);
    for (u32 i = 0; i < count; ++i) {
        bool    none = goods[i].count == 0;
        rb_rect slot = view_draw_count(art, layout, &box, texts[i], none, renderer);
        view_draw_in_slot(art, goods[i].picture, slot, layout->unit, none, renderer);
        rb_ui_layout_cut(layout, &box, RB_UI_SIDE_LEFT,
                         i % 2 == 0 ? VIEW_COUNT_AFTER : VIEW_GOODS_AFTER, 0.0f);
    }
}

/*
 * What Space would do, what is missing for it, or the job under way, at the bottom
 * left; with none of them why the last thing asked was refused, as long as its bubble
 * lasts, or no box.
 */
static void view_draw_use(const seedling_art *art, const seedling_bubble *bubble,
                          const seedling_state *state, seedling_use use, seedling_action action,
                          const rb_ui_layout *layout, rb_arena *frame, rb_renderer *renderer) {
    if (use == SEEDLING_USE_NOTHING && bubble->time_left <= 0.0f) {
        return;
    }
    rb_string        text;
    seedling_picture picture;
    if (use == SEEDLING_USE_NOTHING) {
        text = bubble->says;
        picture = bubble->picture;
    } else if (use == SEEDLING_USE_LACK) {
        seedling_lack     lack = seedling_get_lack(state, action);
        seedling_obstacle obstacle = seedling_front_obstacle(state);
        text = seedling_input_lack_label(lack, obstacle);
        picture = seedling_view_lack(lack, obstacle, action.plant);
    } else if (use == SEEDLING_USE_CHOOSE && action.type != SEEDLING_ACTION_PLANT) {
        /* Several things that have no verb in common: the place they are done at. */
        text = RB_STRING("the stall");
        picture = view_tile(SEEDLING_TILE_SIGN);
    } else {
        text = use == SEEDLING_USE_CHOOSE ? seedling_action_name(action.type)
                                          : seedling_input_label(state, action, frame);
        picture = view_action_picture(state, action);
    }
    rb_text_style style = view_text_style(art, 1.0f, false); /* measured in units */
    f32 width = VIEW_ROW_BEFORE + SEEDLING_CELL + VIEW_ROW_GAP + rb_text_measure(&style, text).x +
                VIEW_ROW_AFTER;
    rb_rect box = rb_ui_layout_rect(layout, RB_UI_ANCHOR_BOTTOM_LEFT, VIEW_EDGE, VIEW_EDGE,
                                    width + 2.0f * VIEW_BOX_BORDER, VIEW_BOX_HEIGHT);
    view_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    rb_rect row = box;
    for (rb_ui_side side = RB_UI_SIDE_LEFT; side <= RB_UI_SIDE_BOTTOM; ++side) {
        rb_ui_layout_cut(layout, &row, side, VIEW_BOX_BORDER, 0.0f);
    }
    bool refused = use == SEEDLING_USE_LACK || use == SEEDLING_USE_NOTHING;
    view_draw_row(art, layout, row, picture, text, refused, renderer);
}

static void view_draw_menu(const seedling_art *art, const seedling_state *state,
                           const seedling_menu *menu, const rb_ui *ui, rb_renderer *renderer) {
    const f32 unit = menu->layout.unit;
    view_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, menu->box, unit, renderer);
    for (u32 i = 0; i < menu->list.count; ++i) {
        const rb_ui_widget *button = &menu->list.items[i];
        rb_ui_state         look = rb_ui_get_state(ui, &menu->list, button);
        if (look == RB_UI_STATE_FOCUSED || look == RB_UI_STATE_HELD) {
            view_draw_piece(art,
                            look == RB_UI_STATE_HELD ? SEEDLING_PIECE_ROW_HELD
                                                     : SEEDLING_PIECE_ROW_FOCUSED,
                            button->rect, unit, renderer);
        }
        view_draw_row(art, &menu->layout, button->rect,
                      view_action_picture(state, menu->actions[button->action]), button->label,
                      look == RB_UI_STATE_DISABLED, renderer);
    }
}

void seedling_view_draw(const seedling_view *view, const seedling_map *map, const seedling_art *art,
                        const seedling_people *previous, const seedling_state *state,
                        const seedling_input *input, f32 alpha, const rb_camera2d *camera,
                        rb_vec2 window, rb_arena *frame, rb_renderer *renderer) {
    RB_ASSERT(view != NULL && map != NULL && art != NULL && previous != NULL && state != NULL);
    RB_ASSERT(input != NULL && camera != NULL);
    seedling_action action;
    seedling_use    use = seedling_input_use(input, state, &action);
    if (state->job.active) {
        /* Space does nothing now: the job under way is shown. */
        use = SEEDLING_USE_ACT;
        action = state->job.action;
    }
    const rb_tilemap_draw_desc shown = {.area = rb_camera2d_shown_rect(camera, window),
                                        .time = (f32)view->time};
    rb_renderer_set_camera(renderer, camera);
    rb_tilemap_draw_layer(map->tiles, renderer, map->ground, &shown);
    rb_tilemap_draw_layer(map->tiles, renderer, map->details, &shown);
    view_draw_soil(art, state, view_cells_in(shown.area), renderer);
    view_draw_standing(art, map, previous, state, view->time, alpha, shown.area, renderer);
    view_draw_signs(art, map, state, view_cells_in(shown.area), renderer);
    view_draw_front(state, use, renderer);
    view_draw_job(art, state, renderer);
    view_draw_customer_bubbles(art, previous, state, alpha, renderer);
    view_draw_refusal(art, &view->bubble, renderer);
    rb_renderer_set_camera(renderer, NULL);
    const rb_ui_layout layout = seedling_input_layout(camera, window);
    view_draw_customer_words(art, previous, state, alpha, camera, &layout, renderer);
    view_draw_purse(art, state, &layout, frame, renderer);
    view_draw_goods(art, state, &layout, frame, renderer);
    if (input->menu_open) {
        seedling_menu menu;
        seedling_input_menu(input, state, camera, window, frame, &menu);
        view_draw_menu(art, state, &menu, &input->ui, renderer);
    } else {
        view_draw_use(art, &view->bubble, state, use, action, &layout, frame, renderer);
    }
}

/* ============================================================================
 * Log
 * ========================================================================== */

static void view_log_event(const seedling_state *state, const seedling_event *event) {
    rb_string plant = seedling_plant_name(event->plant);
    i32       x = event->spot.x;
    i32       y = event->spot.y;
    switch (event->type) {
    case SEEDLING_EVENT_HOED:
        RB_LOG_INFO("Hoed: %d, %d", x, y);
        break;
    case SEEDLING_EVENT_PLANTED:
        RB_LOG_INFO("Planted: " RB_STRING_FMT " at %d, %d, %u seeds left", RB_STRING_ARG(plant), x,
                    y, state->seeds[event->plant]);
        break;
    case SEEDLING_EVENT_WATERED:
        RB_LOG_INFO("Watered: " RB_STRING_FMT " at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_FILLED:
        RB_LOG_INFO("Can filled: %u doses", state->tuning.can_doses);
        break;
    case SEEDLING_EVENT_HARVESTED:
        RB_LOG_INFO("Harvested: " RB_STRING_FMT " at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_REMOVED:
        RB_LOG_INFO("Removed: a dead " RB_STRING_FMT " at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_CLEARED:
        RB_LOG_INFO("Cleared: " RB_STRING_FMT " at %d, %d",
                    RB_STRING_ARG(seedling_obstacle_name(event->obstacle)), x, y);
        break;
    case SEEDLING_EVENT_REFUSED:
        RB_LOG_INFO("Refused at %d, %d: " RB_STRING_FMT, x, y,
                    RB_STRING_ARG(seedling_input_lack_label(event->lack, event->obstacle)));
        break;
    case SEEDLING_EVENT_FOUND:
        RB_LOG_INFO("Found: wild " RB_STRING_FMT " seeds at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_RIPENED:
        RB_LOG_INFO("Ripe: " RB_STRING_FMT " at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_DIED:
        RB_LOG_INFO("Died: " RB_STRING_FMT " at %d, %d", RB_STRING_ARG(plant), x, y);
        break;
    case SEEDLING_EVENT_APPEARED:
        RB_LOG_DEBUG("Appeared: wild " RB_STRING_FMT " seeds at %d, %d", RB_STRING_ARG(plant), x,
                     y);
        break;
    case SEEDLING_EVENT_STOCKED:
        RB_LOG_INFO("Shelves: %u of %u", seedling_count_shelved(state), state->tuning.shelf_room);
        break;
    case SEEDLING_EVENT_OPENED:
        RB_LOG_INFO("The stall opens, pieces: %u", seedling_count_shelved(state));
        break;
    case SEEDLING_EVENT_CLOSED:
        RB_LOG_INFO("The stall closes, pieces left: %u", seedling_count_shelved(state));
        break;
    case SEEDLING_EVENT_PASSED:
        RB_LOG_INFO("A customer found the stall closed");
        break;
    case SEEDLING_EVENT_SOLD:
        RB_LOG_INFO("Sold: " RB_STRING_FMT " for %u", RB_STRING_ARG(plant),
                    state->tuning.plants[event->plant].price);
        break;
    case SEEDLING_EVENT_MISSED:
        RB_LOG_INFO("Not on the shelves: " RB_STRING_FMT ", a customer wanted it",
                    RB_STRING_ARG(plant));
        break;
    }
}

void seedling_view_log(const seedling_state *state, const seedling_events *events) {
    RB_ASSERT(state != NULL && events != NULL);
    for (u32 i = 0; i < events->count; ++i) {
        view_log_event(state, &events->items[i]);
    }
}
