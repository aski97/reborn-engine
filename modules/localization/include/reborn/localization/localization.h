/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Localization: a game's texts in several languages, asked for by a key. A JSON
 * file for each language, in a folder of the game's assets:
 *
 *   { "shop.title": "Il negozio",
 *     "stall.sold": { "one": "{count} pezzo venduto", "other": "{count} pezzi venduti" } }
 *
 *   static const rb_string LANGUAGES[] = {RB_STRING("en"), RB_STRING("it")};
 *   rb_localization *texts = rb_localization_load(&(rb_localization_desc){
 *       .folder = RB_STRING("texts"),       // texts/en.json, texts/it.json
 *       .languages = LANGUAGES,
 *       .language_count = RB_ARRAY_COUNT(LANGUAGES)});
 *   if (texts == NULL) { ... }              // the log says why
 *   rb_localization_set_language(texts, RB_STRING("it"));
 *   ...
 *   rb_string title = rb_localization_get(texts, RB_STRING("shop.title"));
 *   rb_localization_arg args[] = {{.name = RB_STRING("count"), .number = sold}};
 *   rb_string line = rb_localization_format(texts, frame, RB_STRING("stall.sold"), args, 1);
 *   ...
 *   rb_localization_destroy(texts);
 *
 * A key says where a text is, not what it says, and a text is a whole sentence:
 * one made of pieces breaks on the order, the articles and the genders of
 * another language. {name} stands for a value the game gives: the name is of
 * small letters, digits and '_', any other brace is a character like the rest.
 * Where the words change with a number there is an object, a text for each of
 * Unicode's plural categories that the language has ("one" and "other" in
 * English and Italian; "other" always): the value named count chooses.
 *
 * A key that starts with '@' is a note for who translates, not a text.
 *
 * The languages known are English ("en") and Italian ("it"). The first the game
 * lists is its reference: it has every text, and stands in for what another
 * lacks.
 *
 * A module: a game asks for it in CMake (Reborn::Localization). Main thread only.
 */
#ifndef RB_LOCALIZATION_LOCALIZATION_H
#define RB_LOCALIZATION_LOCALIZATION_H

#include <reborn/core/defines.h>
#include <reborn/core/memory.h>
#include <reborn/core/string.h>

/** The texts of a game, in all its languages: the game's, until rb_localization_destroy. */
typedef struct rb_localization rb_localization;

/* ============================================================================
 * Loading
 * ========================================================================== */

/** Which texts to load. */
typedef struct rb_localization_desc {
    rb_string folder; /* from the game's asset folder; none: the asset folder itself */
    /* Their codes: each is the name of a file, without ".json". The first is the reference. */
    const rb_string *languages;
    u32              language_count; /* one at least */
} rb_localization_desc;

/**
 * Loads every language, and starts with the reference.
 *
 * A translation that cannot be read is left out, logged with the reason: the
 * game plays without it, and rb_localization_check counts it.
 *
 * @return NULL (logged, with the reason) when the reference cannot be read, is of
 *     a language not known or holds what is not a text, or memory runs out for it
 */
RB_API rb_localization *rb_localization_load(const rb_localization_desc *desc);

/** Frees the texts, those that rb_localization_get gave too. NULL does nothing. */
RB_API void rb_localization_destroy(rb_localization *texts);

/* ============================================================================
 * The language in use
 * ========================================================================== */

/**
 * Changes the language, at once: the texts already asked for stay valid, in the
 * language they were asked in.
 *
 * @param code as the game listed it, or with a country after it, as a system
 *     says it: "it-IT" and "it_IT.UTF-8" find "it"
 * @return false when the game does not have it: the language stays as it was
 */
RB_API bool rb_localization_set_language(rb_localization *texts, rb_string code);

/** The code of the language in use: "it". For the whole run. */
RB_API rb_string rb_localization_get_language(const rb_localization *texts);

/* ============================================================================
 * Texts
 * ========================================================================== */

/**
 * A text as it is written, its {names} too; of one that changes with a number,
 * the "other".
 *
 * @return until rb_localization_destroy. A text the language lacks comes from the
 *     reference; one that is not there either is `key` itself, as long as the
 *     caller's. Both are logged, once each
 */
RB_API rb_string rb_localization_get(rb_localization *texts, rb_string key);

/** A value for a text. */
typedef struct rb_localization_arg {
    rb_string name; /* as the text has it between braces: small letters, digits and '_' */
    rb_string text; /* put there as it is; none: the number */
    /*
     * Written as the language does, a whole one without decimals, any other with two at
     * the most: 7,5 in Italian.
     */
    f64 number;
} rb_localization_arg;

/**
 * A text with its values in place of their {names}, composed in `arena`.
 *
 * The number named "count" chooses the plural, as it is written: 0.999 is 1.
 * Without one, "other". A {name} that no value has stays as it is written, to be
 * seen, and is logged once; a value that the text does not name is not used.
 *
 * @param args NULL when `arg_count` is 0
 * @return as long as the arena's; the empty text when it is full (logged). A
 *     text missing is as for rb_localization_get
 */
RB_API rb_string rb_localization_format(rb_localization *texts, rb_arena *arena, rb_string key,
                                        const rb_localization_arg *args, u32 arg_count);

/**
 * Compares each language with the reference: a language left out by the load, a
 * key missing or not in the reference, a {name} the other does not have, a plural
 * its language needs and is not there, or does not have. A text without plurals
 * where the other has them is none: "Pieces: {count}". For a game's tests.
 *
 * @return how many differences there are, each logged; 0: all is translated
 */
RB_API u32 rb_localization_check(const rb_localization *texts);

#endif /* RB_LOCALIZATION_LOCALIZATION_H */
