/*
 * Hall 5.6, saves (ADR 0046): the saves folder and a count the sandbox keeps
 * there across runs. A click adds one and writes it: the file goes to a
 * temporary one, forced to the disk, which then replaces the old one; the hall
 * shows how long the last write and the slowest took, the flush being most of
 * it. Started with --save-dir <folder>, the sandbox saves there instead.
 */
#include "sandbox.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <reborn/clock.h>
#include <reborn/log.h>

#define SAVES_NAME "sandbox.txt"
#define SAVES_MAX  64u /* a number and a newline: more is not ours */

static const rb_file_write_desc saves_write_desc = {.root = RB_FILE_ROOT_SAVES};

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
    char         *end = NULL;
    unsigned long count = strtoul((const char *)data.bytes, &end, 10);
    if (end == (char *)data.bytes || count > UINT32_MAX) {
        RB_LOG_WARN("Saves: \"%s\" holds no count, starting from 0", SAVES_NAME);
    } else {
        saves->count = (u32)count;
    }
    rb_file_data_free(&data);
}

static void saves_click(sandbox_state *game, const sandbox_view *view) {
    (void)view;
    sandbox_saves *saves = &game->saves;
    char           text[16];
    int            length = snprintf(text, sizeof(text), "%u\n", saves->count + 1);
    u64            start = rb_time_now();
    bool           ok = rb_file_write(SAVES_NAME, text, (usize)length, &saves_write_desc);
    saves->write_ms = rb_time_to_seconds(rb_time_now() - start) * 1000.0;
    saves->slowest_ms = saves->write_ms > saves->slowest_ms ? saves->write_ms : saves->slowest_ms;
    saves->failed = !ok;
    if (ok) {
        ++saves->count;
        ++saves->writes;
        RB_LOG_INFO("Saves: \"%s\" written, count %u, %.2f ms", SAVES_NAME, saves->count,
                    saves->write_ms);
    }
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

    rb_text_draw(renderer, left, 176.0f, &label,
                 "Click: one more, saved. Close the sandbox and start it again: the count\n"
                 "is still there.\n"
                 "\n"
                 "The count goes to " SAVES_NAME ".tmp, flushed to the disk, which then\n"
                 "replaces " SAVES_NAME " in one step: a crash or a power cut leaves the\n"
                 "old count or the new one, never a broken file.\n"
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
