/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the player reads, in the language in use: from assets/texts/, a file for each
 * language. What the commands, the log and the widgets call things is seedling_names.h's, the
 * same in every language, and those names are the ends of many keys: "plant.carrot".
 */
#ifndef SEEDLING_TEXTS_H
#define SEEDLING_TEXTS_H

#include <reborn/core/memory.h>
#include <reborn/core/string.h>
#include <reborn/localization/localization.h>

/* What it can be played in, by the names of the files: the first is the reference. */
#define SEEDLING_LANGUAGE_COUNT 2u
extern const rb_string SEEDLING_LANGUAGES[SEEDLING_LANGUAGE_COUNT];

/* Passed to who writes for the player: the texts, and where those with values are composed. */
typedef struct seedling_texts {
    rb_localization *all;
    rb_arena        *frame;
} seedling_texts;

/* Every language, starting with the reference; NULL (logged) when that cannot be read. */
rb_localization *seedling_texts_load(void);

/*
 * `language`, one of the game's, chosen by the player; with none, the first of those the user of
 * the computer reads that the game has, or the reference.
 */
void seedling_texts_use_language(rb_localization *all, rb_string language);

/* The one after the language in use: after the last, the first. */
rb_string seedling_texts_next_language(const rb_localization *all);

/* The text of a key. */
rb_string seedling_text(const seedling_texts *texts, rb_string key);

/* The text of the key "<group>.<name>". */
rb_string seedling_text_in(const seedling_texts *texts, rb_string group, rb_string name);

/* The text of a key with its values: numbers, as `args` has them. */
rb_string seedling_text_with(const seedling_texts *texts, rb_string key,
                             const rb_localization_arg *args, u32 arg_count);

/* The same with one alone: `name` is what the text calls it. */
rb_string seedling_text_number(const seedling_texts *texts, rb_string key, rb_string name,
                               f64 number);

#endif /* SEEDLING_TEXTS_H */
