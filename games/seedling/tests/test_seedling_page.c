/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The pages of the stall and of the shop: what is on them, where, what each button is for. */
#include "rb_test.h"

#include "seedling_page.h"
#include "texts_fixture.h"

static const seedling_tuning TUNING = {
    .can_doses = {8, 24, 60},
    .sprinkler_reach = 6,
    .stall = {{.shelf_room = 24},
              {.shelf_room = 36, .customer_seconds = 5.0f, .customer_most = 5, .price = 500},
              {.shelf_room = 48, .customer_seconds = 3.0f, .customer_most = 8, .price = 2000}},
    .building_price = {[SEEDLING_BUILDING_SPRINKLER] = 400, [SEEDLING_BUILDING_WELL] = 1000},
    .tool_price = {[SEEDLING_TOOL_CAN] = {0, 300, 1500}, [SEEDLING_TOOL_SCYTHE] = {800}},
    .plants =
        {[SEEDLING_PLANT_CARROT] = {.grow_seconds = 40.0f, .yield = 3, .seed_price = 5, .price = 4},
         [SEEDLING_PLANT_TULIP] = {.unlock_price = 150, .seed_price = 20},
         [SEEDLING_PLANT_PUMPKIN] = {.unlock_price = 1200, .seed_price = 100}},
};

/* A window of 640x360 units, and what the words live in. */
typedef struct scene {
    seedling_state state;
    rb_ui_layout   layout;
    rb_arena       frame;
    seedling_texts texts;
} scene;

static void scene_start(scene *at) {
    static u8       memory[16384];
    seedling_ground ground = {.width = 1, .height = 1};
    *at =
        (scene){.layout = {.window = {1280.0f, 720.0f}, .center = {640.0f, 360.0f}, .unit = 2.0f}};
    seedling_start(&at->state, &TUNING, &ground, (rb_vec2){8.0f, 8.0f}, 1);
    rb_arena_init_from_buffer(&at->frame, memory, sizeof(memory));
    at->texts = texts_fixture(&at->frame);
}

static seedling_page stall_of(scene *at) {
    seedling_page page;
    rb_arena_reset(&at->frame);
    seedling_page_make_stall(&at->state, &at->layout, &at->texts, &page);
    return page;
}

static seedling_page shop_of(scene *at, seedling_tab tab, f32 scroll) {
    seedling_page page;
    rb_arena_reset(&at->frame);
    seedling_page_make_shop(&at->state, &at->layout, tab, scroll, &at->texts, &page);
    return page;
}

static const rb_ui_widget *find(const seedling_page *page, const char *name) {
    return rb_ui_list_find(&page->list, rb_string_from_cstr(name));
}

/* There, and not disabled. */
static bool can(const seedling_page *page, const char *name) {
    const rb_ui_widget *widget = find(page, name);
    return widget != NULL && !widget->disabled;
}

static bool is_inside(rb_rect in, rb_rect out) {
    return in.x >= out.x && in.y >= out.y && in.x + in.width <= out.x + out.width &&
           in.y + in.height <= out.y + out.height;
}

/* ============================================================================
 * Around the game
 * ========================================================================== */

static seedling_page title_of(scene *at, seedling_saved saved) {
    seedling_page page;
    rb_arena_reset(&at->frame);
    const seedling_slot slots[SEEDLING_SLOT_COUNT] = {{.saved = saved}};
    seedling_page_make_title(slots, 0, 0, &at->layout, &at->texts, &page);
    return page;
}

RB_TEST(seedling_page, the_title_goes_on_only_with_a_garden_there_is) {
    static scene at;
    scene_start(&at);
    seedling_page page = title_of(&at, SEEDLING_SAVED_NOTHING);
    RB_EXPECT(!can(&page, "continue") && can(&page, "new") && can(&page, "quit"));
    RB_EXPECT(!can(&page, "gardens")); /* a first run has nothing to choose from */
    RB_EXPECT_EQ_UINT(page.says.length, 0);
    page = title_of(&at, SEEDLING_SAVED_GAME);
    RB_EXPECT(can(&page, "continue") && !can(&page, "new") && can(&page, "gardens"));
    RB_EXPECT_EQ_UINT(page.says.length, 0);
    page = title_of(&at, SEEDLING_SAVED_COPY);
    RB_EXPECT(can(&page, "continue"));
    RB_EXPECT(page.says.length > 0);
    page = title_of(&at, SEEDLING_SAVED_LOST);
    RB_EXPECT(!can(&page, "continue"));
    RB_EXPECT(can(&page, "gardens")); /* the other slots are there to begin in */
    RB_EXPECT(page.says.length > 0);
}

/* Another garden than the one played last is not shown as if it were that one. */
RB_TEST(seedling_page, the_title_says_when_the_last_garden_cannot_be_read) {
    static scene at;
    scene_start(&at);
    const seedling_slot slots[SEEDLING_SLOT_COUNT] = {
        {.saved = SEEDLING_SAVED_GAME}, {.saved = SEEDLING_SAVED_LOST}, {0}};
    seedling_page page;
    seedling_page_make_title(slots, 0, 1, &at.layout, &at.texts, &page);
    RB_EXPECT(can(&page, "continue"));
    RB_EXPECT_EQ_STR(page.says, "Garden 2 cannot be read: here is another.");
    seedling_page_make_title(slots, 0, 2, &at.layout, &at.texts, &page); /* it had none */
    RB_EXPECT_EQ_UINT(page.says.length, 0);
    seedling_page_make_title(slots, 1, 0, &at.layout, &at.texts, &page); /* found so just now */
    RB_EXPECT_EQ_STR(page.says, "Garden 2 cannot be read. A new one can take its place.");
}

RB_TEST(seedling_page, every_slot_has_its_garden_or_room_for_one) {
    static scene at;
    scene_start(&at);
    seedling_slot slots[SEEDLING_SLOT_COUNT] = {
        {.saved = SEEDLING_SAVED_GAME, .money = 40, .lots = 2},
        {0},
        {.saved = SEEDLING_SAVED_LOST}};
    seedling_page page;
    seedling_page_make_gardens(slots, 0, false, &at.layout, &at.texts, &page);
    RB_EXPECT(can(&page, "slot_1") && can(&page, "slot_2") && can(&page, "slot_3"));
    RB_EXPECT(can(&page, "restart_1") && !can(&page, "restart_2") && !can(&page, "restart_3"));
    RB_EXPECT(can(&page, "leave"));
    RB_EXPECT_EQ_STR(find(&page, "slot_1")->label, "1: coins 40, lots 2");
    RB_EXPECT_EQ_UINT(page.says.length, 0);
    const rb_rect window = {0.0f, 0.0f, at.layout.window.x, at.layout.window.y};
    RB_EXPECT(is_inside(page.logo, window) && is_inside(page.box, window));
    for (u32 i = 0; i < page.list.count; ++i) {
        RB_EXPECT(is_inside(page.list.items[i].rect, page.box));
    }
    slots[1].saved = SEEDLING_SAVED_COPY;
    seedling_page_make_gardens(slots, 0, false, &at.layout, &at.texts, &page);
    RB_EXPECT(page.says.length > 0);
    RB_EXPECT_EQ_STR(find(&page, "slot_2")->label, "2: coins 0, lots 0 *"); /* which one */
    slots[1].saved = SEEDLING_SAVED_GAME;
    seedling_page_make_gardens(slots, 0, true, &at.layout, &at.texts, &page);
    RB_EXPECT(page.says.length > 0);
}

/* The name over the page, both whole in the window: smaller when it is low. */
RB_TEST(seedling_page, the_title_is_whole_in_every_window) {
    static scene at;
    scene_start(&at);
    const rb_vec2 windows[] = {{320.0f, 180.0f}, {640.0f, 360.0f}, {1024.0f, 768.0f}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(windows); ++i) {
        at.layout = (rb_ui_layout){
            .window = windows[i], .center = rb_vec2_scale(windows[i], 0.5f), .unit = 1.0f};
        seedling_page page = title_of(&at, SEEDLING_SAVED_GAME);
        rb_rect       window = {0.0f, 0.0f, windows[i].x, windows[i].y};
        RB_EXPECT(is_inside(page.logo, window) && is_inside(page.box, window));
        RB_EXPECT(page.logo.y + page.logo.height <= page.box.y);
        for (u32 b = 0; b < page.list.count; ++b) {
            RB_EXPECT(is_inside(page.list.items[b].rect, page.box));
        }
    }
}

/* ============================================================================
 * The stall
 * ========================================================================== */

RB_TEST(seedling_page, the_stall_has_a_row_for_what_there_is) {
    static scene at;
    scene_start(&at);
    at.state.harvest[SEEDLING_PLANT_CARROT] = 7;
    at.state.shelves[SEEDLING_PLANT_PUMPKIN] = 2;
    seedling_page page = stall_of(&at);
    RB_REQUIRE_EQ_UINT(page.row_count, 2);
    RB_EXPECT(page.rows[0].plant == SEEDLING_PLANT_CARROT);
    RB_EXPECT(page.rows[1].plant == SEEDLING_PLANT_PUMPKIN);
    RB_EXPECT_EQ_STR(find(&page, "put_carrot")->label, "7");
    RB_EXPECT_EQ_STR(find(&page, "take_pumpkin")->label, "2");
    RB_EXPECT(can(&page, "put_carrot") && !can(&page, "take_carrot"));
    RB_EXPECT(!can(&page, "put_pumpkin") && can(&page, "take_pumpkin"));
    RB_EXPECT(find(&page, "put_tulip") == NULL);
    const seedling_order *order = seedling_page_get_order(&page, find(&page, "take_pumpkin"));
    RB_REQUIRE(order != NULL);
    RB_EXPECT(order->type == SEEDLING_ORDER_TAKE && order->plant == SEEDLING_PLANT_PUMPKIN);
    RB_EXPECT_EQ_UINT(order->count, 1);
    RB_EXPECT(seedling_page_get_order(&page, find(&page, "leave")) == NULL);
}

/* Where the keys go when what they pressed can do no more: beside it, never out. */
RB_TEST(seedling_page, the_nearest_button_is_one_that_does_something) {
    static scene at;
    scene_start(&at);
    at.state.shelves[SEEDLING_PLANT_CARROT] = 1;
    seedling_page page = stall_of(&at);
    rb_vec2       on_fill = rb_rect_center(find(&page, "fill")->rect);
    RB_REQUIRE(!can(&page, "fill"));
    RB_EXPECT_EQ_STR(seedling_page_find_near(&page, on_fill)->name, "open");
    rb_vec2 on_leave = rb_rect_center(find(&page, "leave")->rect);
    RB_EXPECT_EQ_STR(seedling_page_find_near(&page, on_leave)->name, "take_carrot");
}

/* Words take the rows' place, and there is nothing to do but leave. */
RB_TEST(seedling_page, a_stall_with_nothing_says_so) {
    static scene at;
    scene_start(&at);
    seedling_page page = stall_of(&at);
    RB_EXPECT_EQ_UINT(page.row_count, 0);
    RB_EXPECT(page.words.width > 0.0f && page.words.height > 0.0f);
    RB_EXPECT(!can(&page, "fill") && !can(&page, "open") && can(&page, "leave"));
    RB_EXPECT_EQ_STR(seedling_page_get_first(&page), "leave");
    RB_EXPECT(seedling_page_find_near(&page, (rb_vec2){0.0f, 0.0f}) == NULL);
}

/* In the order the player does them: on the shelves, then on sale. */
RB_TEST(seedling_page, the_stall_opens_on_the_next_thing_to_do) {
    static scene at;
    scene_start(&at);
    at.state.harvest[SEEDLING_PLANT_CARROT] = 7;
    at.state.shelves[SEEDLING_PLANT_CARROT] = 1;
    seedling_page page = stall_of(&at);
    RB_EXPECT_EQ_STR(seedling_page_get_first(&page), "fill");
    at.state.harvest[SEEDLING_PLANT_CARROT] = 0;
    page = stall_of(&at);
    RB_EXPECT_EQ_STR(seedling_page_get_first(&page), "open");
    at.state.stall_open = true;
    page = stall_of(&at);
    RB_EXPECT_EQ_STR(seedling_page_get_first(&page), "leave");
    RB_EXPECT(find(&page, "open") == NULL && can(&page, "close"));
}

/* ============================================================================
 * The shop
 * ========================================================================== */

/* All there is, the locked too: what there is to earn for. */
RB_TEST(seedling_page, each_tab_of_the_shop_has_its_wares) {
    static scene at;
    scene_start(&at);
    seedling_page page = shop_of(&at, SEEDLING_TAB_SEEDS, 0.0f);
    RB_EXPECT_EQ_UINT(page.row_count, SEEDLING_PLANT_COUNT - 1);
    RB_EXPECT_EQ_STR(find(&page, "carrot")->label, "1 for 5");
    RB_EXPECT_EQ_STR(find(&page, "carrot_5")->label, "5 for 25");
    RB_EXPECT_EQ_STR(find(&page, "tulip")->label, "unlock for 150");
    RB_EXPECT(find(&page, "tulip_5") == NULL && find(&page, "can") == NULL);
    /* Not the tabs, though they come before it. */
    RB_EXPECT_EQ_STR(seedling_page_get_first(&page), "carrot");

    page = shop_of(&at, SEEDLING_TAB_TOOLS, 0.0f);
    RB_EXPECT_EQ_UINT(page.row_count, SEEDLING_TOOL_COUNT - 1);
    RB_EXPECT_EQ_STR(find(&page, "can")->label, "300");
    /* Without a coin: not disabled, so that the keys get there and it can be read. */
    RB_EXPECT(can(&page, "scythe"));
    RB_EXPECT_EQ_STR(seedling_page_get_first(&page), "can");

    page = shop_of(&at, SEEDLING_TAB_GARDEN, 0.0f);
    RB_REQUIRE_EQ_UINT(page.row_count, 3);
    RB_EXPECT_EQ_STR(find(&page, "stall")->label, "500");
    RB_EXPECT_EQ_STR(find(&page, "sprinkler")->label, "400");
    RB_EXPECT_EQ_STR(find(&page, "well")->label, "1000");
    /* How many are still to be built. */
    RB_EXPECT_EQ_STR(page.rows[1].name, "sprinkler (0)");
}

/* The player finds everything where it was: only the rows change. */
RB_TEST(seedling_page, the_shop_is_the_same_around_every_tab) {
    static const char *const SAME[] = {"tab_seeds", "tab_tools", "tab_garden", "wares", "leave"};
    static scene             at;
    scene_start(&at);
    seedling_page seeds = shop_of(&at, SEEDLING_TAB_SEEDS, 0.0f);
    for (u32 tab = 0; tab < SEEDLING_TAB_COUNT; ++tab) {
        seedling_page page = shop_of(&at, (seedling_tab)tab, 0.0f);
        RB_EXPECT(page.tab == (seedling_tab)tab);
        for (u32 i = 0; i < RB_ARRAY_COUNT(SAME); ++i) {
            const rb_ui_widget *widget = find(&page, SAME[i]);
            RB_REQUIRE(widget != NULL);
            rb_rect as = find(&seeds, SAME[i])->rect;
            RB_EXPECT(is_inside(widget->rect, as) && is_inside(as, widget->rect));
            RB_EXPECT(is_inside(as, page.box));
        }
        for (u32 i = 0; i < page.row_count; ++i) {
            RB_EXPECT(is_inside(page.rows[i].rect, find(&page, "wares")->rect));
        }
    }
}

RB_TEST(seedling_page, a_ware_becomes_the_next_one) {
    static scene at;
    scene_start(&at);
    at.state.unlocked[SEEDLING_PLANT_TULIP] = true;
    at.state.tools[SEEDLING_TOOL_SCYTHE] = 1;
    at.state.tools[SEEDLING_TOOL_CAN] = 2;
    at.state.stall_level = SEEDLING_STALL_LEVELS - 1;
    seedling_page page = shop_of(&at, SEEDLING_TAB_SEEDS, 0.0f);
    RB_EXPECT_EQ_STR(find(&page, "tulip")->label, "1 for 20");
    RB_EXPECT(find(&page, "tulip_5") != NULL);
    page = shop_of(&at, SEEDLING_TAB_TOOLS, 0.0f);
    RB_EXPECT_EQ_STR(find(&page, "can")->label, "1500");
    /* The best there is: its row stays, with nothing to press. */
    RB_EXPECT(find(&page, "scythe") == NULL);
    RB_EXPECT_EQ_STR(page.rows[page.row_count - 1].name, "scythe");
    at.state.tools[SEEDLING_TOOL_CAN] = 3;
    page = shop_of(&at, SEEDLING_TAB_TOOLS, 0.0f);
    RB_EXPECT(find(&page, "can") == NULL);
    RB_EXPECT_EQ_STR(page.rows[0].name, "mister");
    RB_EXPECT_EQ_UINT(page.row_count, SEEDLING_TOOL_COUNT - 1);
    page = shop_of(&at, SEEDLING_TAB_GARDEN, 0.0f);
    RB_EXPECT(find(&page, "stall") == NULL);
    RB_EXPECT_EQ_STR(seedling_page_get_first(&page), "sprinkler");
}

RB_TEST(seedling_page, a_ware_says_what_it_does_and_what_is_missing) {
    static scene at;
    scene_start(&at);
    at.state.money = 100;
    const seedling_order can_order = {.type = SEEDLING_ORDER_TOOL, .tool = SEEDLING_TOOL_CAN};
    RB_EXPECT_EQ_STR(seedling_page_describe(&at.state, can_order, &at.texts),
                     "Holds water for 24 plants, and waters 3 side by side.\nCoins missing: 200.");
    at.state.money = 300;
    RB_EXPECT_EQ_STR(seedling_page_describe(&at.state, can_order, &at.texts),
                     "Holds water for 24 plants, and waters 3 side by side.");
    const seedling_order seeds = {
        .type = SEEDLING_ORDER_SEEDS, .plant = SEEDLING_PLANT_CARROT, .count = 1};
    RB_EXPECT_EQ_STR(seedling_page_describe(&at.state, seeds, &at.texts),
                     "Watered each time it is thirsty, ripe in 40 seconds: 3 to sell at 4.");
    const seedling_order enlarge = {.type = SEEDLING_ORDER_ENLARGE};
    at.state.money = 500;
    RB_EXPECT_EQ_STR(seedling_page_describe(&at.state, enlarge, &at.texts),
                     "Shelves for 36, and a customer every 5 seconds, who buys up to 5.");
    const seedling_order sprinkler = {.type = SEEDLING_ORDER_BUILDING,
                                      .building = SEEDLING_BUILDING_SPRINKLER};
    RB_EXPECT_EQ_STR(seedling_page_describe(&at.state, sprinkler, &at.texts),
                     "Waters the 8 cells around it, if a well or a pond is within 6 cells. "
                     "Built in hoed soil, with Enter.");
}

/* The smallest window shows part of the rows; what is out of the panel is not to press there. */
RB_TEST(seedling_page, in_a_small_window_the_wares_scroll) {
    static scene at;
    scene_start(&at);
    at.layout = rb_ui_layout_make((rb_vec2){320.0f, 180.0f}, 180.0f);
    seedling_page page = shop_of(&at, SEEDLING_TAB_TOOLS, 0.0f);
    const rb_rect window = {0.0f, 0.0f, 320.0f, 180.0f};
    RB_EXPECT(is_inside(page.box, window));
    rb_rect panel = find(&page, "wares")->rect;
    RB_EXPECT(is_inside(panel, page.box) && is_inside(find(&page, "leave")->rect, page.box));
    RB_EXPECT(!is_inside(find(&page, "scythe")->rect, panel));
    page = shop_of(&at, SEEDLING_TAB_TOOLS, 1000.0f); /* to the end, not past it */
    RB_EXPECT(is_inside(find(&page, "scythe")->rect, panel));
    RB_EXPECT(!is_inside(find(&page, "can")->rect, panel));
}
