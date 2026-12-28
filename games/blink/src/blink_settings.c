/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The settings of Blink to a JSON file and back. */
#include "blink_settings.h"

#include <reborn/audio/audio.h>
#include <reborn/core/assert.h>
#include <reborn/core/log.h>

/* Under the saves root: <user data>/reborn/blink/, or --save-dir. */
#define BLINK_SETTINGS_FILE "settings.json"

/*
 * Written first in the file. It changes only when a key changes meaning: a
 * key added reads as its default from older files.
 */
#define BLINK_SETTINGS_VERSION 1u

/* A few values: anything this large is not ours. */
#define BLINK_SETTINGS_MAX RB_KIB(64)

void blink_settings_write(const blink_settings *settings, rb_json_writer *writer) {
    RB_ASSERT(settings != NULL && writer != NULL);
    rb_json_write_object_begin(writer, RB_STRING_NONE);
    rb_json_write_u64(writer, RB_STRING("version"), BLINK_SETTINGS_VERSION);
    rb_json_write_u64(writer, RB_STRING("volume"), settings->volume);
    rb_json_write_bool(writer, RB_STRING("vsync"), settings->vsync);
    rb_json_write_bool(writer, RB_STRING("fullscreen"), settings->fullscreen);
    rb_json_write_u64(writer, RB_STRING("shake"), settings->shake);
    rb_json_write_object_end(writer);
}

/* 100 is the default and the most: what is not there and what is too much read the same. */
static u32 settings_read_percent(const rb_json_value *root, rb_string key) {
    u32 percent = rb_json_get_u32(rb_json_find(root, key), 100);
    return percent < 100 ? percent : 100;
}

blink_settings blink_settings_read(const rb_json_value *root) {
    return (blink_settings){
        .volume = settings_read_percent(root, RB_STRING("volume")),
        .vsync = rb_json_get_bool(rb_json_find(root, RB_STRING("vsync")), true),
        .fullscreen = rb_json_get_bool(rb_json_find(root, RB_STRING("fullscreen")), false),
        .shake = settings_read_percent(root, RB_STRING("shake")),
    };
}

f32 blink_settings_volume_db(const blink_settings *settings) {
    RB_ASSERT(settings != NULL);
    /*
     * Squared, as the ear hears ratios: 50 is then -12 dB, about half as loud.
     * Straight, it would be -6, and most of the change would sit near 0.
     */
    f32 part = (f32)settings->volume / 100.0f;
    return rb_audio_gain_to_db(part * part);
}

static void settings_log(const blink_settings *settings, const char *where) {
    RB_LOG_INFO("Settings: volume %u, vsync %s, fullscreen %s, shake %u, %s \"%s\"",
                settings->volume, settings->vsync ? "on" : "off",
                settings->fullscreen ? "on" : "off", settings->shake, where, BLINK_SETTINGS_FILE);
}

blink_settings blink_settings_load(void) {
    rb_file_read_desc file = {
        .root = RB_FILE_ROOT_SAVES, .max_size = BLINK_SETTINGS_MAX, .optional = true};
    rb_json_doc *doc = NULL;
    if (!rb_json_read_file(rb_string_from_cstr(BLINK_SETTINGS_FILE), &file, NULL, &doc)) {
        RB_LOG_WARN("Settings: \"%s\" cannot be read, the defaults instead", BLINK_SETTINGS_FILE);
    } else if (doc == NULL) {
        RB_LOG_INFO("Settings: no \"%s\" yet, the defaults", BLINK_SETTINGS_FILE);
    }
    blink_settings settings = blink_settings_read(rb_json_get_root(doc));
    if (doc != NULL) {
        settings_log(&settings, "from");
    }
    rb_json_free(doc);
    return settings;
}

bool blink_settings_store(const blink_settings *settings) {
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    if (writer == NULL) {
        RB_LOG_ERROR("Settings: no memory to write \"%s\"", BLINK_SETTINGS_FILE);
        return false;
    }
    blink_settings_write(settings, writer);
    rb_file_write_desc file = {.root = RB_FILE_ROOT_SAVES, .background = true};
    bool ok = rb_json_write_file(writer, rb_string_from_cstr(BLINK_SETTINGS_FILE), &file);
    rb_json_writer_destroy(writer);
    if (ok) {
        settings_log(settings, "to");
    }
    return ok;
}
