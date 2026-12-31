/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The settings to a JSON file and back. */
#include "seedling_settings.h"

#include <reborn/core/assert.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>

#include "seedling_save.h"
#include "seedling_texts.h"

/* Under the saves root: <user data>/reborn/seedling/, or --save-dir. */
#define SETTINGS_FILE RB_STRING("settings.json")

/*
 * Written first in the file. It changes only when a key changes meaning: a key added reads as
 * its default from older files.
 */
#define SETTINGS_VERSION 1u

/* A few values: anything this large is not ours. */
#define SETTINGS_MAX RB_KIB(64)

void seedling_settings_write(const seedling_settings *settings, rb_json_writer *writer) {
    RB_ASSERT(settings != NULL && writer != NULL);
    rb_json_write_object_begin(writer, RB_STRING_NONE);
    rb_json_write_u64(writer, RB_STRING("version"), SETTINGS_VERSION);
    if (settings->language.length > 0) {
        rb_json_write_string(writer, RB_STRING("language"), settings->language);
    }
    rb_json_write_u64(writer, RB_STRING("music"), settings->music);
    rb_json_write_u64(writer, RB_STRING("effects"), settings->effects);
    rb_json_write_bool(writer, RB_STRING("fullscreen"), settings->fullscreen);
    rb_json_write_bool(writer, RB_STRING("pause_unfocused"), !settings->plays_unfocused);
    rb_json_write_u64(writer, RB_STRING("slot"), settings->slot + 1u);
    rb_json_write_object_end(writer);
}

static u32 settings_read_percent(const rb_json_value *root, rb_string key) {
    const u32 percent = rb_json_get_u32(rb_json_find(root, key), 100);
    return percent <= 100 ? percent : 100;
}

seedling_settings seedling_settings_read(const rb_json_value *root) {
    seedling_settings settings = {
        .music = settings_read_percent(root, RB_STRING("music")),
        .effects = settings_read_percent(root, RB_STRING("effects")),
        .fullscreen = rb_json_get_bool(rb_json_find(root, RB_STRING("fullscreen")), false),
        .plays_unfocused =
            !rb_json_get_bool(rb_json_find(root, RB_STRING("pause_unfocused")), true)};
    rb_string language =
        rb_json_get_string(rb_json_find(root, RB_STRING("language")), RB_STRING_NONE);
    for (u32 i = 0; i < SEEDLING_LANGUAGE_COUNT; ++i) {
        if (rb_string_equals(SEEDLING_LANGUAGES[i], language)) {
            settings.language = SEEDLING_LANGUAGES[i]; /* the document's goes with it */
        }
    }
    const i64 slot = rb_json_get_i64(rb_json_find(root, RB_STRING("slot")), 1);
    if (slot >= 1 && slot <= (i64)SEEDLING_SLOT_COUNT) {
        settings.slot = (u32)slot - 1u;
    }
    return settings;
}

static void settings_log(const seedling_settings *settings, const char *where) {
    const rb_string language =
        settings->language.length > 0 ? settings->language : RB_STRING("the system's");
    RB_LOG_INFO(
        "Settings: language " RB_STRING_FMT
        ", music %u, effects %u, fullscreen %s, pause unfocused %s, slot %u, %s \"" RB_STRING_FMT
        "\"",
        RB_STRING_ARG(language), settings->music, settings->effects,
        settings->fullscreen ? "on" : "off", settings->plays_unfocused ? "off" : "on",
        settings->slot + 1u, where, RB_STRING_ARG(SETTINGS_FILE));
}

seedling_settings seedling_settings_load(void) {
    rb_file_read_desc file = {
        .root = RB_FILE_ROOT_SAVES, .max_size = SETTINGS_MAX, .optional = true};
    rb_json_doc *doc = NULL;
    if (!rb_json_read_file(SETTINGS_FILE, &file, NULL, &doc)) {
        RB_LOG_WARN("Settings: \"" RB_STRING_FMT "\" cannot be read, the defaults instead",
                    RB_STRING_ARG(SETTINGS_FILE));
    } else if (doc == NULL) {
        RB_LOG_INFO("Settings: no \"" RB_STRING_FMT "\" yet, the defaults",
                    RB_STRING_ARG(SETTINGS_FILE));
    }
    seedling_settings settings = seedling_settings_read(rb_json_get_root(doc));
    if (doc != NULL) {
        settings_log(&settings, "from");
    }
    rb_json_free(doc);
    return settings;
}

bool seedling_settings_store(const seedling_settings *settings) {
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    if (writer == NULL) {
        RB_LOG_ERROR("Settings: no memory to write \"" RB_STRING_FMT "\"",
                     RB_STRING_ARG(SETTINGS_FILE));
        return false;
    }
    seedling_settings_write(settings, writer);
    rb_file_write_desc file = {.root = RB_FILE_ROOT_SAVES, .background = true};
    bool               ok = rb_json_write_file(writer, SETTINGS_FILE, &file);
    rb_json_writer_destroy(writer);
    if (ok) {
        settings_log(settings, "to");
    }
    return ok;
}
