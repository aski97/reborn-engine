/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Where everything on the two pages goes, and what the wares are called. */
#include "seedling_page.h"

#include <math.h>

#include <reborn/core/assert.h>

#include "seedling_names.h"

/* In units. The border is of the wood, the title's board covers part of it. */
#define PAGE_BORDER        12.0f
#define PAGE_TITLE         4.0f /* more of it on the upper side */
#define PAGE_EDGE          4.0f /* between the page and the window's */
#define PAGE_GAP           4.0f
#define PAGE_BUTTON_HEIGHT 18.0f

/* The page in the middle of the window, `width` by `height` units inside its border. */
static rb_rect page_begin(const rb_ui_layout *layout, rb_string title, f32 width, f32 height,
                          seedling_page *out) {
    *out = (seedling_page){.title = title, .layout = *layout};
    out->list.keys = RB_UI_KEYS_ARROWS_AND_WASD;
    out->box =
        rb_ui_layout_rect(layout, RB_UI_ANCHOR_CENTER, 0.0f, 0.0f, width + 2.0f * PAGE_BORDER,
                          height + 2.0f * PAGE_BORDER + PAGE_TITLE);
    rb_rect inside = out->box;
    for (rb_ui_side side = RB_UI_SIDE_LEFT; side <= RB_UI_SIDE_BOTTOM; ++side) {
        rb_ui_layout_cut(layout, &inside, side, PAGE_BORDER, 0.0f);
    }
    rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, PAGE_TITLE, 0.0f);
    return inside;
}

static rb_ui_widget *page_add_order(seedling_page *page, rb_rect rect, rb_string name,
                                    seedling_order order, rb_string label) {
    RB_ASSERT(page->order_count < RB_ARRAY_COUNT(page->orders));
    page->orders[page->order_count] = order;
    rb_ui_widget *button = rb_ui_list_add_button(&page->list, rect, name, page->order_count++);
    button->label = label;
    return button;
}

static void page_add_row(seedling_page *page, seedling_page_row row) {
    RB_ASSERT(page->row_count < RB_ARRAY_COUNT(page->rows));
    page->rows[page->row_count++] = row;
}

/* How the shop's tabs are called: by an agent, by the player. */
static const struct {
    rb_string name;
    rb_string widget;
    rb_string label;
} SHOP_TABS[SEEDLING_TAB_COUNT] = {
    [SEEDLING_TAB_SEEDS] = {RB_STRING("seeds"), RB_STRING("tab_seeds"), RB_STRING("Seeds")},
    [SEEDLING_TAB_TOOLS] = {RB_STRING("tools"), RB_STRING("tab_tools"), RB_STRING("Tools")},
    [SEEDLING_TAB_GARDEN] = {RB_STRING("garden"), RB_STRING("tab_garden"), RB_STRING("Garden")},
};

rb_string seedling_tab_name(seedling_tab tab) {
    RB_ASSERT(tab < SEEDLING_TAB_COUNT);
    return SHOP_TABS[tab].name;
}

static void page_add_leave(seedling_page *page, rb_rect rect) {
    rb_ui_list_add_button(&page->list, rect, RB_STRING("leave"), SEEDLING_PAGE_LEAVE)->label =
        RB_STRING("leave");
}

const seedling_order *seedling_page_get_order(const seedling_page *page,
                                              const rb_ui_widget  *widget) {
    RB_ASSERT(page != NULL && widget != NULL);
    return widget->action < page->order_count ? &page->orders[widget->action] : NULL;
}

rb_string seedling_page_get_first(const seedling_page *page) {
    static const rb_string STALL[] = {RB_STRING("fill"), RB_STRING("open"), RB_STRING("close")};
    RB_ASSERT(page != NULL);
    for (u32 i = 0; i < RB_ARRAY_COUNT(STALL); ++i) {
        const rb_ui_widget *widget = rb_ui_list_find(&page->list, STALL[i]);
        if (widget != NULL && !widget->disabled) {
            return widget->name;
        }
    }
    for (u32 i = 0; i < page->list.count; ++i) {
        const rb_ui_widget *widget = &page->list.items[i];
        if (seedling_page_get_order(page, widget) != NULL && !widget->disabled) {
            return widget->name;
        }
    }
    const rb_ui_widget *tab = rb_ui_list_find(&page->list, seedling_page_get_tab(page));
    return tab != NULL ? tab->name : RB_STRING("leave");
}

rb_string seedling_page_get_tab(const seedling_page *page) {
    RB_ASSERT(page != NULL);
    return SHOP_TABS[page->tab].widget;
}

const rb_ui_widget *seedling_page_find_near(const seedling_page *page, rb_vec2 point) {
    RB_ASSERT(page != NULL);
    const rb_ui_widget *near = NULL;
    f32                 least = 0.0f;
    for (u32 i = 0; i < page->list.count; ++i) {
        const rb_ui_widget *widget = &page->list.items[i];
        if (widget->disabled || seedling_page_get_order(page, widget) == NULL) {
            continue;
        }
        rb_vec2 center = rb_rect_center(widget->rect);
        f32     distance = hypotf(center.x - point.x, center.y - point.y);
        if (near == NULL || distance < least) {
            near = widget;
            least = distance;
        }
    }
    return near;
}

/* ============================================================================
 * The stall
 * ========================================================================== */

/* In units. Between the two columns, the price of a piece. */
#define STALL_COLUMN_WIDTH 74.0f
#define STALL_PRICE_WIDTH  36.0f
#define STALL_HEAD_HEIGHT  12.0f
#define STALL_ROW_HEIGHT   20.0f
#define STALL_WIDTH        (2.0f * STALL_COLUMN_WIDTH + STALL_PRICE_WIDTH)
#define STALL_BUTTONS      3.0f

void seedling_page_make_stall(const seedling_state *state, const rb_ui_layout *layout,
                              rb_arena *frame, seedling_page *out) {
    RB_ASSERT(state != NULL && layout != NULL && frame != NULL && out != NULL);
    seedling_plant plants[SEEDLING_PLANT_COUNT];
    u32            count = 0;
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        if (state->harvest[plant] > 0 || state->shelves[plant] > 0) {
            plants[count++] = (seedling_plant)plant;
        }
    }
    /* Two rows at least: the words in their place take as much. */
    f32     rows = fmaxf((f32)count, 2.0f) * STALL_ROW_HEIGHT;
    rb_rect inside = page_begin(
        layout, state->stall_open ? RB_STRING("The stall: open") : RB_STRING("The stall: closed"),
        STALL_WIDTH, STALL_HEAD_HEIGHT + rows + PAGE_GAP + PAGE_BUTTON_HEIGHT, out);

    rb_rect heads = rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, STALL_HEAD_HEIGHT, 0.0f);
    out->harvest = rb_ui_layout_cut(layout, &heads, RB_UI_SIDE_LEFT, STALL_COLUMN_WIDTH, 0.0f);
    out->shelves = rb_ui_layout_cut(layout, &heads, RB_UI_SIDE_RIGHT, STALL_COLUMN_WIDTH, 0.0f);
    rb_rect buttons =
        rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_BOTTOM, PAGE_BUTTON_HEIGHT, PAGE_GAP);
    if (count == 0) {
        out->words = inside;
        rb_ui_layout_cut(layout, &out->words, RB_UI_SIDE_TOP, PAGE_GAP, 0.0f); /* off the heads */
    }
    for (u32 i = 0; i < count; ++i) {
        rb_rect row = rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, STALL_ROW_HEIGHT, 0.0f);
        rb_rect left = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, STALL_COLUMN_WIDTH, 0.0f);
        rb_rect right = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_RIGHT, STALL_COLUMN_WIDTH, 0.0f);
        rb_string      name = seedling_plant_name(plants[i]);
        seedling_order put = {.type = SEEDLING_ORDER_PUT, .plant = plants[i], .count = 1};
        seedling_order take = {.type = SEEDLING_ORDER_TAKE, .plant = plants[i], .count = 1};
        page_add_order(out, left,
                       rb_string_format(frame, "put_" RB_STRING_FMT, RB_STRING_ARG(name)), put,
                       rb_string_format(frame, "%u", state->harvest[plants[i]]))
            ->disabled = !seedling_can_order(state, put);
        page_add_order(out, right,
                       rb_string_format(frame, "take_" RB_STRING_FMT, RB_STRING_ARG(name)), take,
                       rb_string_format(frame, "%u", state->shelves[plants[i]]))
            ->disabled = !seedling_can_order(state, take);
        page_add_row(out, (seedling_page_row){.rect = row, .plant = plants[i]});
    }

    const f32      width = (STALL_WIDTH - (STALL_BUTTONS - 1.0f) * PAGE_GAP) / STALL_BUTTONS;
    seedling_order fill = {.type = SEEDLING_ORDER_FILL};
    seedling_order turn = {.type = state->stall_open ? SEEDLING_ORDER_CLOSE : SEEDLING_ORDER_OPEN};
    rb_rect at = rb_ui_layout_cut(layout, &buttons, RB_UI_SIDE_LEFT, floorf(width), PAGE_GAP);
    page_add_order(out, at, RB_STRING("fill"), fill, RB_STRING("fill"))->disabled =
        !seedling_can_order(state, fill);
    at = rb_ui_layout_cut(layout, &buttons, RB_UI_SIDE_LEFT, floorf(width), PAGE_GAP);
    page_add_order(out, at, seedling_order_name(turn.type), turn, seedling_order_name(turn.type))
        ->disabled = !seedling_can_order(state, turn);
    page_add_leave(out, buttons);
}

/* ============================================================================
 * The shop
 * ========================================================================== */

/* In units. */
#define SHOP_WIDTH        284.0f
#define SHOP_ROW_HEIGHT   22.0f
#define SHOP_BUTTON_WIDTH 74.0f
#define SHOP_BUTTON_GAP   2.0f
#define SHOP_BAR_WIDTH    7.0f
#define SHOP_WORDS_HEIGHT 36.0f
#define SHOP_LEAVE_WIDTH  58.0f
#define SHOP_TAB_WIDTH    82.0f
#define SHOP_TAB_HEIGHT   20.0f
#define SHOP_TAB_GAP      2.0f
#define SHOP_KEY_WIDTH    14.0f /* the letter at each end of the tabs */

/* Seeds are sold by one and by so many. */
#define SHOP_MANY 5u

/* By level, from the first: a better one is another thing for who buys it. */
static const rb_string SHOP_TOOLS[SEEDLING_TOOL_COUNT][SEEDLING_TOOL_LEVEL_MAX] = {
    [SEEDLING_TOOL_CAN] = {RB_STRING("watering can"), RB_STRING("better watering can"),
                           RB_STRING("best watering can")},
    [SEEDLING_TOOL_AXE] = {RB_STRING("axe"), RB_STRING("better axe")},
    [SEEDLING_TOOL_PICKAXE] = {RB_STRING("pickaxe"), RB_STRING("better pickaxe")},
    [SEEDLING_TOOL_SCYTHE] = {RB_STRING("scythe")},
};

/* The level the order brings to, or the last there is. */
static u32 shop_next_level(const seedling_state *state, seedling_tool tool) {
    u32 top = seedling_tool_top_level(tool);
    return state->tools[tool] < top ? state->tools[tool] + 1 : top;
}

static rb_string shop_ware_name(const seedling_state *state, seedling_order order,
                                rb_arena *frame) {
    switch (order.type) {
    case SEEDLING_ORDER_UNLOCK:
        return rb_string_format(frame, RB_STRING_FMT " seeds",
                                RB_STRING_ARG(seedling_plant_name(order.plant)));
    case SEEDLING_ORDER_SEEDS:
        return rb_string_format(frame, RB_STRING_FMT " seeds (%u)",
                                RB_STRING_ARG(seedling_plant_name(order.plant)),
                                state->seeds[order.plant]);
    case SEEDLING_ORDER_TOOL:
        return SHOP_TOOLS[order.tool][shop_next_level(state, order.tool) - 1];
    case SEEDLING_ORDER_ENLARGE:
        return RB_STRING("larger stall");
    case SEEDLING_ORDER_BUILDING:
        return rb_string_format(frame, RB_STRING_FMT " (%u)",
                                RB_STRING_ARG(seedling_building_name(order.building)),
                                state->buildings[order.building]);
    case SEEDLING_ORDER_PUT:
    case SEEDLING_ORDER_TAKE:
    case SEEDLING_ORDER_FILL:
    case SEEDLING_ORDER_OPEN:
    case SEEDLING_ORDER_CLOSE:
        break; /* the stall's, not for sale */
    }
    return RB_STRING_NONE;
}

/* The stall and what is built, in the order of the rows. */
static const seedling_order SHOP_BUILT[] = {
    {.type = SEEDLING_ORDER_ENLARGE},
    {.type = SEEDLING_ORDER_BUILDING, .building = SEEDLING_BUILDING_SPRINKLER},
    {.type = SEEDLING_ORDER_BUILDING, .building = SEEDLING_BUILDING_WELL},
};

/* How many wares each tab has. */
static const u32 SHOP_WARES[SEEDLING_TAB_COUNT] = {
    [SEEDLING_TAB_SEEDS] = SEEDLING_PLANT_COUNT - 1u,
    [SEEDLING_TAB_TOOLS] = SEEDLING_TOOL_COUNT - 1u,
    [SEEDLING_TAB_GARDEN] = RB_ARRAY_COUNT(SHOP_BUILT),
};

static seedling_order shop_ware_at(const seedling_state *state, seedling_tab tab, u32 index) {
    RB_ASSERT(index < SHOP_WARES[tab]);
    if (tab == SEEDLING_TAB_SEEDS) {
        seedling_plant plant = (seedling_plant)(SEEDLING_PLANT_NONE + 1u + index);
        return state->unlocked[plant]
                   ? (seedling_order){.type = SEEDLING_ORDER_SEEDS, .plant = plant, .count = 1}
                   : (seedling_order){.type = SEEDLING_ORDER_UNLOCK, .plant = plant};
    }
    if (tab == SEEDLING_TAB_TOOLS) {
        return (seedling_order){.type = SEEDLING_ORDER_TOOL,
                                .tool = (seedling_tool)(SEEDLING_TOOL_HANDS + 1u + index)};
    }
    return SHOP_BUILT[index];
}

/* The buttons of a row, from the right: what is left of it is the ware's. */
static void shop_add_row(const seedling_state *state, seedling_order order, rb_rect row,
                         rb_arena *frame, seedling_page *out) {
    const rb_ui_layout *layout = &out->layout;
    rb_string           id = seedling_order_subject(order);
    rb_ui_layout_cut(layout, &row, RB_UI_SIDE_TOP, 1.0f, 0.0f);
    rb_ui_layout_cut(layout, &row, RB_UI_SIDE_BOTTOM, 1.0f, 0.0f);
    bool    seeds = order.type == SEEDLING_ORDER_SEEDS || order.type == SEEDLING_ORDER_UNLOCK;
    f32     width = seeds ? 2.0f * SHOP_BUTTON_WIDTH + SHOP_BUTTON_GAP : SHOP_BUTTON_WIDTH;
    rb_rect buttons = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_RIGHT, width, SHOP_BUTTON_GAP);
    page_add_row(out, (seedling_page_row){.rect = row,
                                          .order = order,
                                          .name = shop_ware_name(state, order, frame)});
    if (!seedling_is_for_sale(state, order)) {
        return; /* none better */
    }
    u32 price = seedling_order_price(state, order);
    if (order.type == SEEDLING_ORDER_UNLOCK) {
        page_add_order(out, buttons, id, order, rb_string_format(frame, "unlock for %u", price));
        return;
    }
    if (order.type != SEEDLING_ORDER_SEEDS) {
        page_add_order(out, buttons, id, order, rb_string_format(frame, "%u", price));
        return;
    }
    rb_rect one =
        rb_ui_layout_cut(layout, &buttons, RB_UI_SIDE_LEFT, SHOP_BUTTON_WIDTH, SHOP_BUTTON_GAP);
    page_add_order(out, one, id, order, rb_string_format(frame, "1 for %u", price));
    order.count = SHOP_MANY;
    page_add_order(
        out, buttons, rb_string_format(frame, RB_STRING_FMT "_%u", RB_STRING_ARG(id), SHOP_MANY),
        order, rb_string_format(frame, "%u for %u", SHOP_MANY, seedling_order_price(state, order)));
}

/* The tabs in the middle of `row`, between the keys that change them, and the line under them. */
static void shop_add_tabs(rb_rect row, seedling_page *out) {
    const rb_ui_layout *layout = &out->layout;
    const f32           tabs = (f32)SEEDLING_TAB_COUNT;
    const f32 width = tabs * SHOP_TAB_WIDTH + (tabs - 1.0f) * SHOP_TAB_GAP + 2.0f * SHOP_KEY_WIDTH;
    out->tab_line = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_BOTTOM, 1.0f, 0.0f);
    rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, floorf((SHOP_WIDTH - width) * 0.5f), 0.0f);
    out->tab_keys[0] = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, SHOP_KEY_WIDTH, 0.0f);
    for (u32 tab = 0; tab < SEEDLING_TAB_COUNT; ++tab) {
        rb_rect at = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, SHOP_TAB_WIDTH,
                                      tab + 1 < SEEDLING_TAB_COUNT ? SHOP_TAB_GAP : 0.0f);
        rb_ui_list_add_button(&out->list, at, SHOP_TABS[tab].widget, SEEDLING_PAGE_TAB + tab)
            ->label = SHOP_TABS[tab].label;
    }
    out->tab_keys[1] = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, SHOP_KEY_WIDTH, 0.0f);
}

void seedling_page_make_shop(const seedling_state *state, const rb_ui_layout *layout,
                             seedling_tab tab, f32 scroll, rb_arena *frame, seedling_page *out) {
    RB_ASSERT(state != NULL && layout != NULL && frame != NULL && out != NULL);
    RB_ASSERT(tab < SEEDLING_TAB_COUNT);
    u32 most = 0; /* of any tab: the page does not change size from one to the other */
    for (u32 i = 0; i < SEEDLING_TAB_COUNT; ++i) {
        most = SHOP_WARES[i] > most ? SHOP_WARES[i] : most;
    }
    const f32 rows = (f32)most * SHOP_ROW_HEIGHT;
    const f32 others =
        SHOP_TAB_HEIGHT + PAGE_GAP + PAGE_GAP + SHOP_WORDS_HEIGHT + PAGE_GAP + PAGE_BUTTON_HEIGHT;
    /* As high as its rows, or as the window lets it be: then they scroll. */
    f32     room = floorf(layout->window.y / layout->unit) - 2.0f * (PAGE_EDGE + PAGE_BORDER) -
                   PAGE_TITLE - others;
    f32     shown = fmaxf(fminf(rows, room), 2.0f * SHOP_ROW_HEIGHT);
    rb_rect inside = page_begin(layout, RB_STRING("The shop"), SHOP_WIDTH, shown + others, out);

    out->tab = tab;
    shop_add_tabs(rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, SHOP_TAB_HEIGHT, PAGE_GAP),
                  out);
    rb_rect panel = rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, shown, PAGE_GAP);
    out->words = rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, SHOP_WORDS_HEIGHT, PAGE_GAP);
    rb_rect content = rb_ui_list_scroll_begin(
        &out->list, panel, RB_STRING("wares"), SEEDLING_PAGE_WARES,
        &(rb_ui_scroll_desc){
            .content = {0.0f, (f32)SHOP_WARES[tab] * SHOP_ROW_HEIGHT * layout->unit},
            .scroll = {0.0f, scroll},
            .bar_width = SHOP_BAR_WIDTH * layout->unit,
            .wheel_step = SHOP_ROW_HEIGHT * layout->unit});
    for (u32 i = 0; i < SHOP_WARES[tab]; ++i) {
        rb_rect row = rb_ui_layout_cut(layout, &content, RB_UI_SIDE_TOP, SHOP_ROW_HEIGHT, 0.0f);
        shop_add_row(state, shop_ware_at(state, tab, i), row, frame, out);
    }
    rb_ui_list_scroll_end(&out->list);
    page_add_leave(out,
                   rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_RIGHT, SHOP_LEAVE_WIDTH, PAGE_GAP));
    out->purse = inside;
}

static rb_string shop_describe_plant(const seedling_state *state, seedling_order order,
                                     rb_arena *frame) {
    const seedling_plant_tuning *plant = &state->tuning.plants[order.plant];
    if (order.type == SEEDLING_ORDER_UNLOCK) {
        return rb_string_format(frame,
                                "Paid once, to buy its seeds at %u. Ripe after %g seconds "
                                "watered: %u to sell at %u.",
                                plant->seed_price, (double)plant->grow_seconds, plant->yield,
                                plant->price);
    }
    return rb_string_format(frame, "Ripe after %g seconds watered: %u to sell at %u.",
                            (double)plant->grow_seconds, plant->yield, plant->price);
}

static rb_string shop_describe_tool(const seedling_state *state, seedling_tool tool,
                                    rb_arena *frame) {
    static const rb_string WORDS[SEEDLING_TOOL_COUNT][SEEDLING_TOOL_LEVEL_MAX] = {
        [SEEDLING_TOOL_AXE] = {RB_STRING("Chops down trees."),
                               RB_STRING("Chops up large trunks, and trees sooner.")},
        [SEEDLING_TOOL_PICKAXE] = {RB_STRING("Breaks stones."),
                                   RB_STRING("Breaks boulders, and stones sooner.")},
        [SEEDLING_TOOL_SCYTHE] = {RB_STRING("Mows down brambles.")},
    };
    u32 level = shop_next_level(state, tool);
    if (tool == SEEDLING_TOOL_CAN) {
        return rb_string_format(frame, "Holds water for %u plants, and waters %u side by side.",
                                state->tuning.can_doses[level - 1], seedling_can_width(level));
    }
    return WORDS[tool][level - 1];
}

static rb_string shop_describe_stall(const seedling_state *state, rb_arena *frame) {
    u32 level = state->stall_level + 1 < SEEDLING_STALL_LEVELS ? state->stall_level + 1
                                                               : SEEDLING_STALL_LEVELS - 1;
    const seedling_stall_tuning *stall = &state->tuning.stall[level];
    return rb_string_format(
        frame, "Shelves for %u, and a customer every %g seconds, who buys up to %u.",
        stall->shelf_room, (double)stall->customer_seconds, stall->customer_most);
}

static rb_string shop_describe_building(const seedling_state *state, seedling_building building,
                                        rb_arena *frame) {
    const u32   reach = state->tuning.sprinkler_reach;
    const char *cells = reach == 1 ? "cell" : "cells";
    switch (building) {
    case SEEDLING_BUILDING_SPRINKLER:
        return rb_string_format(frame,
                                "Waters the 8 cells around it, if a well or a pond is within "
                                "%u %s. Built in hoed soil, with Enter.",
                                reach, cells);
    case SEEDLING_BUILDING_WELL:
        return rb_string_format(frame,
                                "Fills the can, and feeds the sprinklers up to %u %s away. "
                                "Built in hoed soil, with Enter.",
                                reach, cells);
    case SEEDLING_BUILDING_NONE:
    case SEEDLING_BUILDING_COUNT:
        break;
    }
    return RB_STRING_NONE;
}

rb_string seedling_page_describe(const seedling_state *state, seedling_order order,
                                 rb_arena *frame) {
    RB_ASSERT(state != NULL && frame != NULL);
    rb_string words = RB_STRING_NONE;
    switch (order.type) {
    case SEEDLING_ORDER_UNLOCK:
    case SEEDLING_ORDER_SEEDS:
        words = shop_describe_plant(state, order, frame);
        break;
    case SEEDLING_ORDER_ENLARGE:
        words = shop_describe_stall(state, frame);
        break;
    case SEEDLING_ORDER_TOOL:
        words = shop_describe_tool(state, order.tool, frame);
        break;
    case SEEDLING_ORDER_BUILDING:
        words = shop_describe_building(state, order.building, frame);
        break;
    case SEEDLING_ORDER_PUT:
    case SEEDLING_ORDER_TAKE:
    case SEEDLING_ORDER_FILL:
    case SEEDLING_ORDER_OPEN:
    case SEEDLING_ORDER_CLOSE:
        break;
    }
    u32 price = seedling_order_price(state, order);
    if (price > state->money) {
        words = rb_string_format(frame, RB_STRING_FMT "\nCoins missing: %u.", RB_STRING_ARG(words),
                                 price - state->money);
    }
    return words;
}
