/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The game's texts, loaded by the first test that asks for them. */
#include "texts_fixture.h"

#include "rb_test.h"

seedling_texts texts_fixture(rb_arena *frame) {
    static rb_localization *g_texts;
    if (g_texts == NULL) {
        g_texts = seedling_texts_load();
        RB_EXPECT(g_texts != NULL);
    }
    /* Another test may have changed it, when they all run in one process. */
    rb_localization_set_language(g_texts, RB_STRING("en"));
    return (seedling_texts){.all = g_texts, .frame = frame};
}
