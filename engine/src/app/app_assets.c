/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* The engine's asset command: which files are loaded, and what they take. */
#include <reborn/asset/assets.h>

#include "app/app_state.h"

static void cmd_assets_list(void *state, rb_app *app, const rb_command_args *args,
                            rb_command_reply *reply) {
    (void)state;
    (void)args;
    rb_asset_info   infos[RB_ASSETS_MAX_COUNT];
    u32             count = rb_assets_get_infos(app->assets, infos, RB_ASSETS_MAX_COUNT);
    rb_json_writer *json = rb_command_reply_get_json(reply);
    rb_json_write_u64(json, RB_STRING("count"), count);
    rb_json_write_array_begin(json, RB_STRING("assets"));
    for (u32 i = 0; i < count; ++i) {
        const rb_asset_info *info = &infos[i];
        rb_json_write_object_begin(json, RB_STRING_NONE);
        rb_json_write_string(json, RB_STRING("path"), info->path);
        rb_json_write_string(json, RB_STRING("kind"), rb_asset_kind_name(info->kind));
        if (info->kind == RB_ASSET_KIND_TEXTURE) {
            rb_json_write_string(json, RB_STRING("filter"),
                                 info->filter == RB_TEXTURE_FILTER_LINEAR ? RB_STRING("linear")
                                                                          : RB_STRING("nearest"));
        }
        rb_json_write_u64(json, RB_STRING("bytes"), info->bytes);
        rb_json_write_u64(json, RB_STRING("requests"), info->requests);
        rb_json_write_object_end(json);
    }
    rb_json_write_array_end(json);
}

static const rb_command_desc APP_ASSET_COMMANDS[] = {
    {RB_STRING("assets.list"), RB_STRING_NONE,
     RB_STRING("the game's files loaded: path, kind, filter of an image, bytes, times asked for"),
     0, 0, cmd_assets_list},
};

void rb_app_asset_commands_add(rb_app *app) {
    rb_app_commands_add(app, APP_ASSET_COMMANDS, RB_ARRAY_COUNT(APP_ASSET_COMMANDS));
}
