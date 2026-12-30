/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The pages the player opens at the stall and in the shop: their widgets, where each goes in
 * the window, the order each stands for, the words that go with it. Made again from the
 * rules' state at each use, for the events (seedling_input.h) and for the drawing
 * (seedling_interface.h): what is seen and what is pressed always agree.
 *
 * What cannot be done is disabled; not what is only too dear, whose words say what it is and
 * how much is missing: a disabled button cannot be reached with the keys to be read.
 */
#ifndef SEEDLING_PAGE_H
#define SEEDLING_PAGE_H

#include <reborn/ui/ui.h>

#include "seedling_texts.h"
#include "seedling_trade.h"

/* A widget's `action` when it is not the place of its order. */
#define SEEDLING_PAGE_LEAVE 1000u
#define SEEDLING_PAGE_WARES 1001u /* the panel the shop's rows scroll in */
#define SEEDLING_PAGE_TAB   1002u /* and those after it: the tabs, in their order */

/* The shop's categories: a page each, so that more wares do not make a longer list. */
typedef enum seedling_tab {
    SEEDLING_TAB_SEEDS,
    SEEDLING_TAB_TOOLS,
    SEEDLING_TAB_GARDEN, /* the stall, and what is built */
    SEEDLING_TAB_COUNT,
} seedling_tab;

/* What one bought in the shop is, or one kind of harvest at the stall. */
typedef struct seedling_page_row {
    rb_rect        rect;  /* what no button takes, window pixels */
    seedling_order order; /* the shop: what its first button does, or the last one did */
    seedling_plant plant; /* the stall */
    rb_string      name;  /* the shop: what it is for the player: "better axe" */
} seedling_page_row;

#define SEEDLING_PAGE_MAX_ROWS 8u

typedef struct seedling_page {
    rb_ui_list        list;
    seedling_order    orders[RB_UI_MAX_WIDGETS]; /* by a widget's `action` */
    u32               order_count;
    seedling_page_row rows[SEEDLING_PAGE_MAX_ROWS];
    u32               row_count;
    rb_string         title;
    rb_ui_layout      layout;
    rb_rect           box;     /* around it all, window pixels */
    rb_rect           harvest; /* the stall: over each of its two columns */
    rb_rect           shelves;
    rb_rect           words;  /* the shop: what the ware with the focus is. The stall: in place
                                 of the rows, when there are none */
    rb_rect      purse;       /* the shop: the money, beside the button that leaves */
    seedling_tab tab;         /* the shop: the one shown */
    rb_rect      tab_line;    /* what the tabs stand on */
    rb_rect      tab_keys[2]; /* at their left and right: the keys that change them */
} seedling_page;

/*
 * The stall's: a row for each plant harvested or on the shelves, whose harvest goes on the
 * shelves a piece at a press, and back. The words live in the frame arena, as those of the next.
 */
void seedling_page_make_stall(const seedling_state *state, const rb_ui_layout *layout,
                              const seedling_texts *texts, seedling_page *out);

/*
 * The shop's, as large whatever `tab` is shown: everything of its category, what is locked too,
 * with what unlocks it. `scroll` is how far down the rows are, in window pixels: in a small
 * window not all of them show.
 */
void seedling_page_make_shop(const seedling_state *state, const rb_ui_layout *layout,
                             seedling_tab tab, f32 scroll, const seedling_texts *texts,
                             seedling_page *out);

/* "seeds", "tools"...; its widget is called "tab_seeds". */
rb_string seedling_tab_name(seedling_tab tab);

/* The order `widget` of the page stands for; NULL when it is none. */
const seedling_order *seedling_page_get_order(const seedling_page *page,
                                              const rb_ui_widget  *widget);

/*
 * The widget a page opens on. At the stall what can be done next: fill, open, close, or else
 * leave. In the shop the first ware, or the tab shown when all of its wares are the farmer's.
 */
rb_string seedling_page_get_first(const seedling_page *page);

/* The shop: the widget of the tab shown. */
rb_string seedling_page_get_tab(const seedling_page *page);

/*
 * The enabled button nearest to `point`: where the keys go when the one that was there, just
 * pressed, can do no more. Never a tab nor the one that leaves; NULL when there is no other.
 */
const rb_ui_widget *seedling_page_find_near(const seedling_page *page, rb_vec2 point);

/*
 * What the order buys, in the numbers of the tuning, and how many coins are missing for it.
 * For one of the shop's.
 */
rb_string seedling_page_describe(const seedling_state *state, seedling_order order,
                                 const seedling_texts *texts);

#endif /* SEEDLING_PAGE_H */
