/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The languages the game has, and short ways to ask for a text. */
#include "seedling_texts.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>
#include <reborn/core/system.h>

const rb_string SEEDLING_LANGUAGES[SEEDLING_LANGUAGE_COUNT] = {RB_STRING("en"), RB_STRING("it")};

rb_localization *seedling_texts_load(void) {
    return rb_localization_load(&(rb_localization_desc){.folder = RB_STRING("texts"),
                                                        .languages = SEEDLING_LANGUAGES,
                                                        .language_count = SEEDLING_LANGUAGE_COUNT});
}

void seedling_texts_use_language(rb_localization *all, rb_string language) {
    RB_ASSERT(all != NULL);
    if (language.length > 0) {
        if (!rb_localization_set_language(all, language)) {
            RB_LOG_WARN("No texts in the language chosen, \"" RB_STRING_FMT "\"",
                        RB_STRING_ARG(language));
        }
        return;
    }
    rb_localization_set_language(all, SEEDLING_LANGUAGES[0]);
    char      name[RB_SYSTEM_LANGUAGE_MAX];
    rb_string system;
    for (u32 i = 0; (system = rb_system_get_language(i, name, sizeof(name))).length > 0; ++i) {
        if (rb_localization_set_language(all, system)) {
            RB_LOG_INFO("The system's language, \"" RB_STRING_FMT "\"", RB_STRING_ARG(system));
            return;
        }
    }
    RB_LOG_INFO("None of the system's languages is the game's: \"" RB_STRING_FMT "\"",
                RB_STRING_ARG(SEEDLING_LANGUAGES[0]));
}

rb_string seedling_texts_next_language(const rb_localization *all) {
    rb_string now = rb_localization_get_language(all);
    u32       next = 0;
    for (u32 i = 0; i < SEEDLING_LANGUAGE_COUNT; ++i) {
        if (rb_string_equals(SEEDLING_LANGUAGES[i], now)) {
            next = (i + 1) % SEEDLING_LANGUAGE_COUNT;
        }
    }
    return SEEDLING_LANGUAGES[next];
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
