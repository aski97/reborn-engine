/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Files written in the background: their order, what is waited for, what fails. */
#include "rb_test.h"

#include <reborn/core/clock.h>
#include <reborn/core/file.h>
#include <reborn/core/log.h>
#include <reborn/core/thread.h>

#include <stdio.h>
#include <string.h>

#include "core/file/file_internal.h"
#include "core/file/file_writer.h"
#include "core/os/os_file.h"
#include "core/os/os_semaphore.h"
#include "folders.h"

static const rb_file_write_desc TEST_BACKGROUND = {.background = true};

/* What the file holds now, "?" when there is none: rb_file_read would wait for the writer. */
static const char *test_on_disk(const char *path) {
    static char text[64];
    FILE       *file = rb_os_file_open(path, "rb");
    if (file == NULL) {
        return "?";
    }
    text[fread(text, 1, sizeof(text) - 1, file)] = '\0';
    fclose(file);
    return text;
}

RB_TEST(file_writer, the_bytes_are_copied_by_the_call) {
    const char *path = "test_file_writer_copy.txt";
    char        text[] = "before";
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), text, 6, &TEST_BACKGROUND));
    memcpy(text, "after!", 6);
    rb_file_writer_wait();
    RB_EXPECT_EQ_STR(test_on_disk(path), "before");
    rb_file_writer_stop();
    rb_os_file_remove(path);
}

/* More files than the queue holds: the call waits for a place, none is lost. */
RB_TEST(file_writer, the_last_of_many_writes_stays_and_a_read_finds_it) {
    rb_string path = RB_STRING("test_file_writer_many.txt");
    char      text[16];
    for (u32 i = 0; i < 3 * RB_FILE_WRITER_CAPACITY; ++i) {
        int length = snprintf(text, sizeof(text), "%u", i);
        RB_REQUIRE(rb_file_write(path, text, (usize)length, &TEST_BACKGROUND));
    }
    rb_file_data data;
    RB_REQUIRE(rb_file_read(path, NULL, &data));
    RB_EXPECT_EQ_STR(rb_file_data_get_text(&data), text);
    rb_file_data_free(&data);
    rb_file_writer_stop();
    rb_os_file_remove(path.data);
}

RB_TEST(file_writer, a_plain_write_comes_after_those_in_the_background) {
    const char *path = "test_file_writer_order.txt";
    for (u32 i = 0; i < 4; ++i) {
        RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "older", 5, &TEST_BACKGROUND));
    }
    RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "newer", 5, NULL));
    rb_file_writer_stop();
    RB_EXPECT_EQ_STR(test_on_disk(path), "newer");
    rb_os_file_remove(path);
}

RB_TEST(file_writer, a_save_creates_its_folders_and_an_empty_file_is_written) {
    RB_REQUIRE(rb_test_remove_folders("test_file_writer_saves/slot"));
    RB_REQUIRE(rb_file_set_saves_dir(RB_STRING("test_file_writer_saves")));
    rb_file_write_desc save = {.root = RB_FILE_ROOT_SAVES, .background = true};
    RB_REQUIRE(rb_file_write(RB_STRING("slot/save.txt"), "42", 2, &save));
    RB_REQUIRE(rb_file_write(RB_STRING("slot/empty.txt"), NULL, 0, &save));
    rb_file_writer_stop();
    RB_EXPECT_EQ_STR(test_on_disk("test_file_writer_saves/slot/save.txt"), "42");
    RB_EXPECT_EQ_STR(test_on_disk("test_file_writer_saves/slot/empty.txt"), "");
    rb_os_file_remove("test_file_writer_saves/slot/save.txt");
    rb_os_file_remove("test_file_writer_saves/slot/empty.txt");
    rb_test_remove_folders("test_file_writer_saves/slot");
}

/* The errors logged by the writer's thread, and the last one. */
typedef struct error_log {
    u32  count;
    char thread[RB_THREAD_NAME_MAX];
    char message[RB_LOG_MESSAGE_MAX];
} error_log;

static void capture_errors(const rb_log_record *record, void *user) {
    error_log *log = user;
    if (record->level == RB_LOG_LEVEL_ERROR && record->thread.data != NULL) {
        ++log->count;
        snprintf(log->thread, sizeof(log->thread), RB_STRING_FMT, RB_STRING_ARG(record->thread));
        snprintf(log->message, sizeof(log->message), RB_STRING_FMT, RB_STRING_ARG(record->message));
    }
}

RB_TEST(file_writer, what_the_disk_refuses_is_logged_and_the_next_file_written) {
    const char *path = "test_file_writer_next.txt";
    error_log   log = {0};
    RB_REQUIRE(rb_log_add_sink(capture_errors, &log, RB_LOG_LEVEL_ERROR));
    /* Accepted: that the folder is missing is found by the thread. */
    RB_EXPECT(rb_file_write(RB_STRING("no_such_dir/x.txt"), "x", 1, &TEST_BACKGROUND));
    RB_EXPECT(rb_file_write(rb_string_from_cstr(path), "next", 4, &TEST_BACKGROUND));
    rb_file_writer_stop();
    rb_log_remove_sink(capture_errors, &log);
    RB_EXPECT_EQ_UINT(log.count, 1);
    RB_EXPECT_EQ_STR(log.thread, "files");
    RB_EXPECT(strstr(log.message, "no_such_dir/x.txt") != NULL);
    RB_EXPECT_EQ_STR(test_on_disk(path), "next");
    rb_os_file_remove(path);
}

/* Far more than its log queue holds, with no frame to drain it: the log is where they are told. */
RB_TEST(file_writer, every_failure_of_many_is_logged) {
    error_log log = {0};
    RB_REQUIRE(rb_log_add_sink(capture_errors, &log, RB_LOG_LEVEL_ERROR));
    u32 count = 8 * RB_FILE_WRITER_CAPACITY;
    for (u32 i = 0; i < count; ++i) {
        RB_EXPECT(rb_file_write(RB_STRING("no_such_dir/x.txt"), "x", 1, &TEST_BACKGROUND));
    }
    rb_file_writer_stop();
    rb_log_remove_sink(capture_errors, &log);
    RB_EXPECT_EQ_UINT(log.count, count);
}

/* What is asked, once the disk has answered. */
static rb_file_write_state state_at_last(rb_string path) {
    rb_file_writer_wait();
    return rb_file_get_write_state(path, RB_FILE_ROOT_CURRENT);
}

/* A folder that is not there yet stands for a disk that refuses, then takes the file. */
RB_TEST(file_writer, a_failure_is_told_until_the_file_is_written) {
    const rb_string path = RB_STRING("test_file_writer_later/x.txt");
    const rb_string other = RB_STRING("test_file_writer_other.txt");
    RB_REQUIRE(rb_test_remove_folders("test_file_writer_later"));
    RB_EXPECT(rb_file_get_write_state(path, RB_FILE_ROOT_CURRENT) == RB_FILE_WRITE_DONE);
    RB_EXPECT(rb_file_write(path, "x", 1, &TEST_BACKGROUND));
    RB_EXPECT(rb_file_write(other, "x", 1, &TEST_BACKGROUND));
    RB_EXPECT(state_at_last(path) == RB_FILE_WRITE_FAILED);
    RB_EXPECT(state_at_last(other) == RB_FILE_WRITE_DONE);
    /* The end of the thread forgets nothing. */
    rb_file_writer_stop();
    RB_EXPECT(state_at_last(path) == RB_FILE_WRITE_FAILED);
    rb_os_dir_create("test_file_writer_later");
    RB_EXPECT(rb_file_write(path, "x", 1, &TEST_BACKGROUND));
    RB_EXPECT(state_at_last(path) == RB_FILE_WRITE_DONE);
    rb_file_writer_stop();
    rb_os_file_remove(path.data);
    rb_os_file_remove(other.data);
    rb_test_remove_folders("test_file_writer_later");
}

RB_TEST(file_writer, a_plain_write_has_a_state_too) {
    const rb_string path = RB_STRING("no_such_dir/plain.txt");
    RB_EXPECT(!rb_file_write(path, "x", 1, NULL));
    RB_EXPECT(rb_file_get_write_state(path, RB_FILE_ROOT_CURRENT) == RB_FILE_WRITE_FAILED);
    RB_EXPECT(rb_file_get_write_state(RB_STRING("/absolute"), RB_FILE_ROOT_SAVES) ==
              RB_FILE_WRITE_DONE);
}

/* It may be over before the first question: then WAITING is never seen, but it always ends. */
RB_TEST(file_writer, asking_does_not_wait_and_the_answer_comes) {
    const rb_string path = RB_STRING("no_such_dir/asked.txt");
    RB_EXPECT(rb_file_write(path, "x", 1, &TEST_BACKGROUND));
    u64                 start = rb_time_now();
    rb_file_write_state state = RB_FILE_WRITE_WAITING;
    while (state == RB_FILE_WRITE_WAITING && rb_time_now() - start < 10 * RB_NS_PER_S) {
        state = rb_file_get_write_state(path, RB_FILE_ROOT_CURRENT);
    }
    RB_EXPECT(state == RB_FILE_WRITE_FAILED);
    rb_file_writer_stop();
}

/* A full disk refuses every file: the latest are remembered. */
RB_TEST(file_writer, of_many_files_that_failed_the_latest_are_told) {
    char path[64];
    for (u32 i = 0; i <= RB_FILE_WRITER_FAILURES; ++i) {
        int length = snprintf(path, sizeof(path), "no_such_dir/%u.txt", i);
        rb_file_write((rb_string){path, (usize)length}, "x", 1, &TEST_BACKGROUND);
    }
    RB_EXPECT(state_at_last(RB_STRING("no_such_dir/0.txt")) == RB_FILE_WRITE_DONE);
    RB_EXPECT(state_at_last(RB_STRING("no_such_dir/1.txt")) == RB_FILE_WRITE_FAILED);
    RB_EXPECT(state_at_last(rb_string_from_cstr(path)) == RB_FILE_WRITE_FAILED);
    rb_file_writer_stop();
}

RB_TEST(file_writer, a_wrong_path_fails_at_once_and_starts_no_thread) {
    rb_file_write_desc save = {.root = RB_FILE_ROOT_SAVES, .background = true};
    RB_EXPECT(!rb_file_write(RB_STRING("/absolute.txt"), "x", 1, &save));
    RB_EXPECT(!rb_file_write(RB_STRING("zero\0.txt"), "x", 1, &TEST_BACKGROUND));
    static char longer[RB_FILE_PATH_MAX];
    memset(longer, 'a', sizeof(longer));
    /* It fits alone, not with the temporary file's ".tmp". */
    rb_string path = {longer, RB_FILE_PATH_MAX - 2};
    RB_EXPECT(!rb_file_write(path, "x", 1, &TEST_BACKGROUND));
    RB_EXPECT_EQ_UINT(rb_thread_get_count(), 0);
}

RB_TEST(file_writer, stop_gives_everything_back_and_a_later_write_starts_again) {
    const char *path = "test_file_writer_again.txt";
    rb_file_writer_stop(); /* never started: nothing to do */
    for (u32 i = 0; i < 2; ++i) {
        RB_REQUIRE(rb_file_write(rb_string_from_cstr(path), "x", 1, &TEST_BACKGROUND));
        RB_EXPECT_EQ_UINT(rb_thread_get_count(), 1);
        rb_file_writer_stop();
        RB_EXPECT_EQ_UINT(rb_thread_get_count(), 0);
        RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_FILE).live_blocks, 0);
        RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_THREAD).live_blocks, 0);
    }
    rb_os_file_remove(path);
}

static void wait_run(void *user) {
    rb_os_semaphore_wait(user);
}

/* Every thread the engine allows is taken: the file is written by the call itself. */
RB_TEST(file_writer, without_a_thread_the_call_writes_the_file) {
    const char     *path = "test_file_writer_no_thread.txt";
    rb_os_semaphore leave;
    RB_REQUIRE(rb_os_semaphore_init(&leave));
    rb_thread *threads[RB_THREAD_MAX_COUNT];
    for (u32 i = 0; i < RB_THREAD_MAX_COUNT; ++i) {
        threads[i] = rb_thread_start(&(rb_thread_desc){
            .name = RB_STRING("busy"), .fn = wait_run, .user = &leave, .log_capacity = 1});
        RB_REQUIRE(threads[i] != NULL);
    }
    RB_EXPECT(rb_file_write(rb_string_from_cstr(path), "here", 4, &TEST_BACKGROUND));
    RB_EXPECT_EQ_STR(test_on_disk(path), "here");
    for (u32 i = 0; i < RB_THREAD_MAX_COUNT; ++i) {
        rb_os_semaphore_post(&leave);
    }
    for (u32 i = 0; i < RB_THREAD_MAX_COUNT; ++i) {
        rb_thread_join(threads[i]);
    }
    rb_os_semaphore_deinit(&leave);
    rb_os_file_remove(path);
}
