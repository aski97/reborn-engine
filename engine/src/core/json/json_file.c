/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * JSON files (ADR 0048): the read, the parse and the write of a document in
 * one call each, so a game's save is its fields and nothing around them.
 */
#include <reborn/core/json.h>

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

bool rb_json_read_file(const char *path, const rb_file_read_desc *file,
                       const rb_json_parse_desc *json, rb_json_doc **out) {
    RB_ASSERT(path != NULL && out != NULL);
    *out = NULL;
    rb_file_data data;
    if (!rb_file_read(path, file, &data)) {
        return false;
    }
    /* An optional file not there yet: nothing to parse, and no error. */
    if (data.bytes == NULL) {
        return true;
    }
    rb_json_parse_desc named = json != NULL ? *json : (rb_json_parse_desc){0};
    if (named.name == NULL) {
        named.name = path;
    }
    *out = rb_json_parse((const char *)data.bytes, data.size, &named);
    rb_file_data_free(&data);
    return *out != NULL;
}

bool rb_json_write_file(rb_json_writer *writer, const char *path, const rb_file_write_desc *file) {
    RB_ASSERT(writer != NULL && path != NULL);
    usize       length = 0;
    const char *text = rb_json_writer_get_text(writer, &length);
    /* Why it is not whole is logged by rb_json_writer_get_text: here, which file it was for. */
    if (text == NULL) {
        RB_LOG_ERROR("\"%s\" not written", path);
        return false;
    }
    return rb_file_write(path, text, length, file);
}
