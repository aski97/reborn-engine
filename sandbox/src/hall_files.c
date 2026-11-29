/*
 * Hall 5.1, files (ADR 0032): where the asset folder and the current
 * directory are, the file read from the first (its name, size and how many
 * times F read it) and its first lines; red when it could not be read. Its
 * name is not ASCII: reading it shows that UTF-8 paths work.
 */
#include "sandbox.h"

#include <stdio.h>
#include <string.h>

#include <reborn/log.h>

/* In sandbox/assets/, copied next to the executable by reborn_add_assets (ADR 0032). */
#define FILES_NAME   "città.txt"
#define FILES_MAX    RB_KIB(4) /* a text for a hall: more is a mistake */
#define FILES_LINES  10u       /* of the file's text, at most */
#define FILES_COLUMN 36u       /* bytes per line at 16 units a glyph */

/*
 * The end of `path` that fits in `size` - 1 bytes, cut after a '/' and marked
 * with "...": ".../bin/assets/sandbox/". The whole path when it fits.
 */
static void files_path_tail(const char *path, char *out, usize size) {
    usize length = strlen(path);
    if (length < size) {
        memcpy(out, path, length + 1);
        return;
    }
    const char *tail = path + length - (size - 1 - 3);
    const char *slash = strchr(tail, '/');
    snprintf(out, size, "...%s", slash != NULL ? slash : tail);
}

/* Again from the disk, the old text freed first: an edit of the copy in bin/ shows at once. */
static void files_read(sandbox_files *files, rb_app *app) {
    rb_file_data_free(&files->text);
    rb_file_read_desc desc = {
        .root = RB_FILE_ROOT_ASSETS, .allocator = rb_app_allocator(app), .max_size = FILES_MAX};
    ++files->reads;
    if (rb_file_read(FILES_NAME, &desc, &files->text)) {
        RB_LOG_INFO("Files: \"%s\" read, %zu bytes (read %u)", FILES_NAME, files->text.size,
                    files->reads);
    }
}

/* The roots once: they do not change while the sandbox runs. A failure shows on the hall. */
static void files_init(sandbox_state *game, rb_app *app) {
    sandbox_files *files = &game->files;
    char           path[RB_FILE_PATH_MAX];
    if (rb_file_root_path(RB_FILE_ROOT_ASSETS, path, sizeof(path)) > 0) {
        files_path_tail(path, files->asset_folder, sizeof(files->asset_folder));
    }
    if (rb_file_root_path(RB_FILE_ROOT_CURRENT, path, sizeof(path)) > 0) {
        files_path_tail(path, files->current_folder, sizeof(files->current_folder));
    }
    files_read(files, app);
}

/* Not the renderer's: left here, the end of the run would report it as a leak (ADR 0012). */
static void files_shutdown(sandbox_state *game, rb_app *app) {
    (void)app;
    rb_file_data_free(&game->files.text);
}

static void files_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)dt;
    if (rb_key_was_pressed(rb_app_platform(app), RB_KEY_F)) {
        files_read(&game->files, app);
    }
}

/* The file's first lines, cut to the hall, '\r' dropped (a file saved on Windows), into `out`. */
static void files_excerpt(const rb_file_data *file, char *out, usize size) {
    usize at = 0;
    u32   lines = 1;
    u32   column = 0;
    for (usize i = 0; i < file->size && at + 1 < size; ++i) {
        char c = (char)file->bytes[i];
        if (c == '\r') {
            continue;
        }
        if (c == '\n') {
            if (lines == FILES_LINES) {
                break;
            }
            ++lines;
            column = 0;
        } else if (column++ >= FILES_COLUMN) {
            continue;
        }
        out[at++] = c;
    }
    out[at] = '\0';
}

static void files_draw(const sandbox_state *game, const sandbox_view *view) {
    if (view->font == NULL) {
        return;
    }
    const sandbox_files *files = &game->files;
    rb_renderer         *renderer = view->renderer;
    const f32            left = SANDBOX_HALL_MARGIN;
    rb_text_style        label = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
    rb_text_style        folder = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_BLUE);
    char                 line[96];

    rb_text_draw(renderer, left, 44.0f, &label, "assets");
    rb_text_draw(renderer, left + 64.0f, 44.0f, &folder, files->asset_folder);
    rb_text_draw(renderer, left, 56.0f, &label, "current");
    rb_text_draw(renderer, left + 64.0f, 56.0f, &folder, files->current_folder);

    if (files->text.bytes == NULL) {
        rb_text_style failed = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_RED);
        snprintf(line, sizeof(line), "%s: cannot read it (log)", FILES_NAME);
        rb_text_draw(renderer, left, 76.0f, &failed, line);
        return;
    }
    rb_text_style info = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
    snprintf(line, sizeof(line), "%s  %zu B, read %u", FILES_NAME, files->text.size, files->reads);
    rb_text_draw(renderer, left, 76.0f, &info, line);

    char excerpt[FILES_LINES * (FILES_COLUMN + 1) + 1];
    files_excerpt(&files->text, excerpt, sizeof(excerpt));
    sandbox_draw_panel(renderer, left, 100.0f, SANDBOX_HALL_WIDTH - 2.0f * left, 204.0f);
    rb_text_style text = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    rb_text_draw(renderer, left + 8.0f, 108.0f, &text, excerpt);
    rb_text_draw(renderer, left, 312.0f, &label,
                 "Edit the copy in bin/assets/sandbox/ and press F: read again from the disk.");
}

const sandbox_hall sandbox_hall_files = {
    .name = "files",
    .title = "FILES",
    .keys = "F read again",
    .init = files_init,
    .shutdown = files_shutdown,
    .update = files_update,
    .draw = files_draw,
};
