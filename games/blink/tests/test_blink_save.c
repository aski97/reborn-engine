/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Blink's save layer without a file: the progress to a JSON document and back,
 * and the events that ask for a write.
 */
#include <stdio.h>

#include "rb_test.h"

#include "blink_save.h"

/* The text a progress is saved as: the file's content. */
static void saved_text(const blink_progress *progress, char *out, usize size) {
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    blink_save_write(progress, writer);
    rb_string text = rb_json_writer_get_text(writer);
    snprintf(out, size, RB_STRING_FMT, RB_STRING_ARG(text));
    rb_json_writer_destroy(writer);
}

static blink_progress read_text(rb_string text) {
    rb_json_doc   *doc = rb_json_parse(text, NULL);
    blink_progress progress = blink_save_read(rb_json_get_root(doc));
    rb_json_free(doc);
    return progress;
}

/* ============================================================================
 * The document
 * ========================================================================== */

RB_TEST(blink_save, the_file_holds_its_version_then_the_progress) {
    char           text[256];
    blink_progress progress = {.best = 87, .coins = 12};
    progress.owned[BLINK_ITEM_LIFE] = true;
    progress.owned[BLINK_ITEM_HOURGLASS] = true;
    progress.off[BLINK_ITEM_HOURGLASS] = true;
    saved_text(&progress, text, sizeof(text));
    RB_EXPECT_EQ_STR(text, "{\n"
                           "  \"version\": 1,\n"
                           "  \"best\": 87,\n"
                           "  \"coins\": 12,\n"
                           "  \"items\": {\n"
                           "    \"extra_life\": \"on\",\n"
                           "    \"hourglass\": \"off\"\n"
                           "  }\n"
                           "}\n");
    blink_progress read = read_text(rb_string_from_cstr(text));
    RB_EXPECT_EQ_UINT(read.best, 87);
    RB_EXPECT_EQ_UINT(read.coins, 12);
    RB_EXPECT(read.owned[BLINK_ITEM_LIFE] && !read.off[BLINK_ITEM_LIFE]);
    RB_EXPECT(read.owned[BLINK_ITEM_HOURGLASS] && read.off[BLINK_ITEM_HOURGLASS]);
    RB_EXPECT(!read.owned[BLINK_ITEM_LIFE_2]);
}

/* A save from before the shop: no coins, nothing owned. */
RB_TEST(blink_save, a_save_before_the_shop_owns_nothing) {
    blink_progress read = read_text(RB_STRING("{\"version\": 1, \"best\": 40}"));
    RB_EXPECT_EQ_UINT(read.best, 40);
    RB_EXPECT_EQ_UINT(read.coins, 0);
    for (u32 item = 0; item < BLINK_ITEM_COUNT; ++item) {
        RB_EXPECT(!read.owned[item] && !read.off[item]);
    }
}

/* An item is owned when "on" or "off": another value, or a name unknown, is not. */
RB_TEST(blink_save, items_unknown_or_wrong_are_not_owned) {
    blink_progress read =
        read_text(RB_STRING("{\"items\": {\"hourglass\": true, \"extra_life\": \"yes\", "
                            "\"golden_mouse\": \"on\", \"extra_life_2\": \"off\"}}"));
    RB_EXPECT(!read.owned[BLINK_ITEM_HOURGLASS]);
    RB_EXPECT(!read.owned[BLINK_ITEM_LIFE]);
    RB_EXPECT(read.owned[BLINK_ITEM_LIFE_2] && read.off[BLINK_ITEM_LIFE_2]);
    RB_EXPECT(!read_text(RB_STRING("{\"items\": [\"hourglass\"]}")).owned[BLINK_ITEM_HOURGLASS]);
}

/* No file yet, or one that is not JSON: a first run's progress. */
RB_TEST(blink_save, nothing_to_read_is_a_first_run) {
    RB_EXPECT_EQ_UINT(blink_save_read(NULL).best, 0);
}

/*
 * A file from another version: the keys this one knows are read, the others
 * skipped; a value of the wrong type keeps its default.
 */
RB_TEST(blink_save, keys_unknown_or_wrong_are_left_aside) {
    RB_EXPECT_EQ_UINT(read_text(RB_STRING("{\"version\": 2, \"gems\": 40, \"best\": 12}")).best,
                      12);
    RB_EXPECT_EQ_UINT(read_text(RB_STRING("{\"version\": 1}")).best, 0);
    RB_EXPECT_EQ_UINT(read_text(RB_STRING("{\"best\": \"many\"}")).best, 0);
    RB_EXPECT_EQ_UINT(read_text(RB_STRING("{\"best\": -5}")).best, 0);
    RB_EXPECT_EQ_UINT(read_text(RB_STRING("[87]")).best, 0);
}

/* ============================================================================
 * When to write
 * ========================================================================== */

/* At game over, only a beaten best or coins earned; in the shop, every purchase and switch. */
RB_TEST(blink_save, progress_made_asks_for_a_write) {
    blink_events events = {.count = 2};
    events.items[0] = (blink_event){.type = BLINK_EVENT_EXPIRED};
    events.items[1] = (blink_event){.type = BLINK_EVENT_GAME_OVER};
    RB_EXPECT(!blink_save_wanted(&events));
    events.items[1].new_best = true;
    RB_EXPECT(blink_save_wanted(&events));
    events.items[1] = (blink_event){.type = BLINK_EVENT_GAME_OVER, .coins = 1};
    RB_EXPECT(blink_save_wanted(&events));
    events.items[1] = (blink_event){.type = BLINK_EVENT_BOUGHT, .item = BLINK_ITEM_LIFE};
    RB_EXPECT(blink_save_wanted(&events));
    events.items[1] = (blink_event){.type = BLINK_EVENT_SWITCHED, .item = BLINK_ITEM_LIFE};
    RB_EXPECT(blink_save_wanted(&events));
    events.count = 0;
    RB_EXPECT(!blink_save_wanted(&events));
}
