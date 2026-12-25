/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * JSON: documents read into a tree and written by one writer, as the saves and
 * the commands' replies are. Strict RFC 8259, UTF-8.
 *
 *   rb_json_doc *doc;   // NULL: no file yet, or not JSON (logged)
 *   rb_json_read_file(RB_STRING("save.json"), &(rb_file_read_desc){
 *                     .root = RB_FILE_ROOT_SAVES, .optional = true}, NULL, &doc);
 *   const rb_json_value *root = rb_json_get_root(doc);   // NULL for a NULL doc
 *   u32 coins = rb_json_get_u32(rb_json_find(root, RB_STRING("coins")), 0);   // 0: no such number
 *   rb_json_free(doc);
 *
 *   rb_json_writer *w = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
 *   rb_json_write_object_begin(w, RB_STRING_NONE);
 *   rb_json_write_u64(w, RB_STRING("version"), 1);
 *   rb_json_write_u64(w, RB_STRING("coins"), coins);
 *   rb_json_write_object_end(w);
 *   rb_json_write_file(w, RB_STRING("save.json"),
 *                      &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES});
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
#include <reborn/core/string.h>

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

/** A parsed document: its values live in it until rb_json_free. */
typedef struct rb_json_doc rb_json_doc;

/** A value of a document: read through the functions below. */
typedef struct rb_json_value rb_json_value;

/** Where and why a text is not JSON. */
typedef struct rb_json_error {
    u32  line;        /* from 1; 0 when the text was fine but memory ran out */
    u32  column;      /* from 1, in characters: a UTF-8 sequence counts once */
    char message[96]; /* a C string: the text is the caller's, as the struct is */
} rb_json_error;

/** How to parse a text. Every field defaults to zero. */
typedef struct rb_json_parse_desc {
    rb_allocator   allocator; /* where the document goes; zero: the heap */
    rb_string      name;      /* for the log ("best.json"); none: "JSON" */
    rb_json_error *error;     /* if set, filled when the parse fails, to show it */
} rb_json_parse_desc;

/**
 * Parses a text into a document: one allocation, counted under
 * RB_MEMORY_TAG_JSON.
 *
 * @param text not needed afterwards
 * @param desc NULL: every default
 * @return the document, to be freed with rb_json_free. NULL (logged) when the
 *     text is not JSON, with the line and column, or memory runs out
 */
RB_API rb_json_doc *rb_json_parse(rb_string text, const rb_json_parse_desc *desc);

/** Gives the document back to its allocator. NULL does nothing. */
RB_API void rb_json_free(rb_json_doc *doc);

/** The top value; NULL for a NULL document. */
RB_API const rb_json_value *rb_json_get_root(const rb_json_doc *doc);

/** What the value is; RB_JSON_NULL for a NULL one too. */
RB_API rb_json_type rb_json_get_type(const rb_json_value *value);

/**
 * The member of an object named `key`: the first when a key repeats.
 *
 * @param object may be NULL, or not an object
 * @return NULL when there is none
 */
RB_API const rb_json_value *rb_json_find(const rb_json_value *object, rb_string key);

/**
 * The members of an object or the items of an array, in order: the first, then
 * the one after each. NULL past the last, or for anything else.
 */
RB_API const rb_json_value *rb_json_first(const rb_json_value *container);
RB_API const rb_json_value *rb_json_next(const rb_json_value *value);

/**
 * The key of an object's member, as long as its document lives; none for an
 * array's item, the root and NULL. A key may be empty.
 */
RB_API rb_string rb_json_get_key(const rb_json_value *value);

/** Members or items of a container; a string's length in bytes; 0 for anything else. */
RB_API u32 rb_json_get_count(const rb_json_value *value);

/**
 * The value as a C type. The integers take only whole numbers written without a
 * fraction or an exponent ("3", not "3.0" or "3e0"), exact to 64 bits.
 *
 * @return `fallback` when the value is NULL, of another type, or does not fit
 */
RB_API bool rb_json_get_bool(const rb_json_value *value, bool fallback);
RB_API u32  rb_json_get_u32(const rb_json_value *value, u32 fallback);
RB_API u64  rb_json_get_u64(const rb_json_value *value, u64 fallback);
RB_API i64  rb_json_get_i64(const rb_json_value *value, i64 fallback);
RB_API f32  rb_json_get_f32(const rb_json_value *value, f32 fallback);
RB_API f64  rb_json_get_f64(const rb_json_value *value, f64 fallback);

/**
 * The string in the value: UTF-8, escapes decoded. It lives as long as its
 * document.
 *
 * @return `fallback` when the value is NULL or not a string
 */
RB_API rb_string rb_json_get_string(const rb_json_value *value, rb_string fallback);

/* ============================================================================
 * Writing
 * ========================================================================== */

/** A document being written. */
typedef struct rb_json_writer rb_json_writer;

/** A writer to make. Every field defaults to zero. */
typedef struct rb_json_writer_desc {
    rb_allocator allocator; /* where the writer goes; zero: the heap */
    usize        capacity;  /* bytes of text at most; 0: 4 KiB */
    /* One value per line, indented by two spaces, for files people read; compact otherwise. */
    bool pretty;
} rb_json_writer_desc;

/**
 * Makes a writer, its text included, counted under RB_MEMORY_TAG_JSON.
 *
 * @param desc NULL: every default
 * @return NULL when memory runs out (logged)
 */
RB_API rb_json_writer *rb_json_writer_create(const rb_json_writer_desc *desc);

/** Frees the writer, and with it the text rb_json_writer_get_text gave. NULL does nothing. */
RB_API void rb_json_writer_destroy(rb_json_writer *writer);

/**
 * Writes one value.
 *
 * Strings are UTF-8, escaped by the writer, never none (RB_ASSERT). Floats take
 * the fewest digits that read back as the same number (0.1f is "0.1"), a whole
 * one below 2^53 without an exponent (160.0f is "160", not "1.6e+02"); JSON has
 * no NaN or infinity: they are written as null.
 *
 * @param key its name inside an object, none anywhere else (the top, an array):
 *     a misuse is a bug, asserted, and the document is then refused
 */
RB_API void rb_json_write_null(rb_json_writer *writer, rb_string key);
RB_API void rb_json_write_bool(rb_json_writer *writer, rb_string key, bool value);
RB_API void rb_json_write_i64(rb_json_writer *writer, rb_string key, i64 value);
RB_API void rb_json_write_u64(rb_json_writer *writer, rb_string key, u64 value);
RB_API void rb_json_write_f32(rb_json_writer *writer, rb_string key, f32 value);
RB_API void rb_json_write_f64(rb_json_writer *writer, rb_string key, f64 value);
RB_API void rb_json_write_string(rb_json_writer *writer, rb_string key, rb_string value);

/**
 * Opens or closes a container, at most RB_JSON_DEPTH_MAX deep: values go into
 * it until its end.
 *
 * @param key as for a value
 */
RB_API void rb_json_write_object_begin(rb_json_writer *writer, rb_string key);
RB_API void rb_json_write_object_end(rb_json_writer *writer);
RB_API void rb_json_write_array_begin(rb_json_writer *writer, rb_string key);
RB_API void rb_json_write_array_end(rb_json_writer *writer);

/**
 * The document; a pretty one ends with a newline.
 *
 * @return valid until the next write or the writer's end. None (logged) when
 *     the document is not whole: nothing written, a container still open, the
 *     text longer than the capacity, or a call misused
 */
RB_API rb_string rb_json_writer_get_text(rb_json_writer *writer);

/* ============================================================================
 * Files
 * ========================================================================== */

/**
 * Reads and parses a JSON file. A game's save reads its values from `*out`
 * whatever the outcome: the getters give their defaults for a NULL document.
 *
 * @param file how to read it (its root, an optional file...); NULL: every
 *     default
 * @param json how to parse it; NULL: every default. The log names the document
 *     by `path` unless this names it
 * @param out the document, to be freed with rb_json_free; NULL on failure, and
 *     when an optional file is not there yet
 * @return false (logged) when the file cannot be read or is not JSON
 */
RB_API bool rb_json_read_file(rb_string path, const rb_file_read_desc *file,
                              const rb_json_parse_desc *json, rb_json_doc **out);

/**
 * Writes the writer's document to a file, in one step as rb_file_write. The
 * writer can be destroyed at once, also when `file` asks for the background.
 *
 * @param file NULL: every default
 * @return false (logged) when the document is not whole or rb_file_write
 *     returns false; the old file is untouched
 */
RB_API bool rb_json_write_file(rb_json_writer *writer, rb_string path,
                               const rb_file_write_desc *file);

#endif /* RB_CORE_JSON_H */
