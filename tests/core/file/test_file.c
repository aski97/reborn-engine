/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Files: whole files read and written, relative to a root. */
#include "rb_test.h"

#include <reborn/core/file.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/file/file_internal.h"
#include "core/os/os_file.h"
#include "failing_allocator.h"
#include "folders.h"

/*
 * Each test its own file names: ctest runs tests in parallel, in one folder.
 * Relative to the current directory, which is where ctest runs them.
 */

static bool test_exists(const char *path) {
    FILE *file = rb_os_file_open(path, "rb");
    if (file != NULL) {
        fclose(file);
    }
    return file != NULL;
}

static bool test_ends_with(rb_string text, const char *suffix) {
    usize length = strlen(suffix);
    return text.length >= length &&
           rb_string_equals(rb_string_slice(text, text.length - length, length),
                            rb_string_from_cstr(suffix));
}

/* A file of `size` bytes, byte i being i % 251: no run repeats at the chunk sizes. */
static bool test_write_pattern(const char *path, usize size) {
    FILE *file = rb_os_file_open(path, "wb");
    if (file == NULL) {
        return false;
    }
    for (usize i = 0; i < size; ++i) {
        fputc((int)(i % 251), file);
    }
    return fclose(file) == 0;
}

static bool test_is_pattern(const rb_file_data *data, usize size) {
    if (data->size != size) {
        return false;
    }
    for (usize i = 0; i < size; ++i) {
        if (data->bytes[i] != (u8)(i % 251)) {
            return false;
        }
    }
    return data->bytes[size] == '\0';
}

static rb_file_read_desc test_heap_desc(usize max_size) {
    return (rb_file_read_desc){.allocator = rb_heap_allocator(), .max_size = max_size};
}

/* ============================================================================
 * Reading and writing
 * ========================================================================== */

RB_TEST(file, written_bytes_read_back_with_a_terminator) {
    const char *path = "test_file_round_trip.bin";
    /* "\r\n" and 0x1A: a text-mode read on Windows would change or stop at them. */
    const u8 bytes[] = {0, 1, 2, 0xFF, '\r', '\n', 0x1A, 'x'};
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), bytes, sizeof(bytes), NULL));
    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(path), NULL, &data));
    RB_EXPECT_EQ_UINT(data.size, sizeof(bytes));
    RB_EXPECT(memcmp(data.bytes, bytes, sizeof(bytes)) == 0);
    RB_EXPECT_EQ_UINT(data.bytes[data.size], 0);
    RB_EXPECT_EQ_UINT((uintptr_t)data.bytes % RB_FILE_DATA_ALIGN, 0);
    rb_file_data_free(&data);
    RB_EXPECT(data.bytes == NULL && data.size == 0);
    rb_os_file_remove(path);
}

RB_TEST(file, the_bytes_count_under_the_file_tag_until_freed) {
    const char *path = "test_file_tag.bin";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "abc", 3, NULL));
    rb_memory_stats before = rb_memory_get_stats(RB_MEMORY_TAG_FILE);
    rb_file_data    data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(path), NULL, &data));
    rb_memory_stats during = rb_memory_get_stats(RB_MEMORY_TAG_FILE);
    RB_EXPECT_EQ_UINT(during.live_blocks, before.live_blocks + 1);
    /* The contents and the '\0': nothing more is kept. */
    RB_EXPECT_EQ_UINT(during.live_bytes, before.live_bytes + 4);
    rb_file_data_free(&data);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_FILE).live_blocks, before.live_blocks);
    rb_os_file_remove(path);
}

RB_TEST(file, freeing_zeroed_data_does_nothing) {
    rb_file_data data = {0};
    rb_file_data_free(&data);
    RB_EXPECT(data.bytes == NULL);
}

RB_TEST(file, an_empty_file_reads_as_an_empty_string) {
    const char *path = "test_file_empty.bin";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), NULL, 0, NULL));
    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(path), NULL, &data));
    RB_EXPECT_EQ_UINT(data.size, 0);
    RB_EXPECT(data.bytes != NULL && data.bytes[0] == '\0');
    rb_file_data_free(&data);
    rb_os_file_remove(path);
}

RB_TEST(file, a_write_replaces_the_file_and_leaves_no_temporary) {
    const char *path = "test_file_replace.txt";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "the old contents", 16, NULL));
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "new", 3, NULL));
    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(path), NULL, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "new");
    rb_file_data_free(&data);
    RB_EXPECT(!test_exists("test_file_replace.txt.tmp"));
    rb_os_file_remove(path);
}

RB_TEST(file, a_missing_file_fails_and_zeroes_the_data) {
    rb_file_data data = {.bytes = (u8 *)"garbage", .size = 7};
    RB_EXPECT(!rb_file_read(RB_STRING("no_such_dir/test_file_missing.bin"), NULL, &data));
    RB_EXPECT(data.bytes == NULL && data.size == 0);
}

RB_TEST(file, writing_into_a_missing_folder_fails_and_creates_nothing) {
    RB_EXPECT(!rb_file_write(RB_STRING("no_such_dir/test_file_x.bin"), "x", 1, NULL));
    RB_EXPECT(!test_exists("no_such_dir/test_file_x.bin.tmp"));
}

RB_TEST(file, a_file_larger_than_max_size_fails) {
    const char *path = "test_file_max.bin";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "0123456789", 10, NULL));
    rb_file_data      data;
    rb_file_read_desc nine = test_heap_desc(9);
    RB_EXPECT(!rb_file_read(rb_string_from_cstr(path), &nine, &data));
    rb_file_read_desc ten = test_heap_desc(10);
    RB_EXPECT(rb_file_read(rb_string_from_cstr(path), &ten, &data));
    RB_EXPECT_EQ_UINT(data.size, 10);
    rb_file_data_free(&data);
    rb_os_file_remove(path);
}

RB_TEST(file, reads_into_an_arena) {
    const char *path = "test_file_arena.bin";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "arena", 5, NULL));
    rb_arena arena;
    RB_REQUIRE(rb_arena_init(&arena, RB_MIB(1)));
    rb_file_data      data;
    rb_file_read_desc desc = {.allocator = rb_arena_allocator(&arena)};
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(path), &desc, &data));
    RB_EXPECT(data.bytes >= arena.base && data.bytes + data.size < arena.base + arena.pos);
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "arena");
    /* The arena's last block: freeing it moves the position back. */
    rb_file_data_free(&data);
    RB_EXPECT_EQ_UINT(arena.pos, 0);
    rb_arena_deinit(&arena);
    rb_os_file_remove(path);
}

/* The source is UTF-8, and so are the literal's bytes in the executable. */
RB_TEST(file, a_path_with_non_ascii_characters_works) {
    const char *path = "test_file_città_日本.bin";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "ok", 2, NULL));
    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(path), NULL, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "ok");
    rb_file_data_free(&data);
    RB_EXPECT(rb_os_file_remove(path));
    RB_EXPECT(!test_exists(path));
}

RB_TEST(file, removing_a_file_never_removes_a_folder) {
    const char *path = "test_file_empty_folder";
    rb_os_file_remove(path); /* a file there, left by a failed run */
    RB_REQUIRE(rb_os_dir_create(path));
    RB_EXPECT(!rb_os_file_remove(path));
    /* Still there: a file cannot take its name. */
    RB_EXPECT(rb_os_file_open(path, "wb") == NULL);
}

RB_TEST(file, a_move_never_overwrites) {
    const char *from = "test_file_move_from";
    const char *to = "test_file_move_to";
    RB_REQUIRE(test_write_pattern(from, 3) && test_write_pattern(to, 5));
    errno = 0;
    RB_EXPECT(!rb_os_file_move(from, to));
    RB_EXPECT_EQ_INT(errno, EEXIST);
    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(to), NULL, &data));
    RB_EXPECT(test_is_pattern(&data, 5));
    rb_file_data_free(&data);

    RB_REQUIRE(rb_os_file_remove(to));
    RB_EXPECT(rb_os_file_move(from, to));
    RB_EXPECT(!test_exists(from));
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(to), NULL, &data));
    RB_EXPECT(test_is_pattern(&data, 3));
    rb_file_data_free(&data);

    errno = 0;
    RB_EXPECT(!rb_os_file_move(from, "test_file_move_nothing"));
    RB_EXPECT_EQ_INT(errno, ENOENT);
    rb_os_file_remove(to);
}

RB_TEST(file, an_exclusive_open_refuses_a_file_that_exists) {
    const char *path = "test_file_exclusive";
    rb_os_file_remove(path);
    FILE *file = rb_os_file_open(path, "wbx");
    RB_REQUIRE(file != NULL);
    fclose(file);
    errno = 0;
    RB_EXPECT(rb_os_file_open(path, "wbx") == NULL);
    RB_EXPECT_EQ_INT(errno, EEXIST);
    rb_os_file_remove(path);
}

RB_TEST(file, a_path_longer_than_the_limit_fails) {
    static char path[RB_FILE_PATH_MAX + 8];
    memset(path, 'a', sizeof(path) - 1);
    path[sizeof(path) - 1] = '\0';
    rb_file_data data;
    RB_EXPECT(!rb_file_read(rb_string_from_cstr(path), NULL, &data));
    RB_EXPECT(!rb_file_write(rb_string_from_cstr(path), "x", 1, NULL));
    /* The same limit on both systems, told by the system's services as fopen would. */
    errno = 0;
    RB_EXPECT(rb_os_file_open(path, "rb") == NULL);
    RB_EXPECT_EQ_INT(errno, ENAMETOOLONG);
}

/* ============================================================================
 * Files without a size (pipes): read in chunks
 * ========================================================================== */

RB_TEST(file, a_stream_without_a_size_grows_to_fit) {
    const char *path = "test_file_stream.bin";
    usize       size = 3 * RB_FILE_CHUNK_MIN + 5;
    RB_REQUIRE(test_write_pattern(path, size));
    FILE *file = rb_os_file_open(path, "rb");
    RB_REQUIRE(file != NULL);
    rb_memory_stats   before = rb_memory_get_stats(RB_MEMORY_TAG_FILE);
    rb_file_read_desc desc = test_heap_desc(0);
    rb_file_data      data;
    bool              ok = rb_file_read_stream(file, path, NULL, &desc, &data);
    fclose(file);
    RB_REQUIRE(ok);
    RB_EXPECT(test_is_pattern(&data, size));
    /* Shrunk to the contents and the '\0' once the end was found. */
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_FILE).live_bytes,
                      before.live_bytes + size + 1);
    rb_file_data_free(&data);
    rb_os_file_remove(path);
}

RB_TEST(file, a_stream_without_a_size_stops_at_max_size) {
    const char *path = "test_file_stream_max.bin";
    RB_REQUIRE(test_write_pattern(path, 3 * RB_FILE_CHUNK_MIN));
    FILE *file = rb_os_file_open(path, "rb");
    RB_REQUIRE(file != NULL);
    rb_memory_stats   before = rb_memory_get_stats(RB_MEMORY_TAG_FILE);
    rb_file_read_desc desc = test_heap_desc(RB_FILE_CHUNK_MIN + 1);
    rb_file_data      data;
    RB_EXPECT(!rb_file_read_stream(file, path, NULL, &desc, &data));
    fclose(file);
    RB_EXPECT(data.bytes == NULL);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_FILE).live_blocks, before.live_blocks);
    rb_os_file_remove(path);
}

/* Every allocation of the chunked read, failed in turn: nothing leaks, then it succeeds. */
RB_TEST(file, a_failed_allocation_leaks_nothing) {
    const char *path = "test_file_failing.bin";
    usize       size = 2 * RB_FILE_CHUNK_MIN + 1;
    RB_REQUIRE(test_write_pattern(path, size));
    for (u32 n = 1; n < 16; ++n) {
        rb_failing_allocator failing;
        rb_failing_allocator_init(&failing, rb_heap_allocator(), n);
        rb_file_read_desc desc = {.allocator = rb_failing_allocator_get(&failing)};
        FILE             *file = rb_os_file_open(path, "rb");
        RB_REQUIRE(file != NULL);
        rb_file_data data;
        bool         ok = rb_file_read_stream(file, path, NULL, &desc, &data);
        fclose(file);
        if (!ok) {
            RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
            continue;
        }
        RB_EXPECT(test_is_pattern(&data, size));
        rb_file_data_free(&data);
        RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
        /* The first chunk and two growths each failed once; it never fails a shrink. */
        RB_EXPECT_EQ_UINT(n, 4);
        break;
    }
    rb_os_file_remove(path);
}

/* A path with a zero inside would name another file to the system: refused, not cut there. */
RB_TEST(file, a_path_holding_a_zero_is_refused) {
    rb_file_data data;
    RB_REQUIRE(rb_file_write(RB_STRING("test_file_zero"), "x", 1, NULL));
    RB_EXPECT(!rb_file_read(RB_STRING("test_file_zero\0.txt"), NULL, &data));
    RB_EXPECT(!rb_file_write(RB_STRING("test_file_zero\0.txt"), "y", 1, NULL));
    /* As a part of a longer text: the path ends at its length. */
    rb_string longer = RB_STRING("test_file_zero.txt");
    RB_REQUIRE(rb_file_read(rb_string_slice(longer, 0, longer.length - 4), NULL, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "x");
    rb_file_data_free(&data);
    rb_os_file_remove("test_file_zero");
}

/* ============================================================================
 * Roots
 * ========================================================================== */

RB_TEST(file, the_current_root_is_absolute_and_ends_with_a_slash) {
    char      data[RB_FILE_PATH_MAX];
    rb_string root = rb_file_root_path(RB_FILE_ROOT_CURRENT, data, sizeof(data));
    RB_REQUIRE(root.length > 3);
    RB_EXPECT(root.data == data);
    RB_EXPECT(root.data[root.length - 1] == '/');
    RB_EXPECT(!rb_test_contains(root, "\\"));
#if defined(RB_PLATFORM_WINDOWS)
    RB_EXPECT(root.data[1] == ':' && root.data[2] == '/');
#else
    RB_EXPECT(root.data[0] == '/');
#endif
}

RB_TEST(file, the_asset_root_is_named_after_the_executable) {
    char      data[RB_FILE_PATH_MAX];
    rb_string root = rb_file_root_path(RB_FILE_ROOT_ASSETS, data, sizeof(data));
    RB_EXPECT(test_ends_with(root, "/bin/assets/reborn_tests/"));
    RB_EXPECT(!rb_test_contains(root, "\\"));
}

RB_TEST(file, a_root_that_does_not_fit_fails) {
    char data[4];
    RB_EXPECT(rb_file_root_path(RB_FILE_ROOT_ASSETS, data, sizeof(data)).data == NULL);
}

/* tests/assets/ is copied next to reborn_tests by reborn_add_assets, its non-ASCII name too. */
RB_TEST(file, reads_an_asset_the_build_copied) {
    rb_file_data      data;
    rb_file_read_desc desc = {.root = RB_FILE_ROOT_ASSETS};
    RB_REQUIRE(rb_file_read(RB_STRING("città.txt"), &desc, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "An asset of the tests.\n");
    rb_file_data_free(&data);
    RB_EXPECT(rb_file_read(RB_STRING("sub/nested.txt"), &desc, &data));
    rb_file_data_free(&data);
}

RB_TEST(file, a_path_under_the_assets_or_the_saves_must_be_relative) {
    rb_file_data      data;
    rb_file_read_desc desc = {.root = RB_FILE_ROOT_ASSETS};
    RB_EXPECT(!rb_file_read(RB_STRING("/città.txt"), &desc, &data));
    RB_EXPECT(!rb_file_read(RB_STRING("\\città.txt"), &desc, &data));
    RB_EXPECT(!rb_file_read(RB_STRING("C:/città.txt"), &desc, &data));
    rb_file_write_desc write = {.root = RB_FILE_ROOT_ASSETS};
    RB_EXPECT(!rb_file_write(RB_STRING("/test_file_abs.bin"), "x", 1, &write));
    /* Refused before anything is created, even under a root that makes its folders. */
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_saves_absolute")));
    write.root = RB_FILE_ROOT_SAVES;
    RB_EXPECT(!rb_file_write(RB_STRING("/test_file_abs.bin"), "x", 1, &write));
    rb_file_read_desc optional = {.root = RB_FILE_ROOT_SAVES, .optional = true};
    RB_EXPECT(!rb_file_read(RB_STRING("C:/x.bin"), &optional, &data));
}

/* ============================================================================
 * Saves
 *
 * Every test that writes a save first moves the root under the current
 * directory, as --save-dir does: the user's own folder is never touched. Each
 * test runs in its own process, so the root set here goes no further.
 * ========================================================================== */

static const rb_file_write_desc TEST_SAVES_WRITE = {.root = RB_FILE_ROOT_SAVES};

RB_TEST(file, the_saves_root_is_the_users_data_then_reborn_then_the_game) {
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING_NONE));
    char user[RB_FILE_PATH_MAX];
    RB_REQUIRE(rb_os_get_user_data_dir(user, sizeof(user)) > 0);
    char      data[RB_FILE_PATH_MAX];
    rb_string root = rb_file_root_path(RB_FILE_ROOT_SAVES, data, sizeof(data));
    RB_EXPECT(rb_test_starts_with(root, user));
    RB_EXPECT_EQ_UINT(root.length, strlen(user) + strlen("/reborn/reborn_tests/"));
    RB_EXPECT(test_ends_with(root, "/reborn/reborn_tests/"));
}

RB_TEST(file, the_user_data_folder_is_absolute_without_a_final_slash) {
    char  data[RB_FILE_PATH_MAX];
    usize length = rb_os_get_user_data_dir(data, sizeof(data));
    RB_REQUIRE(length > 0);
    RB_EXPECT_EQ_UINT(length, strlen(data));
    RB_EXPECT(data[length - 1] != '/');
    RB_EXPECT(strchr(data, '\\') == NULL);
#if defined(RB_PLATFORM_WINDOWS)
    RB_EXPECT(data[1] == ':' && data[2] == '/');
#else
    RB_EXPECT(data[0] == '/');
#endif
}

RB_TEST(file, a_relative_save_dir_is_made_absolute_now) {
    char      current_data[RB_FILE_PATH_MAX];
    rb_string current = rb_file_root_path(RB_FILE_ROOT_CURRENT, current_data, sizeof(current_data));
    RB_REQUIRE(current.data != NULL);
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_saves_relative//")));
    char      data[RB_FILE_PATH_MAX];
    rb_string root = rb_file_root_path(RB_FILE_ROOT_SAVES, data, sizeof(data));
    RB_REQUIRE(root.length > current.length);
    RB_EXPECT(rb_string_equals(rb_string_slice(root, 0, current.length), current));
    RB_EXPECT_EQ_STR(rb_string_slice(root, current.length, root.length - current.length),
                     "test_saves_relative/");
    /* Refused: the root stays as it was. */
    RB_EXPECT(!rb_file_set_saves_dir(RB_STRING("")));
    char again[RB_FILE_PATH_MAX];
    RB_EXPECT_EQ_STR(rb_file_root_path(RB_FILE_ROOT_SAVES, again, sizeof(again)), root);
}

RB_TEST(file, a_save_creates_the_folders_it_needs) {
    RB_REQUIRE(rb_test_remove_folders("test_saves_create/game/slot/one"));
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_saves_create/game")));
    RB_REQUIRE(rb_file_write(RB_STRING("slot/one/save.txt"), "42", 2, &TEST_SAVES_WRITE));
    RB_EXPECT(test_exists("test_saves_create/game/slot/one/save.txt"));
    RB_EXPECT(!test_exists("test_saves_create/game/slot/one/save.txt.tmp"));
    /* Again, the folders there now: replaced as any file. */
    RB_REQUIRE(rb_file_write(RB_STRING("slot/one/save.txt"), "43", 2, &TEST_SAVES_WRITE));
    rb_file_data      data;
    rb_file_read_desc read = {.root = RB_FILE_ROOT_SAVES};
    RB_REQUIRE(rb_file_read(RB_STRING("slot/one/save.txt"), &read, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "43");
    rb_file_data_free(&data);
    rb_os_file_remove("test_saves_create/game/slot/one/save.txt");
    rb_test_remove_folders("test_saves_create/game/slot/one");
}

/* The log's path: a file its owner opens itself, so only its folders are made. */
RB_TEST(file, a_prepared_path_under_the_saves_has_its_folders) {
    RB_REQUIRE(rb_test_remove_folders("test_saves_prepare/logs"));
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_saves_prepare")));
    char path[RB_FILE_PATH_MAX];
    RB_REQUIRE(rb_file_prepare_path(RB_FILE_ROOT_SAVES, RB_STRING("logs/game.log"), path).data !=
               NULL);
    RB_EXPECT(!test_exists("test_saves_prepare/logs/game.log"));
    FILE *file = rb_os_file_open(path, "wb");
    RB_REQUIRE(file != NULL);
    fclose(file);
    RB_EXPECT(test_exists("test_saves_prepare/logs/game.log"));
    rb_os_file_remove(path);
    rb_test_remove_folders("test_saves_prepare/logs");
    RB_EXPECT(rb_file_prepare_path(RB_FILE_ROOT_SAVES, RB_STRING("/game.log"), path).data == NULL);
}

RB_TEST(file, an_optional_file_that_is_missing_reads_as_nothing) {
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_saves_optional")));
    rb_file_data      data = {.bytes = (u8 *)"garbage", .size = 7};
    rb_file_read_desc optional = {.root = RB_FILE_ROOT_SAVES, .optional = true};
    /* Its folder missing too: the first run of a game. */
    RB_EXPECT(rb_file_read(RB_STRING("never/saved.txt"), &optional, &data));
    RB_EXPECT(data.bytes == NULL && data.size == 0);
    rb_file_read_desc required = {.root = RB_FILE_ROOT_SAVES};
    RB_EXPECT(!rb_file_read(RB_STRING("never/saved.txt"), &required, &data));
    /* Present, it reads as usual. */
    RB_REQUIRE(rb_file_write(RB_STRING("saved.txt"), "yes", 3, &TEST_SAVES_WRITE));
    RB_REQUIRE(rb_file_read(RB_STRING("saved.txt"), &optional, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "yes");
    rb_file_data_free(&data);
    rb_os_file_remove("test_saves_optional/saved.txt");
}

/* ============================================================================
 * The system's services (core/os/os_file.h)
 * ========================================================================== */

RB_TEST(file, a_folder_is_created_once_and_found_after) {
    RB_EXPECT(rb_os_dir_create("test_file_dir"));
    RB_EXPECT(rb_os_dir_create("test_file_dir"));
    /* Its parent missing: one level at a time. */
    errno = 0;
    RB_EXPECT(!rb_os_dir_create("test_file_no_parent/child"));
    RB_EXPECT_EQ_INT(errno, ENOENT);
}

RB_TEST(file, a_file_is_not_a_folder) {
    const char *path = "test_file_not_a_dir.bin";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "x", 1, NULL));
    errno = 0;
    RB_EXPECT(!rb_os_dir_create(path));
    RB_EXPECT_EQ_INT(errno, EEXIST);
    rb_os_file_remove(path);
}

RB_TEST(file, replace_works_with_or_without_a_target) {
    const char *from = "test_file_replace_from.bin";
    const char *to = "test_file_replace_to.bin";
    rb_os_file_remove(to);
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(from), "1", 1, NULL));
    RB_EXPECT(rb_os_file_replace(from, to));
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(from), "2", 1, NULL));
    RB_EXPECT(rb_os_file_replace(from, to));
    RB_EXPECT(!test_exists(from));
    rb_file_data data;
    RB_REQUIRE(rb_file_read(rb_string_from_cstr(to), NULL, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), "2");
    rb_file_data_free(&data);
    rb_os_file_remove(to);
}

RB_TEST(file, replacing_a_missing_file_fails_with_enoent) {
    errno = 0;
    RB_EXPECT(!rb_os_file_replace("test_file_no_source.bin", "test_file_no_target.bin"));
    RB_EXPECT_EQ_INT(errno, ENOENT);
    RB_EXPECT(!test_exists("test_file_no_target.bin"));
}

RB_TEST(file, a_regular_file_has_a_size) {
    const char *path = "test_file_size.bin";
    RB_REQUIRE(test_write_pattern(path, 1000));
    FILE *file = rb_os_file_open(path, "rb");
    RB_REQUIRE(file != NULL);
    u64 size = 0;
    RB_EXPECT(rb_os_file_get_size(file, &size));
    RB_EXPECT_EQ_UINT(size, 1000);
    fclose(file);
    rb_os_file_remove(path);
}

RB_TEST(file, the_executable_path_is_this_test) {
    char  path[RB_FILE_PATH_MAX];
    usize length = rb_os_get_executable_path(path, sizeof(path));
    RB_REQUIRE(length > 0);
#if defined(RB_PLATFORM_WINDOWS)
    RB_EXPECT(test_ends_with(rb_string_from_cstr(path), "/bin/reborn_tests.exe"));
#else
    RB_EXPECT(test_ends_with(rb_string_from_cstr(path), "/bin/reborn_tests"));
#endif
}

RB_TEST(file, the_executable_name_has_no_folder_and_no_exe) {
    char exe[RB_FILE_PATH_MAX];
    RB_EXPECT_EQ_STR(rb_file_executable_name(exe), "reborn_tests");
}

RB_TEST(file, a_foreign_argv_passes_through) {
    char   arg0[] = "game";
    char   arg1[] = "--script";
    char   arg2[] = "città.txt";
    char  *argv[] = {arg0, arg1, arg2, NULL};
    int    count = 0;
    char **utf8 = rb_os_args_utf8(3, argv, &count);
    RB_EXPECT(utf8 == argv);
    RB_EXPECT_EQ_INT(count, 3);
    rb_os_args_free(argv, utf8);
}
