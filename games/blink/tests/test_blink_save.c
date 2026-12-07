/*
 * Blink's save layer without a file (ADR 0048): the progress to a JSON
 * document and back, and the events that ask for a write.
 */
#include <string.h>

#include "rb_test.h"

#include "blink_save.h"

/* The text a progress is saved as: the file's content. */
static void saved_text(const blink_progress *progress, char *out, usize size) {
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    blink_save_write(progress, writer);
    const char *text = rb_json_writer_text(writer, NULL);
    strncpy(out, text != NULL ? text : "", size - 1);
    out[size - 1] = '\0';
    rb_json_writer_destroy(writer);
}

static blink_progress read_text(const char *text) {
    rb_json_doc   *doc = rb_json_parse(text, strlen(text), NULL);
    blink_progress progress = blink_save_read(rb_json_root(doc));
    rb_json_free(doc);
    return progress;
}

/* ============================================================================
 * The document
 * ========================================================================== */

RB_TEST(blink_save, the_file_holds_its_version_then_the_best_score) {
    char text[128];
    saved_text(&(blink_progress){.best = 87}, text, sizeof(text));
    RB_EXPECT_EQ_STR(text, "{\n  \"version\": 1,\n  \"best\": 87\n}\n");
    RB_EXPECT_EQ_UINT(read_text(text).best, 87);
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
    RB_EXPECT_EQ_UINT(read_text("{\"version\": 2, \"coins\": 40, \"best\": 12}").best, 12);
    RB_EXPECT_EQ_UINT(read_text("{\"version\": 1}").best, 0);
    RB_EXPECT_EQ_UINT(read_text("{\"best\": \"many\"}").best, 0);
    RB_EXPECT_EQ_UINT(read_text("{\"best\": -5}").best, 0);
    RB_EXPECT_EQ_UINT(read_text("[87]").best, 0);
}

/* ============================================================================
 * When to write
 * ========================================================================== */

RB_TEST(blink_save, only_a_beaten_best_score_asks_for_a_write) {
    blink_events events = {.count = 2};
    events.items[0] = (blink_event){.type = BLINK_EVENT_EXPIRED};
    events.items[1] = (blink_event){.type = BLINK_EVENT_GAME_OVER};
    RB_EXPECT(!blink_save_wanted(&events));
    events.items[1].new_best = true;
    RB_EXPECT(blink_save_wanted(&events));
    events.count = 0;
    RB_EXPECT(!blink_save_wanted(&events));
}
