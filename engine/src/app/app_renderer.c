/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The engine's renderer commands: what the renderer runs on (ADR 0025) and
 * the vsync asked for while running (ADR 0039).
 */
#include <reborn/core/assert.h>
#include <reborn/renderer/renderer.h>

#include "app/app_state.h"

static void cmd_renderer_info(void *state, rb_app *app, const rb_command_args *args,
                              rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_renderer_info info = rb_renderer_get_info(app->renderer);
    rb_json_writer  *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, "backend", info.backend);
    rb_json_write_object_begin(json, "gpu");
    rb_json_write_string(json, "name", info.gpu_name);
    rb_json_write_string(json, "type", info.gpu_type);
    rb_json_write_object_end(json);
    rb_json_write_string(json, "present_mode", info.present_mode);
    rb_json_write_string(json, "vsync", rb_vsync_name(info.vsync));
    rb_json_write_object_begin(json, "swapchain");
    rb_json_write_u64(json, "width", info.width);
    rb_json_write_u64(json, "height", info.height);
    rb_json_write_u64(json, "images", info.image_count);
    rb_json_write_object_end(json);
    rb_renderer_validation_stats validation = rb_renderer_get_validation_stats(app->renderer);
    rb_json_write_object_begin(json, "validation");
    rb_json_write_bool(json, "enabled", validation.enabled);
    rb_json_write_u64(json, "errors", validation.errors);
    rb_json_write_u64(json, "warnings", validation.warnings);
    rb_json_write_object_end(json);
}

/*
 * The present mode in the reply is the swapchain's now: after a change it is
 * still the old one, since the swapchain is built again when the next frame
 * begins (renderer.info then shows the new one).
 */
static void cmd_renderer_vsync(void *state, rb_app *app, const rb_command_args *args,
                               rb_command_reply *reply) {
    (void)state;
    if (args->count == 1) {
        /* From rb_vsync_name: the words the command takes are the ones it replies. */
        const char *names[RB_VSYNC_COUNT];
        for (u32 v = 0; v < RB_VSYNC_COUNT; ++v) {
            names[v] = rb_vsync_name((rb_vsync)v);
        }
        u32 vsync;
        if (!rb_command_arg_choice(args, 0, names, RB_VSYNC_COUNT, &vsync, reply)) {
            return;
        }
        rb_renderer_set_vsync(app->renderer, (rb_vsync)vsync);
    }
    rb_renderer_info info = rb_renderer_get_info(app->renderer);
    rb_json_writer  *json = rb_command_reply_get_json(reply);
    rb_json_write_string(json, "vsync", rb_vsync_name(info.vsync));
    rb_json_write_string(json, "present_mode", info.present_mode);
}

static const rb_command_desc APP_RENDERER_COMMANDS[] = {
    {"renderer.info", NULL, "backend, GPU, present mode, vsync, swapchain, validation counts", 0, 0,
     cmd_renderer_info},
    {"renderer.vsync", "[on|off]",
     "the vsync asked for, changed with an argument; the swapchain follows at the next frame", 0, 1,
     cmd_renderer_vsync},
};

void rb_app_renderer_commands_add(rb_app *app) {
    rb_app_commands_add(app, APP_RENDERER_COMMANDS, RB_ARRAY_COUNT(APP_RENDERER_COMMANDS));
}
