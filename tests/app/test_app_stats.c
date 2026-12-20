/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The statistics commands' replies, without a window: only the commands are there. */
#include "rb_test.h"

#include <reborn/core/json.h>
#include <reborn/core/thread.h>

#include "app/app_state.h"

static void do_nothing(void *user) {
    (void)user;
}

/* A thread is listed until it is joined, even when its function has returned. */
RB_TEST(app_stats, threads_of_the_same_name_are_told_by_their_id) {
    static rb_commands commands;
    rb_app             app = {.commands = &commands};
    RB_REQUIRE(rb_commands_init(&commands, rb_heap_allocator()));
    rb_app_stats_commands_add(&app);
    rb_thread *threads[2];
    for (u32 i = 0; i < RB_ARRAY_COUNT(threads); ++i) {
        threads[i] =
            rb_thread_start(&(rb_thread_desc){.name = RB_STRING("worker"), .fn = do_nothing});
        RB_REQUIRE(threads[i] != NULL);
    }

    rb_string reply =
        rb_commands_run(&commands, RB_STRING("thread.stats"), RB_STRING("test"), NULL, &app);
    RB_REQUIRE(reply.data != NULL);
    rb_json_doc         *doc = rb_json_parse(reply, NULL);
    const rb_json_value *result = rb_json_find(rb_json_get_root(doc), RB_STRING("result"));
    const rb_json_value *list = rb_json_find(result, RB_STRING("threads"));
    RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(result, RB_STRING("count")), 0),
                      RB_ARRAY_COUNT(threads));
    RB_EXPECT_EQ_INT(rb_json_get_type(list), RB_JSON_ARRAY);
    RB_EXPECT_EQ_UINT(rb_json_get_count(list), RB_ARRAY_COUNT(threads));
    const rb_json_value *item = rb_json_first(list);
    for (u32 i = 0; i < RB_ARRAY_COUNT(threads); ++i) {
        RB_EXPECT_EQ_UINT(rb_json_get_u32(rb_json_find(item, RB_STRING("id")), 0),
                          rb_thread_get_id(threads[i]));
        RB_EXPECT_EQ_STR(rb_json_get_string(rb_json_find(item, RB_STRING("name")), RB_STRING("")),
                         "worker");
        item = rb_json_next(item);
    }
    rb_json_free(doc);

    for (u32 i = 0; i < RB_ARRAY_COUNT(threads); ++i) {
        rb_thread_join(threads[i]);
    }
    rb_commands_deinit(&commands);
}
