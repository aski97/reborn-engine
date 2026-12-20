/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * reborn_replay_check <reference folder> <results folder> <file>...
 *
 * Compares each file of a replayed session with its reference, run by
 * cmake/RebornReplay.cmake. Exit code: 0 all the same, 1 some differ, 2 a file
 * cannot be read or the arguments are wrong.
 */
#include <reborn/core/file.h>

#include <stdio.h>
#include <string.h>

#include "replay_compare.h"

static bool read_from(const char *folder, const char *name, rb_file_data *out) {
    char path[1024];
    int  length = snprintf(path, sizeof(path), "%s/%s", folder, name);
    return length > 0 && (usize)length < sizeof(path) &&
           rb_file_read((rb_string){path, (usize)length}, NULL, out);
}

static bool ends_with(const char *name, const char *end) {
    usize length = strlen(name);
    usize end_length = strlen(end);
    return length >= end_length && strcmp(name + length - end_length, end) == 0;
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s <reference folder> <results folder> <file>...\n", argv[0]);
        return 2;
    }
    static rb_replay_report report;
    for (int i = 3; i < argc; ++i) {
        const char  *name = argv[i];
        rb_file_data expected = {0};
        rb_file_data actual = {0};
        if (!read_from(argv[1], name, &expected) || !read_from(argv[2], name, &actual)) {
            return 2;
        }
        rb_string expected_text = rb_file_data_get_text(&expected);
        rb_string actual_text = rb_file_data_get_text(&actual);
        if (ends_with(name, ".jsonl")) {
            rb_replay_compare_replies(name, expected_text, actual_text, &report);
        } else if (ends_with(name, ".json")) {
            rb_replay_compare_json(name, expected_text, actual_text, &report);
        } else if (ends_with(name, ".png")) {
            rb_replay_compare_images(name, expected.bytes, expected.size, actual.bytes, actual.size,
                                     &report);
        } else {
            fprintf(stderr, "%s: no comparison for this kind of file\n", name);
            return 2;
        }
        rb_file_data_free(&expected);
        rb_file_data_free(&actual);
    }
    fputs(report.text, stdout);
    if (report.differences > RB_REPLAY_REPORTED_MAX) {
        printf("... and %u more\n", report.differences - RB_REPLAY_REPORTED_MAX);
    }
    return report.differences > 0 ? 1 : 0;
}
