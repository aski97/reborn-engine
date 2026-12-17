# JSON

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.2 (2026-12-07) |
| **Updated** | v0.4.0 (2026-12-15) |
| **Code** | `engine/include/reborn/core/json.h`, `engine/src/core/json/` |
| **ADRs** | [0047](../adr/0047-json.md), [0048](../adr/0048-blink-best-score-saved.md), [0064](../adr/0064-replies-written-in-json.md) |

## Summary
Documents read into a tree and written by one writer: the format of the saves, and later of
levels and settings. A key added in a later version reads as its default from older files. The
command replies are written with the same writer.

## Spec
- **Reading:** strict RFC 8259. Any value at the top, only whitespace after it; a UTF-8 byte
  order mark at the start is skipped. Refused, with the line and the column (in characters) of
  the mistake: comments, trailing commas, keys not in double quotes, numbers like `01`, `1.` or
  `.5`, control characters in strings, unknown escapes, a surrogate half without its pair,
  `\u0000` (strings are C strings), invalid UTF-8, nesting deeper than `RB_JSON_DEPTH_MAX` (64).
- **Document:** one allocation from the descriptor's allocator (the heap by default), under
  `RB_MEMORY_TAG_JSON` until `rb_json_free`; its strings are decoded, `'\0'`-terminated, and live
  as long as it. The text needs a `'\0'` after its `length` bytes, as `rb_file_data` has.
- **Values:** members and items keep their order. `rb_json_find` finds the first member with a
  key, walking the object (fine for the tens of keys of a save). Every function takes a NULL
  value: a missing key gives the getter's default.
- **Numbers:** a whole number written without fraction or exponent is exact to 64 bits
  (`rb_json_get_u64`, `rb_json_get_i64`); the integer getters refuse anything else (`3.0`, `3e0`,
  out of range) with their default. Floats through `strtod`; a number past what a `double` holds
  gives the float getters' default.
- **Writing:** one value per call, a key inside an object and NULL elsewhere (asserted; a misused
  writer refuses its document). Strings escaped; floats in the fewest digits that read back the
  same (`0.1f` is `0.1`), a whole one below 2^53 without an exponent (`160`, not `1.6e+02`); NaN
  and infinities as `null`. Compact, or pretty: two spaces per level,
  one value per line, a newline at the end. The text is refused (logged) when it is not whole or
  passes the capacity (4 KiB by default).
- **Files:** `rb_json_read_file` reads and parses a file in one call: true with no document for
  an optional file not there yet, false (logged) when it cannot be read or is not JSON.
  `rb_json_write_file` writes a whole writer's document with `rb_file_write`: durably, in the
  saves folder or anywhere a root allows.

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

## API
```c
rb_json_doc *doc;   /* NULL: no file yet, or not JSON (logged) */
rb_json_read_file("save.json",
                  &(rb_file_read_desc){.root = RB_FILE_ROOT_SAVES, .optional = true}, NULL, &doc);
const rb_json_value *root = rb_json_get_root(doc);           /* NULL for a NULL doc */
u32 best = rb_json_get_u32(rb_json_find(root, "best"), 0);    /* 0: missing, or not a u32 */
rb_json_free(doc);

rb_json_writer *w = rb_json_writer_create(&(rb_json_writer_desc){.pretty = true});
rb_json_write_object_begin(w, NULL);
rb_json_write_u64(w, "version", 1);
rb_json_write_u64(w, "best", best);
rb_json_write_object_end(w);
rb_json_write_file(w, "save.json", &(rb_file_write_desc){.root = RB_FILE_ROOT_SAVES});
rb_json_writer_destroy(w);
```
`rb_json_first` / `rb_json_next` / `rb_json_get_key` / `rb_json_get_count` walk containers;
`rb_json_get_type` tells a value's type; `rb_json_parse` and `rb_json_writer_get_text` work on text
in memory, for documents that are not files (the command replies). `rb_json_parse_desc.error`
receives the line, column and message of a refused text, for a game that shows it.

## Decisions
- JSON over key = value lines, YAML and tagged binary: it nests, and agents read it (ADR 0047 A).
- A tree in memory over tokens or a pull parser: the game asks by key (ADR 0047 B).
- One writer, shared with the command replies (ADR 0047 C).
- Strict from the start; comments when a file is written by hand (ADR 0047 D).
- A version in each saved document is a convention, not an API: `"version": 1` first.

## Future work
- Comments and trailing commas (JSONC), for settings written by hand.
- A writer that grows, when a document passes a fixed capacity (a level editor's).
- Members found through a hash map, if objects with hundreds of keys appear.

## History
| Version | Date | Change |
|---|---|---|
| v0.3.2 | 2026-12-07 | First version: reader, writer, the command replies on it, the sandbox's JSON hall (ADR 0047) |
| v0.3.2 | 2026-12-07 | `rb_json_read_file`, `rb_json_write_file`; the sandbox's saves hall uses them (ADR 0048) |
| v0.4.0 | 2026-12-15 | The commands write their replies with the writer itself (ADR 0064) |
| v0.4.0 | 2026-12-17 | Names by the rules (ADR 0057): `rb_json_find` (was `rb_json_get`), `rb_json_get_u32` and the other getters |
