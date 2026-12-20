# Strings

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.4.0 (2026-12-20) |
| **Code** | `engine/include/reborn/core/string.h`, `engine/src/core/string.c` |
| **ADRs** | [0068](../adr/0068-strings.md) |

## Summary
A text is an `rb_string`: where it starts and how long it is. It is a view, it owns nothing: a part
of a text is a text too, at no cost, and there is nothing to free. Every text the engine takes,
returns or keeps in a public struct is one: what is drawn, labels, names, paths, JSON keys and
values.

## API
```c
rb_text_draw(renderer, x, y, &style, RB_STRING("PLAY"));          /* a literal */

/* In render: composed as printf does, as long as it needs to be, nothing to free. */
rb_arena *frame = rb_app_get_frame_arena(app);
rb_text_draw(renderer, x, y, &style, rb_string_format(frame, "SCORE %u", score));

RB_LOG_INFO("Loaded " RB_STRING_FMT, RB_STRING_ARG(name));        /* inside a printf format */

rb_string line = RB_STRING("speed=12");
rb_string key = rb_string_slice(line, 0, 5);                      /* "speed", no copy */
u64       speed;
if (rb_string_equals(key, RB_STRING("speed")) &&
    rb_string_parse_u64(rb_string_slice(line, 6, 2), 100, &speed)) {
    /* 12: digits only, at most 100 */
}
```
`rb_string_from_cstr` takes a C string that comes from outside (`argv`, a library);
`rb_string_equals_ignore_case` ignores the case of `A` to `Z` only.

## Spec
- **How long a text lives** is up to whom it belongs, and the compiler does not tell:
  - a literal, for the whole run;
  - one composed in the frame arena, until the callback that composed it returns, not for the whole
    frame: the `step N` command empties the arena before each step. What must last is copied into
    the game's state;
  - one a function returns, as long as its comment says.
- **No text is not an empty text:** `RB_STRING_NONE`, the zero of a struct's field, is none;
  `RB_STRING("")` has nothing in it. They compare equal: only `data`, NULL for none, tells them
  apart.
- **No zero marks the end:** `data` never goes to a function that takes a C string.
- **Bytes, not characters:** texts are UTF-8 and an accented letter counts two.
- `RB_STRING` takes only a literal, and a C string where an `rb_string` is wanted does not compile.
- When the arena is full `rb_string_format` gives the empty text (logged).
- **Still `const char *`:** `printf` formats, which the compiler checks against their arguments,
  what comes from `__FILE__`, `argv`, and the `message` of `rb_json_error`, an array of the
  caller's.
- **Not yet:** searching, splitting, a string that grows.

## Design
- The zero that C and the system want is added at the border, by the code that calls them, in a copy
  of its own. A path that holds one is refused: the system would stop there and open another file.
- Cutting at a character is the job of `core/utf8.h`: `rb_utf8_prefix`, `rb_utf8_copy`.
- `rb_text_writer` (`core/text_writer.h`, internal) adds a piece at a time to a memory of a fixed
  size: the logger and the JSON writer use it.

## History
| Version | What it brought |
|---|---|
| v0.4.0 | First version: every text of the engine's interface, no longer a `const char *` |
