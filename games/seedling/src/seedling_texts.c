/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The languages the game has, and short ways to ask for a text. */
#include "seedling_texts.h"

#include <reborn/core/assert.h>

const rb_string SEEDLING_LANGUAGES[SEEDLING_LANGUAGE_COUNT] = {RB_STRING("en"), RB_STRING("it")};

rb_localization *seedling_texts_load(void) {
    return rb_localization_load(&(rb_localization_desc){.folder = RB_STRING("texts"),
                                                        .languages = SEEDLING_LANGUAGES,
                                                        .language_count = SEEDLING_LANGUAGE_COUNT});
}

rb_string seedling_text(const seedling_texts *texts, rb_string key) {
    RB_ASSERT(texts != NULL);
    return rb_localization_get(texts->all, key);
}

rb_string seedling_text_in(const seedling_texts *texts, rb_string group, rb_string name) {
    RB_ASSERT(texts != NULL);
    return rb_localization_get(texts->all,
                               rb_string_format(texts->frame, RB_STRING_FMT "." RB_STRING_FMT,
                                                RB_STRING_ARG(group), RB_STRING_ARG(name)));
}

rb_string seedling_text_with(const seedling_texts *texts, rb_string key,
                             const rb_localization_arg *args, u32 arg_count) {
    RB_ASSERT(texts != NULL);
    return rb_localization_format(texts->all, texts->frame, key, args, arg_count);
}

rb_string seedling_text_number(const seedling_texts *texts, rb_string key, rb_string name,
                               f64 number) {
    const rb_localization_arg arg = {.name = name, .number = number};
    return seedling_text_with(texts, key, &arg, 1);
}
