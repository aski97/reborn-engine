/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* One language: its rules, its texts read from a document and found by their key. */
#include "localization_internal.h"

#include <stdio.h>

#include <reborn/core/assert.h>
#include <reborn/core/hash.h>

/* ============================================================================
 * Rules
 * ========================================================================== */

rb_string rb_plural_name(rb_plural plural) {
    static const rb_string NAMES[RB_PLURAL_COUNT] = {
        [RB_PLURAL_ZERO] = RB_STRING("zero"), [RB_PLURAL_ONE] = RB_STRING("one"),
        [RB_PLURAL_TWO] = RB_STRING("two"),   [RB_PLURAL_FEW] = RB_STRING("few"),
        [RB_PLURAL_MANY] = RB_STRING("many"), [RB_PLURAL_OTHER] = RB_STRING("other"),
    };
    RB_ASSERT(plural < RB_PLURAL_COUNT);
    return NAMES[plural];
}

static rb_plural plural_one_or_other(f64 number) {
    return number == 1.0 ? RB_PLURAL_ONE : RB_PLURAL_OTHER;
}

static const rb_language_rules LANGUAGE_RULES[] = {
    {.code = RB_STRING("en"),
     .plural = plural_one_or_other,
     .plurals = {[RB_PLURAL_ONE] = true, [RB_PLURAL_OTHER] = true},
     .decimal = '.'},
    /* Unicode has a "many" too, for whole millions ("un milione di pezzi"): left out. */
    {.code = RB_STRING("it"),
     .plural = plural_one_or_other,
     .plurals = {[RB_PLURAL_ONE] = true, [RB_PLURAL_OTHER] = true},
     .decimal = ','},
};

/* NULL when the language is not known. */
static const rb_language_rules *language_find_rules(rb_string code) {
    for (u32 i = 0; i < RB_ARRAY_COUNT(LANGUAGE_RULES); ++i) {
        if (rb_string_equals(LANGUAGE_RULES[i].code, code)) {
            return &LANGUAGE_RULES[i];
        }
    }
    return NULL;
}

/* ============================================================================
 * Texts
 * ========================================================================== */

static bool language_is_note(rb_string key) {
    return key.length > 0 && key.data[0] == '@';
}

/* The plurals of a text; false, with the reason, when one is not a text or has no such name. */
static bool language_read_plurals(const rb_json_value *value, rb_language_text *out,
                                  char error[RB_LANGUAGE_ERROR_MAX]) {
    out->plural = true;
    for (const rb_json_value *form = rb_json_first(value); form != NULL;
         form = rb_json_next(form)) {
        rb_string name = rb_json_get_key(form);
        u32       plural = 0;
        while (plural < RB_PLURAL_COUNT &&
               !rb_string_equals(rb_plural_name((rb_plural)plural), name)) {
            ++plural;
        }
        if (plural == RB_PLURAL_COUNT || rb_json_get_type(form) != RB_JSON_STRING ||
            out->forms[plural].data != NULL) {
            snprintf(error, RB_LANGUAGE_ERROR_MAX,
                     "\"" RB_STRING_FMT "\": \"" RB_STRING_FMT
                     "\" is not a plural with a text, or is there twice",
                     RB_STRING_ARG(out->key), RB_STRING_ARG(name));
            return false;
        }
        out->forms[plural] = rb_json_get_string(form, RB_STRING_NONE);
    }
    if (out->forms[RB_PLURAL_OTHER].data == NULL) {
        snprintf(error, RB_LANGUAGE_ERROR_MAX, "\"" RB_STRING_FMT "\" has no \"other\"",
                 RB_STRING_ARG(out->key));
        return false;
    }
    return true;
}

static bool language_read_text(rb_language *language, const rb_json_value *value,
                               char error[RB_LANGUAGE_ERROR_MAX]) {
    rb_language_text *text = &language->items[language->count];
    text->key = rb_json_get_key(value);
    rb_json_type type = rb_json_get_type(value);
    if (type != RB_JSON_STRING && type != RB_JSON_OBJECT) {
        snprintf(error, RB_LANGUAGE_ERROR_MAX,
                 "\"" RB_STRING_FMT "\" is neither a text nor its plurals",
                 RB_STRING_ARG(text->key));
        return false;
    }
    if (type == RB_JSON_STRING) {
        text->forms[RB_PLURAL_OTHER] = rb_json_get_string(value, RB_STRING_NONE);
    } else if (!language_read_plurals(value, text, error)) {
        return false;
    }
    /* Two keys with the same hash would be refused too: once in many billions, and it is told. */
    u64 hash = rb_hash_string(text->key);
    if (rb_hash_map_get(&language->places, hash, NULL)) {
        snprintf(error, RB_LANGUAGE_ERROR_MAX, "\"" RB_STRING_FMT "\" is there twice",
                 RB_STRING_ARG(text->key));
        return false;
    }
    if (!rb_hash_map_set(&language->places, hash, language->count)) {
        snprintf(error, RB_LANGUAGE_ERROR_MAX, "out of memory");
        return false;
    }
    language->count += 1;
    return true;
}

static bool language_read(rb_language *language, rb_string code, rb_allocator allocator,
                          char error[RB_LANGUAGE_ERROR_MAX]) {
    const rb_json_value *root = rb_json_get_root(language->doc);
    language->rules = language_find_rules(code);
    if (language->rules == NULL) {
        snprintf(error, RB_LANGUAGE_ERROR_MAX,
                 "the plurals and the numbers of \"" RB_STRING_FMT "\" are not known",
                 RB_STRING_ARG(code));
        return false;
    }
    if (rb_json_get_type(root) != RB_JSON_OBJECT) {
        snprintf(error, RB_LANGUAGE_ERROR_MAX, "it is not an object of texts by key");
        return false;
    }
    language->capacity = rb_json_get_count(root);
    language->items =
        RB_ALLOC_ARRAY(allocator, rb_language_text, language->capacity, RB_MEMORY_TAG_MODULE);
    if (language->items == NULL ||
        !rb_hash_map_init(&language->places, &(rb_hash_map_desc){.allocator = allocator,
                                                                 .tag = RB_MEMORY_TAG_MODULE,
                                                                 .capacity = language->capacity})) {
        snprintf(error, RB_LANGUAGE_ERROR_MAX, "out of memory");
        return false;
    }
    for (const rb_json_value *value = rb_json_first(root); value != NULL;
         value = rb_json_next(value)) {
        if (!language_is_note(rb_json_get_key(value)) &&
            !language_read_text(language, value, error)) {
            return false;
        }
    }
    return true;
}

bool rb_language_init(rb_language *language, rb_string code, rb_json_doc *doc,
                      rb_allocator allocator, char error[RB_LANGUAGE_ERROR_MAX]) {
    RB_ASSERT(language != NULL && doc != NULL && error != NULL);
    *language = (rb_language){.doc = doc};
    if (!language_read(language, code, allocator, error)) {
        rb_language_deinit(language, allocator);
        return false;
    }
    return true;
}

void rb_language_deinit(rb_language *language, rb_allocator allocator) {
    rb_hash_map_deinit(&language->places);
    RB_FREE_ARRAY(allocator, language->items, rb_language_text, language->capacity,
                  RB_MEMORY_TAG_MODULE);
    rb_json_free(language->doc);
    *language = (rb_language){0};
}

const rb_language_text *rb_language_find(const rb_language *language, rb_string key) {
    u64 place;
    if (!rb_hash_map_get(&language->places, rb_hash_string(key), &place) ||
        !rb_string_equals(language->items[place].key, key)) {
        return NULL;
    }
    return &language->items[place];
}
