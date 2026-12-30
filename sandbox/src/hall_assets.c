/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 5.3, the assets: every file the halls have loaded, the images shown, what
 * each takes and how many times it was asked for. R asks for the images and the
 * sounds again: their requests go up, the files and the memory stay. Not for the
 * fonts, which their paths alone do not give. An image with two filters is there
 * twice (T in the quads' hall).
 */
#include "sandbox.h"

#include <reborn/core/log.h>

#define ASSETS_TOP          44.0f
#define ASSETS_WIDTH        (SANDBOX_HALL_WIDTH - 2.0f * SANDBOX_HALL_MARGIN)
#define ASSETS_ROWS_TOP     (ASSETS_TOP + 24.0f)
#define ASSETS_ROW          20.0f
#define ASSETS_ROWS         12u
#define ASSETS_THUMB        19.0f /* its height; a sheet's width follows */
#define ASSETS_THUMB_COLUMN 88.0f /* the room for it: a sheet up to three times as wide as high */
#define ASSETS_HEIGHT       (24.0f + (f32)ASSETS_ROWS * ASSETS_ROW + 2.0f)
#define ASSETS_CELL         104.0f

static sandbox_table assets_table(const sandbox_view *view) {
    sandbox_table table = sandbox_table_make(view->renderer, view->font, SANDBOX_FONT_SIZE);
    table.left = SANDBOX_HALL_MARGIN + ASSETS_THUMB_COLUMN;
    table.top = ASSETS_ROWS_TOP + (ASSETS_THUMB - SANDBOX_FONT_SIZE) * 0.5f;
    table.line = ASSETS_ROW;
    table.column = SANDBOX_HALL_MARGIN + ASSETS_WIDTH - 8.0f - table.left;
    table.cell = ASSETS_CELL;
    return table;
}

/* The whole image, small: a font's is its atlas. A sound has none. */
static void assets_draw_thumb(const sandbox_view *view, rb_texture texture, f32 y) {
    rb_vec2 size = rb_texture_get_size(view->renderer, texture);
    if (size.y == 0.0f) {
        return;
    }
    rb_rect place = {SANDBOX_HALL_MARGIN + 8.0f, y, ASSETS_THUMB * size.x / size.y, ASSETS_THUMB};
    rb_renderer_draw_sprite(
        view->renderer, &(rb_sprite){.rect = place, .texture = texture, .color = SANDBOX_WHITE});
}

static void assets_draw(const sandbox_state *game, const sandbox_view *view) {
    (void)game;
    if (view->font == NULL) {
        return;
    }
    rb_asset_info infos[RB_ASSETS_MAX_COUNT];
    u32 count = rb_assets_get_infos(rb_app_get_assets(view->app), infos, RB_ASSETS_MAX_COUNT);
    sandbox_draw_panel(view->renderer, SANDBOX_HALL_MARGIN, ASSETS_TOP, ASSETS_WIDTH,
                       ASSETS_HEIGHT);
    sandbox_table table = assets_table(view);
    /* The titles, a row of the same columns that starts above the images. */
    sandbox_table titles = table;
    titles.left = SANDBOX_HALL_MARGIN + 8.0f;
    titles.column += table.left - titles.left;
    titles.top = ASSETS_TOP + 8.0f;
    titles.label = table.title;
    titles.value.color = table.title.color;
    sandbox_table_row(&titles, 0, RB_STRING("FILES LOADED"), RB_STRING("KIND"), RB_STRING("MEMORY"),
                      RB_STRING("ASKED FOR"));

    u64 bytes = 0;
    u32 requests = 0;
    for (u32 i = 0; i < count; ++i) {
        const rb_asset_info *info = &infos[i];
        bytes += info->bytes;
        requests += info->requests;
        if (i >= ASSETS_ROWS) {
            continue; /* in the totals all the same */
        }
        rb_string kind = rb_asset_kind_name(info->kind);
        if (info->kind == RB_ASSET_TEXTURE) {
            assets_draw_thumb(view, info->texture, ASSETS_ROWS_TOP + (f32)i * ASSETS_ROW);
            kind = info->filter == RB_TEXTURE_FILTER_LINEAR ? RB_STRING("image, linear")
                                                            : RB_STRING("image, nearest");
        } else if (info->kind == RB_ASSET_FONT) {
            assets_draw_thumb(view, rb_font_get_atlas(info->font),
                              ASSETS_ROWS_TOP + (f32)i * ASSETS_ROW);
        }
        sandbox_table_row(&table, i, info->path, kind,
                          rb_string_format(view->frame, "%.0f KiB", (f64)info->bytes / 1024.0),
                          rb_string_format(view->frame, "%u", info->requests));
    }

    rb_text_style total = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
    f32           y = ASSETS_TOP + ASSETS_HEIGHT + 8.0f;
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN, y, &total,
                 rb_string_format(view->frame, "%u loaded, %.0f KiB, asked for %u times", count,
                                  (f64)bytes / 1024.0, requests));
    rb_text_style hint = table.label;
    hint.align_x = RB_TEXT_ALIGN_RIGHT;
    rb_text_draw(view->renderer, SANDBOX_HALL_MARGIN + ASSETS_WIDTH, y, &hint,
                 RB_STRING("R: only the requests go up"));
}

static void assets_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)game;
    if (key != RB_KEY_R) {
        return;
    }
    rb_assets    *assets = rb_app_get_assets(app);
    rb_asset_info infos[RB_ASSETS_MAX_COUNT];
    u32           count = rb_assets_get_infos(assets, infos, RB_ASSETS_MAX_COUNT);
    u32           asked = 0;
    for (u32 i = 0; i < count; ++i) {
        if (infos[i].kind == RB_ASSET_TEXTURE) {
            rb_assets_load_texture(assets, infos[i].path,
                                   &(rb_asset_texture_desc){.filter = infos[i].filter});
            ++asked;
        } else if (infos[i].kind == RB_ASSET_SOUND) {
            rb_assets_load_sound(assets, infos[i].path, NULL);
            ++asked;
        }
    }
    RB_LOG_INFO("Assets: %u asked for again (R)", asked);
}

const sandbox_hall SANDBOX_HALL_ASSETS = {
    .name = RB_STRING("assets"),
    .title = RB_STRING("ASSETS"),
    .keys = RB_STRING("R ask again"),
    .draw = assets_draw,
    .key = assets_key,
};
