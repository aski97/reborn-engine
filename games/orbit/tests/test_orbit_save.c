/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's save layer without a file: the progress to a JSON document and back,
 * and the events that ask for a write.
 */

#include "rb_test.h"

#include "orbit_save.h"

static orbit_progress read_text(rb_string text) {
    rb_json_doc   *doc = rb_json_parse(text, NULL);
    orbit_progress progress = orbit_save_read(rb_json_get_root(doc));
    rb_json_free(doc);
    return progress;
}

RB_TEST(orbit_save, the_file_holds_its_version_then_the_best_score) {
    orbit_progress  progress = {.best = 240};
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    orbit_save_write(&progress, writer);
    rb_string text = rb_json_writer_get_text(writer);
    RB_REQUIRE(text.data != NULL);
    RB_EXPECT_EQ_STR(text, "{\n"
                           "  \"version\": 1,\n"
                           "  \"best\": 240\n"
                           "}\n");
    RB_EXPECT_EQ_UINT(read_text(text).best, 240);
    rb_json_writer_destroy(writer);
}

/* No file yet, one that is not JSON, another version's: what is known is read, the rest is zero. */
RB_TEST(orbit_save, what_is_missing_or_wrong_is_a_first_runs) {
    RB_EXPECT_EQ_UINT(orbit_save_read(NULL).best, 0);
    RB_EXPECT_EQ_UINT(read_text(RB_STRING("{\"version\": 2, \"skins\": 3, \"best\": 12}")).best,
                      12);
    RB_EXPECT_EQ_UINT(read_text(RB_STRING("{\"version\": 1}")).best, 0);
    RB_EXPECT_EQ_UINT(read_text(RB_STRING("{\"best\": \"many\"}")).best, 0);
    RB_EXPECT_EQ_UINT(read_text(RB_STRING("{\"best\": -5}")).best, 0);
}

RB_TEST(orbit_save, only_a_beaten_best_asks_for_a_write) {
    orbit_events events = {.count = 2};
    events.items[0] = (orbit_event){.type = ORBIT_EVENT_BOUNCED, .points = 1};
    events.items[1] = (orbit_event){.type = ORBIT_EVENT_GAME_OVER};
    RB_EXPECT(!orbit_save_wanted(&events));
    events.items[1].new_best = true;
    RB_EXPECT(orbit_save_wanted(&events));
    events.count = 1;
    RB_EXPECT(!orbit_save_wanted(&events));
}
