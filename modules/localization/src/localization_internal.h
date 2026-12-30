/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the texts are in memory, and how a language is made of a document. The
 * tests build theirs from texts written there, without files.
 */
#ifndef RB_LOCALIZATION_INTERNAL_H
#define RB_LOCALIZATION_INTERNAL_H

#include <reborn/core/hash_map.h>
#include <reborn/core/json.h>
#include <reborn/core/memory.h>
#include <reborn/localization/localization.h>

/* Unicode's plural categories (CLDR): a language has some of them, OTHER always. */
typedef enum rb_plural {
    RB_PLURAL_ZERO,
    RB_PLURAL_ONE,
    RB_PLURAL_TWO,
    RB_PLURAL_FEW,
    RB_PLURAL_MANY,
    RB_PLURAL_OTHER,
    RB_PLURAL_COUNT,
} rb_plural;

/* "one", "other"...: what the files call it. */
rb_string rb_plural_name(rb_plural plural);

/* What a language does in its own way. */
typedef struct rb_language_rules {
    rb_string code;
    /* The category of a number, never negative. */
    rb_plural (*plural)(f64 number);
    bool plurals[RB_PLURAL_COUNT]; /* those it has */
    char decimal;                  /* between the units and the tenths */
} rb_language_rules;

/* A text of a language. Its strings are the document's. */
typedef struct rb_language_text {
    rb_string key;
    bool      plural;
    rb_string forms[RB_PLURAL_COUNT]; /* none where there is not; not plural: OTHER alone */
} rb_language_text;

typedef struct rb_language {
    const rb_language_rules *rules;
    rb_json_doc             *doc;
    rb_language_text        *items; /* `capacity` of them, in the order of the file */
    u32                      count;
    u32                      capacity;
    rb_hash_map              places; /* a key's hash to its place in `items` */
} rb_language;

#define RB_LANGUAGE_ERROR_MAX 256u

/*
 * Reads a document's texts. The document is the language's from here on, freed by
 * rb_language_deinit; on failure, false with the reason in `error`, it is freed already and
 * there is nothing to deinit.
 */
bool rb_language_init(rb_language *language, rb_string code, rb_json_doc *doc,
                      rb_allocator allocator, char error[RB_LANGUAGE_ERROR_MAX]);
void rb_language_deinit(rb_language *language, rb_allocator allocator);

/* NULL when the language does not have it. */
const rb_language_text *rb_language_find(const rb_language *language, rb_string key);

struct rb_localization {
    rb_allocator allocator;
    rb_hash_map  told;     /* what is missing and was already logged, hashed */
    u32          current;  /* the language in use */
    u32          count;    /* languages read, the reference first */
    u32          capacity; /* languages the game listed */
    rb_language  languages[];
};

/* Without a language yet: the first added is the reference. NULL when memory runs out. */
rb_localization *rb_localization_create(u32 capacity, rb_allocator allocator);

/* As rb_language_init, for one language more: at most `capacity`. */
bool rb_localization_add(rb_localization *texts, rb_string code, rb_json_doc *doc,
                         char error[RB_LANGUAGE_ERROR_MAX]);

#endif /* RB_LOCALIZATION_INTERNAL_H */
