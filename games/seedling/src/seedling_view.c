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

/* The sheets are all cut the same way. */
static const rb_sprite_sheet VIEW_SHEET = {
    .columns = 12, .cell_width = SEEDLING_CELL, .cell_height = SEEDLING_CELL};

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
}

void seedling_view_update(seedling_view *view, const seedling_state *state, rb_vec2 window,
                          f32 dt) {
    RB_ASSERT(view != NULL && state != NULL);
    view->center_previous = view->center;
    rb_vec2 center = rb_vec2_damp(view->center, state->farmer.position, VIEW_FOLLOW_RATE, dt);
    view->center = view_camera_at(center, state, window).center;
    view->bubble.time_left = fmaxf(view->bubble.time_left - dt, 0.0f);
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

/* The farmer, in the game's sheet: for each way three cells, standing and two steps; no left. */
#define VIEW_STANDING_DOWN 0u
#define VIEW_STANDING_UP   3u
#define VIEW_STANDING_SIDE 6u /* facing right */

/* What to add to the standing cell: a step first, so that a walk shows at once. */
static const u32          VIEW_WALK_CELLS[] = {1, 0, 2, 0};
static const rb_animation VIEW_WALK = {
    .cells = VIEW_WALK_CELLS, .cell_count = RB_ARRAY_COUNT(VIEW_WALK_CELLS), .cell_time = 0.13f};

seedling_pose seedling_view_pose(const seedling_farmer *farmer) {
    RB_ASSERT(farmer != NULL);
    u32 standing = farmer->facing == SEEDLING_FACING_DOWN ? VIEW_STANDING_DOWN
                   : farmer->facing == SEEDLING_FACING_UP ? VIEW_STANDING_UP
                                                          : VIEW_STANDING_SIDE;
    u32 step = farmer->walk_time > 0.0f ? rb_animation_cell_at(&VIEW_WALK, farmer->walk_time) : 0u;
    return (seedling_pose){.cell = standing + step,
                           .flip_x = farmer->facing == SEEDLING_FACING_LEFT};
}

/* ============================================================================
 * Garden
 * ========================================================================== */

/* The farm's sheet: a row of soil from its left end, its middle, its right end, a cell alone. */
#define VIEW_SOIL_WET 48u
#define VIEW_SOIL_DRY 60u

typedef struct view_plant_pictures {
    seedling_picture sprout; /* until half way */
    seedling_picture half;
    seedling_picture ripe;
    seedling_picture dead;
    seedling_picture seeds;
} view_plant_pictures;

static const view_plant_pictures VIEW_PLANTS[SEEDLING_PLANT_COUNT] = {
    [SEEDLING_PLANT_CARROT] = {{SEEDLING_SHEET_FARM, 4},
                               {SEEDLING_SHEET_FARM, 5},
                               {SEEDLING_SHEET_FARM, 6},
                               {SEEDLING_SHEET_FARM, 7},
                               {SEEDLING_SHEET_FARM, 10}},
    [SEEDLING_PLANT_TULIP] = {{SEEDLING_SHEET_FARM, 40},
                              {SEEDLING_SHEET_OWN, 12},
                              {SEEDLING_SHEET_OWN, 13},
                              {SEEDLING_SHEET_OWN, 14},
                              {SEEDLING_SHEET_OWN, 16}},
    [SEEDLING_PLANT_PUMPKIN] = {{SEEDLING_SHEET_FARM, 52},
                                {SEEDLING_SHEET_OWN, 24},
                                {SEEDLING_SHEET_OWN, 25},
                                {SEEDLING_SHEET_OWN, 26},
                                {SEEDLING_SHEET_OWN, 28}},
};

/* Dead before half way: whatever it was going to be. */
static const seedling_picture VIEW_DEAD_SPROUT = {SEEDLING_SHEET_OWN, 40};
static const seedling_picture VIEW_WILD = {SEEDLING_SHEET_FARM, 81};
static const seedling_picture VIEW_DROP = {SEEDLING_SHEET_OWN, 39};

static const seedling_picture VIEW_HAND = {SEEDLING_SHEET_OWN, 43};
static const seedling_picture VIEW_HOE = {SEEDLING_SHEET_FARM, 87};
static const seedling_picture VIEW_CAN = {SEEDLING_SHEET_FARM, 73};
static const seedling_picture VIEW_EMPTY_CAN = {SEEDLING_SHEET_FARM, 72};

/* By level, from the first: a better one looks better. */
static const seedling_picture VIEW_TOOLS[SEEDLING_TOOL_COUNT][SEEDLING_TOOL_LEVEL_MAX] = {
    [SEEDLING_TOOL_AXE] = {{SEEDLING_SHEET_TOWN, 127}, {SEEDLING_SHEET_OWN, 41}},
    [SEEDLING_TOOL_PICKAXE] = {{SEEDLING_SHEET_TOWN, 115}, {SEEDLING_SHEET_OWN, 42}},
    [SEEDLING_TOOL_SCYTHE] = {{SEEDLING_SHEET_FARM, 88}},
};

static const seedling_picture VIEW_OBSTACLES[SEEDLING_OBSTACLE_COUNT] = {
    [SEEDLING_OBSTACLE_WEEDS] = {SEEDLING_SHEET_FARM, 80},
    [SEEDLING_OBSTACLE_TREE] = {SEEDLING_SHEET_TOWN, 28},
    [SEEDLING_OBSTACLE_STONE] = {SEEDLING_SHEET_FARM, 77},
    [SEEDLING_OBSTACLE_TRUNK] = {SEEDLING_SHEET_TOWN, 106},
    [SEEDLING_OBSTACLE_BOULDER] = {SEEDLING_SHEET_FARM, 89},
    [SEEDLING_OBSTACLE_BRAMBLES] = {SEEDLING_SHEET_FARM, 78},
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
    u32  piece = left && right ? 1u : left ? 2u : right ? 0u : 3u;
    bool wet = seedling_get_condition(&state->tuning, cell) == SEEDLING_CONDITION_GROWING;
    return (seedling_picture){SEEDLING_SHEET_FARM, (wet ? VIEW_SOIL_WET : VIEW_SOIL_DRY) + piece};
}

/* Outside the garden is not closed either: a lot at its edge has its fence there too. */
static bool view_is_closed(const seedling_ground *ground, i32 x, i32 y) {
    const seedling_cell *cell = seedling_get_cell(ground, (seedling_spot){x, y});
    return cell != NULL && cell->closed;
}

/* The town's sheet: a fence's corners and its sides. */
#define VIEW_FENCE_TOP          45u
#define VIEW_FENCE_TOP_LEFT     44u
#define VIEW_FENCE_TOP_RIGHT    46u
#define VIEW_FENCE_LEFT         56u
#define VIEW_FENCE_RIGHT        58u
#define VIEW_FENCE_BOTTOM_LEFT  68u
#define VIEW_FENCE_BOTTOM_RIGHT 70u
#define VIEW_FENCE_BOTTOM       81u

bool seedling_view_fence(const seedling_ground *ground, seedling_spot spot, seedling_picture *out) {
    RB_ASSERT(ground != NULL && out != NULL);
    if (!view_is_closed(ground, spot.x, spot.y)) {
        return false;
    }
    bool top = !view_is_closed(ground, spot.x, spot.y - 1);
    bool bottom = !view_is_closed(ground, spot.x, spot.y + 1);
    bool left = !view_is_closed(ground, spot.x - 1, spot.y);
    bool right = !view_is_closed(ground, spot.x + 1, spot.y);
    out->sheet = SEEDLING_SHEET_TOWN;
    if (top) {
        out->cell = left ? VIEW_FENCE_TOP_LEFT : right ? VIEW_FENCE_TOP_RIGHT : VIEW_FENCE_TOP;
    } else if (bottom) {
        out->cell = left    ? VIEW_FENCE_BOTTOM_LEFT
                    : right ? VIEW_FENCE_BOTTOM_RIGHT
                            : VIEW_FENCE_BOTTOM;
    } else {
        out->cell = left ? VIEW_FENCE_LEFT : VIEW_FENCE_RIGHT;
    }
    return top || bottom || left || right;
}

seedling_picture seedling_view_plant(const seedling_cell *cell) {
    RB_ASSERT(cell != NULL && cell->plant != SEEDLING_PLANT_NONE);
    const view_plant_pictures *pictures = &VIEW_PLANTS[cell->plant];
    if (cell->dead) {
        return cell->grown < 0.5f ? VIEW_DEAD_SPROUT : pictures->dead;
    }
    return cell->grown < 0.5f   ? pictures->sprout
           : cell->grown < 1.0f ? pictures->half
                                : pictures->ripe;
}

seedling_picture seedling_view_obstacle(seedling_obstacle obstacle) {
    RB_ASSERT(obstacle > SEEDLING_OBSTACLE_NONE && obstacle < SEEDLING_OBSTACLE_COUNT);
    return VIEW_OBSTACLES[obstacle];
}

/* The tool at `level`; a hand at 0, for who has none. */
static seedling_picture view_tool_picture(seedling_tool tool, u32 level) {
    RB_ASSERT(level <= seedling_tool_top_level(tool));
    return level == 0 ? VIEW_HAND : VIEW_TOOLS[tool][level - 1];
}

seedling_picture seedling_view_lack(seedling_lack lack, seedling_obstacle obstacle,
                                    seedling_plant plant) {
    RB_ASSERT(lack != SEEDLING_LACK_NONE);
    if (lack == SEEDLING_LACK_TOOL) {
        seedling_clearing clearing = seedling_obstacle_clearing(obstacle);
        return view_tool_picture(clearing.tool, clearing.level);
    }
    return lack == SEEDLING_LACK_WATER ? VIEW_EMPTY_CAN : VIEW_PLANTS[plant].seeds;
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
                .picture = seedling_view_lack(event->lack, event->obstacle, event->plant)};
        }
    }
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/* A picture with its top left at (x, y), a pixel of the art `scale` units of the space large. */
static void view_draw_picture(const seedling_art *art, seedling_picture picture, f32 x, f32 y,
                              f32 scale, rb_color color, rb_renderer *renderer) {
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {x, y, SEEDLING_CELL * scale, SEEDLING_CELL * scale},
                               .texture = art->sheets[picture.sheet],
                               .source = rb_sprite_sheet_cell_region(&VIEW_SHEET, picture.cell),
                               .color = color});
}

static rb_color view_white(f32 alpha) {
    return rb_color_srgb(1.0f, 1.0f, 1.0f, alpha);
}

static void view_draw_cell(const seedling_art *art, const seedling_state *state, seedling_spot spot,
                           const seedling_cell *cell, rb_renderer *renderer) {
    f32              x = (f32)spot.x * SEEDLING_CELL;
    f32              y = (f32)spot.y * SEEDLING_CELL;
    seedling_picture fence;
    if (seedling_view_fence(&state->ground, spot, &fence)) {
        view_draw_picture(art, fence, x, y, 1.0f, view_white(1.0f), renderer);
    }
    if (cell->obstacle != SEEDLING_OBSTACLE_NONE) {
        view_draw_picture(art, seedling_view_obstacle(cell->obstacle), x, y, 1.0f, view_white(1.0f),
                          renderer);
    }
    if (cell->hoed) {
        view_draw_picture(art, seedling_view_soil(state, spot), x, y, 1.0f, view_white(1.0f),
                          renderer);
    }
    if (cell->wild) {
        view_draw_picture(art, VIEW_WILD, x, y, 1.0f, view_white(1.0f), renderer);
    }
    seedling_condition condition = seedling_get_condition(&state->tuning, cell);
    if (condition == SEEDLING_CONDITION_NONE) {
        return;
    }
    bool dying = condition == SEEDLING_CONDITION_DYING;
    view_draw_picture(art, seedling_view_plant(cell), x, y, 1.0f,
                      dying ? rb_color_srgb(1.0f, 0.7f, 0.35f, 1.0f) : view_white(1.0f), renderer);
    if (dying || condition == SEEDLING_CONDITION_THIRSTY) {
        view_draw_picture(art, VIEW_DROP, x, y, 1.0f, view_white(1.0f), renderer);
    }
}

/* Only the cells shown: the garden is several windows large. */
static void view_draw_garden(const seedling_art *art, const seedling_state *state, rb_rect shown,
                             rb_renderer *renderer) {
    i32 last_x = (i32)ceilf((shown.x + shown.width) / SEEDLING_CELL);
    i32 last_y = (i32)ceilf((shown.y + shown.height) / SEEDLING_CELL);
    for (i32 y = (i32)floorf(shown.y / SEEDLING_CELL); y < last_y; ++y) {
        for (i32 x = (i32)floorf(shown.x / SEEDLING_CELL); x < last_x; ++x) {
            seedling_spot        spot = {x, y};
            const seedling_cell *cell = seedling_get_cell(&state->ground, spot);
            if (cell != NULL) {
                view_draw_cell(art, state, spot, cell, renderer);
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
#define VIEW_BAR_MARGIN 2.0f
#define VIEW_BAR_HEIGHT 3.0f

/* How far the job is, at the bottom of its cell. */
static void view_draw_job(const seedling_state *state, rb_renderer *renderer) {
    if (!state->job.active) {
        return;
    }
    seedling_spot spot = seedling_front_spot(&state->farmer);
    rb_rect       bar = {(f32)spot.x * SEEDLING_CELL + VIEW_BAR_MARGIN,
                         (f32)(spot.y + 1) * SEEDLING_CELL - VIEW_BAR_MARGIN - VIEW_BAR_HEIGHT,
                         SEEDLING_CELL - 2.0f * VIEW_BAR_MARGIN, VIEW_BAR_HEIGHT};
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = bar, .color = rb_color_srgb(0.15f, 0.1f, 0.12f, 0.8f)});
    rb_rect done = {bar.x + 0.5f, bar.y + 0.5f, (bar.width - 1.0f) * seedling_job_progress(state),
                    bar.height - 1.0f};
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = done, .color = rb_color_srgb(1.0f, 0.85f, 0.35f, 1.0f)});
}

/* In units; the bubble holds a picture of 16. */
#define VIEW_BUBBLE_SIZE   22.0f
#define VIEW_BUBBLE_BORDER 1.0f
#define VIEW_BUBBLE_TAIL   6.0f
#define VIEW_BUBBLE_GAP    4.0f

/* What was missing, in a speech bubble whose tail points at the cell. */
static void view_draw_bubble(const seedling_art *art, const seedling_bubble *bubble,
                             rb_renderer *renderer) {
    if (bubble->time_left <= 0.0f) {
        return;
    }
    const rb_color line = rb_color_srgb(0.25f, 0.15f, 0.19f, 1.0f);
    const rb_color paper = rb_color_srgb(1.0f, 0.97f, 0.9f, 1.0f);
    const f32      top = (f32)bubble->spot.y * SEEDLING_CELL;
    const f32      middle = ((f32)bubble->spot.x + 0.5f) * SEEDLING_CELL;
    rb_rect        box = {middle - VIEW_BUBBLE_SIZE * 0.5f,
                          bubble->below ? top + SEEDLING_CELL + VIEW_BUBBLE_GAP
                                        : top - VIEW_BUBBLE_GAP - VIEW_BUBBLE_SIZE,
                          VIEW_BUBBLE_SIZE, VIEW_BUBBLE_SIZE};
    /* A square on its corner, half of it under the box, which leaves it a triangle. */
    const f32 edge = bubble->below ? box.y : box.y + box.height;
    rb_sprite tail = {.rect = {middle, edge, VIEW_BUBBLE_TAIL, VIEW_BUBBLE_TAIL},
                      .centered = true,
                      .rotation = RB_PI * 0.25f,
                      .color = paper,
                      .border_width = VIEW_BUBBLE_BORDER,
                      .border_color = line};
    rb_sprite body = {.rect = box,
                      .color = paper,
                      .corner_radius = 4.0f,
                      .border_width = VIEW_BUBBLE_BORDER,
                      .border_color = line};
    rb_renderer_draw_sprite(renderer, &tail);
    rb_renderer_draw_sprite(renderer, &body);
    const f32 inside = (VIEW_BUBBLE_SIZE - SEEDLING_CELL) * 0.5f;
    view_draw_picture(art, bubble->picture, box.x + inside, box.y + inside, 1.0f, view_white(1.0f),
                      renderer);
}

/* ============================================================================
 * Interface
 * ========================================================================== */

static seedling_picture view_action_picture(const seedling_state *state, seedling_action action) {
    if (action.type == SEEDLING_ACTION_PLANT) {
        return VIEW_PLANTS[action.plant].seeds;
    }
    switch (action.type) {
    case SEEDLING_ACTION_HOE:
        return VIEW_HOE;
    case SEEDLING_ACTION_WATER:
    case SEEDLING_ACTION_FILL:
        return VIEW_CAN;
    case SEEDLING_ACTION_CHOP:
        return view_tool_picture(SEEDLING_TOOL_AXE, state->tools[SEEDLING_TOOL_AXE]);
    case SEEDLING_ACTION_BREAK:
        return view_tool_picture(SEEDLING_TOOL_PICKAXE, state->tools[SEEDLING_TOOL_PICKAXE]);
    case SEEDLING_ACTION_MOW:
        return view_tool_picture(SEEDLING_TOOL_SCYTHE, state->tools[SEEDLING_TOOL_SCYTHE]);
    case SEEDLING_ACTION_GATHER:
    case SEEDLING_ACTION_PULL:
    case SEEDLING_ACTION_PLANT:
        break;
    }
    return VIEW_HAND;
}

/* A row, in units: the picture between two spaces, the text, a space. */
#define VIEW_ROW_HEIGHT 20.0f
#define VIEW_ROW_BEFORE 3.0f
#define VIEW_ROW_GAP    5.0f
#define VIEW_ROW_AFTER  6.0f

static rb_text_style view_text_style(const seedling_art *art, f32 unit, f32 alpha) {
    return (rb_text_style){.font = art->font,
                           .size = 8.0f * unit,
                           .color = view_white(alpha),
                           .align_y = RB_TEXT_ALIGN_MIDDLE};
}

static void view_draw_box(rb_rect box, f32 unit, rb_renderer *renderer) {
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = box,
                                                   .color = rb_color_srgb(0.15f, 0.1f, 0.12f, 0.8f),
                                                   .corner_radius = 3.0f * unit});
}

/* A picture and a text in `row`, which the text never leaves. */
static void view_draw_row(const seedling_art *art, const rb_ui_layout *layout, rb_rect row,
                          seedling_picture picture, rb_string text, f32 alpha,
                          rb_renderer *renderer) {
    rb_text_style style = view_text_style(art, layout->unit, alpha);
    f32           middle = rb_rect_center(row).y;
    rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, VIEW_ROW_BEFORE, 0.0f);
    rb_rect slot = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, SEEDLING_CELL, VIEW_ROW_GAP);
    view_draw_picture(art, picture, slot.x, middle - SEEDLING_CELL * 0.5f * layout->unit,
                      layout->unit, view_white(alpha), renderer);
    rb_text_draw(renderer, row.x, middle, &style, rb_text_fit(&style, text, row.width));
}

/*
 * What Space would do, what is missing for it, or the job under way, at the bottom
 * left; no box when there is none of them.
 */
static void view_draw_use(const seedling_art *art, const seedling_state *state, seedling_use use,
                          seedling_action action, const rb_camera2d *camera, rb_vec2 window,
                          rb_arena *frame, rb_renderer *renderer) {
    if (use == SEEDLING_USE_NOTHING) {
        return;
    }
    rb_string        text;
    seedling_picture picture;
    if (use == SEEDLING_USE_LACK) {
        text = seedling_input_lack_label(state, action);
        picture = seedling_view_lack(seedling_get_lack(state, action),
                                     seedling_front_obstacle(state), action.plant);
    } else {
        text = use == SEEDLING_USE_CHOOSE ? seedling_action_name(action.type)
                                          : seedling_input_label(state, action, frame);
        picture = view_action_picture(state, action);
    }
    const rb_ui_layout layout = seedling_input_layout(camera, window);
    rb_text_style      style = view_text_style(art, 1.0f, 1.0f); /* measured in units */
    f32 width = VIEW_ROW_BEFORE + SEEDLING_CELL + VIEW_ROW_GAP + rb_text_measure(&style, text).x +
                VIEW_ROW_AFTER;
    rb_rect box =
        rb_ui_layout_rect(&layout, RB_UI_ANCHOR_BOTTOM_LEFT, 4.0f, 4.0f, width, VIEW_ROW_HEIGHT);
    view_draw_box(box, layout.unit, renderer);
    view_draw_row(art, &layout, box, picture, text, use == SEEDLING_USE_LACK ? 0.6f : 1.0f,
                  renderer);
}

static void view_draw_menu(const seedling_art *art, const seedling_state *state,
                           const seedling_menu *menu, const rb_ui *ui, rb_renderer *renderer) {
    const f32 unit = menu->layout.unit;
    view_draw_box(menu->box, unit, renderer);
    for (u32 i = 0; i < menu->list.count; ++i) {
        const rb_ui_widget *button = &menu->list.items[i];
        rb_ui_state         look = rb_ui_get_state(ui, &menu->list, button);
        if (look == RB_UI_STATE_FOCUSED || look == RB_UI_STATE_HELD) {
            rb_renderer_draw_sprite(
                renderer, &(rb_sprite){.rect = button->rect,
                                       .color = view_white(look == RB_UI_STATE_HELD ? 0.1f : 0.25f),
                                       .corner_radius = 2.0f * unit,
                                       .border_width = unit,
                                       .border_color = view_white(1.0f)});
        }
        view_draw_row(art, &menu->layout, button->rect,
                      view_action_picture(state, menu->actions[button->action]), button->label,
                      look == RB_UI_STATE_DISABLED ? 0.35f : 1.0f, renderer);
    }
}

void seedling_view_draw(const seedling_view *view, const seedling_map *map, const seedling_art *art,
                        const seedling_farmer *previous, const seedling_state *state,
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
    const rb_tilemap_draw_desc shown = {.area = rb_camera2d_shown_rect(camera, window)};
    rb_renderer_set_camera(renderer, camera);
    rb_tilemap_draw_layer(map->tiles, renderer, map->ground, &shown);
    rb_tilemap_draw_layer(map->tiles, renderer, map->solid, &shown);
    view_draw_garden(art, state, shown.area, renderer);
    view_draw_front(state, use, renderer);

    /* The figure stands on the bottom of the feet's box. */
    rb_vec2       feet = rb_vec2_lerp(previous->position, state->farmer.position, alpha);
    f32           bottom = feet.y + SEEDLING_FEET.y * 0.5f;
    seedling_pose pose = seedling_view_pose(&state->farmer);
    rb_renderer_draw_sprite(
        renderer, &(rb_sprite){.rect = {feet.x - SEEDLING_CELL * 0.5f, bottom - SEEDLING_CELL,
                                        SEEDLING_CELL, SEEDLING_CELL},
                               .texture = art->sheets[SEEDLING_SHEET_OWN],
                               .source = rb_sprite_sheet_cell_region(&VIEW_SHEET, pose.cell),
                               .flip_x = pose.flip_x,
                               .color = view_white(1.0f)});

    rb_tilemap_draw_layer(map->tiles, renderer, map->above, &shown);
    view_draw_job(state, renderer);
    view_draw_bubble(art, &view->bubble, renderer);
    rb_renderer_set_camera(renderer, NULL);
    if (input->menu_open) {
        seedling_menu menu;
        seedling_input_menu(input, state, camera, window, frame, &menu);
        view_draw_menu(art, state, &menu, &input->ui, renderer);
    } else {
        view_draw_use(art, state, use, action, camera, window, frame, renderer);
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
        RB_LOG_INFO("Refused at %d, %d, missing: " RB_STRING_FMT, x, y,
                    RB_STRING_ARG(seedling_lack_name(event->lack)));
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
    }
}

void seedling_view_log(const seedling_state *state, const seedling_events *events) {
    RB_ASSERT(state != NULL && events != NULL);
    for (u32 i = 0; i < events->count; ++i) {
        view_log_event(state, &events->items[i]);
    }
}
