/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What reborn_add_windows_resources puts in an executable, read from this one:
 * tests/CMakeLists.txt gives it a name with an accent. Built on Windows only.
 */
#include "rb_test.h"

#include <string.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

RB_TEST(win32_resources, the_name_keeps_its_accents) {
    HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(1), (LPCWSTR)RT_VERSION);
    RB_REQUIRE(found != NULL);
    const u8 *block = LockResource(LoadResource(NULL, found));
    RB_REQUIRE(block != NULL);

    /*
     * The name's end in UTF-16, spelled as numbers: the test does not depend on the
     * source's encoding.
     */
    static const wchar_t citta[] = {0x63, 0x69, 0x74, 0x74, 0xE0, 0};
    const usize          size = SizeofResource(NULL, found);
    u32                  count = 0;
    for (usize i = 0; i + sizeof(citta) <= size; i += sizeof(wchar_t)) {
        count += memcmp(block + i, citta, sizeof(citta)) == 0;
    }
    RB_EXPECT_EQ_UINT(count, 2); /* FileDescription and ProductName */
}
