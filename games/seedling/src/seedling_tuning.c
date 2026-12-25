/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The tuning file read: every object checked key by key, then its numbers. */
#include "seedling_tuning.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

/* Every message names the file: a start that fails shows the player the last one alone. */
#define TUNING_FILE "tuning.json"

static bool tuning_is_key(rb_string key, const rb_string *keys, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        if (rb_string_equals(key, keys[i])) {
            return true;
        }
    }
    return false;
}

/*
 * Whether `value` is an object with exactly these keys. It goes on after a
 * mistake: a misspelled key is both missing and unknown. The unknown ones come
 * last, as the last message is the one to say what to correct.
 */
static bool tuning_check_object(const rb_json_value *value, rb_string name, const rb_string *keys,
                                u32 count) {
    if (rb_json_get_type(value) != RB_JSON_OBJECT) {
        RB_LOG_ERROR(TUNING_FILE ": " RB_STRING_FMT " is not an object", RB_STRING_ARG(name));
        return false;
    }
    bool ok = true;
    for (u32 i = 0; i < count; ++i) {
        if (rb_json_find(value, keys[i]) == NULL) {
            RB_LOG_ERROR(TUNING_FILE ": " RB_STRING_FMT " has no \"" RB_STRING_FMT "\"",
                         RB_STRING_ARG(name), RB_STRING_ARG(keys[i]));
            ok = false;
        }
    }
    for (const rb_json_value *member = rb_json_first(value); member != NULL;
         member = rb_json_next(member)) {
        rb_string key = rb_json_get_key(member);
        if (!tuning_is_key(key, keys, count)) {
            RB_LOG_ERROR(TUNING_FILE ": " RB_STRING_FMT " has an unknown \"" RB_STRING_FMT "\"",
                         RB_STRING_ARG(name), RB_STRING_ARG(key));
            ok = false;
        } else if (rb_json_find(value, key) != member) {
            /* Only the first would be read: a change to the other would do nothing. */
            RB_LOG_ERROR(TUNING_FILE ": " RB_STRING_FMT " has \"" RB_STRING_FMT "\" twice",
                         RB_STRING_ARG(name), RB_STRING_ARG(key));
            ok = false;
        }
    }
    return ok;
}

/* A number above 0, of an object already checked. */
static bool tuning_positive_f32(const rb_json_value *object, rb_string name, rb_string key,
                                f32 *out) {
    /* What is no number, or is too large for one, reads as 0: refused with it. */
    *out = rb_json_get_f32(rb_json_find(object, key), 0.0f);
    if (*out <= 0.0f) {
        RB_LOG_ERROR(TUNING_FILE ": \"" RB_STRING_FMT "\" of " RB_STRING_FMT
                                 " is not a number above 0",
                     RB_STRING_ARG(key), RB_STRING_ARG(name));
        return false;
    }
    return true;
}

static bool tuning_farmer(const rb_json_value *farmer, seedling_tuning *out) {
    static const rb_string KEYS[] = {RB_STRING("walk_speed")};
    rb_string              name = RB_STRING("farmer");
    return tuning_check_object(farmer, name, KEYS, RB_ARRAY_COUNT(KEYS)) &&
           tuning_positive_f32(farmer, name, RB_STRING("walk_speed"), &out->walk_speed);
}

bool seedling_tuning_read(const rb_json_value *root, seedling_tuning *out) {
    static const rb_string KEYS[] = {RB_STRING("farmer")};
    RB_ASSERT(out != NULL);
    *out = (seedling_tuning){0};
    return tuning_check_object(root, RB_STRING("the file"), KEYS, RB_ARRAY_COUNT(KEYS)) &&
           tuning_farmer(rb_json_find(root, RB_STRING("farmer")), out);
}

bool seedling_tuning_load(seedling_tuning *out) {
    rb_json_doc *doc;
    if (!rb_json_read_file(RB_STRING(TUNING_FILE),
                           &(rb_file_read_desc){.root = RB_FILE_ROOT_ASSETS}, NULL, &doc)) {
        return false;
    }
    bool ok = seedling_tuning_read(rb_json_get_root(doc), out);
    rb_json_free(doc);
    return ok;
}
