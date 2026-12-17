/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Command scripts given with --script (ADR 0022): read whole, then line by line. */
#include "command/command_internal.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <string.h>

void rb_command_script_init(rb_command_script *script, char *text, usize size) {
    RB_ASSERT(script != NULL && text != NULL);
    RB_ASSERT(text[size] == '\0');
    *script = (rb_command_script){.text = text, .size = size};
}

/*
 * The bytes as they are, '\r' included: the reader drops it itself, the same
 * on every OS. The file layer reads pipes too, and adds the NUL after the text.
 */
bool rb_command_script_load(rb_command_script *script, rb_allocator allocator, const char *path) {
    RB_ASSERT(script != NULL && path != NULL);
    rb_file_data      file;
    rb_file_read_desc desc = {.allocator = allocator, .max_size = RB_COMMAND_SCRIPT_MAX};
    if (!rb_file_read(path, &desc, &file)) {
        RB_LOG_ERROR("Script \"%s\": not loaded", path);
        return false;
    }
    rb_command_script_init(script, (char *)file.bytes, file.size);
    script->file = file;
    RB_LOG_INFO("Script \"%s\": %zu bytes", path, file.size);
    return true;
}

void rb_command_script_unload(rb_command_script *script) {
    RB_ASSERT(script != NULL);
    rb_file_data_free(&script->file);
    *script = (rb_command_script){0};
}

bool rb_command_script_next(rb_command_script *script, const char **line) {
    RB_ASSERT(script != NULL && line != NULL);
    if (script->position >= script->size) {
        return false;
    }
    char *start = script->text + script->position;
    char *end = memchr(start, '\n', script->size - script->position);
    if (end == NULL) {
        end = script->text + script->size;
        script->position = script->size;
    } else {
        script->position = (usize)(end - script->text) + 1;
    }
    *end = '\0';
    if (end > start && end[-1] == '\r') {
        end[-1] = '\0';
    }
    ++script->line_number;
    *line = start;
    return true;
}
