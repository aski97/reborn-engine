/* Files and paths, Win32 (ADR 0032): UTF-8 in, UTF-16 to the system. */
#include "rb_test.h"

#include <reborn/file.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/platform_os.h"
#include "platform/win32/win32_file.h"

/* Escapes, not the characters: what reaches the system is spelled out byte by byte. */
RB_TEST(win32_file, a_utf8_name_is_the_same_name_in_utf16) {
    const char *path = "test_win32_citt\xC3\xA0.txt";
    RB_REQUIRE(rb_file_write(path, "x", 1, NULL));
    /* "città" as Windows stores it; the ANSI path of fopen would have made "cittÃ ". */
    FILE *file = _wfopen(L"test_win32_citt\u00E0.txt", L"rb");
    RB_EXPECT(file != NULL);
    if (file != NULL) {
        fclose(file);
    }
    RB_EXPECT(_wfopen(L"test_win32_citt\u00C3\u00A0.txt", L"rb") == NULL);
    rb_platform_file_remove(path);
}

RB_TEST(win32_file, a_path_that_is_not_utf8_fails_with_eilseq) {
    errno = 0;
    RB_EXPECT(rb_platform_file_open("test_win32_\xFF.txt", "rb") == NULL);
    RB_EXPECT_EQ_INT(errno, EILSEQ);
}

/* CommandLineToArgvW's rules: quotes group, a backslash not before a quote is itself. */
RB_TEST(win32_file, a_command_line_splits_into_utf8_arguments) {
    int    argc = 0;
    char **argv =
        win32_args_split(L"game.exe --script \"dir citt\u00E0\\x.txt\" \u65E5\u672C", &argc);
    RB_REQUIRE(argv != NULL);
    RB_EXPECT_EQ_INT(argc, 4);
    if (argc == 4) {
        RB_EXPECT_EQ_STR(argv[0], "game.exe");
        RB_EXPECT_EQ_STR(argv[1], "--script");
        RB_EXPECT_EQ_STR(argv[2], "dir citt\xC3\xA0\\x.txt");
        RB_EXPECT_EQ_STR(argv[3], "\xE6\x97\xA5\xE6\x9C\xAC");
        RB_EXPECT(argv[4] == NULL);
    }
    rb_platform_heap_free(argv);
}

/* An unpaired surrogate is a valid Windows name but no UTF-8 text. */
RB_TEST(win32_file, a_command_line_without_utf8_form_fails) {
    int argc = 0;
    RB_EXPECT(win32_args_split(L"game.exe \xD800", &argc) == NULL);
}

/* This test's own command line, from ctest: ASCII, so both tables hold the same arguments. */
RB_TEST(win32_file, mains_argv_is_split_again_from_the_command_line) {
    int    count = 0;
    char **utf8 = rb_platform_args_utf8(__argc, __argv, &count);
    RB_EXPECT(utf8 != __argv);
    RB_EXPECT_EQ_INT(count, __argc);
    for (int i = 1; i < count && i < __argc; ++i) {
        RB_EXPECT_EQ_STR(utf8[i], __argv[i]);
    }
    rb_platform_args_free(__argv, utf8);
}
