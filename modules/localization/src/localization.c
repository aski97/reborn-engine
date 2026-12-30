/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The languages together: loaded from their files, a text found in the one in use
 * or in the reference, its values put in, the languages compared.
 */
#include "localization_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <reborn/core/assert.h>
#include <reborn/core/hash.h>
#include <reborn/core/log.h>

/* ============================================================================
 * Loading
 * ========================================================================== */

static usize localization_size(u32 capacity) {
    return sizeof(rb_localization) + (usize)capacity * sizeof(rb_language);
}

rb_localization *rb_localization_create(u32 capacity, rb_allocator allocator) {
    rb_localization *texts = rb_alloc(allocator, localization_size(capacity),
                                      _Alignof(rb_localization), RB_MEMORY_TAG_MODULE);
    if (texts == NULL) {
        return NULL;
    }
    texts->allocator = allocator;
    texts->capacity = capacity;
    /* With no capacity it takes no memory until something is missing, so it cannot fail. */
    rb_hash_map_init(&texts->told,
                     &(rb_hash_map_desc){.allocator = allocator, .tag = RB_MEMORY_TAG_MODULE});
    return texts;
}

bool rb_localization_add(rb_localization *texts, rb_string code, rb_json_doc *doc,
                         char error[RB_LANGUAGE_ERROR_MAX]) {
    RB_ASSERT(texts != NULL && texts->count < texts->capacity);
    if (!rb_language_init(&texts->languages[texts->count], code, doc, texts->allocator, error)) {
        return false;
    }
    texts->count += 1;
    return true;
}

static bool localization_load_language(rb_localization *texts, rb_string folder, rb_string code) {
    char name[RB_FILE_PATH_MAX];
    int length = snprintf(name, sizeof(name), RB_STRING_FMT "%s" RB_STRING_FMT ".json",
                          RB_STRING_ARG(folder), folder.length > 0 ? "/" : "", RB_STRING_ARG(code));
    rb_string path = {name, length < 0 ? 0 : (usize)length};
    if (path.length == 0 || path.length >= sizeof(name)) {
        RB_LOG_ERROR("Localization: the path of \"" RB_STRING_FMT "\" is too long",
                     RB_STRING_ARG(code));
        return false;
    }
    /* The reasons a file cannot be read or is not JSON are logged by the read. */
    rb_json_doc *doc;
    if (!rb_json_read_file(path, &(rb_file_read_desc){.root = RB_FILE_ROOT_ASSETS}, NULL, &doc)) {
        return false;
    }
    char error[RB_LANGUAGE_ERROR_MAX];
    if (!rb_localization_add(texts, code, doc, error)) {
        RB_LOG_ERROR("Localization: " RB_STRING_FMT ": %s", RB_STRING_ARG(path), error);
        return false;
    }
    RB_LOG_INFO("Localization: " RB_STRING_FMT ", %u texts", RB_STRING_ARG(path),
                texts->languages[texts->count - 1].count);
    return true;
}

rb_localization *rb_localization_load(const rb_localization_desc *desc) {
    RB_ASSERT(desc != NULL && desc->languages != NULL && desc->language_count > 0);
    rb_localization *texts = rb_localization_create(desc->language_count, rb_heap_allocator());
    if (texts == NULL) {
        return NULL;
    }
    for (u32 i = 0; i < desc->language_count; ++i) {
        if (localization_load_language(texts, desc->folder, desc->languages[i])) {
            continue;
        }
        if (i == 0) {
            rb_localization_destroy(texts);
            return NULL;
        }
        RB_LOG_WARN("Localization: the game goes on without \"" RB_STRING_FMT "\"",
                    RB_STRING_ARG(desc->languages[i]));
    }
    return texts;
}

void rb_localization_destroy(rb_localization *texts) {
    if (texts == NULL) {
        return;
    }
    for (u32 i = 0; i < texts->count; ++i) {
        rb_language_deinit(&texts->languages[i], texts->allocator);
    }
    rb_hash_map_deinit(&texts->told);
    rb_free(texts->allocator, texts, localization_size(texts->capacity), _Alignof(rb_localization),
            RB_MEMORY_TAG_MODULE);
}

/* ============================================================================
 * The language in use
 * ========================================================================== */

/* "it-IT" and "it_IT.UTF-8" are of "it"; "ita" is not. */
static bool localization_is_of(rb_string code, rb_string language) {
    if (code.length < language.length ||
        !rb_string_equals_ignore_case(rb_string_slice(code, 0, language.length), language)) {
        return false;
    }
    return code.length == language.length || code.data[language.length] == '-' ||
           code.data[language.length] == '_';
}

bool rb_localization_set_language(rb_localization *texts, rb_string code) {
    RB_ASSERT(texts != NULL);
    for (u32 i = 0; i < texts->count; ++i) {
        if (localization_is_of(code, texts->languages[i].rules->code)) {
            texts->current = i;
            return true;
        }
    }
    return false;
}

rb_string rb_localization_get_language(const rb_localization *texts) {
    RB_ASSERT(texts != NULL);
    return texts->languages[texts->current].rules->code;
}

/* ============================================================================
 * Texts
 * ========================================================================== */

/*
 * True the first time that `what` is missing from the text `key` in the language in use, which is
 * then remembered: the caller logs it.
 */
static bool localization_tell_once(rb_localization *texts, rb_string key, rb_string what) {
    const u64 parts[] = {rb_hash_string(key), rb_hash_string(what), texts->current};
    u64       hash = rb_hash_bytes(parts, sizeof(parts));
    if (rb_hash_map_get(&texts->told, hash, NULL)) {
        return false;
    }
    /* Out of memory it would be told again: no harm. */
    rb_hash_map_set(&texts->told, hash, 1);
    return true;
}

/* The text, and whose it is: its language decides the plural and the numbers. NULL: no such key. */
static const rb_language_text *localization_find(rb_localization *texts, rb_string key,
                                                 const rb_language_rules **rules) {
    const rb_language      *language = &texts->languages[texts->current];
    const rb_language_text *text = rb_language_find(language, key);
    if (text == NULL && texts->current != 0) {
        language = &texts->languages[0];
        text = rb_language_find(language, key);
    }
    *rules = language->rules;
    if (language != &texts->languages[texts->current] || text == NULL) {
        if (localization_tell_once(texts, key, RB_STRING_NONE)) {
            RB_LOG_WARN("Localization: no \"" RB_STRING_FMT "\" in \"" RB_STRING_FMT "\"%s",
                        RB_STRING_ARG(key), RB_STRING_ARG(rb_localization_get_language(texts)),
                        text == NULL ? ", nor in the reference" : "");
        }
    }
    return text;
}

rb_string rb_localization_get(rb_localization *texts, rb_string key) {
    RB_ASSERT(texts != NULL);
    const rb_language_rules *rules;
    const rb_language_text  *text = localization_find(texts, key, &rules);
    return text != NULL ? text->forms[RB_PLURAL_OTHER] : key;
}

/* ============================================================================
 * Values
 * ========================================================================== */

/*
 * The next {name} of `text` from `*at`, which goes past it: where its brace is, the name alone
 * in `name`. Names are of small letters, digits and '_': any other brace is a character like the
 * rest. False when there are no more.
 */
static bool value_next(rb_string text, usize *at, usize *brace, rb_string *name) {
    for (usize i = *at; i < text.length; ++i) {
        if (text.data[i] != '{') {
            continue;
        }
        usize end = i + 1;
        while (end < text.length &&
               ((text.data[end] >= 'a' && text.data[end] <= 'z') ||
                (text.data[end] >= '0' && text.data[end] <= '9') || text.data[end] == '_')) {
            ++end;
        }
        if (end > i + 1 && end < text.length && text.data[end] == '}') {
            *brace = i;
            *name = rb_string_slice(text, i + 1, end - i - 1);
            *at = end + 1;
            return true;
        }
    }
    return false;
}

static const rb_localization_arg *value_find(const rb_localization_arg *args, u32 count,
                                             rb_string name) {
    for (u32 i = 0; i < count; ++i) {
        if (rb_string_equals(args[i].name, name)) {
            return &args[i];
        }
    }
    return NULL;
}

/* As it will be written: with two decimals at the most, and no minus before a 0. */
static f64 value_round(f64 number) {
    f64 rounded = round(number * 100.0) / 100.0;
    return rounded == 0.0 ? 0.0 : rounded;
}

/* The largest number there is, its sign, its decimals and the zero at the end. */
#define VALUE_NUMBER_MAX 320u

static rb_string value_write_number(const rb_language_rules *rules, f64 number,
                                    char out[VALUE_NUMBER_MAX]) {
    int length = snprintf(out, VALUE_NUMBER_MAX, "%.2f", value_round(number));
    if (length < 0 || (u32)length >= VALUE_NUMBER_MAX) {
        return RB_STRING("");
    }
    rb_string text = {out, (usize)length};
    char     *point = memchr(out, '.', text.length);
    if (point == NULL) {
        return text; /* not a number, or infinite */
    }
    while (out[text.length - 1] == '0') {
        text.length -= 1;
    }
    if (&out[text.length - 1] == point) {
        text.length -= 1;
    } else {
        *point = rules->decimal;
    }
    return text;
}

typedef struct value_buffer {
    char *data; /* NULL: only to know how long it is */
    usize length;
} value_buffer;

static void value_append(value_buffer *out, rb_string text) {
    if (out->data != NULL && text.length > 0) {
        memcpy(out->data + out->length, text.data, text.length);
    }
    out->length += text.length;
}

/* `text` with its values, at the end of `out`. */
static void value_compose(const rb_language_rules *rules, rb_string text,
                          const rb_localization_arg *args, u32 arg_count, value_buffer *out) {
    usize     at = 0;
    usize     from = 0;
    usize     brace;
    rb_string name;
    while (value_next(text, &at, &brace, &name)) {
        const rb_localization_arg *arg = value_find(args, arg_count, name);
        if (arg == NULL) {
            continue; /* it goes with what is around it, as it is written */
        }
        value_append(out, rb_string_slice(text, from, brace - from));
        char digits[VALUE_NUMBER_MAX];
        value_append(out, arg->text.data != NULL ? arg->text
                                                 : value_write_number(rules, arg->number, digits));
        from = at;
    }
    value_append(out, rb_string_slice(text, from, text.length - from));
}

static void value_warn_missing(rb_localization *texts, rb_string key, rb_string text,
                               const rb_localization_arg *args, u32 arg_count) {
    usize     at = 0;
    usize     brace;
    rb_string name;
    while (value_next(text, &at, &brace, &name)) {
        if (value_find(args, arg_count, name) == NULL && localization_tell_once(texts, key, name)) {
            RB_LOG_WARN("Localization: \"" RB_STRING_FMT "\" in \"" RB_STRING_FMT
                        "\" is not given its {" RB_STRING_FMT "}",
                        RB_STRING_ARG(key), RB_STRING_ARG(rb_localization_get_language(texts)),
                        RB_STRING_ARG(name));
        }
    }
}

static rb_string value_choose_plural(const rb_language_rules *rules, const rb_language_text *text,
                                     const rb_localization_arg *args, u32 arg_count) {
    const rb_localization_arg *count = value_find(args, arg_count, RB_STRING("count"));
    if (text->plural && count != NULL && count->text.data == NULL) {
        rb_string form = text->forms[rules->plural(fabs(value_round(count->number)))];
        if (form.data != NULL) {
            return form;
        }
    }
    return text->forms[RB_PLURAL_OTHER];
}

rb_string rb_localization_format(rb_localization *texts, rb_arena *arena, rb_string key,
                                 const rb_localization_arg *args, u32 arg_count) {
    RB_ASSERT(texts != NULL && arena != NULL);
    RB_ASSERT(args != NULL || arg_count == 0);
    const rb_language_rules *rules;
    const rb_language_text  *found = localization_find(texts, key, &rules);
    if (found == NULL) {
        return key;
    }
    rb_string text = value_choose_plural(rules, found, args, arg_count);
    value_warn_missing(texts, key, text, args, arg_count);
    value_buffer out = {0};
    value_compose(rules, text, args, arg_count, &out);
    out.data = rb_arena_push_uninit(arena, out.length, 1);
    if (out.data == NULL) {
        return RB_STRING("");
    }
    out.length = 0;
    value_compose(rules, text, args, arg_count, &out);
    return (rb_string){out.data, out.length};
}

/* ============================================================================
 * Comparing
 * ========================================================================== */

/* Where the first {name} of `text` is, in any of its forms; NULL when it has none. */
static const char *check_find_value(const rb_language_text *text, rb_string name) {
    for (u32 i = 0; i < RB_PLURAL_COUNT; ++i) {
        usize     at = 0;
        usize     brace;
        rb_string other;
        while (value_next(text->forms[i], &at, &brace, &other)) {
            if (rb_string_equals(other, name)) {
                return other.data;
            }
        }
    }
    return NULL;
}

/* The values of `text` that `other` does not have, `code` being the language they are missing in.
 */
static u32 check_values(const rb_language_text *text, const rb_language_text *other,
                        rb_string code) {
    u32 count = 0;
    for (u32 i = 0; i < RB_PLURAL_COUNT; ++i) {
        usize     at = 0;
        usize     brace;
        rb_string name;
        while (value_next(text->forms[i], &at, &brace, &name)) {
            /* Once for the text, however many times and in however many plurals it is there. */
            bool first = check_find_value(text, name) == name.data;
            if (first && check_find_value(other, name) == NULL) {
                RB_LOG_WARN("Localization: \"" RB_STRING_FMT "\" has no {" RB_STRING_FMT
                            "} in \"" RB_STRING_FMT "\"",
                            RB_STRING_ARG(text->key), RB_STRING_ARG(name), RB_STRING_ARG(code));
                ++count;
            }
        }
    }
    return count;
}

/* The plurals that the language has and the text does not, or the reverse. */
static u32 check_plurals(const rb_language_text *text, const rb_language_rules *rules) {
    u32 count = 0;
    for (u32 i = 0; text->plural && i < RB_PLURAL_COUNT; ++i) {
        bool there = text->forms[i].data != NULL;
        if (there != rules->plurals[i]) {
            RB_LOG_WARN("Localization: \"" RB_STRING_FMT "\" %s \"" RB_STRING_FMT
                        "\", which \"" RB_STRING_FMT "\" %s",
                        RB_STRING_ARG(text->key), there ? "has a" : "lacks the",
                        RB_STRING_ARG(rb_plural_name((rb_plural)i)), RB_STRING_ARG(rules->code),
                        there ? "does not use" : "needs");
            ++count;
        }
    }
    return count;
}

/* The texts of `language` that `other` lacks. */
static u32 check_keys(const rb_language *language, const rb_language *other) {
    u32 count = 0;
    for (u32 i = 0; i < language->count; ++i) {
        rb_string key = language->items[i].key;
        if (rb_language_find(other, key) == NULL) {
            RB_LOG_WARN("Localization: \"" RB_STRING_FMT "\" is in \"" RB_STRING_FMT
                        "\" and not in \"" RB_STRING_FMT "\"",
                        RB_STRING_ARG(key), RB_STRING_ARG(language->rules->code),
                        RB_STRING_ARG(other->rules->code));
            ++count;
        }
    }
    return count;
}

u32 rb_localization_check(const rb_localization *texts) {
    RB_ASSERT(texts != NULL);
    const rb_language *reference = &texts->languages[0];
    u32                count = texts->capacity - texts->count;
    if (count > 0) {
        RB_LOG_WARN("Localization: languages that could not be read: %u", count);
    }
    for (u32 i = 0; i < texts->count; ++i) {
        const rb_language *language = &texts->languages[i];
        for (u32 t = 0; t < language->count; ++t) {
            count += check_plurals(&language->items[t], language->rules);
        }
        if (i == 0) {
            continue;
        }
        count += check_keys(reference, language) + check_keys(language, reference);
        for (u32 t = 0; t < language->count; ++t) {
            const rb_language_text *text = &language->items[t];
            const rb_language_text *original = rb_language_find(reference, text->key);
            if (original != NULL) {
                count += check_values(text, original, reference->rules->code);
                count += check_values(original, text, language->rules->code);
            }
        }
    }
    return count;
}
