/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Files and paths, Linux: a path's bytes reach the kernel as they are. */

/* setenv and unsetenv are POSIX, not C17. */
#define _POSIX_C_SOURCE 200809L

#include "rb_test.h"

#include <reborn/core/file.h>

#include <stdio.h>
#include <stdlib.h>

#include "core/os/os_file.h"

RB_TEST(linux_file, a_utf8_name_is_the_same_bytes_on_disk) {
    const char *path = "test_linux_citt\xC3\xA0.txt";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "x", 1, NULL));
    /* Plain fopen, no conversion anywhere: the name on disk is these bytes. */
    FILE *file = fopen(path, "rb");
    RB_EXPECT(file != NULL);
    if (file != NULL) {
        fclose(file);
    }
    rb_os_file_remove(path);
}

/* The XDG spec's order. Each test runs in its own process: the variables set here go no further. */
RB_TEST(linux_file, the_user_data_folder_follows_xdg_then_home) {
    char out[RB_FILE_PATH_MAX];
    RB_REQUIRE(setenv("XDG_DATA_HOME", "/tmp/xdg-data//", 1) == 0);
    RB_EXPECT_EQ_UINT(rb_os_get_user_data_dir(out, sizeof(out)), 13);
    RB_EXPECT_EQ_STR(out, "/tmp/xdg-data");
    /* A relative one is to be ignored. */
    RB_REQUIRE(setenv("XDG_DATA_HOME", "relative/data", 1) == 0);
    RB_REQUIRE(setenv("HOME", "/home/someone/", 1) == 0);
    RB_REQUIRE(rb_os_get_user_data_dir(out, sizeof(out)) > 0);
    RB_EXPECT_EQ_STR(out, "/home/someone/.local/share");
    RB_REQUIRE(unsetenv("XDG_DATA_HOME") == 0);
    RB_REQUIRE(rb_os_get_user_data_dir(out, sizeof(out)) > 0);
    RB_EXPECT_EQ_STR(out, "/home/someone/.local/share");
}
