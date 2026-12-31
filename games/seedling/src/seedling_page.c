/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Where everything on the pages goes, and what the wares are called. */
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

/* The shop's tabs: what an agent calls each, and its widget, whose name ends its text's key. */
static const struct {
    rb_string name;
    rb_string widget;
} SHOP_TABS[SEEDLING_TAB_COUNT] = {
    [SEEDLING_TAB_SEEDS] = {RB_STRING("seeds"), RB_STRING("tab_seeds")},
    [SEEDLING_TAB_TOOLS] = {RB_STRING("tools"), RB_STRING("tab_tools")},
    [SEEDLING_TAB_GARDEN] = {RB_STRING("garden"), RB_STRING("tab_garden")},
};

rb_string seedling_tab_name(seedling_tab tab) {
    RB_ASSERT(tab < SEEDLING_TAB_COUNT);
    return SHOP_TABS[tab].name;
}

static void page_add_leave(seedling_page *page, rb_rect rect, const seedling_texts *texts) {
    rb_ui_list_add_button(&page->list, rect, RB_STRING("leave"), SEEDLING_PAGE_LEAVE)->label =
        seedling_text(texts, RB_STRING("page.leave"));
}

const seedling_order *seedling_page_get_order(const seedling_page *page,
                                              const rb_ui_widget  *widget) {
    RB_ASSERT(page != NULL && widget != NULL);
    return widget->action < page->order_count ? &page->orders[widget->action] : NULL;
}

rb_string seedling_page_get_first(const seedling_page *page) {
    static const rb_string STALL[] = {RB_STRING("fill"), RB_STRING("open")};
    RB_ASSERT(page != NULL);
    for (u32 i = 0; i < RB_ARRAY_COUNT(STALL); ++i) {
        const rb_ui_widget *widget = rb_ui_list_find(&page->list, STALL[i]);
        if (widget != NULL && !widget->disabled) {
            return widget->name;
        }
    }
    if (rb_ui_list_find(&page->list, RB_STRING("close")) != NULL) {
        return RB_STRING("leave"); /* open, with nothing to fill it with: it sells by itself */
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
 * Around the game
 * ========================================================================== */

/* In units: as wide as the longest label asks. */
#define AROUND_WIDTH        140.0f
#define AROUND_WORDS_HEIGHT 36.0f /* three lines */

/* A button of a column, as wide as the page. */
typedef struct around_button {
    rb_string name;
    u32       action;
    rb_string key;   /* of its label */
    bool      check; /* a check box */
    bool      checked;
    bool      slides; /* a slider at the right of the row, its label at the left */
    u32       percent;
} around_button;

static f32 around_height(rb_string says, u32 count) {
    f32 words = says.length > 0 ? AROUND_WORDS_HEIGHT + PAGE_GAP : 0.0f;
    return words + (f32)count * (PAGE_BUTTON_HEIGHT + PAGE_GAP) - PAGE_GAP;
}

/* What the page says, if anything, at the top of `inside`, which loses it. */
static void around_add_words(rb_rect *inside, rb_string says, seedling_page *out) {
    if (says.length > 0) {
        out->says = says;
        out->words =
            rb_ui_layout_cut(&out->layout, inside, RB_UI_SIDE_TOP, AROUND_WORDS_HEIGHT, PAGE_GAP);
    }
}

/* In units. */
#define AROUND_SLIDER_WIDTH 104.0f
#define AROUND_THUMB_WIDTH  10.0f
#define AROUND_SLIDER_STEP  5.0f /* of the 100 it goes to */

static rb_ui_widget *around_add_slider(const rb_ui_layout *layout, rb_rect row,
                                       const around_button *button, rb_ui_list *list) {
    const rb_rect track =
        rb_ui_layout_cut(layout, &row, RB_UI_SIDE_RIGHT, AROUND_SLIDER_WIDTH, 0.0f);
    rb_ui_widget *slider = rb_ui_list_add_slider(list, track, button->name, button->action,
                                                 (f32)button->percent, 0.0f, 100.0f);
    slider->step = AROUND_SLIDER_STEP;
    slider->thumb_width = AROUND_THUMB_WIDTH * layout->unit;
    return slider;
}

/* What it says, if anything, then its buttons one under the other. */
static void around_fill(rb_rect inside, rb_string says, const around_button *buttons, u32 count,
                        const seedling_texts *texts, seedling_page *out) {
    const rb_ui_layout *layout = &out->layout;
    around_add_words(&inside, says, out);
    for (u32 i = 0; i < count; ++i) {
        rb_rect rect =
            rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, PAGE_BUTTON_HEIGHT, PAGE_GAP);
        const around_button *button = &buttons[i];
        rb_ui_widget        *widget =
            button->slides  ? around_add_slider(layout, rect, button, &out->list)
            : button->check ? rb_ui_list_add_check_box(&out->list, rect, button->name,
                                                       button->action, button->checked)
                            : rb_ui_list_add_button(&out->list, rect, button->name, button->action);
        widget->label = seedling_text(texts, button->key);
    }
}

/*
 * The game's name over the page, `width` by `height` units inside its border, the two in the
 * middle of the window. A pixel of it is two units, or one where they would not fit.
 */
static rb_rect around_begin_under_logo(const rb_ui_layout *layout, f32 width, f32 height,
                                       seedling_page *out) {
    const f32 box = height + 2.0f * PAGE_BORDER;
    const f32 room = floorf(layout->window.y / layout->unit) - 2.0f * PAGE_EDGE;
    const f32 scale = box + PAGE_GAP + 2.0f * SEEDLING_PAGE_LOGO_HEIGHT <= room ? 2.0f : 1.0f;
    const f32 logo = SEEDLING_PAGE_LOGO_HEIGHT * scale;
    const f32 top = roundf((layout->window.y / layout->unit - logo - PAGE_GAP - box) * 0.5f);
    *out = (seedling_page){.layout = *layout};
    out->list.keys = RB_UI_KEYS_ARROWS_AND_WASD;
    out->logo = rb_ui_layout_rect(layout, RB_UI_ANCHOR_TOP, 0.0f, top,
                                  SEEDLING_PAGE_LOGO_WIDTH * scale, logo);
    out->box = rb_ui_layout_rect(layout, RB_UI_ANCHOR_TOP, 0.0f, top + logo + PAGE_GAP,
                                 width + 2.0f * PAGE_BORDER, box);
    rb_rect inside = out->box;
    for (rb_ui_side side = RB_UI_SIDE_LEFT; side <= RB_UI_SIDE_BOTTOM; ++side) {
        rb_ui_layout_cut(layout, &inside, side, PAGE_BORDER, 0.0f);
    }
    return inside;
}

static void around_make_under_logo(rb_string says, const around_button *buttons, u32 count,
                                   const rb_ui_layout *layout, const seedling_texts *texts,
                                   seedling_page *out) {
    rb_rect inside = around_begin_under_logo(layout, AROUND_WIDTH, around_height(says, count), out);
    around_fill(inside, says, buttons, count, texts, out);
}

/* In the middle of the window, with the text of `title` on its board; `says` may be empty. */
static void around_make_over_garden(rb_string title, rb_string says, const around_button *buttons,
                                    u32 count, const rb_ui_layout *layout,
                                    const seedling_texts *texts, seedling_page *out) {
    rb_rect inside = page_begin(layout, seedling_text(texts, title), AROUND_WIDTH,
                                around_height(says, count), out);
    around_fill(inside, says, buttons, count, texts, out);
}

/* What became of a save that could not be read; the one played last comes before the title's. */
static rb_string title_says(const seedling_slot *slots, u32 slot, u32 last,
                            const seedling_texts *texts) {
    const u32 lost = slots[last].saved == SEEDLING_SAVED_LOST ? last : slot;
    if (slots[lost].saved == SEEDLING_SAVED_LOST) {
        return seedling_text_number(texts,
                                    seedling_saved_has_game(slots[slot].saved)
                                        ? RB_STRING("title.says_other")
                                        : RB_STRING("title.says_lost"),
                                    RB_STRING("slot"), lost + 1u);
    }
    return slots[slot].saved == SEEDLING_SAVED_COPY
               ? seedling_text(texts, RB_STRING("title.says_copy"))
               : RB_STRING_NONE;
}

void seedling_page_make_title(const seedling_slot *slots, u32 slot, u32 last,
                              const rb_ui_layout *layout, const seedling_texts *texts,
                              seedling_page *out) {
    static const around_button CONTINUE = {.name = RB_STRING("continue"),
                                           .action = SEEDLING_PAGE_CONTINUE,
                                           .key = RB_STRING("title.continue")};
    static const around_button NEW = {
        .name = RB_STRING("new"), .action = SEEDLING_PAGE_NEW, .key = RB_STRING("title.new")};
    static const around_button GARDENS = {.name = RB_STRING("gardens"),
                                          .action = SEEDLING_PAGE_GARDENS,
                                          .key = RB_STRING("title.gardens")};
    static const around_button SETTINGS = {.name = RB_STRING("settings"),
                                           .action = SEEDLING_PAGE_SETTINGS,
                                           .key = RB_STRING("settings.open")};
    static const around_button QUIT = {
        .name = RB_STRING("quit"), .action = SEEDLING_PAGE_QUIT, .key = RB_STRING("title.quit")};
    RB_ASSERT(slots != NULL && slot < SEEDLING_SLOT_COUNT && last < SEEDLING_SLOT_COUNT);
    RB_ASSERT(layout != NULL && texts != NULL && out != NULL);
    bool any = false;
    for (u32 i = 0; i < SEEDLING_SLOT_COUNT; ++i) {
        any = any || slots[i].saved != SEEDLING_SAVED_NOTHING;
    }
    around_button buttons[4];
    u32           count = 0;
    buttons[count++] = seedling_saved_has_game(slots[slot].saved) ? CONTINUE : NEW;
    if (any) {
        buttons[count++] = GARDENS;
    }
    buttons[count++] = SETTINGS;
    buttons[count++] = QUIT;
    around_make_under_logo(title_says(slots, slot, last, texts), buttons, count, layout, texts,
                           out);
}

/* In units: a slot's button, and the one beside it. */
#define GARDENS_SLOT_WIDTH    190.0f
#define GARDENS_RESTART_WIDTH 76.0f
#define GARDENS_WIDTH         (GARDENS_SLOT_WIDTH + PAGE_GAP + GARDENS_RESTART_WIDTH)

/* What a slot's button says: the garden it has, or that it has none. */
static rb_string gardens_label(const seedling_slot *slot, u32 number, const seedling_texts *texts) {
    const rb_localization_arg args[] = {{.name = RB_STRING("slot"), .number = number},
                                        {.name = RB_STRING("money"), .number = slot->money},
                                        {.name = RB_STRING("lots"), .number = slot->lots}};
    if (seedling_saved_has_game(slot->saved)) {
        return seedling_text_with(texts,
                                  slot->saved == SEEDLING_SAVED_COPY ? RB_STRING("gardens.copy")
                                                                     : RB_STRING("gardens.slot"),
                                  args, RB_ARRAY_COUNT(args));
    }
    return seedling_text_with(texts,
                              slot->saved == SEEDLING_SAVED_LOST ? RB_STRING("gardens.lost")
                                                                 : RB_STRING("gardens.empty"),
                              args, 1);
}

static rb_string gardens_says(const seedling_slot *slots, u32 slot, bool unsaved,
                              const seedling_texts *texts) {
    if (unsaved) {
        return seedling_text_number(texts, RB_STRING("gardens.says_unsaved"), RB_STRING("slot"),
                                    slot + 1u);
    }
    for (u32 i = 0; i < SEEDLING_SLOT_COUNT; ++i) {
        if (slots[i].saved == SEEDLING_SAVED_COPY) {
            return seedling_text(texts, RB_STRING("gardens.says_copy"));
        }
    }
    return RB_STRING_NONE;
}

/* The gardens' page: the widgets of a slot. */
static const struct {
    rb_string slot;
    rb_string restart;
} GARDENS_NAMES[SEEDLING_SLOT_COUNT] = {
    {RB_STRING("slot_1"), RB_STRING("restart_1")},
    {RB_STRING("slot_2"), RB_STRING("restart_2")},
    {RB_STRING("slot_3"), RB_STRING("restart_3")},
};

rb_string seedling_page_get_slot(u32 slot) {
    RB_ASSERT(slot < SEEDLING_SLOT_COUNT);
    return GARDENS_NAMES[slot].slot;
}

void seedling_page_make_gardens(const seedling_slot *slots, u32 slot, bool unsaved,
                                const rb_ui_layout *layout, const seedling_texts *texts,
                                seedling_page *out) {
    RB_ASSERT(slots != NULL && slot < SEEDLING_SLOT_COUNT);
    RB_ASSERT(layout != NULL && texts != NULL && out != NULL);
    const rb_string says = gardens_says(slots, slot, unsaved, texts);
    rb_rect inside = around_begin_under_logo(layout, GARDENS_WIDTH,
                                             around_height(says, SEEDLING_SLOT_COUNT + 1u), out);
    around_add_words(&inside, says, out);
    for (u32 i = 0; i < SEEDLING_SLOT_COUNT; ++i) {
        rb_rect row =
            rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, PAGE_BUTTON_HEIGHT, PAGE_GAP);
        rb_rect left =
            rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, GARDENS_SLOT_WIDTH, PAGE_GAP);
        rb_ui_list_add_button(&out->list, left, GARDENS_NAMES[i].slot, SEEDLING_PAGE_SLOT + i)
            ->label = gardens_label(&slots[i], i + 1u, texts);
        if (seedling_saved_has_game(slots[i].saved)) {
            rb_ui_list_add_button(&out->list, row, GARDENS_NAMES[i].restart,
                                  SEEDLING_PAGE_RESTART + i)
                ->label = seedling_text(texts, RB_STRING("gardens.restart"));
        }
    }
    rb_ui_list_add_button(&out->list, inside, RB_STRING("leave"), SEEDLING_PAGE_LEAVE)->label =
        seedling_text(texts, RB_STRING("settings.leave"));
}

void seedling_page_make_confirm(u32 slot, const rb_ui_layout *layout, const seedling_texts *texts,
                                seedling_page *out) {
    static const around_button BUTTONS[] = {
        {.name = RB_STRING("replace"),
         .action = SEEDLING_PAGE_REPLACE,
         .key = RB_STRING("confirm.replace")},
        {.name = RB_STRING("leave"),
         .action = SEEDLING_PAGE_LEAVE,
         .key = RB_STRING("confirm.leave")},
    };
    RB_ASSERT(layout != NULL && texts != NULL && out != NULL);
    around_make_under_logo(
        seedling_text_number(texts, RB_STRING("confirm.says"), RB_STRING("slot"), slot + 1u),
        BUTTONS, RB_ARRAY_COUNT(BUTTONS), layout, texts, out);
}

#define PAUSE_WORDS_HEIGHT 12.0f /* a line */

void seedling_page_make_pause(rb_string says_key, const rb_ui_layout *layout,
                              const seedling_texts *texts, seedling_page *out) {
    static const around_button BUTTONS[] = {
        {.name = RB_STRING("leave"),
         .action = SEEDLING_PAGE_LEAVE,
         .key = RB_STRING("pause.leave")},
        {.name = RB_STRING("settings"),
         .action = SEEDLING_PAGE_SETTINGS,
         .key = RB_STRING("settings.open")},
        {.name = RB_STRING("story"), .action = SEEDLING_PAGE_STORY, .key = RB_STRING("story.open")},
        {.name = RB_STRING("title"),
         .action = SEEDLING_PAGE_TITLE,
         .key = RB_STRING("pause.to_title")},
    };
    RB_ASSERT(layout != NULL && texts != NULL && out != NULL);
    const u32 count = RB_ARRAY_COUNT(BUTTONS);
    rb_rect   inside =
        page_begin(layout, seedling_text(texts, RB_STRING("pause.title")), AROUND_WIDTH,
                   PAUSE_WORDS_HEIGHT + PAGE_GAP + around_height(RB_STRING_NONE, count), out);
    out->says = seedling_text(texts, says_key);
    out->words = rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, PAUSE_WORDS_HEIGHT, PAGE_GAP);
    around_fill(inside, RB_STRING_NONE, BUTTONS, count, texts, out);
}

void seedling_page_make_unsaved(const rb_ui_layout *layout, const seedling_texts *texts,
                                seedling_page *out) {
    static const around_button BUTTONS[] = {
        {.name = RB_STRING("title"),
         .action = SEEDLING_PAGE_TITLE,
         .key = RB_STRING("unsaved.retry")},
        {.name = RB_STRING("leave_unsaved"),
         .action = SEEDLING_PAGE_LEAVE_UNSAVED,
         .key = RB_STRING("unsaved.leave")},
    };
    RB_ASSERT(layout != NULL && texts != NULL && out != NULL);
    around_make_over_garden(RB_STRING("pause.title"),
                            seedling_text(texts, RB_STRING("unsaved.says")), BUTTONS,
                            RB_ARRAY_COUNT(BUTTONS), layout, texts, out);
}

#define SETTINGS_WIDTH 172.0f /* in units: a box's words are longer than a button's */

void seedling_page_make_settings(const seedling_settings *settings, bool titled,
                                 const rb_ui_layout *layout, const seedling_texts *texts,
                                 seedling_page *out) {
    RB_ASSERT(settings != NULL && layout != NULL && texts != NULL && out != NULL);
    const around_button buttons[] = {
        {.name = RB_STRING("language"),
         .action = SEEDLING_PAGE_LANGUAGE,
         .key = RB_STRING("settings.language")},
        {.name = RB_STRING("music"),
         .action = SEEDLING_PAGE_MUSIC,
         .key = RB_STRING("settings.music"),
         .slides = true,
         .percent = settings->music},
        {.name = RB_STRING("effects"),
         .action = SEEDLING_PAGE_EFFECTS,
         .key = RB_STRING("settings.effects"),
         .slides = true,
         .percent = settings->effects},
        {.name = RB_STRING("fullscreen"),
         .action = SEEDLING_PAGE_FULLSCREEN,
         .key = RB_STRING("settings.fullscreen"),
         .check = true,
         .checked = settings->fullscreen},
        {.name = RB_STRING("unfocused"),
         .action = SEEDLING_PAGE_UNFOCUSED,
         .key = RB_STRING("settings.unfocused"),
         .check = true,
         .checked = !settings->plays_unfocused},
        {.name = RB_STRING("leave"),
         .action = SEEDLING_PAGE_LEAVE,
         .key = RB_STRING("settings.leave")},
    };
    const u32 count = RB_ARRAY_COUNT(buttons);
    const f32 height = around_height(RB_STRING_NONE, count);
    rb_rect inside = titled ? around_begin_under_logo(layout, SETTINGS_WIDTH, height, out)
                            : page_begin(layout, seedling_text(texts, RB_STRING("settings.title")),
                                         SETTINGS_WIDTH, height, out);
    around_fill(inside, RB_STRING_NONE, buttons, count, texts, out);
}

/* In units: six lines, for the four of the scene. */
#define STORY_WIDTH        250.0f
#define STORY_WORDS_HEIGHT 72.0f

rb_string seedling_line_words(seedling_line line, const seedling_tuning *tuning,
                              const seedling_texts *texts) {
    static const rb_string KEYS[SEEDLING_LINE_COUNT] = {
        [SEEDLING_LINE_CLOSED] = RB_STRING("story.closed"),
        [SEEDLING_LINE_SLOW] = RB_STRING("story.slow"),
        [SEEDLING_LINE_STAY] = RB_STRING("story.stay"),
        [SEEDLING_LINE_START] = RB_STRING("story.start"),
    };
    RB_ASSERT(line < SEEDLING_LINE_COUNT && tuning != NULL && texts != NULL);
    if (line == SEEDLING_LINE_START) {
        return seedling_text_number(texts, KEYS[line], RB_STRING("count"),
                                    tuning->plants[SEEDLING_PLANT_CARROT].start_seeds);
    }
    return seedling_text(texts, KEYS[line]);
}

void seedling_page_make_story(const seedling_tuning *tuning, const rb_ui_layout *layout,
                              const seedling_texts *texts, seedling_page *out) {
    RB_ASSERT(tuning != NULL && layout != NULL && texts != NULL && out != NULL);
    rb_rect inside = page_begin(layout, seedling_text(texts, RB_STRING("story.title")), STORY_WIDTH,
                                STORY_WORDS_HEIGHT + PAGE_GAP + PAGE_BUTTON_HEIGHT, out);
    out->words = rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, STORY_WORDS_HEIGHT, PAGE_GAP);
    for (u32 line = 0; line < SEEDLING_LINE_COUNT; ++line) {
        rb_string words = seedling_line_words((seedling_line)line, tuning, texts);
        out->says = line == 0 ? words
                              : rb_string_format(texts->frame, RB_STRING_FMT "\n" RB_STRING_FMT,
                                                 RB_STRING_ARG(out->says), RB_STRING_ARG(words));
    }
    rb_ui_list_add_button(&out->list, inside, RB_STRING("leave"), SEEDLING_PAGE_LEAVE)->label =
        seedling_text(texts, RB_STRING("settings.leave"));
}

/* ============================================================================
 * The stall
 * ========================================================================== */

/* In units. Between the two columns, the price of a piece. */
#define STALL_COLUMN_WIDTH 90.0f
#define STALL_PRICE_WIDTH  36.0f
#define STALL_HEAD_HEIGHT  12.0f
#define STALL_ROW_HEIGHT   20.0f
#define STALL_WIDTH        (2.0f * STALL_COLUMN_WIDTH + STALL_PRICE_WIDTH)
#define STALL_SIDE_WIDTH   44.0f /* of "fill" and "leave"; between them, what opens or closes */

void seedling_page_make_stall(const seedling_state *state, const rb_ui_layout *layout,
                              const seedling_texts *texts, seedling_page *out) {
    RB_ASSERT(state != NULL && layout != NULL && texts != NULL && out != NULL);
    seedling_plant plants[SEEDLING_PLANT_COUNT];
    u32            count = 0;
    for (u32 plant = SEEDLING_PLANT_NONE + 1; plant < SEEDLING_PLANT_COUNT; ++plant) {
        if (state->harvest[plant] > 0 || state->shelves[plant] > 0) {
            plants[count++] = (seedling_plant)plant;
        }
    }
    /* Two rows at least: the words in their place take as much. */
    f32     rows = fmaxf((f32)count, 2.0f) * STALL_ROW_HEIGHT;
    rb_rect inside =
        page_begin(layout,
                   seedling_text(texts, state->stall_open ? RB_STRING("stall.title_open")
                                                          : RB_STRING("stall.title_closed")),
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
                       rb_string_format(texts->frame, "put_" RB_STRING_FMT, RB_STRING_ARG(name)),
                       put, rb_string_format(texts->frame, "%u", state->harvest[plants[i]]))
            ->disabled = !seedling_can_order(state, put);
        page_add_order(out, right,
                       rb_string_format(texts->frame, "take_" RB_STRING_FMT, RB_STRING_ARG(name)),
                       take, rb_string_format(texts->frame, "%u", state->shelves[plants[i]]))
            ->disabled = !seedling_can_order(state, take);
        page_add_row(out, (seedling_page_row){.rect = row, .plant = plants[i]});
    }

    seedling_order fill = {.type = SEEDLING_ORDER_FILL};
    seedling_order turn = {.type = state->stall_open ? SEEDLING_ORDER_CLOSE : SEEDLING_ORDER_OPEN};
    rb_rect at = rb_ui_layout_cut(layout, &buttons, RB_UI_SIDE_LEFT, STALL_SIDE_WIDTH, PAGE_GAP);
    rb_rect leave =
        rb_ui_layout_cut(layout, &buttons, RB_UI_SIDE_RIGHT, STALL_SIDE_WIDTH, PAGE_GAP);
    page_add_order(out, at, RB_STRING("fill"), fill, seedling_text(texts, RB_STRING("stall.fill")))
        ->disabled = !seedling_can_order(state, fill);
    page_add_order(out, buttons, seedling_order_name(turn.type), turn,
                   seedling_text_in(texts, RB_STRING("stall"), seedling_order_name(turn.type)))
        ->disabled = !seedling_can_order(state, turn);
    page_add_leave(out, leave, texts);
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

/* The level the order brings to, or the last there is. */
static u32 shop_next_level(const seedling_state *state, seedling_tool tool) {
    u32 top = seedling_tool_top_level(tool);
    return state->tools[tool] < top ? state->tools[tool] + 1 : top;
}

/* The key's last part for a tool at a level, a thing of its own for who buys it: "axe_2". */
static rb_string shop_tool_key(const seedling_texts *texts, seedling_tool tool, u32 level) {
    return rb_string_format(texts->frame, RB_STRING_FMT "_%u",
                            RB_STRING_ARG(seedling_tool_name(tool)), level);
}

static rb_string shop_seeds_name(const seedling_texts *texts, seedling_plant plant) {
    return seedling_text_in(texts, RB_STRING("shop"),
                            rb_string_format(texts->frame, "seeds_" RB_STRING_FMT,
                                             RB_STRING_ARG(seedling_plant_name(plant))));
}

static rb_string shop_ware_name(const seedling_state *state, seedling_order order,
                                const seedling_texts *texts) {
    switch (order.type) {
    case SEEDLING_ORDER_UNLOCK:
        return shop_seeds_name(texts, order.plant);
    case SEEDLING_ORDER_SEEDS:
        return rb_string_format(texts->frame, RB_STRING_FMT " (%u)",
                                RB_STRING_ARG(shop_seeds_name(texts, order.plant)),
                                state->seeds[order.plant]);
    case SEEDLING_ORDER_TOOL:
        return seedling_text_in(
            texts, RB_STRING("shop"),
            shop_tool_key(texts, order.tool, shop_next_level(state, order.tool)));
    case SEEDLING_ORDER_ENLARGE:
        return seedling_text(texts, RB_STRING("shop.stall"));
    case SEEDLING_ORDER_BUILDING:
        return rb_string_format(
            texts->frame, RB_STRING_FMT " (%u)",
            RB_STRING_ARG(seedling_text_in(texts, RB_STRING("building"),
                                           seedling_building_name(order.building))),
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

static rb_string shop_price_label(const seedling_texts *texts, u32 pieces, u32 price) {
    const rb_localization_arg args[] = {{.name = RB_STRING("pieces"), .number = pieces},
                                        {.name = RB_STRING("price"), .number = price}};
    return seedling_text_with(texts, RB_STRING("shop.price"), args, RB_ARRAY_COUNT(args));
}

/* The buttons of a row, from the right: what is left of it is the ware's. */
static void shop_add_row(const seedling_state *state, seedling_order order, rb_rect row,
                         const seedling_texts *texts, seedling_page *out) {
    const rb_ui_layout *layout = &out->layout;
    rb_string           id = seedling_order_subject(order);
    rb_ui_layout_cut(layout, &row, RB_UI_SIDE_TOP, 1.0f, 0.0f);
    rb_ui_layout_cut(layout, &row, RB_UI_SIDE_BOTTOM, 1.0f, 0.0f);
    bool    seeds = order.type == SEEDLING_ORDER_SEEDS || order.type == SEEDLING_ORDER_UNLOCK;
    f32     width = seeds ? 2.0f * SHOP_BUTTON_WIDTH + SHOP_BUTTON_GAP : SHOP_BUTTON_WIDTH;
    rb_rect buttons = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_RIGHT, width, SHOP_BUTTON_GAP);
    page_add_row(out, (seedling_page_row){.rect = row,
                                          .order = order,
                                          .name = shop_ware_name(state, order, texts)});
    if (!seedling_is_for_sale(state, order)) {
        return; /* none better */
    }
    u32 price = seedling_order_price(state, order);
    if (order.type == SEEDLING_ORDER_UNLOCK) {
        page_add_order(
            out, buttons, id, order,
            seedling_text_number(texts, RB_STRING("shop.unlock"), RB_STRING("price"), price));
        return;
    }
    if (order.type != SEEDLING_ORDER_SEEDS) {
        page_add_order(out, buttons, id, order, rb_string_format(texts->frame, "%u", price));
        return;
    }
    rb_rect one =
        rb_ui_layout_cut(layout, &buttons, RB_UI_SIDE_LEFT, SHOP_BUTTON_WIDTH, SHOP_BUTTON_GAP);
    page_add_order(out, one, id, order, shop_price_label(texts, 1, price));
    order.count = SHOP_MANY;
    page_add_order(
        out, buttons,
        rb_string_format(texts->frame, RB_STRING_FMT "_%u", RB_STRING_ARG(id), SHOP_MANY), order,
        shop_price_label(texts, SHOP_MANY, seedling_order_price(state, order)));
}

/* The tabs in the middle of `row`, between the keys that change them, and the line under them. */
static void shop_add_tabs(rb_rect row, const seedling_texts *texts, seedling_page *out) {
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
            ->label = seedling_text_in(texts, RB_STRING("shop"), SHOP_TABS[tab].widget);
    }
    out->tab_keys[1] = rb_ui_layout_cut(layout, &row, RB_UI_SIDE_LEFT, SHOP_KEY_WIDTH, 0.0f);
}

void seedling_page_make_shop(const seedling_state *state, const rb_ui_layout *layout,
                             seedling_tab tab, f32 scroll, const seedling_texts *texts,
                             seedling_page *out) {
    RB_ASSERT(state != NULL && layout != NULL && texts != NULL && out != NULL);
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
    rb_rect inside = page_begin(layout, seedling_text(texts, RB_STRING("shop.title")), SHOP_WIDTH,
                                shown + others, out);

    out->tab = tab;
    shop_add_tabs(rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_TOP, SHOP_TAB_HEIGHT, PAGE_GAP),
                  texts, out);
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
        shop_add_row(state, shop_ware_at(state, tab, i), row, texts, out);
    }
    rb_ui_list_scroll_end(&out->list);
    page_add_leave(out,
                   rb_ui_layout_cut(layout, &inside, RB_UI_SIDE_RIGHT, SHOP_LEAVE_WIDTH, PAGE_GAP),
                   texts);
    out->purse = inside;
}

static rb_string shop_describe_plant(const seedling_state *state, seedling_order order,
                                     const seedling_texts *texts) {
    const seedling_plant_tuning *plant = &state->tuning.plants[order.plant];
    const rb_localization_arg    args[] = {
        {.name = RB_STRING("seconds"), .number = (f64)plant->grow_seconds},
        {.name = RB_STRING("pieces"), .number = plant->yield},
        {.name = RB_STRING("price"), .number = plant->price},
        {.name = RB_STRING("seed_price"), .number = plant->seed_price}};
    return seedling_text_with(texts,
                              order.type == SEEDLING_ORDER_UNLOCK ? RB_STRING("shop.about_unlock")
                                                                  : RB_STRING("shop.about_seeds"),
                              args, RB_ARRAY_COUNT(args));
}

static rb_string shop_describe_tool(const seedling_state *state, seedling_tool tool,
                                    const seedling_texts *texts) {
    u32 level = shop_next_level(state, tool);
    if (tool == SEEDLING_TOOL_CAN) {
        const rb_localization_arg args[] = {
            {.name = RB_STRING("plants"), .number = state->tuning.can_doses[level - 1]},
            {.name = RB_STRING("cells"), .number = seedling_can_width(level)}};
        return seedling_text_with(texts, RB_STRING("shop.about_can"), args, RB_ARRAY_COUNT(args));
    }
    return seedling_text_in(texts, RB_STRING("shop"),
                            rb_string_format(texts->frame, "about_" RB_STRING_FMT,
                                             RB_STRING_ARG(shop_tool_key(texts, tool, level))));
}

static rb_string shop_describe_stall(const seedling_state *state, const seedling_texts *texts) {
    u32 level = state->stall_level + 1 < SEEDLING_STALL_LEVELS ? state->stall_level + 1
                                                               : SEEDLING_STALL_LEVELS - 1;
    const seedling_stall_tuning *stall = &state->tuning.stall[level];
    const rb_localization_arg    args[] = {
        {.name = RB_STRING("room"), .number = stall->shelf_room},
        {.name = RB_STRING("seconds"), .number = (f64)stall->customer_seconds},
        {.name = RB_STRING("pieces"), .number = stall->customer_most}};
    return seedling_text_with(texts, RB_STRING("shop.about_stall"), args, RB_ARRAY_COUNT(args));
}

static rb_string shop_describe_building(const seedling_state *state, seedling_building building,
                                        const seedling_texts *texts) {
    rb_string key = rb_string_format(texts->frame, "shop.about_" RB_STRING_FMT,
                                     RB_STRING_ARG(seedling_building_name(building)));
    return seedling_text_number(texts, key, RB_STRING("count"), state->tuning.sprinkler_reach);
}

rb_string seedling_page_describe(const seedling_state *state, seedling_order order,
                                 const seedling_texts *texts) {
    RB_ASSERT(state != NULL && texts != NULL);
    rb_string words = RB_STRING_NONE;
    switch (order.type) {
    case SEEDLING_ORDER_UNLOCK:
    case SEEDLING_ORDER_SEEDS:
        words = shop_describe_plant(state, order, texts);
        break;
    case SEEDLING_ORDER_ENLARGE:
        words = shop_describe_stall(state, texts);
        break;
    case SEEDLING_ORDER_TOOL:
        words = shop_describe_tool(state, order.tool, texts);
        break;
    case SEEDLING_ORDER_BUILDING:
        words = shop_describe_building(state, order.building, texts);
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
        rb_string missing = seedling_text_number(texts, RB_STRING("shop.missing"),
                                                 RB_STRING("coins"), price - state->money);
        words = rb_string_format(texts->frame, RB_STRING_FMT "\n" RB_STRING_FMT,
                                 RB_STRING_ARG(words), RB_STRING_ARG(missing));
    }
    return words;
}
