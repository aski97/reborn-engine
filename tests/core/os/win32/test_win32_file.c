/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Files and paths, Win32: UTF-8 in, UTF-16 to the system. */
#include "rb_test.h"

#include <reborn/core/clock.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>
#include <reborn/core/thread.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#include "core/os/os_file.h"
#include "core/os/os_memory.h"
#include "core/os/win32/win32_file.h"

#define WIN32_LEAN_AND_MEAN
#define UNICODE
#include <windows.h>

/* Escapes, not the characters: what reaches the system is spelled out byte by byte. */
RB_TEST(win32_file, a_utf8_name_is_the_same_name_in_utf16) {
    const char *path = "test_win32_citt\xC3\xA0.txt";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "x", 1, NULL));
    /* "città" as Windows stores it; the ANSI path of fopen would have made "cittÃ ". */
    FILE *file = _wfopen(L"test_win32_citt\u00E0.txt", L"rb");
    RB_EXPECT(file != NULL);
    if (file != NULL) {
        fclose(file);
    }
    RB_EXPECT(_wfopen(L"test_win32_citt\u00C3\u00A0.txt", L"rb") == NULL);
    rb_os_file_remove(path);
}

RB_TEST(win32_file, a_path_that_is_not_utf8_fails_with_eilseq) {
    errno = 0;
    RB_EXPECT(rb_os_file_open("test_win32_\xFF.txt", "rb") == NULL);
    RB_EXPECT_EQ_INT(errno, EILSEQ);
}

/* CommandLineToArgvW's rules: quotes group, a backslash not before a quote is itself. */
RB_TEST(win32_file, a_command_line_splits_into_utf8_arguments) {
    int    argc = 0;
    char **argv =
        rb_win32_args_split(L"game.exe --script \"dir citt\u00E0\\x.txt\" \u65E5\u672C", &argc);
    RB_REQUIRE(argv != NULL);
    RB_EXPECT_EQ_INT(argc, 4);
    if (argc == 4) {
        RB_EXPECT_EQ_STR(argv[0], "game.exe");
        RB_EXPECT_EQ_STR(argv[1], "--script");
        RB_EXPECT_EQ_STR(argv[2], "dir citt\xC3\xA0\\x.txt");
        RB_EXPECT_EQ_STR(argv[3], "\xE6\x97\xA5\xE6\x9C\xAC");
        RB_EXPECT(argv[4] == NULL);
    }
    rb_os_heap_free(argv);
}

/* An unpaired surrogate is a valid Windows name but no UTF-8 text. */
RB_TEST(win32_file, a_command_line_without_utf8_form_fails) {
    int argc = 0;
    RB_EXPECT(rb_win32_args_split(L"game.exe \xD800", &argc) == NULL);
}

/* This test's own command line, from ctest: ASCII, so both tables hold the same arguments. */
RB_TEST(win32_file, mains_argv_is_split_again_from_the_command_line) {
    int    count = 0;
    char **utf8 = rb_os_args_utf8(__argc, __argv, &count);
    RB_EXPECT(utf8 != __argv);
    RB_EXPECT_EQ_INT(count, __argc);
    for (int i = 1; i < count && i < __argc; ++i) {
        RB_EXPECT_EQ_STR(utf8[i], __argv[i]);
    }
    rb_os_args_free(__argv, utf8);
}

/* ============================================================================
 * Replacing a file another program holds
 * ========================================================================== */

/* As an antivirus does: open for reading, without letting others delete or move the file. */
static HANDLE hold(const char *path) {
    return CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
}

static void let_go_soon(void *user) {
    rb_time_sleep(50 * RB_NS_PER_MS);
    CloseHandle((HANDLE)user);
}

/* `held` is one of the two. Names of each test's own: CTest runs them at the same time. */
static void expect_replaced_once_let_go(const char *from, const char *to, const char *held) {
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(from), "new", 3, NULL) &&
               rb_file_write(rb_string_from_cstr(to), "old", 3, NULL));
    HANDLE file = hold(held);
    RB_REQUIRE(file != INVALID_HANDLE_VALUE);
    rb_thread *holder = rb_thread_start(
        &(rb_thread_desc){.name = RB_STRING("holder"), .fn = let_go_soon, .user = file});
    RB_REQUIRE(holder != NULL);
    RB_EXPECT(rb_os_file_replace(from, to));
    rb_thread_join(holder);
    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(to), NULL, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "new");
    rb_file_data_free(&data);
    rb_os_file_remove(to);
}

/* A log that another program holds cannot move: the new run goes on in it. */
RB_TEST(win32_file, a_log_held_for_good_is_added_to) {
    const char *path = "test_win32_log.jsonl";
    const char *moved = "test_win32_log.1.jsonl";
    rb_os_file_remove(moved);
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "earlier\n", 8, NULL));
    /* It lets others write, as the engine must, but not move the file. */
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                              OPEN_EXISTING, 0, NULL);
    RB_REQUIRE(file != INVALID_HANDLE_VALUE);
    RB_EXPECT(rb_log_startup(&(rb_log_config){.console_level = RB_LOG_LEVEL_FATAL,
                                              .file_path = rb_string_from_cstr(path),
                                              .previous_files = 1}));
    rb_log_shutdown();
    CloseHandle(file);

    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(path), NULL, &data));
    rb_string text = rb_file_data_get_text(&data);
    RB_EXPECT(rb_test_starts_with(text, "earlier\n"));
    RB_EXPECT(rb_test_contains(text, "Log clock"));
    RB_EXPECT(rb_test_contains(text, "this run is added to it"));
    rb_file_data_free(&data);
    RB_EXPECT(rb_os_file_open(moved, "rb") == NULL);
    rb_os_file_remove(path);
}

/* The reasons the player reads: a wrong name is not a broken disk. */
RB_TEST(win32_file, a_name_windows_does_not_allow_is_an_invalid_argument) {
    errno = 0;
    RB_EXPECT(rb_os_file_open("test_win32_a?b.txt", "wb") == NULL);
    RB_EXPECT_EQ_INT(errno, EINVAL);
}

RB_TEST(win32_file, a_target_held_for_a_moment_is_replaced) {
    const char *to = "test_win32_target_to.txt";
    expect_replaced_once_let_go("test_win32_target_from.txt", to, to);
}

RB_TEST(win32_file, a_source_held_for_a_moment_replaces) {
    const char *from = "test_win32_source_from.txt";
    expect_replaced_once_let_go(from, "test_win32_source_to.txt", from);
}

RB_TEST(win32_file, a_target_held_for_good_is_left_as_it_was) {
    const char *from = "test_win32_held_from.txt";
    const char *to = "test_win32_held_to.txt";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(from), "new", 3, NULL) &&
               rb_file_write(rb_string_from_cstr(to), "old", 3, NULL));
    HANDLE file = hold(to);
    RB_REQUIRE(file != INVALID_HANDLE_VALUE);
    errno = 0;
    RB_EXPECT(!rb_os_file_replace(from, to));
    RB_EXPECT_EQ_INT(errno, EACCES);
    CloseHandle(file);
    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(to), NULL, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "old");
    rb_file_data_free(&data);
    rb_os_file_remove(from);
    rb_os_file_remove(to);
}
