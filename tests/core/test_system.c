/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The user's languages out of the lists that systems give, and those of this machine. */

#include "rb_test.h"

#include <reborn/core/system.h>

#include <string.h>

#include "core/system_internal.h"

/* All of them, with a space between two. */
static rb_string pick_all(rb_string list, char *all) {
    char      name[RB_SYSTEM_LANGUAGE_MAX];
    rb_string language;
    usize     used = 0;
    for (u32 i = 0; (language = rb_system_pick_language(list, i, name, sizeof(name))).length > 0;
         ++i) {
        if (used > 0) {
            all[used++] = ' ';
        }
        memcpy(all + used, language.data, language.length);
        used += language.length;
    }
    return (rb_string){all, used};
}

RB_TEST(system, a_language_has_the_same_form_on_every_system) {
    char all[256];
    RB_EXPECT_EQ_STR(pick_all(RB_STRING("it-IT:el"), all), "it-IT el");
    RB_EXPECT_EQ_STR(pick_all(RB_STRING("it_IT.UTF-8"), all), "it-IT");
    RB_EXPECT_EQ_STR(pick_all(RB_STRING("de_AT@euro:ca_ES.UTF-8@valencia"), all), "de-AT ca-ES");
    RB_EXPECT_EQ_STR(pick_all(RB_STRING("zh-Hans-CN"), all), "zh-Hans-CN");
}

RB_TEST(system, a_language_comes_once) {
    char all[256];
    RB_EXPECT_EQ_STR(pick_all(RB_STRING("it-IT:it-IT:el:it-IT:en-US"), all), "it-IT el en-US");
    RB_EXPECT_EQ_STR(pick_all(RB_STRING("it_IT:it_IT.UTF-8"), all), "it-IT");
    /* Another one: a game may have the Portuguese of one country alone. */
    RB_EXPECT_EQ_STR(pick_all(RB_STRING("pt_BR:pt"), all), "pt-BR pt");
}

RB_TEST(system, a_list_may_name_no_language) {
    char all[256];
    RB_EXPECT_EQ_UINT(pick_all(RB_STRING_NONE, all).length, 0);
    RB_EXPECT_EQ_UINT(pick_all(RB_STRING("C"), all).length, 0);
    RB_EXPECT_EQ_UINT(pick_all(RB_STRING("C.UTF-8"), all).length, 0);
    RB_EXPECT_EQ_UINT(pick_all(RB_STRING("POSIX:::"), all).length, 0);
    RB_EXPECT_EQ_STR(pick_all(RB_STRING("::it::C:en"), all), "it en");
}

/* The environment holds anything: it must not hide the languages after it. */
RB_TEST(system, what_is_too_long_for_a_language_is_passed_over) {
    char list[RB_SYSTEM_LANGUAGE_MAX + 4];
    memset(list, 'x', sizeof(list));
    memcpy(list + sizeof(list) - 3, ":it", 3);
    char all[256];
    RB_EXPECT_EQ_STR(pick_all((rb_string){list, sizeof(list)}, all), "it");
}

RB_TEST(system, a_language_that_does_not_fit_is_none) {
    char name[4];
    RB_EXPECT_EQ_UINT(rb_system_pick_language(RB_STRING("it-IT"), 0, name, sizeof(name)).length, 0);
}

/* Whatever this machine has: names that can be read, then no more. */
RB_TEST(system, the_languages_of_this_machine_come_to_an_end) {
    char name[RB_SYSTEM_LANGUAGE_MAX];
    u32  count = 0;
    while (count < 100) {
        rb_string language = rb_system_get_language(count, name, sizeof(name));
        if (language.length == 0) {
            break;
        }
        RB_EXPECT(language.length >= 2);
        for (usize i = 0; i < language.length; ++i) {
            char c = language.data[i];
            RB_EXPECT((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                      c == '-');
        }
        ++count;
    }
    RB_EXPECT(count < 100);
}
