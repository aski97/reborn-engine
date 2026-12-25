/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The progress of Orbit to a JSON file and back. */
#include "orbit_save.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

/* Under the saves root: <user data>/reborn/orbit/, or --save-dir. */
#define ORBIT_SAVE_FILE "save.json"

/*
 * Written first in the file. It changes only when a key changes meaning: a
 * key added reads as its default from older files.
 */
#define ORBIT_SAVE_VERSION 1u

/* A save holds a few numbers: anything this large is not ours. */
#define ORBIT_SAVE_MAX RB_KIB(64)

void orbit_save_write(const orbit_progress *progress, rb_json_writer *writer) {
    RB_ASSERT(progress != NULL && writer != NULL);
    rb_json_write_object_begin(writer, RB_STRING_NONE);
    rb_json_write_u64(writer, RB_STRING("version"), ORBIT_SAVE_VERSION);
    rb_json_write_u64(writer, RB_STRING("best"), progress->best);
    rb_json_write_object_end(writer);
}

orbit_progress orbit_save_read(const rb_json_value *root) {
    return (orbit_progress){.best = rb_json_get_u32(rb_json_find(root, RB_STRING("best")), 0)};
}

bool orbit_save_wanted(const orbit_events *events) {
    RB_ASSERT(events != NULL);
    for (u32 i = 0; i < events->count; ++i) {
        if (events->items[i].type == ORBIT_EVENT_GAME_OVER && events->items[i].new_best) {
            return true;
        }
    }
    return false;
}

orbit_progress orbit_save_load(void) {
    rb_file_read_desc file = {
        .root = RB_FILE_ROOT_SAVES, .max_size = ORBIT_SAVE_MAX, .optional = true};
    rb_json_doc *doc = NULL;
    if (!rb_json_read_file(rb_string_from_cstr(ORBIT_SAVE_FILE), &file, NULL, &doc)) {
        RB_LOG_WARN("Save: \"%s\" cannot be read, starting from nothing; the next save "
                    "replaces it",
                    ORBIT_SAVE_FILE);
    } else if (doc == NULL) {
        RB_LOG_INFO("Save: no \"%s\" yet, a first run", ORBIT_SAVE_FILE);
    }
    orbit_progress progress = orbit_save_read(rb_json_get_root(doc));
    if (doc != NULL) {
        RB_LOG_INFO("Save: best %u, from \"%s\"", progress.best, ORBIT_SAVE_FILE);
    }
    rb_json_free(doc);
    return progress;
}

bool orbit_save_store(const orbit_progress *progress) {
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    if (writer == NULL) {
        RB_LOG_ERROR("Save: no memory to write \"%s\"", ORBIT_SAVE_FILE);
        return false;
    }
    orbit_save_write(progress, writer);
    /* In the background: the last effects still move while the disk takes its time. */
    rb_file_write_desc file = {.root = RB_FILE_ROOT_SAVES, .background = true};
    bool               ok = rb_json_write_file(writer, rb_string_from_cstr(ORBIT_SAVE_FILE), &file);
    rb_json_writer_destroy(writer);
    if (ok) {
        RB_LOG_INFO("Save: best %u, to \"%s\"", progress->best, ORBIT_SAVE_FILE);
    }
    return ok;
}
