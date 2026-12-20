/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Command scripts given with --script: read whole, then line by line. */
#include "command/command_internal.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <string.h>

void rb_command_script_init(rb_command_script *script, rb_string text) {
    RB_ASSERT(script != NULL && text.data != NULL);
    *script = (rb_command_script){.text = text};
}

/*
 * The bytes as they are, '\r' included: the reader drops it itself, the same
 * on every OS. The file layer reads pipes too.
 */
bool rb_command_script_load(rb_command_script *script, rb_allocator allocator, rb_string path) {
    RB_ASSERT(script != NULL && path.data != NULL);
    rb_file_data      file;
    rb_file_read_desc desc = {.allocator = allocator, .max_size = RB_COMMAND_SCRIPT_MAX};
    if (!rb_file_read(path, &desc, &file)) {
        RB_LOG_ERROR("Script \"" RB_STRING_FMT "\": not loaded", RB_STRING_ARG(path));
        return false;
    }
    rb_command_script_init(script, rb_file_data_get_text(&file));
    script->file = file;
    RB_LOG_INFO("Script \"" RB_STRING_FMT "\": %zu bytes", RB_STRING_ARG(path), file.size);
    return true;
}

void rb_command_script_unload(rb_command_script *script) {
    RB_ASSERT(script != NULL);
    rb_file_data_free(&script->file);
    *script = (rb_command_script){0};
}

bool rb_command_script_next(rb_command_script *script, rb_string *line) {
    RB_ASSERT(script != NULL && line != NULL);
    if (script->position >= script->text.length) {
        return false;
    }
    usize       left = script->text.length - script->position;
    const char *start = script->text.data + script->position;
    const char *newline = memchr(start, '\n', left);
    usize       length = newline != NULL ? (usize)(newline - start) : left;
    *line = (rb_string){start, length};
    script->position += newline != NULL ? length + 1 : length;
    if (length > 0 && start[length - 1] == '\r') {
        --line->length;
    }
    ++script->line_number;
    return true;
}
