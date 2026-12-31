/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The game's texts in every language: none missing, each with its values, and as large as the
 * place it is written in. The interface is made as the game does, a pixel a unit.
 */
#include "rb_test.h"

#include "assets_fixture.h"
#include "renderer/renderer_internal.h"
#include "seedling_art.h"
#include "seedling_input.h"
#include "seedling_interface.h"
#include "seedling_page.h"
#include "seedling_tuning.h"
#include "seedling_view.h"
#include "texts_fixture.h"

/* In units: what is beside the text of a row, and of one that is alone in its box. */
#define BESIDE_ROW_TEXT (SEEDLING_INTERFACE_ROW_BEFORE + SEEDLING_CELL + SEEDLING_INTERFACE_ROW_GAP)
#define BESIDE_USE_TEXT                                                                            \
    (BESIDE_ROW_TEXT + SEEDLING_INTERFACE_ROW_AFTER + 2.0f * SEEDLING_INTERFACE_BOX_BORDER)
#define USE_TEXT_WIDTH (SEEDLING_INTERFACE_USE_WIDTH - BESIDE_USE_TEXT)
/* Nothing is beside the words over a column of the stall: they may go past it a little. */
#define PAST_COLUMN 8.0f
/* What a customer says is over the road, where others walk. */
#define CUSTOMER_WIDTH 160.0f
#define CUSTOMER_LINES 2u

typedef struct scene {
    rb_test_assets test;
    seedling_art   art; /* the font alone */
    seedling_state state;
    rb_ui_layout   layout;
    rb_arena       frame;
    seedling_texts texts;
    u32            warnings; /* of the module's: a text or a value missing */
} scene;

static void count_warnings(const rb_log_record *record, void *user) {
    (void)record;
    *(u32 *)user += 1;
}

static bool scene_start(scene *at, u8 *memory, usize size) {
    static seedling_ground ground; /* too large for the stack */
    seedling_tuning        tuning;
    ground = (seedling_ground){.width = 3, .height = 3, .land = {{0, 0}, 3, 3}};
    if (!rb_test_assets_open(&at->test, rb_heap_allocator())) {
        return false;
    }
    at->art.font = seedling_art_load_font(at->test.assets);
    if (at->art.font == NULL || !seedling_tuning_load(&tuning)) {
        rb_test_assets_close(&at->test);
        return false;
    }
    seedling_start(&at->state, &tuning, &ground, (rb_vec2){24.0f, 24.0f}, 1);
    at->layout =
        (rb_ui_layout){.window = {640.0f, 360.0f}, .center = {320.0f, 180.0f}, .unit = 1.0f};
    rb_arena_init_from_buffer(&at->frame, memory, size);
    at->texts = texts_fixture(&at->frame);
    return rb_log_add_sink(count_warnings, &at->warnings, RB_LOG_LEVEL_WARN);
}

static void scene_end(scene *at) {
    rb_log_remove_sink(count_warnings, &at->warnings);
    rb_test_assets_close(&at->test);
}

/* Every letter is one the font has: any other would be an empty box, and nothing would tell. */
static void expect_letters(rb_string text) {
    const rb_string letters = RB_STRING(SEEDLING_FONT_CHARACTERS);
    for (usize i = 0, length; i < text.length; i += length) {
        length = 1;
        while (i + length < text.length && ((u8)text.data[i + length] & 0xC0u) == 0x80u) {
            ++length; /* the rest of a letter of more bytes */
        }
        rb_string letter = rb_string_slice(text, i, length);
        bool      found = rb_string_equals(letter, RB_STRING("\n"));
        for (usize at = 0; !found && at + length <= letters.length; ++at) {
            found = rb_string_equals(rb_string_slice(letters, at, length), letter);
        }
        if (!found) {
            RB_EXPECT_EQ_STR(text, "letters the font has");
            return;
        }
    }
}

/* `text` is there, and in `width` units. */
static void expect_fits(const scene *at, rb_string text, f32 width) {
    rb_text_style style = seedling_art_text_style(&at->art, 1.0f, false);
    f32           measured = rb_text_measure(&style, text).x;
    RB_EXPECT(text.length > 0);
    expect_letters(text);
    if (measured > width) {
        RB_EXPECT_EQ_STR(text, "a shorter text"); /* tells which it is */
    }
}

static void expect_words_fit(const scene *at, rb_string words, rb_rect rect) {
    rb_text_style style = seedling_art_text_style(&at->art, 1.0f, false);
    f32           height =
        rb_text_measure(&style, rb_text_wrap(at->texts.frame, &style, words, rect.width, NULL)).y;
    RB_EXPECT(words.length > 0);
    expect_letters(words);
    if (height > rect.height) {
        RB_EXPECT_EQ_STR(words, "shorter words");
    }
}

/* The cell in front of the farmer, to be made what a test needs. */
static seedling_cell *front(scene *at) {
    seedling_spot spot = seedling_front_spot(&at->state);
    return &at->state.ground.cells[(u32)spot.y * at->state.ground.width + (u32)spot.x];
}

RB_TEST(seedling_texts, every_language_has_every_text) {
    rb_localization *texts = seedling_texts_load();
    RB_REQUIRE(texts != NULL);
    RB_EXPECT_EQ_UINT(rb_localization_check(texts), 0);
    rb_localization_destroy(texts);
}

static void expect_actions_fit(scene *at) {
    seedling_input input = {.screen = SEEDLING_SCREEN_MENU};
    rb_camera2d    camera = rb_camera2d_make((rb_vec2){160.0f, 90.0f}, (rb_vec2){320.0f, 180.0f});
    rb_vec2        window = {320.0f, 180.0f}; /* a pixel a unit */
    seedling_cell  cells[SEEDLING_OBSTACLE_COUNT + 6u];
    u32            count = 0;
    for (u32 i = SEEDLING_OBSTACLE_NONE + 1; i < SEEDLING_OBSTACLE_COUNT; ++i) {
        cells[count++] =
            (seedling_cell){.place = SEEDLING_PLACE_LAND, .obstacle = (seedling_obstacle)i};
    }
    cells[count++] = (seedling_cell){.place = SEEDLING_PLACE_LAND};
    cells[count++] = (seedling_cell){.place = SEEDLING_PLACE_LAND, .closed = true};
    cells[count++] = (seedling_cell){.place = SEEDLING_PLACE_WELL, .solid = true};
    cells[count++] = (seedling_cell){.place = SEEDLING_PLACE_LAND, .hoed = true};
    cells[count++] = (seedling_cell){
        .place = SEEDLING_PLACE_LAND, .hoed = true, .building = SEEDLING_BUILDING_WELL};
    cells[count++] = (seedling_cell){
        .place = SEEDLING_PLACE_LAND, .hoed = true, .plant = SEEDLING_PLANT_CARROT, .dead = true};
    for (u32 i = 0; i < SEEDLING_PLANT_COUNT; ++i) {
        at->state.seeds[i] = 99;
    }
    for (u32 i = 0; i < SEEDLING_BUILDING_COUNT; ++i) {
        at->state.buildings[i] = 99;
    }
    at->state.tools[SEEDLING_TOOL_CAN] = 3;
    at->state.water = seedling_can_room(&at->state);
    for (u32 i = 0; i < count; ++i) {
        *front(at) = cells[i];
        rb_arena_reset(&at->frame);
        seedling_menu menu;
        seedling_input_menu(&input, &at->state, &camera, window, &at->texts, &menu);
        RB_EXPECT(menu.list.count > 0);
        for (u32 b = 0; b < menu.list.count; ++b) {
            const rb_ui_widget *button = &menu.list.items[b];
            expect_fits(at, button->label, button->rect.width - BESIDE_ROW_TEXT);
        }
    }
    *front(at) = (seedling_cell){.place = SEEDLING_PLACE_MEADOW, .wild = true};
    expect_fits(at,
                seedling_input_label(&at->state, (seedling_action){.type = SEEDLING_ACTION_GATHER},
                                     &at->texts),
                USE_TEXT_WIDTH);
    *front(at) = (seedling_cell){0};
    const seedling_action others[] = {{.type = SEEDLING_ACTION_WATER},
                                      {.type = SEEDLING_ACTION_GATHER}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(others); ++i) {
        expect_fits(at, seedling_input_label(&at->state, others[i], &at->texts), USE_TEXT_WIDTH);
    }
}

static void expect_refusals_fit(scene *at) {
    rb_arena_reset(&at->frame);
    for (u32 i = SEEDLING_REFUSAL_NONE + 1; i < SEEDLING_REFUSAL_COUNT; ++i) {
        for (u32 obstacle = SEEDLING_OBSTACLE_TREE; obstacle < SEEDLING_OBSTACLE_COUNT;
             ++obstacle) {
            for (u32 level = 0; level < 2; ++level) { /* no tool, then the first */
                at->state.tools[SEEDLING_TOOL_AXE] = level;
                at->state.tools[SEEDLING_TOOL_PICKAXE] = level;
                expect_fits(at,
                            seedling_input_refusal_label(&at->state, (seedling_refusal)i,
                                                         (seedling_obstacle)obstacle, &at->texts),
                            USE_TEXT_WIDTH);
            }
        }
    }
    for (u32 id = 0; id < 10; ++id) {
        const seedling_customer customer = {.id = id};
        rb_string               words = seedling_view_customer_words(&customer, &at->texts);
        u32                     lines = 1;
        for (usize i = 0; i < words.length; ++i) {
            lines += words.data[i] == '\n' ? 1u : 0u;
        }
        expect_fits(at, words, CUSTOMER_WIDTH);
        RB_EXPECT(lines <= CUSTOMER_LINES);
    }
}

/* The labels of a page's buttons, and in the shop the coin after the prices. */
static void expect_buttons_fit(const scene *at, const seedling_page *page) {
    const f32 coin =
        SEEDLING_PIECES[SEEDLING_PIECE_COIN].source.width + SEEDLING_INTERFACE_COIN_GAP;
    for (u32 i = 0; i < page->list.count; ++i) {
        const rb_ui_widget *button = &page->list.items[i];
        if (button->kind == RB_UI_WIDGET_BUTTON) {
            f32 beside = button->action >= SEEDLING_PAGE_TAB ? BESIDE_ROW_TEXT
                         : button->action == SEEDLING_PAGE_LEAVE || page->words.width == 0.0f
                             ? 0.0f
                             : coin;
            expect_fits(at, button->label, button->rect.width - beside);
        }
    }
}

static void expect_shop_fits(scene *at) {
    for (u32 tab = 0; tab < SEEDLING_TAB_COUNT; ++tab) {
        seedling_page page;
        rb_arena_reset(&at->frame);
        seedling_page_make_shop(&at->state, &at->layout, (seedling_tab)tab, 0.0f, &at->texts,
                                &page);
        const rb_ui_widget *panel = rb_ui_list_find(&page.list, RB_STRING("wares"));
        RB_REQUIRE(panel != NULL);
        expect_fits(at, page.title, page.box.width);
        expect_buttons_fit(at, &page);
        for (u32 i = 0; i < page.row_count; ++i) {
            const rb_rect row = page.rows[i].rect;
            expect_fits(at, page.rows[i].name, row.width - BESIDE_ROW_TEXT);
            if (!seedling_is_for_sale(&at->state, page.rows[i].order)) {
                /* Where the button was, on the right of the row. */
                expect_fits(at, seedling_text(&at->texts, RB_STRING("shop.yours")),
                            panel->view.x + panel->view.width - SEEDLING_INTERFACE_ROW_AFTER -
                                (row.x + row.width));
            }
            expect_words_fit(at, seedling_page_describe(&at->state, page.rows[i].order, &at->texts),
                             page.words);
        }
        expect_words_fit(at, seedling_text(&at->texts, RB_STRING("shop.greeting")), page.words);
    }
}

/* The title, whatever it found, its pages, the pause, the settings, the story: words, buttons. */
static void expect_pages_around_fit(scene *at) {
    static const seedling_input PAGES[] = {
        {.screen = SEEDLING_SCREEN_TITLE, .slots = {{.saved = SEEDLING_SAVED_COPY}}},
        {.screen = SEEDLING_SCREEN_TITLE, .slots = {{.saved = SEEDLING_SAVED_LOST}}},
        {.screen = SEEDLING_SCREEN_TITLE,
         .slot = 1,
         .slots = {{.saved = SEEDLING_SAVED_LOST}, {.saved = SEEDLING_SAVED_GAME}}},
        {.screen = SEEDLING_SCREEN_GARDENS,
         .slots = {{SEEDLING_SAVED_COPY, 999999, 99}, {0}, {.saved = SEEDLING_SAVED_LOST}}},
        {.screen = SEEDLING_SCREEN_GARDENS, .save_failed = true},
        {.screen = SEEDLING_SCREEN_CONFIRM},
        {.screen = SEEDLING_SCREEN_PAUSE},
        {.screen = SEEDLING_SCREEN_PAUSE, .saved = true},
        {.screen = SEEDLING_SCREEN_PAUSE, .save_failed = true},
        {.screen = SEEDLING_SCREEN_SETTINGS},
        {.screen = SEEDLING_SCREEN_UNSAVED},
        {.screen = SEEDLING_SCREEN_STORY},
        {.screen = SEEDLING_SCREEN_TITLE_SETTINGS},
    };
    rb_camera2d camera = rb_camera2d_make((rb_vec2){160.0f, 90.0f}, (rb_vec2){320.0f, 180.0f});
    for (u32 i = 0; i < RB_ARRAY_COUNT(PAGES); ++i) {
        seedling_page page;
        rb_arena_reset(&at->frame);
        RB_EXPECT(seedling_input_page(&PAGES[i], &at->state, &camera, (rb_vec2){320.0f, 180.0f},
                                      &at->texts, &page));
        if (page.title.length > 0) {
            expect_fits(at, page.title, page.box.width);
        }
        if (page.words.width > 0.0f) {
            expect_words_fit(at, page.says, page.words);
        }
        for (u32 b = 0; b < page.list.count; ++b) {
            const rb_ui_widget *button = &page.list.items[b];
            const f32           beside = button->kind == RB_UI_WIDGET_CHECK_BOX ? 24.0f : 8.0f;
            /* A slider's is at its left, from where the page's first button begins. */
            const f32 room = button->kind == RB_UI_WIDGET_SLIDER
                                 ? button->rect.x - page.list.items[0].rect.x
                                 : button->rect.width;
            expect_fits(at, button->label, room - beside);
        }
    }
}

/* The opening scene's lines, in the smallest window; how to skip it, on a line. */
static void expect_story_fits(scene *at) {
    const f32 line = 12.0f;
    rb_arena_reset(&at->frame);
    for (u32 i = 0; i < SEEDLING_LINE_COUNT; ++i) {
        expect_words_fit(at, seedling_line_words((seedling_line)i, &at->state.tuning, &at->texts),
                         (rb_rect){.width = SEEDLING_INTERFACE_SCENE_WIDTH - 12.0f,
                                   .height = (f32)SEEDLING_INTERFACE_SCENE_LINES * line});
    }
    expect_fits(at, seedling_text(&at->texts, RB_STRING("story.skip")), 100.0f);
}

/* What the farmer says to itself, in the smallest window too. */
static void expect_hints_fit(scene *at) {
    const f32 line = 12.0f;
    rb_arena_reset(&at->frame);
    for (u32 i = SEEDLING_HINT_NONE + 1; i < SEEDLING_HINT_COUNT; ++i) {
        expect_words_fit(at, seedling_hint_words((seedling_hint)i, &at->texts),
                         (rb_rect){.width = SEEDLING_INTERFACE_HINT_WIDTH,
                                   .height = (f32)SEEDLING_INTERFACE_HINT_LINES * line});
    }
}

static void expect_stall_fits(scene *at) {
    seedling_page page;
    rb_arena_reset(&at->frame);
    seedling_page_make_stall(&at->state, &at->layout, &at->texts, &page);
    expect_fits(at, page.title, page.box.width);
    expect_buttons_fit(at, &page);
    expect_fits(at, seedling_text(&at->texts, RB_STRING("stall.harvest")),
                page.harvest.width + PAST_COLUMN);
    const rb_localization_arg shelves[] = {{.name = RB_STRING("used"), .number = 48},
                                           {.name = RB_STRING("room"), .number = 48}};
    expect_fits(at, seedling_text_with(&at->texts, RB_STRING("stall.shelves"), shelves, 2),
                page.shelves.width + PAST_COLUMN);
    if (page.words.width > 0.0f) {
        expect_words_fit(at, seedling_text(&at->texts, RB_STRING("stall.empty")), page.words);
    }
}

/* With a longer word, a language would lose the end of it or go over what is beside it. */
RB_TEST(seedling_texts, every_text_fits_its_place_in_every_language) {
    static scene at;
    static u8    memory[65536];
    RB_REQUIRE(scene_start(&at, memory, sizeof(memory)));
    const seedling_state start = at.state;
    for (u32 i = 0; i < SEEDLING_LANGUAGE_COUNT; ++i) {
        at.state = start;
        RB_EXPECT(rb_localization_set_language(at.texts.all, SEEDLING_LANGUAGES[i]));
        expect_actions_fit(&at);
        expect_refusals_fit(&at);
        expect_pages_around_fit(&at);
        expect_story_fits(&at);
        expect_hints_fit(&at);
        /* As a new game begins, without a coin; then with more of everything, to the last. */
        at.state = start;
        at.state.money = 0;
        expect_stall_fits(&at);
        for (u32 level = 0; level < SEEDLING_TOOL_LEVEL_MAX + 1u; ++level) {
            for (u32 tool = SEEDLING_TOOL_HANDS + 1; tool < SEEDLING_TOOL_COUNT; ++tool) {
                u32 top = seedling_tool_top_level((seedling_tool)tool);
                at.state.tools[tool] = level < top ? level : top;
            }
            at.state.stall_level =
                level < SEEDLING_STALL_LEVELS ? level : SEEDLING_STALL_LEVELS - 1;
            for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
                at.state.unlocked[plant] = level > 0;
                at.state.seeds[plant] = 99;
            }
            expect_shop_fits(&at);
        }
        at.state.stall_open = true;
        expect_stall_fits(&at);
        expect_fits(&at, seedling_text(&at.texts, RB_STRING("unsaved.garden")),
                    SEEDLING_INTERFACE_UNSAVED_WIDTH);
        const rb_string alone[] = {RB_STRING("shop.place"), RB_STRING("stall.place"),
                                   RB_STRING("action.plant")};
        for (u32 key = 0; key < RB_ARRAY_COUNT(alone); ++key) {
            expect_fits(&at, seedling_text(&at.texts, alone[key]), USE_TEXT_WIDTH);
        }
    }
    /* A key misspelled in the code, or a value not given, is in the log. */
    RB_EXPECT_EQ_UINT(at.warnings, 0);
    scene_end(&at);
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/* The interface as it is now, on the null renderer. */
static void draw_with(scene *at, const seedling_input *input, seedling_hint hint) {
    static const seedling_people previous;
    const seedling_view          view = {.saved = true, .gain = {.time_left = 1.0f, .coins = 28}};
    rb_renderer                 *renderer = at->test.window.renderer;
    rb_camera2d camera = rb_camera2d_make((rb_vec2){160.0f, 90.0f}, (rb_vec2){320.0f, 180.0f});
    rb_arena_reset(&at->frame);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    const rb_vec2 window = {1280.0f, 720.0f};
    const f32     covered =
        seedling_interface_covered(&at->art, hint, &at->state, input, &camera, window, &at->texts);
    seedling_interface_draw(&at->art, &view, hint, &previous, &at->state, input, 3.0, 1.0f, covered,
                            &camera, window, &at->texts, renderer);
    rb_renderer_end_frame(renderer);
}

static void draw(scene *at, const seedling_input *input) {
    draw_with(at, input, SEEDLING_HINT_NONE);
}

/* Hours of play may be at stake: it is seen as long as the last save is a failed one. */
RB_TEST(seedling_texts, a_garden_not_saved_is_told_over_it) {
    static scene at;
    static u8    memory[65536];
    RB_REQUIRE(scene_start(&at, memory, sizeof(memory)));
    seedling_input input = {0};
    draw(&at, &input);
    const u32 saved = rb_renderer_get_frame_counts(at.test.window.renderer).draws;
    input.save_failed = true;
    draw(&at, &input);
    /* At least a shape for each letter. */
    RB_EXPECT(rb_renderer_get_frame_counts(at.test.window.renderer).draws > saved + 30);
    scene_end(&at);
}

/* What the customers say goes under all the boxes at the top: each that comes reaches lower. */
RB_TEST(seedling_texts, the_window_is_covered_down_to_the_lowest_box) {
    static scene at;
    static u8    memory[65536];
    RB_REQUIRE(scene_start(&at, memory, sizeof(memory)));
    const rb_vec2     window = {1280.0f, 720.0f};
    const rb_camera2d camera =
        rb_camera2d_make((rb_vec2){160.0f, 90.0f}, (rb_vec2){320.0f, 180.0f});
    seedling_input input = {0};
    const f32 money = seedling_interface_covered(&at.art, SEEDLING_HINT_NONE, &at.state, &input,
                                                 &camera, window, &at.texts);
    const f32 hint = seedling_interface_covered(&at.art, SEEDLING_HINT_KEYS, &at.state, &input,
                                                &camera, window, &at.texts);
    input.save_failed = true;
    const f32 unsaved = seedling_interface_covered(&at.art, SEEDLING_HINT_NONE, &at.state, &input,
                                                   &camera, window, &at.texts);
    const f32 both = seedling_interface_covered(&at.art, SEEDLING_HINT_KEYS, &at.state, &input,
                                                &camera, window, &at.texts);
    RB_EXPECT(money > 0.0f);
    RB_EXPECT(hint > money);
    RB_EXPECT(unsaved > money);
    RB_EXPECT(both > unsaved && both > hint);
    scene_end(&at);
}

/* Over the garden and its menu; a page tells what there is by itself. */
RB_TEST(seedling_texts, a_hint_is_over_the_garden_and_not_over_a_page) {
    static scene at;
    static u8    memory[65536];
    RB_REQUIRE(scene_start(&at, memory, sizeof(memory)));
    const seedling_screen screens[] = {SEEDLING_SCREEN_GARDEN, SEEDLING_SCREEN_MENU,
                                       SEEDLING_SCREEN_PAUSE};
    for (u32 i = 0; i < RB_ARRAY_COUNT(screens); ++i) {
        const seedling_input input = {.screen = screens[i]};
        draw(&at, &input);
        const u32 without = rb_renderer_get_frame_counts(at.test.window.renderer).draws;
        draw_with(&at, &input, SEEDLING_HINT_WATER);
        const u32 with = rb_renderer_get_frame_counts(at.test.window.renderer).draws;
        RB_EXPECT(screens[i] == SEEDLING_SCREEN_PAUSE ? with == without : with > without + 30);
    }
    scene_end(&at);
}

/* Some texts are asked for only while drawing: a key misspelled there is in no other test. */
RB_TEST(seedling_texts, what_is_drawn_asks_for_texts_that_are_there) {
    static scene at;
    static u8    memory[65536];
    RB_REQUIRE(scene_start(&at, memory, sizeof(memory)));
    seedling_input input = {.screen = SEEDLING_SCREEN_STALL};
    draw(&at, &input); /* with nothing to sell */
    at.state.harvest[SEEDLING_PLANT_CARROT] = 1;
    draw(&at, &input);
    input.screen = SEEDLING_SCREEN_SHOP;
    for (u32 tab = 0; tab < SEEDLING_TAB_COUNT; ++tab) {
        input.shop_tab = (seedling_tab)tab;
        draw(&at, &input);
    }
    for (u32 tool = SEEDLING_TOOL_HANDS + 1; tool < SEEDLING_TOOL_COUNT; ++tool) {
        at.state.tools[tool] = seedling_tool_top_level((seedling_tool)tool);
    }
    input.shop_tab = SEEDLING_TAB_TOOLS;
    draw(&at, &input); /* nothing better to buy */
    for (u32 screen = SEEDLING_SCREEN_PAUSE; screen <= SEEDLING_SCREEN_CONFIRM; ++screen) {
        input.screen = (seedling_screen)screen;
        draw(&at, &input);
    }
    /* The corner of the window: a page to open, seeds to choose. */
    input = (seedling_input){0};
    seedling_action action;
    *front(&at) = (seedling_cell){.place = SEEDLING_PLACE_STALL, .solid = true};
    RB_EXPECT(seedling_input_use(&input, &at.state, &action) == SEEDLING_USE_OPEN);
    draw(&at, &input);
    *front(&at) = (seedling_cell){.place = SEEDLING_PLACE_SHOP, .solid = true};
    RB_EXPECT(seedling_input_use(&input, &at.state, &action) == SEEDLING_USE_OPEN);
    draw(&at, &input);
    *front(&at) = (seedling_cell){.place = SEEDLING_PLACE_LAND, .hoed = true};
    at.state.seeds[SEEDLING_PLANT_CARROT] = 1;
    at.state.seeds[SEEDLING_PLANT_TULIP] = 1;
    RB_EXPECT(seedling_input_use(&input, &at.state, &action) == SEEDLING_USE_CHOOSE);
    draw(&at, &input);
    RB_EXPECT_EQ_UINT(at.warnings, 0);
    scene_end(&at);
}
