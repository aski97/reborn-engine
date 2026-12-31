/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The pages the player opens at the stall and in the shop, and those around the game: the title,
 * the gardens, the pause, the settings, the story. Their widgets, where each goes in the window,
 * the order each stands for, the words that go with it. Made again from the rules' state at each
 * use, for the events (seedling_input.h) and for the drawing (seedling_interface.h): what is seen
 * and what is pressed always agree.
 *
 * What cannot be done is disabled; not what is only too dear, whose words say what it is and
 * how much is missing: a disabled button cannot be reached with the keys to be read.
 */
#ifndef SEEDLING_PAGE_H
#define SEEDLING_PAGE_H

#include <reborn/ui/ui.h>

#include "seedling_save.h"
#include "seedling_settings.h"
#include "seedling_texts.h"
#include "seedling_trade.h"

/* A widget's `action` when it is not the place of its order. */
#define SEEDLING_PAGE_CONTINUE      900u /* the garden of the title's slot */
#define SEEDLING_PAGE_NEW           901u /* one in the title's slot, which has none to go on with */
#define SEEDLING_PAGE_REPLACE       902u /* the answer: in place of the one there is */
#define SEEDLING_PAGE_TITLE         903u /* the garden saved, then the title */
#define SEEDLING_PAGE_QUIT          904u
#define SEEDLING_PAGE_SETTINGS      905u
#define SEEDLING_PAGE_LANGUAGE      906u /* the next one */
#define SEEDLING_PAGE_FULLSCREEN    907u /* the whole screen, or a window */
#define SEEDLING_PAGE_UNFOCUSED     911u /* whether leaving the window pauses the garden */
#define SEEDLING_PAGE_MUSIC         912u /* sliders, from 0 to 100 */
#define SEEDLING_PAGE_EFFECTS       913u
#define SEEDLING_PAGE_LEAVE_UNSAVED 908u /* to the title without the save the disk refuses */
#define SEEDLING_PAGE_STORY         909u /* what the opening scene tells */
#define SEEDLING_PAGE_GARDENS       910u
#define SEEDLING_PAGE_SLOT    920u /* and those after it: a slot's garden, or a new one there */
#define SEEDLING_PAGE_RESTART 930u /* and those after it: a new one in a slot that has one */
#define SEEDLING_PAGE_LEAVE   1000u
#define SEEDLING_PAGE_WARES   1001u /* the panel the shop's rows scroll in */
#define SEEDLING_PAGE_TAB     1002u /* and those after it: the tabs, in their order */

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

/* What the opening scene tells, in its order: a page has it too. */
typedef enum seedling_line {
    SEEDLING_LINE_CLOSED,
    SEEDLING_LINE_SLOW,
    SEEDLING_LINE_STAY,
    SEEDLING_LINE_START,
    SEEDLING_LINE_COUNT,
} seedling_line;

/* The game's name on the title, in pixels of its art: room for the letters that spring up. */
#define SEEDLING_PAGE_LOGO_WIDTH  130.0f
#define SEEDLING_PAGE_LOGO_HEIGHT 46.0f

typedef struct seedling_page {
    rb_ui_list        list;
    seedling_order    orders[RB_UI_MAX_WIDGETS]; /* by a widget's `action` */
    u32               order_count;
    seedling_page_row rows[SEEDLING_PAGE_MAX_ROWS];
    u32               row_count;
    rb_string         title; /* on a board over its edge; empty: none */
    rb_ui_layout      layout;
    rb_rect           box;     /* around it all, window pixels */
    rb_rect           harvest; /* the stall: over each of its two columns */
    rb_rect           shelves;
    rb_rect           words;  /* the shop: what the ware with the focus is. The stall: in place
                                 of the rows, when there are none */
    rb_string    says;        /* the pages around the game: what is written there; or empty */
    rb_rect      logo;        /* the title: the game's name, over the box */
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

/*
 * The title's, under the game's name: "continue" when `slot`, of the SEEDLING_SLOT_COUNT there are,
 * has a garden, or else "new"; "gardens" when any has or had one; "settings" and "quit". When the
 * slot's save, or that of `last`, the one played last, could not be read, words say so.
 */
void seedling_page_make_title(const seedling_slot *slots, u32 slot, u32 last,
                              const rb_ui_layout *layout, const seedling_texts *texts,
                              seedling_page *out);

/*
 * In its place, a row for each slot: "slot_1" is its garden, or a new one, and beside it
 * "restart_1" when it has one; "leave" goes back. A row says when its save could not be read, and
 * words what the mark of a copy is, or, with `unsaved`, that the garden of `slot` is in memory
 * alone.
 */
void seedling_page_make_gardens(const seedling_slot *slots, u32 slot, bool unsaved,
                                const rb_ui_layout *layout, const seedling_texts *texts,
                                seedling_page *out);

/* In its place, before a new garden takes the place of the one in `slot`: "replace" or "leave". */
void seedling_page_make_confirm(u32 slot, const rb_ui_layout *layout, const seedling_texts *texts,
                                seedling_page *out);

/*
 * The pause's: "leave" goes back to the garden, "settings", "story", "title" saves it and
 * leaves it. `says_key` is the key of what it tells of the garden's save, made as it opens.
 */
void seedling_page_make_pause(rb_string says_key, const rb_ui_layout *layout,
                              const seedling_texts *texts, seedling_page *out);

/*
 * In the pause's place when the garden could not be saved before leaving it: "title" tries again,
 * "leave_unsaved" leaves all the same.
 */
void seedling_page_make_unsaved(const rb_ui_layout *layout, const seedling_texts *texts,
                                seedling_page *out);

/*
 * The settings': "language" goes to the next one, "music" and "effects" are sliders, their label
 * at their left, "fullscreen" and "unfocused" are check boxes, "leave" goes back.
 * `titled`: opened from the title, whose place it takes under the game's name.
 */
void seedling_page_make_settings(const seedling_settings *settings, bool titled,
                                 const rb_ui_layout *layout, const seedling_texts *texts,
                                 seedling_page *out);

/* The lines of the opening scene, for who skipped it or wants them again; "leave" goes back. */
void seedling_page_make_story(const seedling_tuning *tuning, const rb_ui_layout *layout,
                              const seedling_texts *texts, seedling_page *out);

/* A line of the scene as the player reads it. */
rb_string seedling_line_words(seedling_line line, const seedling_tuning *tuning,
                              const seedling_texts *texts);

/* The widget of a slot on the gardens' page. */
rb_string seedling_page_get_slot(u32 slot);

/* "seeds", "tools"...; its widget is called "tab_seeds". */
rb_string seedling_tab_name(seedling_tab tab);

/* The order `widget` of the page stands for; NULL when it is none. */
const seedling_order *seedling_page_get_order(const seedling_page *page,
                                              const rb_ui_widget  *widget);

/*
 * The widget a page opens on. At the stall what can be done next: fill, open, or else leave,
 * never close. In the shop the first ware, or the tab shown when all of its wares are the farmer's.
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
