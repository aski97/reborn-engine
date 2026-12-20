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
#include <reborn/image/image.h>

#include <inttypes.h>

#include "app/app_state.h"
#include "renderer/renderer_internal.h"

/*
 * Renders a frame of its own, as `step` runs steps of its own: the image is
 * there when the command replies, paused or not, and the reply can say at which
 * step. The extra frame reaches the window like any other.
 */
static void cmd_screen_capture(void *state, rb_app *app, const rb_command_args *args,
                               rb_command_reply *reply) {
    rb_string path = args->count == 1 ? args->values[0]
                                      : rb_string_format(&app->frame, "screenshot-%" PRIu64 ".png",
                                                         app->frame_count);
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
    usize bytes = 0;
    if (!rb_image_write_png(image, path, rb_heap_allocator(), &bytes)) {
        rb_command_reply_error(reply, "cannot write \"" RB_STRING_FMT "\" (see the log)",
                               RB_STRING_ARG(path));
        return;
    }
    RB_LOG_INFO("Screen captured to " RB_STRING_FMT " (%ux%u, %zu bytes) at step %" PRIu64,
                RB_STRING_ARG(path), image->width, image->height, bytes, app->step_count);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, RB_STRING("path"), path);
    rb_json_write_u64(json, RB_STRING("width"), image->width);
    rb_json_write_u64(json, RB_STRING("height"), image->height);
    rb_json_write_u64(json, RB_STRING("bytes"), bytes);
    rb_json_write_u64(json, RB_STRING("frame"), app->frame_count);
    rb_json_write_u64(json, RB_STRING("step"), app->step_count);
}

static const rb_command_desc APP_SCREEN_COMMANDS[] = {
    {RB_STRING("screen.capture"), RB_STRING("[path]"),
     RB_STRING("render a frame now and save it as PNG (screenshot-<frame>.png)"), 0, 1,
     cmd_screen_capture},
};

void rb_app_screen_commands_add(rb_app *app) {
    rb_app_commands_add(app, APP_SCREEN_COMMANDS, RB_ARRAY_COUNT(APP_SCREEN_COMMANDS));
}
