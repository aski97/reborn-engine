# JSON

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.2 (2026-12-07) |
| **Code** | `engine/include/reborn/core/json.h`, `engine/src/core/json/` |
| **ADRs** | [0047](../adr/0047-json.md), [blink-0005](../../games/blink/adr/blink-0005-best-score-saved.md), [0064](../adr/0064-replies-written-in-json.md) |

## Summary
Documents read into a tree and written by one writer: the format of the saves, the settings, a game's
numbers, its texts and its maps. A key added in a later version reads as its default from older files.
The command replies are written with the same writer.

## API
```c
rb_json_doc *doc;   /* NULL: no file yet, or not JSON (logged) */
rb_json_read_file(RB_STRING("save.json"),
                  &(rb_file_read_desc){.root = RB_FILE_ROOT_SAVES, .optional = true}, NULL, &doc);
const rb_json_value *root = rb_json_get_root(doc);           /* NULL for a NULL doc */
u32 best = rb_json_get_u32(rb_json_find(root, RB_STRING("best")), 0);   /* 0: missing, or not a u32 */
rb_json_free(doc);

rb_json_writer *w = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
rb_json_write_object_begin(w, RB_STRING_NONE);
rb_json_write_u64(w, RB_STRING("version"), 1);
rb_json_write_u64(w, RB_STRING("best"), best);
rb_json_write_object_end(w);
rb_json_write_file(w, RB_STRING("save.json"),
                   &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES, .background = true});
rb_json_writer_destroy(w);   /* at once: the text was copied */
```
`rb_json_first` / `rb_json_next` / `rb_json_get_key` / `rb_json_get_count` walk containers;
`rb_json_get_type` tells a value's type; `rb_json_parse` and `rb_json_writer_get_text` work on text
in memory, for documents that are not files (the command replies). `rb_json_parse_desc.error`
receives the line, column and message of a refused text, for a game that shows it.

## Spec
- **Reading:** strict RFC 8259. Any value at the top, only whitespace after it; a UTF-8 byte
  order mark at the start is skipped. Refused, with the line and the column (in characters) of
  the mistake: comments, trailing commas, keys not in double quotes, numbers like `01`, `1.` or
  `.5`, control characters in strings, unknown escapes, a surrogate half without its pair,
  invalid UTF-8, nesting deeper than `RB_JSON_DEPTH_MAX` (64).
- **Document:** one allocation from the descriptor's allocator (the heap by default), under
  `RB_MEMORY_TAG_JSON` until `rb_json_free`; its strings are decoded and live as long
  as it. The text is not needed afterwards. `\u0000` is a character like the others.
- **Values:** members and items keep their order. `rb_json_find` finds the first member with a
  key, walking the object (fine for the tens of keys of a save). Every function takes a NULL
  value: a missing key gives the getter's default.
- **Numbers:** a whole number written without fraction or exponent is exact to 64 bits
  (`rb_json_get_u64`, `rb_json_get_i64`); the integer getters refuse anything else (`3.0`, `3e0`,
  out of range) with their default. Floats through `strtod`; a number past what a `double` holds
  gives the float getters' default.
- **Writing:** one value per call, a key inside an object and `RB_STRING_NONE` elsewhere (asserted;
  a misused writer refuses its document). Strings escaped; floats in the fewest digits that read
  back the same (`0.1f` is `0.1`), a whole one below 2^53 without an exponent (`160`, not
  `1.6e+02`); NaN and infinities as `null`. Compact, or pretty: two spaces per level, one value per
  line, a newline at the end. The text is refused (logged) when it is not whole or passes the
  capacity (4 KiB by default).
- **Files:** `rb_json_read_file` reads and parses a file in one call: true with no document for
  an optional file not there yet, false (logged) when it cannot be read or is not JSON.
  `rb_json_write_file` writes a whole writer's document with `rb_file_write`: durably, in the
  saves folder or anywhere a root allows, in the background while the game is played
  ([files.md](files.md)).
- **Versions** are a convention, not an API: a saved document starts with `"version": 1`.
- **Not yet:** comments and trailing commas, for files written by hand; a writer that grows past its
  capacity.

## Design
- `json_read.c`: a recursive descent, one function per kind of value. It runs twice over the
  text: the first pass checks it and counts the values and their strings' bytes, the second fills
  one block `[document][values][strings]` of exactly that size. Each value links to the next one
  in its container. UTF-8 is checked with the engine's decoder (`core/utf8.h`).
- `json_write.c`: the writer over the core's `rb_text_writer`, which also escapes strings. A
  float is printed with `%g` at 1, 2, ... digits until it reads back the same; a whole one with
  `%.0f`, since `%g` turns to an exponent when the digits are fewer than the number's. It
  tracks, per level, whether the container is an array and has a value already (for the commas).
- `json_file.c`: the read and the write of a file, over `rb_file_read` and `rb_file_write`.
- `json_internal.h`: the writer's layout, so a command reply embeds one without an allocation
  (`rb_json_writer_init` over its own buffer, 16 KiB) and hands it to the command
  (`rb_command_reply_get_json`).

## History
| Version | What it brought |
|---|---|
| v0.3.2 | Reader, writer, whole files |
| v0.4.0 | `rb_json_find` and the `rb_json_get_` functions: new names; texts read and written in about 60% of the time, `\u0000` accepted |
