/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The engine's screen commands: what the window shows, as a PNG file an agent
 * can open.
 */
#include <reborn/core/assert.h>
#include <reborn/core/log.h>
#include <reborn/core/memory.h>
#include <reborn/core/thread.h>
#include <reborn/image/image.h>

#include <inttypes.h>
#include <string.h>

#include "app/app_state.h"
#include "core/file/file_internal.h"
#include "core/file/file_writer.h"
#include "image/png_write.h"
#include "renderer/renderer_internal.h"

/* What the reply says of a capture besides its size on the disk. */
typedef struct capture_info {
    rb_string path; /* as given */
    u32       width;
    u32       height;
    u64       frame;
    u64       step;
} capture_info;

static void capture_reply(const capture_info *info, bool ok, usize bytes, rb_command_reply *reply) {
    if (!ok) {
        rb_command_reply_error(reply, "cannot write \"" RB_STRING_FMT "\" (see the log)",
                               RB_STRING_ARG(info->path));
        return;
    }
    RB_LOG_INFO("Screen captured to " RB_STRING_FMT " (%ux%u, %zu bytes) at step %" PRIu64,
                RB_STRING_ARG(info->path), info->width, info->height, bytes, info->step);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, RB_STRING("path"), info->path);
    rb_json_write_u64(json, RB_STRING("width"), info->width);
    rb_json_write_u64(json, RB_STRING("height"), info->height);
    rb_json_write_u64(json, RB_STRING("bytes"), bytes);
    rb_json_write_u64(json, RB_STRING("frame"), info->frame);
    rb_json_write_u64(json, RB_STRING("step"), info->step);
}

/* ============================================================================
 * The file written by a thread
 *
 * Encoding takes several frames. For a connection a thread does it, on a copy
 * of the pixels, and the game goes on; the line is answered when the file is
 * there. A thread for each capture: they are rare, and one at a time.
 * ========================================================================== */

struct rb_app_capture {
    rb_thread   *thread; /* NULL once joined */
    capture_info info;   /* its path in `path` */
    u8   *pixels; /* a copy: the renderer's last until the next capture, a script's perhaps */
    usize pixels_size;
    char  path[RB_COMMAND_LINE_MAX];
    char  full_path[RB_FILE_PATH_MAX];
    /* The thread's answer, read after the join. */
    bool  ok;
    usize bytes;
};

static void capture_run(void *user) {
    rb_app_capture *capture = user;
    rb_image        image = {
        .width = capture->info.width, .height = capture->info.height, .pixels = capture->pixels};
    rb_png_data data;
    if (!rb_png_encode(&image, rb_heap_allocator(), &data)) {
        return;
    }
    capture->ok = rb_file_write_now(capture->full_path, data.bytes, data.size, false);
    capture->bytes = data.size;
    rb_png_data_free(&data, rb_heap_allocator());
}

static void capture_free(rb_app_capture *capture) {
    rb_allocator heap = rb_heap_allocator();
    rb_free(heap, capture->pixels, capture->pixels_size, 1, RB_MEMORY_TAG_IMAGE);
    RB_FREE_TYPE(heap, capture, rb_app_capture, RB_MEMORY_TAG_IMAGE);
}

/*
 * `full_path` is rb_file_write_path's. False: no memory or no thread; whoever
 * asked writes the file itself.
 */
static bool capture_start(rb_app *app, const rb_image *image, const capture_info *info,
                          rb_string full_path) {
    RB_ASSERT(app->capture == NULL && info->path.length <= RB_COMMAND_LINE_MAX);
    rb_allocator    heap = rb_heap_allocator();
    rb_app_capture *capture = RB_ALLOC_TYPE(heap, rb_app_capture, RB_MEMORY_TAG_IMAGE);
    if (capture == NULL) {
        return false;
    }
    capture->info = *info;
    memcpy(capture->path, info->path.data, info->path.length);
    capture->info.path = (rb_string){capture->path, info->path.length};
    capture->pixels_size = (usize)image->width * image->height * 4;
    capture->pixels = rb_alloc_uninit(heap, capture->pixels_size, 1, RB_MEMORY_TAG_IMAGE);
    if (capture->pixels != NULL) {
        memcpy(capture->pixels, image->pixels, capture->pixels_size);
        memcpy(capture->full_path, full_path.data, full_path.length + 1);
        capture->thread = rb_thread_start(
            &(rb_thread_desc){.name = RB_STRING("capture"), .fn = capture_run, .user = capture});
    }
    if (capture->thread == NULL) {
        capture_free(capture);
        return false;
    }
    app->capture = capture;
    return true;
}

static void capture_join(rb_app *app) {
    rb_app_capture *capture = app->capture;
    if (capture != NULL && capture->thread != NULL) {
        rb_thread_join(capture->thread);
        capture->thread = NULL;
        /* As a write of rb_file_write's: rb_file_get_write_state tells it. */
        rb_file_writer_remember(rb_string_from_cstr(capture->full_path), capture->ok);
    }
}

bool rb_app_capture_is_over(const rb_app *app) {
    RB_ASSERT(app != NULL && app->capture != NULL);
    const rb_thread *thread = app->capture->thread;
    return thread == NULL || !rb_thread_get_stats(thread).running;
}

void rb_app_capture_finish(rb_app *app, rb_command_reply *reply) {
    RB_ASSERT(app != NULL && app->capture != NULL && reply != NULL);
    capture_join(app);
    capture_reply(&app->capture->info, app->capture->ok, app->capture->bytes, reply);
    capture_free(app->capture);
    app->capture = NULL;
}

void rb_app_capture_drop(rb_app *app) {
    RB_ASSERT(app != NULL);
    if (app->capture != NULL) {
        capture_join(app);
        capture_free(app->capture);
        app->capture = NULL;
    }
}

/* ============================================================================
 * Commands
 * ========================================================================== */

/*
 * Renders a frame of its own, as `step` runs steps of its own: the image is of
 * the step the command came at, paused or not, and the reply says which. The
 * extra frame reaches the window like any other.
 *
 * A script waits for the file: its lines, and the steps between them, are the
 * same at every run.
 */
static void cmd_screen_capture(void *state, rb_app *app, const rb_command_args *args,
                               rb_command_reply *reply) {
    rb_string path = args->count == 1 ? args->values[0]
                                      : rb_string_format(&app->frame, "screenshot-%" PRIu64 ".png",
                                                         app->frame_count);
    capture_info info = {.path = path, .frame = app->frame_count, .step = app->step_count};
    /* Before the work of a frame and of an image that nothing could be written of. */
    char      full_path_data[RB_FILE_PATH_MAX];
    rb_string full_path = rb_file_write_path(RB_FILE_ROOT_CURRENT, path, full_path_data);
    if (full_path.data == NULL) {
        capture_reply(&info, false, 0, reply);
        return;
    }
    if (!rb_renderer_begin_frame(app->renderer)) {
        rb_command_reply_error(reply, "nothing to capture: the window is minimized or shows "
                                      "nothing (see the log)");
        return;
    }
    if (app->callbacks->render != NULL) {
        /*
         * Alpha 0, not the time since the last step: the same steps always give
         * the same image. A game that interpolates draws the step before.
         */
        app->callbacks->render(state, app, 0.0);
    }
    rb_renderer_capture_frame(app->renderer);
    rb_renderer_end_frame(app->renderer);

    const rb_image *image = rb_renderer_get_captured_image(app->renderer);
    if (image == NULL) {
        rb_command_reply_error(reply, "the capture failed (see the log)");
        return;
    }
    info.width = image->width;
    info.height = image->height;
    if (!app->running_script && capture_start(app, image, &info, full_path)) {
        rb_command_reply_defer(reply);
        return;
    }
    /* A connection's, still being written, may have the same path, so the same temporary file. */
    capture_join(app);
    usize bytes = 0;
    bool  ok = rb_image_write_png(image, path, rb_heap_allocator(), &bytes);
    capture_reply(&info, ok, bytes, reply);
}

static const rb_command_desc APP_SCREEN_COMMANDS[] = {
    {RB_STRING("screen.capture"), RB_STRING("[path]"),
     RB_STRING("render a frame now and save it as PNG (screenshot-<frame>.png)"), 0, 1,
     cmd_screen_capture},
};

void rb_app_screen_commands_add(rb_app *app) {
    rb_app_commands_add(app, APP_SCREEN_COMMANDS, RB_ARRAY_COUNT(APP_SCREEN_COMMANDS));
}
