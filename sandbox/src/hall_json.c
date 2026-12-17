/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 5.7, JSON (ADR 0047): two documents read from the asset folder. The
 * first is walked value by value, as a game reads a level: each key, its
 * type and its value, containers indented. The second has a mistake: the
 * reader refuses it and says where, which the hall marks on its text.
 */
#include "sandbox.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* In sandbox/assets/, copied next to the executable by reborn_add_assets (ADR 0032). */
#define JSON_LEVEL  "level.json"
#define JSON_BROKEN "broken.json"
#define JSON_MAX    RB_KIB(4) /* a sample for a hall: more is a mistake */

/* Appends to the tree's text; what does not fit is dropped. */
static void json_append(sandbox_json *json, const char *fmt, ...) RB_PRINTF_FORMAT(2, 3);
static void json_append(sandbox_json *json, const char *fmt, ...) {
    usize length = strlen(json->tree);
    if (length + 1 >= sizeof(json->tree)) {
        return;
    }
    va_list args;
    va_start(args, fmt);
    vsnprintf(json->tree + length, sizeof(json->tree) - length, fmt, args);
    va_end(args);
}

/* One line per value, `depth` levels in: its key (or index), then what it holds. */
static void json_walk(sandbox_json *json, const rb_json_value *value, const char *name, u32 depth) {
    json_append(json, "%*s%s", (int)(2 * depth), "", name);
    switch (rb_json_get_type(value)) {
    case RB_JSON_NULL:
        json_append(json, "null\n");
        return;
    case RB_JSON_BOOL:
        json_append(json, "%s\n", rb_json_get_bool(value, false) ? "true" : "false");
        return;
    case RB_JSON_NUMBER:
        json_append(json, "%g\n", rb_json_get_f64(value, 0.0));
        return;
    case RB_JSON_STRING:
        json_append(json, "\"%s\"\n", rb_json_get_string(value, ""));
        return;
    case RB_JSON_ARRAY:
    case RB_JSON_OBJECT:
        break;
    }
    bool object = rb_json_get_type(value) == RB_JSON_OBJECT;
    json_append(json, "%s, %u\n", object ? "object" : "array", rb_json_get_count(value));
    u32 index = 0;
    for (const rb_json_value *item = rb_json_first(value); item != NULL;
         item = rb_json_next(item), ++index) {
        char item_name[48];
        if (object) {
            snprintf(item_name, sizeof(item_name), "%s: ", rb_json_get_key(item));
        } else {
            snprintf(item_name, sizeof(item_name), "[%u] ", index);
        }
        json_walk(json, item, item_name, depth + 1);
    }
}

/* Both documents again from the disk: an edit of the copies in bin/ shows at the next click. */
static void json_read(sandbox_json *json, rb_app *app) {
    ++json->reads;
    json->tree[0] = '\0';
    json->level_failed = true;
    rb_file_read_desc desc = {
        .root = RB_FILE_ROOT_ASSETS, .allocator = rb_app_get_allocator(app), .max_size = JSON_MAX};
    rb_file_data data;
    if (rb_file_read(JSON_LEVEL, &desc, &data)) {
        rb_json_doc *doc = rb_json_parse((const char *)data.bytes, data.size,
                                         &(rb_json_parse_desc){.name = JSON_LEVEL});
        if (doc != NULL) {
            json_walk(json, rb_json_get_root(doc), "", 0);
            json->level_failed = false;
            rb_json_free(doc);
        }
        rb_file_data_free(&data);
    }

    json->broken[0] = '\0';
    json->error = (rb_json_error){0};
    if (!rb_file_read(JSON_BROKEN, &desc, &data)) {
        return;
    }
    snprintf(json->broken, sizeof(json->broken), "%s", (const char *)data.bytes);
    rb_json_doc *doc =
        rb_json_parse((const char *)data.bytes, data.size,
                      &(rb_json_parse_desc){.name = JSON_BROKEN, .error = &json->error});
    if (doc != NULL) {
        snprintf(json->error.message, sizeof(json->error.message), "read fine: no mistake left");
        rb_json_free(doc);
    }
    rb_file_data_free(&data);
}

static void json_init(sandbox_state *game, rb_app *app) {
    json_read(&game->json, app);
}

static void json_click(sandbox_state *game, const sandbox_view *view) {
    json_read(&game->json, view->app);
}

/* Over the broken text, the character the reader stopped at. */
static void json_mark_error(const sandbox_json *json, const sandbox_view *view, f32 x, f32 y,
                            const rb_text_style *text) {
    if (json->error.line == 0) {
        return;
    }
    rb_vec2 glyph = rb_text_measure(text, "x");
    rb_vec2 two_lines = rb_text_measure(text, "x\nx");
    f32     pitch = two_lines.y - glyph.y;
    f32     at_x = x + (f32)(json->error.column - 1) * glyph.x;
    f32     at_y = y + (f32)(json->error.line - 1) * pitch;
    rb_renderer_draw_quad(view->renderer, at_x, at_y, glyph.x, glyph.y,
                          rb_color_srgb(0.95f, 0.3f, 0.25f, 0.6f));
}

static void json_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    const sandbox_json *json = &game->json;
    rb_renderer        *renderer = view->renderer;
    const f32           left = SANDBOX_HALL_MARGIN;
    const f32           middle = 312.0f;
    rb_text_style       label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style       text = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_style level_title = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE,
                                              json->level_failed ? SANDBOX_RED : SANDBOX_YELLOW);
    rb_text_style broken_title = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_RED);
    char          line[96];

    rb_text_draw(renderer, left, 44.0f, &level_title, JSON_LEVEL);
    snprintf(line, sizeof(line), "read %u", json->reads);
    rb_text_draw(renderer, left + 184.0f, 50.0f, &label, line);
    sandbox_draw_panel(renderer, left, 64.0f, middle - 8.0f - left, 236.0f);
    rb_text_draw(renderer, left + 8.0f, 72.0f, &text,
                 json->level_failed ? "cannot read it (log)" : json->tree);

    rb_text_draw(renderer, middle, 44.0f, &broken_title, JSON_BROKEN);
    sandbox_draw_panel(renderer, middle, 64.0f, SANDBOX_HALL_WIDTH - left - middle, 236.0f);
    json_mark_error(json, view, middle + 8.0f, 72.0f, &text);
    rb_text_draw(renderer, middle + 8.0f, 72.0f, &text, json->broken);
    rb_text_style error = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_RED);
    if (json->error.line != 0) {
        snprintf(line, sizeof(line), "line %u, column %u:", json->error.line, json->error.column);
        rb_text_draw(renderer, middle + 8.0f, 160.0f, &error, line);
    }
    rb_text_draw(renderer, middle + 8.0f, 172.0f, &error, json->error.message);
    rb_text_draw(renderer, middle + 8.0f, 196.0f, &label,
                 "Strict JSON: no comments, no\n"
                 "trailing commas, keys in double\n"
                 "quotes. A file that breaks a rule\n"
                 "is refused whole, with where.");

    rb_text_draw(renderer, left, 312.0f, &label,
                 "Click: both read again from the disk. Edit the copies in bin/assets/sandbox/");
}

const sandbox_hall SANDBOX_HALL_JSON = {
    .name = "json",
    .title = "JSON",
    .keys = "click: read again",
    .init = json_init,
    .draw = json_draw,
    .click = json_click,
};
