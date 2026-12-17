/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * JSON (ADR 0047): documents read into a tree and written by one writer, for
 * saves and the commands' replies today, levels and settings later. Strict
 * RFC 8259, UTF-8.
 *
 *   rb_json_doc *doc;   // NULL: no file yet, or not JSON (logged)
 *   rb_json_read_file("save.json", &(rb_file_read_desc){.root = RB_FILE_ROOT_SAVES,
 *                     .optional = true}, NULL, &doc);
 *   const rb_json_value *root = rb_json_get_root(doc);   // NULL for a NULL doc
 *   u32 coins = rb_json_get_u32(rb_json_find(root, "coins"), 0);   // 0: missing, not a u32
 *   rb_json_free(doc);
 *
 *   rb_json_writer *w = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
 *   rb_json_write_object_begin(w, NULL);
 *   rb_json_write_u64(w, "version", 1);
 *   rb_json_write_u64(w, "coins", coins);
 *   rb_json_write_object_end(w);
 *   rb_json_write_file(w, "save.json", &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES});
 *   rb_json_writer_destroy(w);
 *
 * Every getter takes a NULL value and gives its default: a missing key needs
 * no check of its own.
 */
#ifndef RB_CORE_JSON_H
#define RB_CORE_JSON_H

#include <reborn/core/defines.h>
#include <reborn/core/file.h>
#include <reborn/core/memory.h>

/* Deeper documents are refused, so a hostile file cannot exhaust the stack. */
#define RB_JSON_DEPTH_MAX 64u

/* ============================================================================
 * Reading
 * ========================================================================== */

typedef enum rb_json_type {
    RB_JSON_NULL,
    RB_JSON_BOOL,
    RB_JSON_NUMBER,
    RB_JSON_STRING,
    RB_JSON_ARRAY,
    RB_JSON_OBJECT,
} rb_json_type;

/* A parsed document: its values live in it until rb_json_free. */
typedef struct rb_json_doc rb_json_doc;
/* A value of a document: read through the functions below. */
typedef struct rb_json_value rb_json_value;

/* Where and why a text is not JSON. */
typedef struct rb_json_error {
    u32  line;   /* from 1; 0 when the text was fine but memory ran out */
    u32  column; /* from 1, in characters: a UTF-8 sequence counts once */
    char message[96];
} rb_json_error;

/* Every field defaults to zero. */
typedef struct rb_json_parse_desc {
    rb_allocator   allocator; /* where the document goes; zero: the heap */
    const char    *name;      /* for the log ("best.json"); NULL: "JSON" */
    rb_json_error *error;     /* if set, filled when the parse fails, to show it */
} rb_json_parse_desc;

/*
 * The document in `text`, `length` bytes followed by a '\0' (rb_file_data's
 * bytes are). `desc` may be NULL: every default. NULL when the text is not
 * JSON (logged with the line and column) or memory runs out. One allocation,
 * counted under RB_MEMORY_TAG_JSON.
 */
RB_API rb_json_doc *rb_json_parse(const char *text, usize length, const rb_json_parse_desc *desc);

/* Gives the document back to its allocator. NULL does nothing. */
RB_API void rb_json_free(rb_json_doc *doc);

/* The top value; NULL for a NULL document. */
RB_API const rb_json_value *rb_json_get_root(const rb_json_doc *doc);

/* RB_JSON_NULL for a NULL value too. */
RB_API rb_json_type rb_json_get_type(const rb_json_value *value);

/*
 * The member of an object named `key`: the first when a key repeats. NULL
 * when there is none, or `object` is NULL or not an object.
 */
RB_API const rb_json_value *rb_json_find(const rb_json_value *object, const char *key);

/* Members of an object or items of an array, in order: NULL past the last or for anything else. */
RB_API const rb_json_value *rb_json_first(const rb_json_value *container);
RB_API const rb_json_value *rb_json_next(const rb_json_value *value);

/* The key of an object's member; NULL for an array's item, the root and NULL. */
RB_API const char *rb_json_get_key(const rb_json_value *value);

/* Members or items of a container; a string's length in bytes; 0 for anything else. */
RB_API u32 rb_json_get_count(const rb_json_value *value);

/*
 * The value as a C type, or `fallback` when it is NULL, of another type, or
 * does not fit: the integer getters take only whole numbers written without
 * a fraction or an exponent ("3", not "3.0" or "3e0"), exact to 64 bits.
 */
RB_API bool rb_json_get_bool(const rb_json_value *value, bool fallback);
RB_API u32  rb_json_get_u32(const rb_json_value *value, u32 fallback);
RB_API u64  rb_json_get_u64(const rb_json_value *value, u64 fallback);
RB_API i64  rb_json_get_i64(const rb_json_value *value, i64 fallback);
RB_API f32  rb_json_get_f32(const rb_json_value *value, f32 fallback);
RB_API f64  rb_json_get_f64(const rb_json_value *value, f64 fallback);
/* UTF-8, escapes decoded, '\0'-terminated; it lives as long as its document. */
RB_API const char *rb_json_get_string(const rb_json_value *value, const char *fallback);

/* ============================================================================
 * Writing
 * ========================================================================== */

/* A document being written. */
typedef struct rb_json_writer rb_json_writer;

/* Every field defaults to zero. */
typedef struct rb_json_writer_desc {
    rb_allocator allocator; /* where the writer goes; zero: the heap */
    usize        capacity;  /* bytes of text at most; 0: 4 KiB */
    /* One value per line, indented by two spaces, for files people read; compact otherwise. */
    bool pretty;
} rb_json_writer_desc;

/* `desc` may be NULL: every default. NULL when memory runs out. Under RB_MEMORY_TAG_JSON. */
RB_API rb_json_writer *rb_json_writer_create(const rb_json_writer_desc *desc);

/* NULL does nothing. The text from rb_json_writer_get_text goes with it. */
RB_API void rb_json_writer_destroy(rb_json_writer *writer);

/*
 * One value each. `key` names it inside an object and must be NULL anywhere
 * else (the top, an array): a misuse is a bug, asserted, and the document is
 * then refused. Strings are UTF-8, escaped by the writer. Floats take the
 * fewest digits that read back as the same number (0.1f is "0.1"), a whole
 * one below 2^53 without an exponent (160.0f is "160", not "1.6e+02"); JSON
 * has no NaN or infinity: they are written as null.
 */
RB_API void rb_json_write_null(rb_json_writer *writer, const char *key);
RB_API void rb_json_write_bool(rb_json_writer *writer, const char *key, bool value);
RB_API void rb_json_write_i64(rb_json_writer *writer, const char *key, i64 value);
RB_API void rb_json_write_u64(rb_json_writer *writer, const char *key, u64 value);
RB_API void rb_json_write_f32(rb_json_writer *writer, const char *key, f32 value);
RB_API void rb_json_write_f64(rb_json_writer *writer, const char *key, f64 value);
RB_API void rb_json_write_string(rb_json_writer *writer, const char *key, const char *value);

/* A container, at most RB_JSON_DEPTH_MAX deep; values go into it until its end. */
RB_API void rb_json_write_object_begin(rb_json_writer *writer, const char *key);
RB_API void rb_json_write_object_end(rb_json_writer *writer);
RB_API void rb_json_write_array_begin(rb_json_writer *writer, const char *key);
RB_API void rb_json_write_array_end(rb_json_writer *writer);

/*
 * The document, '\0'-terminated, its length in `*length` (may be NULL); a
 * pretty one ends with a newline. NULL (logged) when it is not whole: nothing
 * written, a container still open, the text longer than the capacity, or a
 * call misused. Valid until the next write or the writer's end.
 */
RB_API const char *rb_json_writer_get_text(rb_json_writer *writer, usize *length);

/* ============================================================================
 * Files
 * ========================================================================== */

/*
 * The JSON file at `path`, read with `file` (its root, an optional file...)
 * and parsed with `json` (named by `path` in the log unless it names it;
 * either may be NULL). True with `*out` a document to free, or NULL when an
 * optional file is not there yet; false (logged) when it cannot be read or is
 * not JSON, `*out` NULL. A game's save reads its values from `*out` either
 * way: the getters give their defaults for a NULL document.
 */
RB_API bool rb_json_read_file(const char *path, const rb_file_read_desc *file,
                              const rb_json_parse_desc *json, rb_json_doc **out);

/*
 * The writer's document into the file at `path`, with rb_file_write (to a
 * temporary file forced to the disk, then moved over the old one). False
 * (logged) when the document is not whole or the write fails.
 */
RB_API bool rb_json_write_file(rb_json_writer *writer, const char *path,
                               const rb_file_write_desc *file);

#endif /* RB_CORE_JSON_H */
