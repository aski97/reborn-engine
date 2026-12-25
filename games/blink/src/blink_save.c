/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The progress of Blink to a JSON file and back. */
#include "blink_save.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

/* Under the saves root: <user data>/reborn/blink/, or --save-dir. */
#define BLINK_SAVE_FILE "save.json"

/*
 * Written first in the file. It changes only when a key changes meaning: a
 * key added reads as its default from older files.
 */
#define BLINK_SAVE_VERSION 1u

/* A save holds a few numbers: anything this large is not ours. */
#define BLINK_SAVE_MAX RB_KIB(64)

void blink_save_write(const blink_progress *progress, rb_json_writer *writer) {
    RB_ASSERT(progress != NULL && writer != NULL);
    rb_json_write_object_begin(writer, RB_STRING_NONE);
    rb_json_write_u64(writer, RB_STRING("version"), BLINK_SAVE_VERSION);
    rb_json_write_u64(writer, RB_STRING("best"), progress->best);
    rb_json_write_u64(writer, RB_STRING("coins"), progress->coins);
    /* By name, not by index: the items may be reordered, a save keeps what it bought. */
    rb_json_write_object_begin(writer, RB_STRING("items"));
    for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
        if (progress->owned[item]) {
            rb_json_write_string(writer, blink_item_name((blink_item)item),
                                 progress->off[item] ? RB_STRING("off") : RB_STRING("on"));
        }
    }
    rb_json_write_object_end(writer);
    rb_json_write_object_end(writer);
}

blink_progress blink_save_read(const rb_json_value *root) {
    blink_progress progress = {
        .best = rb_json_get_u32(rb_json_find(root, RB_STRING("best")), 0),
        .coins = rb_json_get_u32(rb_json_find(root, RB_STRING("coins")), 0),
    };
    /* An item owned is "on" or "off"; any other value, or a name unknown, is not owned. */
    const rb_json_value *items = rb_json_find(root, RB_STRING("items"));
    for (u32 item = BLINK_ITEM_NONE + 1; item < BLINK_ITEM_COUNT; ++item) {
        rb_string value = rb_json_get_string(rb_json_find(items, blink_item_name((blink_item)item)),
                                             RB_STRING(""));
        progress.off[item] = rb_string_equals(value, RB_STRING("off"));
        progress.owned[item] = progress.off[item] || rb_string_equals(value, RB_STRING("on"));
    }
    return progress;
}

bool blink_save_wanted(const blink_events *events) {
    RB_ASSERT(events != NULL);
    for (u32 i = 0; i < events->count; ++i) {
        const blink_event *event = &events->items[i];
        bool               progress =
            event->type == BLINK_EVENT_GAME_OVER && (event->new_best || event->coins > 0);
        if (progress || event->type == BLINK_EVENT_BOUGHT || event->type == BLINK_EVENT_SWITCHED) {
            return true;
        }
    }
    return false;
}

blink_progress blink_save_load(void) {
    rb_file_read_desc file = {
        .root = RB_FILE_ROOT_SAVES, .max_size = BLINK_SAVE_MAX, .optional = true};
    rb_json_doc *doc = NULL;
    if (!rb_json_read_file(rb_string_from_cstr(BLINK_SAVE_FILE), &file, NULL, &doc)) {
        RB_LOG_WARN("Save: \"%s\" cannot be read, starting from nothing; the next save "
                    "replaces it",
                    BLINK_SAVE_FILE);
    } else if (doc == NULL) {
        RB_LOG_INFO("Save: no \"%s\" yet, a first run", BLINK_SAVE_FILE);
    }
    blink_progress progress = blink_save_read(rb_json_get_root(doc));
    if (doc != NULL) {
        RB_LOG_INFO("Save: best %u, %u coins, from \"%s\"", progress.best, progress.coins,
                    BLINK_SAVE_FILE);
    }
    rb_json_free(doc);
    return progress;
}

bool blink_save_store(const blink_progress *progress) {
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    if (writer == NULL) {
        RB_LOG_ERROR("Save: no memory to write \"%s\"", BLINK_SAVE_FILE);
        return false;
    }
    blink_save_write(progress, writer);
    /* In the background: the last effects still move while the disk takes its time. */
    rb_file_write_desc file = {.root = RB_FILE_ROOT_SAVES, .background = true};
    bool               ok = rb_json_write_file(writer, rb_string_from_cstr(BLINK_SAVE_FILE), &file);
    rb_json_writer_destroy(writer);
    if (ok) {
        RB_LOG_INFO("Save: best %u, %u coins, to \"%s\"", progress->best, progress->coins,
                    BLINK_SAVE_FILE);
    }
    return ok;
}
