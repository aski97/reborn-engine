/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* UTF-8 and UTF-16 on Windows: strict both ways (ADR 0006, ADR 0032). */
#include "rb_test.h"

#include <string.h>
#include <wchar.h>

#include "core/os/win32/win32_utf8.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* "città" in UTF-16, spelled as numbers: the test does not depend on the source's encoding. */
static const wchar_t TEST_CITTA[] = {0x63, 0x69, 0x74, 0x74, 0xE0, 0};

RB_TEST(win32_utf8, utf8_becomes_utf16_with_its_terminator) {
    wchar_t wide[16];
    RB_REQUIRE(rb_win32_utf8_to_wide("citt\xC3\xA0", wide, (int)RB_ARRAY_COUNT(wide)));
    RB_EXPECT(wcscmp(wide, TEST_CITTA) == 0);
}

RB_TEST(win32_utf8, malformed_utf8_fails_and_says_so) {
    wchar_t wide[16];
    RB_EXPECT(!rb_win32_utf8_to_wide("citt\xC3", wide, (int)RB_ARRAY_COUNT(wide)));
    RB_EXPECT_EQ_UINT(GetLastError(), ERROR_NO_UNICODE_TRANSLATION);
}

RB_TEST(win32_utf8, a_buffer_too_small_fails_and_says_so) {
    wchar_t wide[5]; /* "città" needs 6 units with the terminator */
    RB_EXPECT(!rb_win32_utf8_to_wide("citt\xC3\xA0", wide, (int)RB_ARRAY_COUNT(wide)));
    RB_EXPECT_EQ_UINT(GetLastError(), ERROR_INSUFFICIENT_BUFFER);
}

RB_TEST(win32_utf8, utf16_becomes_utf8_and_can_be_measured_first) {
    RB_EXPECT_EQ_INT(rb_win32_wide_to_utf8(TEST_CITTA, NULL, 0), 7);
    char text[16];
    RB_EXPECT_EQ_INT(rb_win32_wide_to_utf8(TEST_CITTA, text, (int)sizeof(text)), 7);
    RB_EXPECT_EQ_STR(text, "citt\xC3\xA0");
}

/* Valid in a Windows name, but no UTF-8 text can carry it. */
RB_TEST(win32_utf8, an_unpaired_surrogate_fails) {
    const wchar_t lone[] = {0x61, 0xD800, 0};
    char          text[16];
    RB_EXPECT_EQ_INT(rb_win32_wide_to_utf8(lone, text, (int)sizeof(text)), 0);
    RB_EXPECT_EQ_INT(rb_win32_wide_to_utf8(lone, NULL, 0), 0);
}
