/*
 * Hall 5.6, saves (ADR 0046, 0047): the saves folder and a count the sandbox
 * keeps there across runs, in a JSON file, as a game keeps its best score. A
 * click adds one and writes it: the file goes to a temporary one, forced to
 * the disk, which then replaces the old one; the hall shows how long the last
 * write and the slowest took, the flush being most of it. Started with
 * --save-dir <folder>, the sandbox saves there instead.
 */
#include "sandbox.h"

#include <stdio.h>

#include <reborn/clock.h>
#include <reborn/log.h>

#define SAVES_NAME    "sandbox.json"
#define SAVES_MAX     RB_KIB(4) /* a count and its version: more is not ours */
#define SAVES_VERSION 1u        /* written first: a later sandbox knows what it reads */

static const rb_file_write_desc saves_write_desc = {.root = RB_FILE_ROOT_SAVES};

static void saves_keep_text(sandbox_saves *saves, const char *text, usize length) {
    snprintf(saves->text, sizeof(saves->text), "%.*s", (int)length, text);
}

/* The count from the last run, if any: a missing file is a sandbox never saved. */
static void saves_init(sandbox_state *game, rb_app *app) {
    (void)app;
    sandbox_saves *saves = &game->saves;
    saves->write_ms = -1.0;
    char path[RB_FILE_PATH_MAX];
    if (rb_file_root_path(RB_FILE_ROOT_SAVES, path, sizeof(path)) > 0) {
        sandbox_path_tail(path, saves->folder, sizeof(saves->folder));
    }
    rb_file_data      data;
    rb_file_read_desc desc = {.root = RB_FILE_ROOT_SAVES, .max_size = SAVES_MAX, .optional = true};
    if (!rb_file_read(SAVES_NAME, &desc, &data)) {
        saves->failed = true;
        return;
    }
    if (data.bytes == NULL) {
        return;
    }
    saves_keep_text(saves, (const char *)data.bytes, data.size);
    /* Not JSON: logged with where, shown in red; the next click writes a new one from 0. */
    rb_json_doc *doc = rb_json_parse((const char *)data.bytes, data.size,
                                     &(rb_json_parse_desc){.name = SAVES_NAME});
    saves->failed = doc == NULL;
    saves->count = rb_json_u32(rb_json_get(rb_json_root(doc), "count"), 0);
    rb_json_free(doc);
    rb_file_data_free(&data);
}

static void saves_click(sandbox_state *game, const sandbox_view *view) {
    (void)view;
    sandbox_saves  *saves = &game->saves;
    rb_json_writer *writer = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
    if (writer == NULL) {
        saves->failed = true;
        return;
    }
    rb_json_write_object_begin(writer, NULL);
    rb_json_write_u64(writer, "version", SAVES_VERSION);
    rb_json_write_u64(writer, "count", saves->count + 1);
    rb_json_write_object_end(writer);
    usize       length = 0;
    const char *text = rb_json_writer_text(writer, &length);
    u64         start = rb_time_now();
    bool        ok = text != NULL && rb_file_write(SAVES_NAME, text, length, &saves_write_desc);
    saves->write_ms = rb_time_to_seconds(rb_time_now() - start) * 1000.0;
    saves->slowest_ms = saves->write_ms > saves->slowest_ms ? saves->write_ms : saves->slowest_ms;
    saves->failed = !ok;
    if (ok) {
        ++saves->count;
        ++saves->writes;
        saves_keep_text(saves, text, length);
        RB_LOG_INFO("Saves: \"%s\" written, count %u, %.2f ms", SAVES_NAME, saves->count,
                    saves->write_ms);
    }
    rb_json_writer_destroy(writer);
}

static void saves_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    const sandbox_saves *saves = &game->saves;
    rb_renderer         *renderer = view->renderer;
    const f32            left = SANDBOX_HALL_MARGIN;
    rb_text_style        label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style        folder = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    char                 line[96];

    rb_text_draw(renderer, left, 44.0f, &label, "saves");
    rb_text_draw(renderer, left + 64.0f, 44.0f, &folder, saves->folder);

    rb_text_style big = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE,
                                      saves->failed ? SANDBOX_RED : SANDBOX_YELLOW);
    if (saves->failed) {
        snprintf(line, sizeof(line), "%s: cannot read or write it (log)", SAVES_NAME);
    } else if (saves->count == 0) {
        snprintf(line, sizeof(line), "%s: never saved", SAVES_NAME);
    } else {
        snprintf(line, sizeof(line), "%s: %u saves", SAVES_NAME, saves->count);
    }
    rb_text_draw(renderer, left, 64.0f, &big, line);
    snprintf(line, sizeof(line), "%u in this run", saves->writes);
    rb_text_draw(renderer, left, 84.0f, &label, line);

    sandbox_draw_panel(renderer, left, 100.0f, SANDBOX_HALL_WIDTH - 2.0f * left, 56.0f);
    rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    if (saves->write_ms < 0.0) {
        snprintf(line, sizeof(line), "last write: none yet");
    } else {
        snprintf(line, sizeof(line), "last %.1f ms   slowest %.1f ms", saves->write_ms,
                 saves->slowest_ms);
    }
    rb_text_draw(renderer, left + 8.0f, 108.0f, &value, line);
    rb_text_draw(renderer, left + 8.0f, 132.0f, &label,
                 "most of it the flush to the disk; it varies: not in the middle of play");

    sandbox_draw_panel(renderer, left, 164.0f, 192.0f, 52.0f);
    rb_text_style file = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_draw(renderer, left + 8.0f, 172.0f, &file,
                 saves->text[0] != '\0' ? saves->text : "(no file yet)");
    rb_text_draw(renderer, left + 208.0f, 172.0f, &label,
                 "The file, in JSON: a version, so a\n"
                 "later sandbox knows what it reads,\n"
                 "and keys, so new ones can be added.");

    rb_text_draw(renderer, left, 232.0f, &label,
                 "Click: one more, saved. Close the sandbox and start it again: the count\n"
                 "is still there.\n"
                 "\n"
                 "It goes to " SAVES_NAME
                 ".tmp, flushed to the disk, which then replaces\n" SAVES_NAME
                 " in one step: a crash or a power cut leaves the old count\n"
                 "or the new one, never a broken file.\n"
                 "\n"
                 "--save-dir <folder> saves somewhere else for one run (tests, agents).");
}

const sandbox_hall sandbox_hall_saves = {
    .name = "saves",
    .title = "SAVES",
    .keys = "click: save one more",
    .init = saves_init,
    .draw = saves_draw,
    .click = saves_click,
};
