/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * A running application driven from its connection: the client is the test's
 * render callback, which goes on in a pause too. As test_app_run.c, each run
 * opens the main window; what a capture shows is a picture of the test's, as
 * the null renderer has none.
 */
#include "rb_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <reborn/app/app.h>
#include <reborn/core/clock.h>
#include <reborn/core/file.h>
#include <reborn/core/memory.h>
#include <reborn/core/thread.h>
#include <reborn/image/image.h>

#include "app/app_state.h"
#include "core/os/os_socket.h"
#include "renderer/renderer_state.h"

/* ============================================================================
 * The client
 * ========================================================================== */

/* No run lasts so long: a reply that never comes fails its test instead of hanging it. */
#define CLIENT_PATIENCE_S 20.0

typedef struct client_state {
    const char *lines;          /* sent as the run starts */
    usize       lines_size;     /* 0: as long as a C string */
    u32         wanted;         /* the replies that end the run */
    u32         leave_at_frame; /* 0: never. It leaves without its replies, and another comes */
    const char *next_lines;     /* what the other sends */
    bool        quit_during_capture;

    u32          captures; /* frames copied for one */
    rb_os_socket socket;
    u64          start;
    u32          frames;
    bool         timed_out;
    char         replies[8192];
    usize        length;
    u32          count;
} client_state;

static client_state g_client;

static u8 g_picture[64 * 48 * 4];

static void picture_capture_frame(void *state) {
    (void)state;
    ++g_client.captures;
}

static const rb_image *picture_get_captured_image(const void *state) {
    static const rb_image image = {.width = 64, .height = 48, .pixels = g_picture};
    (void)state;
    return &image;
}

static bool client_configure(rb_app_config *config) {
    config->window.title = RB_STRING("reborn_tests");
    config->window.width = 320;
    config->window.height = 200;
    config->update_rate = 1000;
    config->max_fps = RB_APP_FPS_UNCAPPED;
    config->renderer.backend = RB_STRING("null");
    return true;
}

static void client_connect(const rb_app *app, const char *lines, usize size) {
    g_client.socket = rb_os_socket_connect(app->server.port);
    RB_EXPECT(g_client.socket != RB_OS_SOCKET_INVALID);
    RB_EXPECT(rb_os_socket_send_all(g_client.socket, lines, size, 1000));
}

static bool client_init(void *state, rb_app *app) {
    (void)state;
    /* The null renderer with a picture to capture: this run's alone, as the renderer is. */
    static rb_renderer_backend backend;
    backend = *app->renderer->backend;
    backend.capture_frame = picture_capture_frame;
    backend.get_captured_image = picture_get_captured_image;
    app->renderer->backend = &backend;
    for (usize i = 0; i < sizeof(g_picture); ++i) {
        g_picture[i] = i % 4 == 3 ? 255 : (u8)(i * 7);
    }
    g_client.start = rb_time_now();
    client_connect(app, g_client.lines,
                   g_client.lines_size > 0 ? g_client.lines_size : strlen(g_client.lines));
    return true;
}

static void client_update(void *state, rb_app *app, f64 dt) {
    (void)state;
    (void)app;
    (void)dt;
}

static void client_render(void *state, rb_app *app, f64 alpha) {
    (void)state;
    (void)alpha;
    ++g_client.frames;
    if (g_client.quit_during_capture && app->capture != NULL) {
        rb_app_quit(app);
    }
    if (g_client.leave_at_frame != 0 && g_client.frames == g_client.leave_at_frame) {
        rb_os_socket_close(g_client.socket);
        client_connect(app, g_client.next_lines, strlen(g_client.next_lines));
    }
    usize received = 0;
    usize room = sizeof(g_client.replies) - 1 - g_client.length;
    /* The client's socket blocks: read only when something is there. */
    if (rb_os_socket_wait_readable(g_client.socket, 0) &&
        rb_os_socket_receive(g_client.socket, g_client.replies + g_client.length, room,
                             &received) == RB_OS_SOCKET_OK) {
        for (usize i = 0; i < received; ++i) {
            g_client.count += g_client.replies[g_client.length + i] == '\n';
        }
        g_client.length += received;
    }
    g_client.timed_out = rb_time_to_seconds(rb_time_now() - g_client.start) > CLIENT_PATIENCE_S;
    if (g_client.timed_out || (g_client.wanted > 0 && g_client.count >= g_client.wanted)) {
        rb_app_quit(app);
    }
}

static const rb_app_callbacks CLIENT_CALLBACKS = {
    .configure = client_configure,
    .init = client_init,
    .update = client_update,
    .render = client_render,
};

/* With a script beside the connection; NULL: none. The file is named after the test, as its run. */
static void client_run(const char *name, const char *script) {
    RB_REQUIRE(rb_os_socket_startup());
    char path[128];
    snprintf(path, sizeof(path), "test_app_connection_%s.txt", name);
    if (script != NULL) {
        RB_EXPECT(rb_file_write(rb_string_from_cstr(path), script, strlen(script), NULL));
    }
    char *argv[] = {"reborn_tests", "--listen", "0", "--script", path};
    RB_EXPECT_EQ_INT(rb_app_run(&CLIENT_CALLBACKS, script != NULL ? 5 : 3, argv), 0);
    rb_os_socket_close(g_client.socket);
    rb_os_socket_shutdown();
    remove(path);
    RB_EXPECT(!g_client.timed_out);
    RB_EXPECT_EQ_UINT(rb_thread_get_count(), 0);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_IMAGE).live_blocks, 0);
}

/* The reply at `index`, without its '\n'; empty past the last. */
static rb_string client_reply(u32 index) {
    const char *at = g_client.replies;
    for (;; --index) {
        const char *end = strchr(at, '\n');
        if (end == NULL) {
            return RB_STRING("");
        }
        if (index == 0) {
            return (rb_string){at, (usize)(end - at)};
        }
        at = end + 1;
    }
}

static u64 reply_step(u32 index) {
    const char *at = strstr(client_reply(index).data, "\"step\":");
    return at != NULL ? strtoull(at + strlen("\"step\":"), NULL, 10) : 0;
}

/* ============================================================================
 * wait
 * ========================================================================== */

RB_TEST(app_connection, wait_replies_when_it_is_over_and_the_next_line_runs_then) {
    g_client = (client_state){.lines = "status\nwait 25\nstatus\n", .wanted = 3};
    client_run("wait", NULL);
    RB_EXPECT(rb_test_contains(client_reply(1), "{\"id\":2,\"ok\":true,\"from\":\"socket\","
                                                "\"line\":\"wait 25\",\"result\":{\"step\":"));
    RB_EXPECT(reply_step(1) >= reply_step(0) + 25);
    RB_EXPECT(rb_test_contains(client_reply(2), "\"line\":\"status\""));
    RB_EXPECT(reply_step(2) >= reply_step(1));
}

RB_TEST(app_connection, wait_has_a_limit_and_wants_the_game_to_go_on) {
    g_client = (client_state){.lines = "wait 1801\npause\nwait 5\nwait 0\n", .wanted = 4};
    client_run("limits", NULL);
    RB_EXPECT(rb_test_contains(client_reply(0), "at most 1800 steps from a connection"));
    RB_EXPECT(rb_test_contains(client_reply(2), "paused: the wait would never end"));
    RB_EXPECT(rb_test_contains(client_reply(3), "\"ok\":true"));
}

/* The script goes on while the connection waits, and what it does is seen by both. */
RB_TEST(app_connection, a_pause_ends_the_wait_with_an_error) {
    g_client = (client_state){.lines = "wait 1800\nstatus\n", .wanted = 2};
    client_run("pause", "wait 30\npause\n");
    RB_EXPECT(rb_test_contains(client_reply(0), "\"line\":\"wait 1800\",\"error\":\"paused at "));
    RB_EXPECT(rb_test_contains(client_reply(1), "\"paused\":true"));
}

RB_TEST(app_connection, a_client_that_leaves_ends_its_wait) {
    g_client = (client_state){
        .lines = "wait 1800\nstatus\n", .leave_at_frame = 5, .next_lines = "help wait\n"};
    g_client.wanted = 1;
    client_run("leaves", NULL);
    /* Its other lines are gone with it, and it is not answered: the ids go on. */
    RB_EXPECT(rb_test_contains(client_reply(0), "{\"id\":2,\"ok\":true"));
    RB_EXPECT(rb_test_contains(client_reply(0), "\"name\":\"wait\""));
}

/* ============================================================================
 * screen.capture
 * ========================================================================== */

/* Whether the file holds the test's picture; it is then removed. */
static bool picture_is_in(const char *path) {
    rb_image_data loaded;
    bool          same = rb_image_load(rb_string_from_cstr(path), NULL, &loaded) &&
                         loaded.image.width == 64 && loaded.image.height == 48 &&
                         memcmp(loaded.image.pixels, g_picture, sizeof(g_picture)) == 0;
    rb_image_data_free(&loaded);
    remove(path);
    return same;
}

RB_TEST(app_connection, a_capture_is_answered_once_its_file_is_there) {
    g_client = (client_state){
        .lines = "screen.capture test_connection_capture.png\nstatus\n"
                 "screen.capture no/such/folder/a.png\nstatus\n",
        .wanted = 4,
    };
    client_run("capture", NULL);
    RB_EXPECT(rb_test_contains(client_reply(0),
                               "\"result\":{\"path\":\"test_connection_capture.png\",\"width\":64,"
                               "\"height\":48,\"bytes\":"));
    RB_EXPECT(rb_test_contains(client_reply(1), "\"line\":\"status\""));
    RB_EXPECT(rb_test_contains(client_reply(2), "cannot write \\\"no/such/folder/a.png\\\""));
    RB_EXPECT(rb_test_contains(client_reply(3), "\"line\":\"status\""));
    RB_EXPECT(picture_is_in("test_connection_capture.png"));
}

/* A missing folder is found while writing; a path no file can have, before drawing anything. */
RB_TEST(app_connection, a_capture_with_an_impossible_path_is_refused_at_once) {
    static const char lines[] = "screen.capture a\0b.png\nstatus\n";
    g_client = (client_state){.lines = lines, .lines_size = sizeof(lines) - 1, .wanted = 2};
    client_run("path", NULL);
    RB_EXPECT(rb_test_contains(client_reply(0), "\"error\":\"cannot write "));
    RB_EXPECT(rb_test_contains(client_reply(1), "\"line\":\"status\""));
    RB_EXPECT_EQ_UINT(g_client.captures, 0);
}

/* Nobody is told, but the file was asked for. */
RB_TEST(app_connection, a_run_that_ends_during_a_capture_writes_it) {
    g_client = (client_state){.lines = "screen.capture test_connection_quit.png\n",
                              .quit_during_capture = true};
    client_run("quit", NULL);
    RB_EXPECT_EQ_UINT(g_client.count, 0);
    RB_EXPECT(picture_is_in("test_connection_quit.png"));
}
