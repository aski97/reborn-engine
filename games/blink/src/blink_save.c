/* Blink's save layer (ADR 0048): the progress to a JSON file and back. */
#include "blink_save.h"

#include <reborn/assert.h>
#include <reborn/log.h>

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
    rb_json_write_object_begin(writer, NULL);
    rb_json_write_u64(writer, "version", BLINK_SAVE_VERSION);
    rb_json_write_u64(writer, "best", progress->best);
    rb_json_write_object_end(writer);
}

blink_progress blink_save_read(const rb_json_value *root) {
    return (blink_progress){.best = rb_json_u32(rb_json_get(root, "best"), 0)};
}

bool blink_save_wanted(const blink_events *events) {
    RB_ASSERT(events != NULL);
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type == BLINK_EVENT_GAME_OVER && events->items[i].new_best) {
            return true;
        }
    }
    return false;
}

blink_progress blink_save_load(void) {
    rb_file_read_desc file = {
        .root = RB_FILE_ROOT_SAVES, .max_size = BLINK_SAVE_MAX, .optional = true};
    rb_json_doc *doc = NULL;
    if (!rb_json_read_file(BLINK_SAVE_FILE, &file, NULL, &doc)) {
        RB_LOG_WARN("Save: \"%s\" cannot be read, starting from nothing; the next best score "
                    "replaces it",
                    BLINK_SAVE_FILE);
    } else if (doc == NULL) {
        RB_LOG_INFO("Save: no \"%s\" yet, a first run", BLINK_SAVE_FILE);
    }
    blink_progress progress = blink_save_read(rb_json_root(doc));
    if (doc != NULL) {
        RB_LOG_INFO("Save: best %u, from \"%s\"", progress.best, BLINK_SAVE_FILE);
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
    bool ok = rb_json_write_file(writer, BLINK_SAVE_FILE,
                                 &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES});
    rb_json_writer_destroy(writer);
    if (ok) {
        RB_LOG_INFO("Save: best %u, in \"%s\"", progress->best, BLINK_SAVE_FILE);
    }
    return ok;
}
