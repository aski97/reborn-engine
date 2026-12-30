/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The user's languages, Linux: which variables of the environment count, and before which. */

/* setenv and unsetenv are POSIX, not C17. */
#define _POSIX_C_SOURCE 200809L

#include "rb_test.h"

#include <stdlib.h>

#include "core/os/os_language.h"

static rb_string languages(char *out, usize size) {
    return (rb_string){out, rb_os_get_languages(out, size)};
}

/* Each test runs in its own process: the variables set here go no further. */
RB_TEST(linux_language, the_environment_is_read_as_gettext_does) {
    char out[64];
    unsetenv("LANGUAGE");
    unsetenv("LC_ALL");
    unsetenv("LC_MESSAGES");
    unsetenv("LANG");
    RB_EXPECT_EQ_UINT(languages(out, sizeof(out)).length, 0);
    /* Without a locale the list does not count. */
    RB_REQUIRE(setenv("LANGUAGE", "de:it", 1) == 0);
    RB_EXPECT_EQ_UINT(languages(out, sizeof(out)).length, 0);
    RB_REQUIRE(setenv("LANG", "C.UTF-8", 1) == 0);
    RB_EXPECT_EQ_UINT(languages(out, sizeof(out)).length, 0);
    RB_REQUIRE(setenv("LANG", "it_IT.UTF-8", 1) == 0);
    RB_EXPECT_EQ_STR(languages(out, sizeof(out)), "de:it:it_IT.UTF-8");
    unsetenv("LANGUAGE");
    RB_EXPECT_EQ_STR(languages(out, sizeof(out)), "it_IT.UTF-8");
    RB_REQUIRE(setenv("LC_MESSAGES", "en_GB", 1) == 0);
    RB_EXPECT_EQ_STR(languages(out, sizeof(out)), "en_GB");
    RB_REQUIRE(setenv("LC_ALL", "C", 1) == 0);
    RB_EXPECT_EQ_UINT(languages(out, sizeof(out)).length, 0);
    RB_REQUIRE(setenv("LC_ALL", "", 1) == 0); /* as if it were not there */
    RB_EXPECT_EQ_STR(languages(out, sizeof(out)), "en_GB");
}

RB_TEST(linux_language, what_does_not_fit_is_left_out) {
    char out[8];
    unsetenv("LC_ALL");
    unsetenv("LC_MESSAGES");
    RB_REQUIRE(setenv("LANGUAGE", "de:it", 1) == 0);
    RB_REQUIRE(setenv("LANG", "it_IT.UTF-8", 1) == 0);
    RB_EXPECT_EQ_STR(languages(out, sizeof(out)), "de:it");
}
