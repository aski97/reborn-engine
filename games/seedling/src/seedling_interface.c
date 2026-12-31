/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The boxes over the garden, the menu, the pages: where things go, and their look. */
#include "seedling_interface.h"

#include <math.h>

#include <reborn/core/assert.h>
#include <reborn/text/text.h>
#include <reborn/ui/ui.h>

#include "seedling_title.h"

/* In units; the other measures of a row and of its box are in the header. */
#define INTERFACE_ROW_HEIGHT 20.0f
#define INTERFACE_BOX_HEIGHT (INTERFACE_ROW_HEIGHT + 2.0f * SEEDLING_INTERFACE_BOX_BORDER)

/* How much of a picture is seen when what it stands for cannot be had now. */
#define INTERFACE_FADED 0.6f

/* `picture` in the middle of `slot`, as wide as it is. */
static void interface_draw_in_slot(const seedling_art *art, seedling_picture picture, rb_rect slot,
                                   f32 unit, bool faded, rb_renderer *renderer) {
    seedling_art_draw_picture(art, picture, slot.x,
                              rb_rect_center(slot).y - SEEDLING_CELL * 0.5f * unit, unit,
                              seedling_art_white(faded ? INTERFACE_FADED : 1.0f), renderer);
}

/* A picture and a text in `row`, which the text never leaves. */
static void interface_draw_row(const seedling_art *art, const rb_ui_layout *layout, rb_rect row,
                               seedling_picture picture, rb_string text, bool faded,
                               rb_renderer *renderer) {
    rb_text_style style = seedling_art_text_style(art, layout->unit, faded);
    rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, SEEDLING_INTERFACE_ROW_BEFORE, 0.0f);
    rb_rect slot =
        rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, SEEDLING_CELL, SEEDLING_INTERFACE_ROW_GAP);
    interface_draw_in_slot(art, picture, slot, layout->unit, faded, renderer);
    rb_text_draw(renderer, row.x, rb_rect_center(row).y, &style,
                 rb_text_fit(&style, text, row.width));
}

/* The paper around the words, in units. */
#define INTERFACE_WORDS_ASIDE 6.0f
#define INTERFACE_WORDS_ABOVE 4.0f
/* The font's space over its letters is less than the paper's shade under them. */
#define INTERFACE_WORDS_BELOW 5.0f

/* What the customers say in words, in their bubbles: as large as the interface, not the garden. */
static void interface_draw_customer_words(const seedling_art *art, const seedling_people *previous,
                                          const seedling_state *state, f32 alpha, f32 covered,
                                          const rb_camera2d *camera, const rb_ui_layout *layout,
                                          const seedling_texts *texts, rb_renderer *renderer) {
    const f32     unit = layout->unit;
    rb_text_style style = seedling_art_text_style(art, unit, false);
    style.align_y = RB_TEXT_ALIGN_TOP;
    for (u32 i = 0; i < state->customer_count; ++i) {
        const seedling_customer *customer = &state->customers[i];
        if (seedling_view_customer_say(customer, state->stall_open) != SEEDLING_SAY_CLOSED) {
            continue;
        }
        rb_string words = seedling_view_customer_words(customer, texts);
        rb_vec2   size = rb_text_measure(&style, words);
        size.x += 2.0f * INTERFACE_WORDS_ASIDE * unit;
        size.y += (INTERFACE_WORDS_ABOVE + INTERFACE_WORDS_BELOW) * unit;
        rb_vec2 feet = seedling_view_customer_feet(previous, state, customer, alpha);
        const seedling_say_spot at = seedling_view_say_spot(
            feet, size.y + SEEDLING_BUBBLE_GAP * unit, covered, camera, layout->window);
        rb_vec2 point = rb_camera2d_world_to_screen(camera, layout->window, at.point);
        /* The left edge on a whole pixel, for the letters to be sharp. */
        point = (rb_vec2){roundf(point.x - size.x * 0.5f) + size.x * 0.5f, roundf(point.y)};
        rb_rect box = seedling_art_draw_bubble(art, point, at.below, size, unit, renderer);
        rb_text_draw(renderer, box.x + INTERFACE_WORDS_ASIDE * unit,
                     box.y + INTERFACE_WORDS_ABOVE * unit, &style, words);
    }
}

u32 seedling_interface_get_goods(const seedling_state *state, const seedling_input *input,
                                 seedling_good out[SEEDLING_MAX_GOODS]) {
    RB_ASSERT(state != NULL && input != NULL && out != NULL);
    u32 count = 0;
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        bool chosen = input->choice.type == SEEDLING_ACTION_PLANT &&
                      input->choice.plant == (seedling_plant)plant;
        if (state->seeds[plant] > 0 || chosen) {
            out[count++] = (seedling_good){
                .kind = SEEDLING_GOOD_SEEDS,
                .picture = seedling_art_tile(seedling_art_plant((seedling_plant)plant)->seeds),
                .count = state->seeds[plant],
                .chosen = chosen};
        }
    }
    for (u32 building = SEEDLING_BUILDING_NONE + 1; building < SEEDLING_BUILDING_COUNT;
         ++building) {
        if (state->buildings[building] > 0) {
            out[count++] =
                (seedling_good){.kind = SEEDLING_GOOD_BUILDING,
                                .picture = seedling_art_building((seedling_building)building),
                                .count = state->buildings[building]};
        }
    }
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        if (state->harvest[plant] > 0) {
            out[count++] = (seedling_good){
                .kind = SEEDLING_GOOD_HARVEST,
                .picture = seedling_art_tile(seedling_art_plant((seedling_plant)plant)->ripe),
                .count = state->harvest[plant]};
        }
    }
    return count;
}

/* A picture and its number, in units; more space between a kind and the next. */
#define INTERFACE_COUNT_GAP   2.0f
#define INTERFACE_COUNT_AFTER 4.0f
#define INTERFACE_GOODS_AFTER 12.0f

/* From the window's edges, in units, as the box of what Space does. */
#define INTERFACE_EDGE 4.0f

/* In units: at least two digits, so that the box does not change size at every ten. */
static f32 interface_count_width(const seedling_art *art, rb_string text) {
    rb_text_style style = seedling_art_text_style(art, 1.0f, false);
    return SEEDLING_CELL + INTERFACE_COUNT_GAP +
           fmaxf(rb_text_measure(&style, text).x, rb_text_measure(&style, RB_STRING("00")).x);
}

/* A picture's place cut from the left of `row`, the number drawn beside it. */
static rb_rect interface_draw_count(const seedling_art *art, const rb_ui_layout *layout,
                                    rb_rect *row, rb_string text, bool faded,
                                    rb_renderer *renderer) {
    rb_text_style style = seedling_art_text_style(art, layout->unit, faded);
    rb_rect       whole =
        rb_ui_layout_cut(layout, row, RB_UI_SIDE_LEFT, interface_count_width(art, text), 0);
    rb_rect slot =
        rb_ui_layout_cut(layout, &whole, RB_UI_SIDE_LEFT, SEEDLING_CELL, INTERFACE_COUNT_GAP);
    rb_text_draw(renderer, whole.x, rb_rect_center(whole).y, &style, text);
    return slot;
}

/* The money and the water, at the top left. */
typedef struct interface_purse {
    rb_rect   box; /* for what goes beside it */
    rb_string money;
    rb_string water;
} interface_purse;

static interface_purse interface_place_purse(const seedling_art *art, const seedling_state *state,
                                             const rb_ui_layout   *layout,
                                             const seedling_texts *texts) {
    interface_purse purse = {
        .money = rb_string_format(texts->frame, "%u", state->money),
        .water = rb_string_format(texts->frame, "%u/%u", state->water, seedling_can_room(state))};
    const f32 width = SEEDLING_INTERFACE_ROW_BEFORE + interface_count_width(art, purse.money) +
                      INTERFACE_GOODS_AFTER + interface_count_width(art, purse.water) +
                      SEEDLING_INTERFACE_ROW_AFTER;
    purse.box = rb_ui_layout_rect(layout, RB_UI_ANCHOR_TOP_LEFT, INTERFACE_EDGE, INTERFACE_EDGE,
                                  width, INTERFACE_BOX_HEIGHT);
    return purse;
}

static void interface_draw_purse(const seedling_art *art, const seedling_state *state,
                                 const interface_purse *purse, const rb_ui_layout *layout,
                                 rb_renderer *renderer) {
    rb_rect box = purse->box;
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    rb_ui_layout_cut(layout, &box, RB_UI_SIDE_LEFT, SEEDLING_INTERFACE_ROW_BEFORE, 0.0f);
    rb_rect coin = interface_draw_count(art, layout, &box, purse->money, false, renderer);
    seedling_art_draw_coin(art, rb_rect_center(coin), layout->unit, renderer);
    rb_ui_layout_cut(layout, &box, RB_UI_SIDE_LEFT, INTERFACE_GOODS_AFTER, 0.0f);
    bool    empty = state->water == 0;
    rb_rect can = interface_draw_count(art, layout, &box, purse->water, empty, renderer);
    interface_draw_in_slot(
        art,
        empty ? seedling_art_tile(SEEDLING_TILE_CAN_EMPTY)
              : seedling_art_tool(SEEDLING_TOOL_CAN, state->tools[SEEDLING_TOOL_CAN]),
        can, layout->unit, false, renderer);
}

/* Between two goods. */
static f32 interface_good_gap(const seedling_good *good, const seedling_good *next) {
    return good->kind == next->kind ? INTERFACE_COUNT_AFTER : INTERFACE_GOODS_AFTER;
}

/* Around the seeds chosen, in units. */
#define INTERFACE_CHOSEN_ASIDE 2.0f

/*
 * What the farmer carries, in the middle of the bottom, or as near as the box of what
 * Space does allows in a narrow window. The seeds chosen are marked, faded when they have run
 * out. No box for who has nothing.
 */
static void interface_draw_goods(const seedling_art *art, const seedling_state *state,
                                 const seedling_input *input, const rb_ui_layout *layout,
                                 const seedling_texts *texts, rb_renderer *renderer) {
    seedling_good goods[SEEDLING_MAX_GOODS];
    rb_string     numbers[SEEDLING_MAX_GOODS];
    u32           count = seedling_interface_get_goods(state, input, goods);
    f32           width = 2.0f * SEEDLING_INTERFACE_ROW_AFTER;
    if (count == 0) {
        return;
    }
    for (u32 i = 0; i < count; ++i) {
        numbers[i] = rb_string_format(texts->frame, "%u", goods[i].count);
        width += interface_count_width(art, numbers[i]);
        width += i + 1 < count ? interface_good_gap(&goods[i], &goods[i + 1]) : 0.0f;
    }
    rb_rect box = rb_ui_layout_rect(layout, RB_UI_ANCHOR_BOTTOM, 0.0f, INTERFACE_EDGE, width,
                                    INTERFACE_BOX_HEIGHT);
    box.x = fmaxf(box.x, (SEEDLING_INTERFACE_USE_WIDTH + 2.0f * INTERFACE_EDGE) * layout->unit);
    box.x = fminf(box.x, layout->window.x - box.width - INTERFACE_EDGE * layout->unit);
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    rb_ui_layout_cut(layout, &box, RB_UI_SIDE_LEFT, SEEDLING_INTERFACE_ROW_AFTER, 0.0f);
    for (u32 i = 0; i < count; ++i) {
        bool none = goods[i].count == 0;
        if (goods[i].chosen) {
            const f32 aside = INTERFACE_CHOSEN_ASIDE * layout->unit;
            rb_rect   mark = {box.x - aside, box.y + aside,
                              interface_count_width(art, numbers[i]) * layout->unit + 2.0f * aside,
                              box.height - 2.0f * aside};
            seedling_art_draw_piece(art, SEEDLING_PIECE_ROW_FOCUSED, mark, layout->unit, renderer);
        }
        rb_rect slot = interface_draw_count(art, layout, &box, numbers[i], none, renderer);
        interface_draw_in_slot(art, goods[i].picture, slot, layout->unit, none, renderer);
        if (i + 1 < count) {
            rb_ui_layout_cut(layout, &box, RB_UI_SIDE_LEFT,
                             interface_good_gap(&goods[i], &goods[i + 1]), 0.0f);
        }
    }
}

/*
 * What Space would do, what is missing for it, or the job under way, at the bottom
 * left; but why the last thing asked was refused, as long as its bubble lasts: a picture
 * alone may not be understood. With nothing to say, no box.
 */
static void interface_draw_use(const seedling_art *art, const seedling_bubble *bubble,
                               const seedling_state *state, seedling_use use,
                               seedling_action action, const rb_ui_layout *layout,
                               const seedling_texts *texts, rb_renderer *renderer) {
    const bool answers = bubble->time_left > 0.0f && !state->job.active;
    if (use == SEEDLING_USE_NOTHING && !answers) {
        return;
    }
    rb_string        text;
    seedling_picture picture;
    if (answers) {
        text = seedling_input_refusal_label(state, bubble->refusal, bubble->obstacle, texts);
        picture = bubble->picture;
    } else if (use == SEEDLING_USE_LACK) {
        seedling_refusal  refusal = seedling_get_refusal(state, action);
        seedling_obstacle obstacle = seedling_front_obstacle(state);
        text = seedling_input_refusal_label(state, refusal, obstacle, texts);
        picture = seedling_art_refusal(state, refusal, obstacle, action.plant);
    } else if (use == SEEDLING_USE_OPEN) {
        bool shop = seedling_front_place(state) == SEEDLING_PLACE_SHOP;
        text = seedling_text(texts, shop ? RB_STRING("shop.place") : RB_STRING("stall.place"));
        picture = shop ? seedling_art_tile(seedling_art_plant(SEEDLING_PLANT_CARROT)->seeds)
                       : seedling_art_tile(SEEDLING_TILE_STALL_SIGN);
    } else {
        /* Which seeds is still to be chosen. */
        bool seeds = use == SEEDLING_USE_CHOOSE && action.type == SEEDLING_ACTION_PLANT;
        text = seeds ? seedling_text(texts, RB_STRING("action.plant"))
                     : seedling_input_label(state, action, texts);
        picture = seedling_art_action(state, action);
    }
    rb_text_style style = seedling_art_text_style(art, 1.0f, false); /* measured in units */
    f32     width = SEEDLING_INTERFACE_ROW_BEFORE + SEEDLING_CELL + SEEDLING_INTERFACE_ROW_GAP +
                    rb_text_measure(&style, text).x + SEEDLING_INTERFACE_ROW_AFTER;
    rb_rect box =
        rb_ui_layout_rect(layout, RB_UI_ANCHOR_BOTTOM_LEFT, INTERFACE_EDGE, INTERFACE_EDGE,
                          width + 2.0f * SEEDLING_INTERFACE_BOX_BORDER, INTERFACE_BOX_HEIGHT);
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    rb_rect row = box;
    for (rb_ui_side side = RB_UI_SIDE_LEFT; side <= RB_UI_SIDE_BOTTOM; ++side) {
        rb_ui_layout_cut(layout, &row, side, SEEDLING_INTERFACE_BOX_BORDER, 0.0f);
    }
    bool refused = answers || use == SEEDLING_USE_LACK;
    interface_draw_row(art, layout, row, picture, text, refused, renderer);
}

/* In the middle, under the money and the water: what the player loses hours to is not in a corner.
 */
static rb_rect interface_place_unsaved(const seedling_art *art, const rb_ui_layout *layout,
                                       const seedling_texts *texts) {
    const rb_string     words = seedling_text(texts, RB_STRING("unsaved.garden"));
    const rb_text_style measured = seedling_art_text_style(art, 1.0f, false);
    return rb_ui_layout_rect(
        layout, RB_UI_ANCHOR_TOP, 0.0f, 2.0f * INTERFACE_EDGE + INTERFACE_BOX_HEIGHT,
        ceilf(rb_text_measure(&measured, words).x) + 2.0f * SEEDLING_INTERFACE_ROW_AFTER,
        INTERFACE_BOX_HEIGHT);
}

static rb_rect interface_draw_unsaved(const seedling_art *art, const rb_ui_layout *layout,
                                      const seedling_texts *texts, rb_renderer *renderer) {
    const rb_string words = seedling_text(texts, RB_STRING("unsaved.garden"));
    const rb_rect   box = interface_place_unsaved(art, layout, texts);
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    const rb_text_style style = seedling_art_text_style(art, layout->unit, false);
    rb_text_draw(renderer, box.x + SEEDLING_INTERFACE_ROW_AFTER * layout->unit,
                 rb_rect_center(box).y, &style, words);
    return box;
}

/* What the farmer says to itself, and where. */
typedef struct interface_hint {
    rb_rect   box;
    rb_string words;  /* in lines */
    f32       height; /* theirs, in units */
} interface_hint;

/* The portrait before the words, in units. */
#define INTERFACE_HINT_BEFORE                                                                      \
    (SEEDLING_INTERFACE_ROW_AFTER + SEEDLING_CELL + SEEDLING_INTERFACE_ROW_GAP)

/*
 * At the top, in the middle; under the money where the window has no room beside it, and under what
 * is said there of a garden not saved.
 */
static interface_hint interface_place_hint(const seedling_art *art, seedling_hint hint,
                                           bool unsaved, rb_rect purse, const rb_ui_layout *layout,
                                           const seedling_texts *texts) {
    const rb_text_style measured = seedling_art_text_style(art, 1.0f, false);
    const rb_string words = rb_text_wrap(texts->frame, &measured, seedling_hint_words(hint, texts),
                                         SEEDLING_INTERFACE_HINT_WIDTH, NULL);
    const rb_vec2   text = rb_text_measure(&measured, words);
    const rb_vec2   size = {
        INTERFACE_HINT_BEFORE + ceilf(text.x) + SEEDLING_INTERFACE_ROW_AFTER,
        fmaxf(text.y + INTERFACE_WORDS_ABOVE + INTERFACE_WORDS_BELOW, INTERFACE_BOX_HEIGHT)};
    const f32 row = INTERFACE_EDGE + INTERFACE_BOX_HEIGHT;
    rb_rect box = rb_ui_layout_rect(layout, RB_UI_ANCHOR_TOP, 0.0f, INTERFACE_EDGE, size.x, size.y);
    const bool beside = box.x >= purse.x + purse.width + INTERFACE_EDGE * layout->unit;
    box.y += (unsaved ? 2.0f * row : beside ? 0.0f : row) * layout->unit;
    return (interface_hint){.box = box, .words = words, .height = text.y};
}

static void interface_draw_hint(const seedling_art *art, const interface_hint *hint,
                                const rb_ui_layout *layout, rb_renderer *renderer) {
    const rb_rect box = hint->box;
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    /* On whole pixels, for the art and the letters to be sharp. */
    const f32 x = roundf(box.x);
    seedling_art_draw_portrait(art, x + SEEDLING_INTERFACE_ROW_AFTER * layout->unit,
                               roundf(rb_rect_center(box).y - SEEDLING_CELL * 0.5f * layout->unit),
                               layout->unit, renderer);
    rb_text_style style = seedling_art_text_style(art, layout->unit, false);
    style.align_y = RB_TEXT_ALIGN_TOP;
    rb_text_draw(renderer, x + INTERFACE_HINT_BEFORE * layout->unit,
                 roundf(rb_rect_center(box).y - hint->height * 0.5f * layout->unit), &style,
                 hint->words);
}

f32 seedling_interface_covered(const seedling_art *art, seedling_hint hint,
                               const seedling_state *state, const seedling_input *input,
                               const rb_camera2d *camera, rb_vec2 window,
                               const seedling_texts *texts) {
    RB_ASSERT(art != NULL && state != NULL && input != NULL && camera != NULL && texts != NULL);
    const rb_ui_layout layout = seedling_input_layout(camera, window);
    const rb_rect      purse = interface_place_purse(art, state, &layout, texts).box;
    rb_rect            lowest = purse;
    /* Each ends lower than the ones before, or level with them: a hint of one line, the money. */
    if (input->save_failed) {
        lowest = interface_place_unsaved(art, &layout, texts);
    }
    if (hint != SEEDLING_HINT_NONE) {
        lowest = interface_place_hint(art, hint, input->save_failed, purse, &layout, texts).box;
    }
    return lowest.y + lowest.height;
}

/* The garden is on the disk: a sign alone, in a corner, as it comes every minute. */
static void interface_draw_saved(const seedling_art *art, const rb_ui_layout *layout,
                                 rb_renderer *renderer) {
    const rb_rect box =
        rb_ui_layout_rect(layout, RB_UI_ANCHOR_TOP_RIGHT, INTERFACE_EDGE, INTERFACE_EDGE,
                          INTERFACE_BOX_HEIGHT, INTERFACE_BOX_HEIGHT);
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    seedling_art_draw_piece_at(art, SEEDLING_PIECE_SAVED, rb_rect_center(box), layout->unit,
                               renderer);
}

/*
 * What the last sales brought, under the money; in a narrow window also under what is written
 * there, one of the `words`.
 */
static void interface_draw_gain(const seedling_art *art, const seedling_gain *gain,
                                const rb_rect *words, u32 word_count, const rb_ui_layout *layout,
                                const seedling_texts *texts, rb_renderer *renderer) {
    const rb_string number = rb_string_format(texts->frame, "+%u", gain->coins);
    rb_rect         box = rb_ui_layout_rect(
        layout, RB_UI_ANCHOR_TOP_LEFT, INTERFACE_EDGE, 2.0f * INTERFACE_EDGE + INTERFACE_BOX_HEIGHT,
        SEEDLING_INTERFACE_ROW_BEFORE + interface_count_width(art, number) +
            SEEDLING_INTERFACE_ROW_AFTER,
        INTERFACE_BOX_HEIGHT);
    for (u32 i = 0; i < word_count; ++i) {
        if (rb_rect_overlaps(box, words[i])) {
            box.y = words[i].y + words[i].height + INTERFACE_EDGE * layout->unit;
        }
    }
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    rb_ui_layout_cut(layout, &box, RB_UI_SIDE_LEFT, SEEDLING_INTERFACE_ROW_BEFORE, 0.0f);
    rb_rect coin = interface_draw_count(art, layout, &box, number, false, renderer);
    seedling_art_draw_coin(art, rb_rect_center(coin), layout->unit, renderer);
}

static void interface_draw_menu(const seedling_art *art, const seedling_state *state,
                                const seedling_menu *menu, const rb_ui *ui, rb_renderer *renderer) {
    const f32 unit = menu->layout.unit;
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, menu->box, unit, renderer);
    for (u32 i = 0; i < menu->list.count; ++i) {
        const rb_ui_widget *button = &menu->list.items[i];
        rb_ui_state         look = rb_ui_get_state(ui, &menu->list, button);
        if (look == RB_UI_STATE_FOCUSED || look == RB_UI_STATE_HELD) {
            seedling_art_draw_piece(art,
                                    look == RB_UI_STATE_HELD ? SEEDLING_PIECE_ROW_HELD
                                                             : SEEDLING_PIECE_ROW_FOCUSED,
                                    button->rect, unit, renderer);
        }
        interface_draw_row(art, &menu->layout, button->rect,
                           seedling_art_action(state, menu->actions[button->action]), button->label,
                           !seedling_can_act(state, menu->actions[button->action]), renderer);
    }
}

/* ============================================================================
 * Pages
 * ========================================================================== */

/* In units: how much of the title's board is over the page's edge, and around its words. */
#define PAGE_TITLE_HEIGHT 18.0f
#define PAGE_TITLE_ABOVE  5.0f
#define PAGE_TITLE_ASIDE  10.0f
/* A button's face is over its shade, at the bottom: what is on it is higher by this. */
#define PAGE_BUTTON_FOOT 1.0f

static void page_draw_frame(const seedling_art *art, const seedling_page *page,
                            rb_renderer *renderer) {
    const f32     unit = page->layout.unit;
    rb_text_style style = seedling_art_text_style(art, unit, false);
    f32           width = rb_text_measure(&style, page->title).x + 2.0f * PAGE_TITLE_ASIDE * unit;
    rb_rect       board = {roundf(rb_rect_center(page->box).x - width * 0.5f),
                           page->box.y - PAGE_TITLE_ABOVE * unit, width, PAGE_TITLE_HEIGHT * unit};
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_WOOD, page->box, unit, renderer);
    if (page->title.length == 0) {
        return;
    }
    seedling_art_draw_piece(art, SEEDLING_PIECE_TITLE_BOARD, board, unit, renderer);
    rb_text_draw(renderer, board.x + PAGE_TITLE_ASIDE * unit, rb_rect_center(board).y, &style,
                 page->title);
}

/*
 * The button alone; where its face is, to write on. `dear`: it can be pressed, but there is not
 * the money for it, so it looks disabled until the focus is on it. Of a slider, its thumb.
 */
static rb_rect page_draw_button(const seedling_art *art, const rb_ui *ui, const seedling_page *page,
                                const rb_ui_widget *button, bool dear, rb_renderer *renderer) {
    static const seedling_piece LOOKS[] = {
        [RB_UI_STATE_IDLE] = SEEDLING_PIECE_BUTTON_IDLE,
        [RB_UI_STATE_FOCUSED] = SEEDLING_PIECE_BUTTON_FOCUSED,
        [RB_UI_STATE_HELD] = SEEDLING_PIECE_BUTTON_HELD,
        [RB_UI_STATE_DISABLED] = SEEDLING_PIECE_BUTTON_DISABLED,
    };
    rb_ui_state look = rb_ui_get_state(ui, &page->list, button);
    if (dear && look == RB_UI_STATE_IDLE) {
        look = RB_UI_STATE_DISABLED;
    }
    rb_rect face = button->kind == RB_UI_WIDGET_SLIDER ? rb_ui_slider_thumb(button) : button->rect;
    seedling_art_draw_piece(art, LOOKS[look], face, page->layout.unit, renderer);
    rb_ui_layout_cut(&page->layout, &face, RB_UI_SIDE_BOTTOM, 2.0f * PAGE_BUTTON_FOOT, 0.0f);
    return face;
}

/* Words in the middle of `rect`, and a coin after them if they are a price. */
static void page_draw_label(const seedling_art *art, rb_rect rect, f32 unit, rb_string label,
                            bool priced, bool faded, rb_renderer *renderer) {
    rb_text_style style = seedling_art_text_style(art, unit, faded);
    const f32     coin = SEEDLING_PIECES[SEEDLING_PIECE_COIN].source.width * unit;
    const f32     more = priced ? coin + SEEDLING_INTERFACE_COIN_GAP * unit : 0.0f;
    rb_vec2       middle = rb_rect_center(rect);
    f32           width = rb_text_measure(&style, label).x;
    f32           x = roundf(middle.x - (width + more) * 0.5f);
    rb_text_draw(renderer, x, middle.y, &style, label);
    if (priced) {
        seedling_art_draw_coin(
            art,
            (rb_vec2){x + width + SEEDLING_INTERFACE_COIN_GAP * unit + coin * 0.5f,
                      roundf(middle.y)},
            unit, renderer);
    }
}

/* In units, from the sides of a button of the stall. */
#define STALL_INSIDE 4.0f

/* A kind and how many pieces, and the way they go: to the shelves on the right, or back. */
static void page_draw_pieces(const seedling_art *art, const seedling_page *page,
                             const rb_ui_widget *button, rb_rect face, const seedling_order *order,
                             rb_renderer *renderer) {
    const rb_ui_layout *layout = &page->layout;
    const bool          back = order->type == SEEDLING_ORDER_TAKE;
    rb_text_style       style = seedling_art_text_style(art, layout->unit, button->disabled);
    rb_string           way = back ? RB_STRING("<") : RB_STRING(">");
    f32                 way_width = rb_text_measure(&style, way).x / layout->unit;
    rb_ui_layout_cut(layout, &face, RB_UI_SIDE_LEFT, STALL_INSIDE, 0.0f);
    rb_ui_layout_cut(layout, &face, RB_UI_SIDE_RIGHT, STALL_INSIDE, 0.0f);
    rb_rect arrow = rb_ui_layout_cut(layout, &face, back ? RB_UI_SIDE_LEFT : RB_UI_SIDE_RIGHT,
                                     way_width, STALL_INSIDE);
    rb_rect slot =
        rb_ui_layout_cut(layout, &face, RB_UI_SIDE_LEFT, SEEDLING_CELL, INTERFACE_COUNT_GAP);
    interface_draw_in_slot(art, seedling_art_tile(seedling_art_plant(order->plant)->ripe), slot,
                           layout->unit, button->disabled, renderer);
    rb_text_draw(renderer, face.x, rb_rect_center(face).y, &style, button->label);
    rb_text_draw(renderer, arrow.x, rb_rect_center(arrow).y, &style, way);
}

static void page_draw_words(const seedling_art *art, const rb_ui_layout *layout, rb_rect rect,
                            rb_string words, const seedling_texts *texts, rb_renderer *renderer) {
    rb_text_style style = seedling_art_text_style(art, layout->unit, false);
    style.align_y = RB_TEXT_ALIGN_TOP;
    rb_text_draw(renderer, rect.x, rect.y, &style,
                 rb_text_wrap(texts->frame, &style, words, rect.width, NULL));
}

/* Between the words of a check box and its box, in units. */
#define PAGE_CHECK_GAP 6.0f

static void page_draw_check_box(const seedling_art *art, rb_rect rect, f32 unit,
                                const rb_ui_widget *widget, rb_renderer *renderer) {
    const seedling_piece piece =
        widget->checked ? SEEDLING_PIECE_CHECK_BOX_TICKED : SEEDLING_PIECE_CHECK_BOX;
    const rb_rect source = SEEDLING_PIECES[piece].source;
    rb_text_style style = seedling_art_text_style(art, unit, false);
    const f32     words = rb_text_measure(&style, widget->label).x + PAGE_CHECK_GAP * unit;
    const rb_vec2 middle = rb_rect_center(rect);
    f32           x = roundf(middle.x - (words + source.width * unit) * 0.5f);
    rb_text_draw(renderer, x, middle.y, &style, widget->label);
    seedling_art_draw_piece(art, piece,
                            (rb_rect){x + words, roundf(middle.y - source.height * unit * 0.5f),
                                      source.width * unit, source.height * unit},
                            unit, renderer);
}

/* In units: between a slider and its words, how high its groove is. */
#define PAGE_SLIDER_GAP    6.0f
#define PAGE_SLIDER_GROOVE 5.0f

/* The groove, filled up to the thumb, which is a small button and looks as one. */
static void page_draw_slider(const seedling_art *art, const rb_ui *ui, const seedling_page *page,
                             const rb_ui_widget *slider, rb_renderer *renderer) {
    const f32 unit = page->layout.unit;
    const f32 middle = rb_rect_center(slider->rect).y - PAGE_BUTTON_FOOT * unit;
    rb_rect   groove = {slider->rect.x, roundf(middle - PAGE_SLIDER_GROOVE * 0.5f * unit),
                        slider->rect.width, PAGE_SLIDER_GROOVE * unit};
    seedling_art_draw_piece(art, SEEDLING_PIECE_BAR, groove, unit, renderer);
    const rb_rect done = {groove.x + unit, groove.y + unit,
                          rb_rect_center(rb_ui_slider_thumb(slider)).x - groove.x - unit,
                          groove.height - 2.0f * unit};
    seedling_art_draw_piece(art, SEEDLING_PIECE_BAR_DONE, done, unit, renderer);
    page_draw_button(art, ui, page, slider, false, renderer);
    rb_text_style style = seedling_art_text_style(art, unit, false);
    style.align_x = RB_TEXT_ALIGN_RIGHT;
    rb_text_draw(renderer, slider->rect.x - PAGE_SLIDER_GAP * unit, middle, &style, slider->label);
}

/* The title and its pages, the pause, the settings, the story: words, if any, and buttons. */
static void page_draw_around(const seedling_art *art, const rb_ui *ui, const seedling_page *page,
                             f64 title_time, const seedling_texts *texts, rb_renderer *renderer) {
    if (page->logo.width > 0.0f) {
        seedling_title_draw_logo(art, page->logo, title_time, renderer);
    }
    page_draw_frame(art, page, renderer);
    if (page->says.length > 0) {
        page_draw_words(art, &page->layout, page->words, page->says, texts, renderer);
    }
    for (u32 i = 0; i < page->list.count; ++i) {
        const rb_ui_widget *button = &page->list.items[i];
        if (button->kind == RB_UI_WIDGET_SLIDER) {
            page_draw_slider(art, ui, page, button, renderer);
            continue;
        }
        rb_rect face = page_draw_button(art, ui, page, button, false, renderer);
        if (button->kind == RB_UI_WIDGET_CHECK_BOX) {
            page_draw_check_box(art, face, page->layout.unit, button, renderer);
        } else {
            page_draw_label(art, face, page->layout.unit, button->label, false, false, renderer);
        }
    }
}

static void page_draw_stall(const seedling_art *art, const seedling_state *state, const rb_ui *ui,
                            const seedling_page *page, const seedling_texts *texts,
                            rb_renderer *renderer) {
    const f32 unit = page->layout.unit;
    page_draw_frame(art, page, renderer);
    page_draw_label(art, page->harvest, unit, seedling_text(texts, RB_STRING("stall.harvest")),
                    false, false, renderer);
    const rb_localization_arg shelves[] = {
        {.name = RB_STRING("used"), .number = seedling_count_shelved(state)},
        {.name = RB_STRING("room"), .number = seedling_shelf_room(state)}};
    page_draw_label(
        art, page->shelves, unit,
        seedling_text_with(texts, RB_STRING("stall.shelves"), shelves, RB_ARRAY_COUNT(shelves)),
        false, false, renderer);
    for (u32 i = 0; i < page->row_count; ++i) {
        const seedling_page_row *row = &page->rows[i];
        rb_string                price =
            rb_string_format(texts->frame, "%u", state->tuning.plants[row->plant].price);
        page_draw_label(art, row->rect, unit, price, true, false, renderer);
    }
    if (page->row_count == 0) {
        page_draw_words(art, &page->layout, page->words,
                        seedling_text(texts, RB_STRING("stall.empty")), texts, renderer);
    }
    for (u32 i = 0; i < page->list.count; ++i) {
        const rb_ui_widget   *button = &page->list.items[i];
        const seedling_order *order = seedling_page_get_order(page, button);
        rb_rect               face = page_draw_button(art, ui, page, button, false, renderer);
        if (order != NULL &&
            (order->type == SEEDLING_ORDER_PUT || order->type == SEEDLING_ORDER_TAKE)) {
            page_draw_pieces(art, page, button, face, order, renderer);
        } else {
            page_draw_label(art, face, unit, button->label, false, button->disabled, renderer);
        }
    }
}

static seedling_picture page_ware_picture(const seedling_state *state, seedling_order order) {
    switch (order.type) {
    case SEEDLING_ORDER_UNLOCK:
    case SEEDLING_ORDER_SEEDS:
        return seedling_art_tile(seedling_art_plant(order.plant)->seeds);
    case SEEDLING_ORDER_ENLARGE:
        return seedling_art_tile(SEEDLING_TILE_STALL_SIGN);
    case SEEDLING_ORDER_TOOL:
        return seedling_art_tool(order.tool, state->tools[order.tool] +
                                                 (seedling_is_for_sale(state, order) ? 1u : 0u));
    case SEEDLING_ORDER_BUILDING:
        return seedling_art_building(order.building);
    case SEEDLING_ORDER_PUT:
    case SEEDLING_ORDER_TAKE:
    case SEEDLING_ORDER_FILL:
    case SEEDLING_ORDER_OPEN:
    case SEEDLING_ORDER_CLOSE:
        break; /* the stall's, not for sale */
    }
    return seedling_art_tile(SEEDLING_TILE_HAND);
}

static void page_draw_ware(const seedling_art *art, const seedling_state *state,
                           const seedling_page *page, const seedling_page_row *row,
                           const seedling_texts *texts, rb_renderer *renderer) {
    const rb_ui_layout *layout = &page->layout;
    bool                there = seedling_is_for_sale(state, row->order);
    bool                locked = row->order.type == SEEDLING_ORDER_UNLOCK;
    rb_text_style       style = seedling_art_text_style(art, layout->unit, locked);
    interface_draw_row(art, layout, row->rect, page_ware_picture(state, row->order), row->name,
                       locked, renderer);
    if (!there) {
        /* Where its button was. */
        rb_string words = seedling_text(texts, RB_STRING("shop.yours"));
        style.align_x = RB_TEXT_ALIGN_RIGHT;
        const rb_ui_widget *panel = rb_ui_list_find(&page->list, RB_STRING("wares"));
        rb_text_draw(renderer,
                     panel->view.x + panel->view.width -
                         SEEDLING_INTERFACE_ROW_AFTER * layout->unit,
                     rb_rect_center(row->rect).y, &style, words);
    }
}

static void page_draw_bar(const seedling_art *art, const rb_ui *ui, const seedling_page *page,
                          const rb_ui_widget *panel, rb_renderer *renderer) {
    rb_ui_bar bar;
    if (rb_ui_scroll_bar(panel, RB_UI_AXIS_Y, &bar)) {
        rb_ui_state look = rb_ui_get_state(ui, &page->list, panel);
        seedling_art_draw_piece(art, SEEDLING_PIECE_SLOT, bar.track, page->layout.unit, renderer);
        seedling_art_draw_piece(art,
                                look == RB_UI_STATE_IDLE ? SEEDLING_PIECE_BUTTON_IDLE
                                                         : SEEDLING_PIECE_BUTTON_FOCUSED,
                                bar.thumb, page->layout.unit, renderer);
    }
}

/* The tab shown is one with the page under it, even with the focus on it. */
static void page_draw_tabs(const seedling_art *art, const rb_ui *ui, const seedling_page *page,
                           rb_renderer *renderer) {
    const rb_ui_layout    *layout = &page->layout;
    const seedling_picture pictures[SEEDLING_TAB_COUNT] = {
        [SEEDLING_TAB_SEEDS] = seedling_art_tile(seedling_art_plant(SEEDLING_PLANT_CARROT)->seeds),
        [SEEDLING_TAB_TOOLS] = seedling_art_tool(SEEDLING_TOOL_AXE, 1),
        [SEEDLING_TAB_GARDEN] = seedling_art_tile(SEEDLING_TILE_STALL_SIGN),
    };
    seedling_art_draw_piece(art, SEEDLING_PIECE_TAB_LINE, page->tab_line, layout->unit, renderer);
    page_draw_label(art, page->tab_keys[0], layout->unit, RB_STRING("Q"), false, true, renderer);
    page_draw_label(art, page->tab_keys[1], layout->unit, RB_STRING("E"), false, true, renderer);
    for (u32 i = 0; i < page->list.count; ++i) {
        const rb_ui_widget *button = &page->list.items[i];
        if (button->action < SEEDLING_PAGE_TAB) {
            continue;
        }
        const u32   tab = button->action - SEEDLING_PAGE_TAB;
        rb_ui_state look = rb_ui_get_state(ui, &page->list, button);
        rb_rect     rect = button->rect;
        bool        shown = tab == (u32)page->tab;
        if (shown) {
            rect.height += page->tab_line.height;
        }
        seedling_art_draw_piece(art,
                                look != RB_UI_STATE_IDLE ? SEEDLING_PIECE_TAB_FOCUSED
                                : shown                  ? SEEDLING_PIECE_TAB_SHOWN
                                                         : SEEDLING_PIECE_TAB,
                                rect, layout->unit, renderer);
        interface_draw_row(art, layout, button->rect, pictures[tab], button->label, false,
                           renderer);
    }
}

static void page_draw_shop(const seedling_art *art, const seedling_state *state, const rb_ui *ui,
                           const seedling_page *page, const seedling_texts *texts,
                           rb_renderer *renderer) {
    const f32           unit = page->layout.unit;
    const rb_ui_widget *panel = rb_ui_list_find(&page->list, RB_STRING("wares"));
    rb_string           words = seedling_text(texts, RB_STRING("shop.greeting"));
    page_draw_frame(art, page, renderer);
    page_draw_tabs(art, ui, page, renderer);
    rb_renderer_set_clip(renderer, &panel->view);
    for (u32 i = 0; i < page->row_count; ++i) {
        page_draw_ware(art, state, page, &page->rows[i], texts, renderer);
    }
    for (u32 i = 0; i < page->list.count; ++i) {
        const rb_ui_widget *widget = &page->list.items[i];
        if (widget->kind != RB_UI_WIDGET_BUTTON || widget->action >= SEEDLING_PAGE_TAB) {
            continue;
        }
        const rb_ui_widget *around = rb_ui_list_get_panel(&page->list, widget);
        rb_renderer_set_clip(renderer, around != NULL ? &around->view : NULL);
        const seedling_order *order = seedling_page_get_order(page, widget);
        bool                  dear = order != NULL && !seedling_can_order(state, *order);
        rb_rect               face = page_draw_button(art, ui, page, widget, dear, renderer);
        rb_ui_state           look = rb_ui_get_state(ui, &page->list, widget);
        bool                  on = look == RB_UI_STATE_FOCUSED || look == RB_UI_STATE_HELD;
        page_draw_label(art, face, unit, widget->label, order != NULL, dear && !on, renderer);
        if (order != NULL && on) {
            words = seedling_page_describe(state, *order, texts);
        }
    }
    rb_renderer_set_clip(renderer, NULL);
    page_draw_bar(art, ui, page, panel, renderer);
    page_draw_words(art, &page->layout, page->words, words, texts, renderer);
    rb_rect purse = page->purse;
    rb_rect coin =
        interface_draw_count(art, &page->layout, &purse,
                             rb_string_format(texts->frame, "%u", state->money), false, renderer);
    seedling_art_draw_coin(art, rb_rect_center(coin), unit, renderer);
}

void seedling_interface_draw(const seedling_art *art, const seedling_view *view, seedling_hint hint,
                             const seedling_people *previous, const seedling_state *state,
                             const seedling_input *input, f64 title_time, f32 alpha, f32 covered,
                             const rb_camera2d *camera, rb_vec2 window, const seedling_texts *texts,
                             rb_renderer *renderer) {
    RB_ASSERT(art != NULL && view != NULL && previous != NULL && state != NULL);
    RB_ASSERT(input != NULL && camera != NULL && texts != NULL);
    const rb_ui_layout layout = seedling_input_layout(camera, window);
    interface_draw_customer_words(art, previous, state, alpha, covered, camera, &layout, texts,
                                  renderer);
    seedling_page page;
    if (seedling_input_page(input, state, camera, window, texts, &page)) {
        if (input->screen == SEEDLING_SCREEN_SHOP) {
            page_draw_shop(art, state, &input->ui, &page, texts, renderer);
        } else if (input->screen != SEEDLING_SCREEN_STALL) {
            page_draw_around(art, &input->ui, &page, title_time, texts, renderer);
        } else {
            page_draw_stall(art, state, &input->ui, &page, texts, renderer);
        }
        return; /* the page tells what there is: no boxes that stick out from behind it */
    }
    rb_rect words[2]; /* from the top down */
    u32     word_count = 0;
    if (input->save_failed) {
        words[word_count++] = interface_draw_unsaved(art, &layout, texts, renderer);
    }
    const interface_purse purse = interface_place_purse(art, state, &layout, texts);
    interface_draw_purse(art, state, &purse, &layout, renderer);
    if (hint != SEEDLING_HINT_NONE) {
        const interface_hint placed =
            interface_place_hint(art, hint, input->save_failed, purse.box, &layout, texts);
        interface_draw_hint(art, &placed, &layout, renderer);
        words[word_count++] = placed.box;
    }
    if (view->saved) {
        interface_draw_saved(art, &layout, renderer);
    }
    if (view->gain.time_left > 0.0f) {
        interface_draw_gain(art, &view->gain, words, word_count, &layout, texts, renderer);
    }
    interface_draw_goods(art, state, input, &layout, texts, renderer);
    if (input->screen == SEEDLING_SCREEN_MENU) {
        seedling_menu menu;
        seedling_input_menu(input, state, camera, window, texts, &menu);
        interface_draw_menu(art, state, &menu, &input->ui, renderer);
        return;
    }
    seedling_action action;
    seedling_use    use = seedling_input_shown_use(input, state, &action);
    interface_draw_use(art, &view->bubble, state, use, action, &layout, texts, renderer);
}

/* ============================================================================
 * The opening scene
 * ========================================================================== */

/* Words on paper, at `anchor`. */
static void scene_draw_words(const seedling_art *art, const rb_ui_layout *layout,
                             rb_ui_anchor anchor, rb_string words, const seedling_texts *texts,
                             rb_renderer *renderer) {
    rb_text_style measured = seedling_art_text_style(art, 1.0f, false);
    const f32     room = layout->window.x / layout->unit - 2.0f * INTERFACE_EDGE;
    const f32 inside = fminf(SEEDLING_INTERFACE_SCENE_WIDTH, room) - 2.0f * INTERFACE_WORDS_ASIDE;
    rb_string lines = rb_text_wrap(texts->frame, &measured, words, inside, NULL);
    rb_vec2   size = rb_text_measure(&measured, lines);
    const rb_rect box =
        rb_ui_layout_rect(layout, anchor, anchor == RB_UI_ANCHOR_TOP ? 0.0f : INTERFACE_EDGE,
                          INTERFACE_EDGE, ceilf(size.x) + 2.0f * INTERFACE_WORDS_ASIDE,
                          size.y + INTERFACE_WORDS_ABOVE + INTERFACE_WORDS_BELOW);
    seedling_art_draw_piece(art, SEEDLING_PIECE_PANEL_PAPER, box, layout->unit, renderer);
    rb_text_style style = seedling_art_text_style(art, layout->unit, false);
    style.align_y = RB_TEXT_ALIGN_TOP;
    rb_text_draw(renderer, box.x + INTERFACE_WORDS_ASIDE * layout->unit,
                 box.y + INTERFACE_WORDS_ABOVE * layout->unit, &style, lines);
}

void seedling_interface_draw_scene(const seedling_art *art, const seedling_scene *scene,
                                   const seedling_tuning *tuning, const rb_camera2d *camera,
                                   rb_vec2 window, const seedling_texts *texts,
                                   rb_renderer *renderer) {
    RB_ASSERT(art != NULL && scene != NULL && tuning != NULL && camera != NULL && texts != NULL);
    const rb_ui_layout layout = seedling_input_layout(camera, window);
    const f32          darkness = seedling_scene_darkness(scene);
    if (darkness > 0.0f) {
        rb_renderer_draw_quad(renderer, 0.0f, 0.0f, window.x, window.y,
                              rb_color_srgb(0.0f, 0.0f, 0.0f, darkness));
    }
    scene_draw_words(art, &layout, RB_UI_ANCHOR_TOP,
                     seedling_line_words(scene->line, tuning, texts), texts, renderer);
    scene_draw_words(art, &layout, RB_UI_ANCHOR_BOTTOM_RIGHT,
                     seedling_text(texts, RB_STRING("story.skip")), texts, renderer);
}
