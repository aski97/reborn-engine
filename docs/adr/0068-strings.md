# 0068 — Strings: a view of a text, composed in an arena

- **Status:** Accepted
- **Date:** 2026-12-20

## Context
The engine and the games use C's strings: the address of the first byte, the end marked by a zero.
Three things are awkward with them:

- **A part of a text is not a string.** It needs its zero: a copy, or an address and a length
  carried apart, as `file.c` does with the executable's name.
- **Composing a text asks where it goes, and how long it may be.** The 24 texts that Blink's and
  Orbit's views compose (`"SCORE %u"`...) go through arrays of a guessed size, which cut what does
  not fit without a word.
- **The same small functions are written again.** A whole number is read from digits in `command.c`,
  in `app_commands.c` and in `reborn-cmd`.

How long a text lives decides who frees it. Ours live in three ways: written in the code (the whole
run), composed to be drawn (one callback), part of a game's state (as long as the game). None is
shared by owners that end at moments nobody knows.

The application layer already has an arena emptied at every frame. No game uses it yet.

## Options
**A. What a string is**
1. `const char *`, as today — nothing new; the three problems stay.
2. A view, address and length, which owns nothing — a part costs no copy, the length is known; it
   must not outlive the text it looks at, and a part has no zero at its end.
3. A string that owns its memory and grows — right for a text edited for a long time; each one must
   be freed by hand, and nearly all of ours are read once.
4. A string with a count of its users, freed when the last one leaves — right for what is shared. In
   C nobody adds and takes away by itself: one release forgotten is a leak, one too many frees a
   text still in use.

**B. Where a composed text goes**
1. An array of the caller's, through a builder that never writes past it — no allocation; the caller
   still guesses the size.
2. An arena given by the caller — as long as it needs to be, nothing to free; it is gone when the
   arena is emptied.
3. The heap — it lives as long as wanted; each one is to be freed.

**C. What the engine's functions take and return**
1. `const char *`, as today — literals pass as they are; a part must be copied first, and giving the
   address of a part by mistake uses the rest of the text too.
2. The view, everywhere — parts pass too, and a C string in its place does not compile; each literal
   is wrapped, and about 790 calls and fields change.
3. The view only where parts are likely (text, JSON) — fewer changes; who writes a game must
   remember which function takes what.

**D. Its name**
1. `rb_string` — a whole word, as `rb_json_get_string` already says; who knows C++ may expect it to
   own its memory.
2. `rb_str` — shorter for what is written everywhere; an abbreviation.
3. `rb_string_view` — the most exact; the longest.

## Decision
**A2, B2, C2, D1**: `<reborn/core/string.h>`. The change is the cheapest now: two games,
and a version that already renames most public functions.

```c
typedef struct rb_string {
    const char *data;
    usize       length; /* bytes, not characters */
} rb_string;

rb_text_draw(renderer, x, y, &style, RB_STRING("PLAY"));

/* In render: no size to guess, nothing to free. */
rb_arena *frame = rb_app_get_frame_arena(app);
rb_text_draw(renderer, x, y, &style, rb_string_format(frame, "SCORE %u", score));
```

| Name | What it does |
|---|---|
| `RB_STRING("text")` | A literal, its length known when compiling; in constant tables too |
| `RB_STRING_NONE` | No text, what NULL is for a pointer |
| `rb_string_from_cstr(text)` | A C string that comes from outside: `argv`, the system, a driver |
| `rb_string_slice(str, start, length)` | A part, no copy |
| `rb_string_equals(a, b)`, `rb_string_equals_ignore_case(a, b)` | The second: `A` to `Z` only |
| `rb_string_parse_u64(str, max, &out)` | Digits only, no sign and no spaces; false when it is not a number or above `max` |
| `rb_string_format(arena, fmt, ...)` | As `printf`, checked by the compiler; the text goes in the arena |
| `RB_STRING_FMT`, `RB_STRING_ARG(str)` | A view inside a `printf` format |

- **Every text the engine takes, returns or keeps in a public struct is an `rb_string`**: what is
  drawn, labels, names, paths, JSON keys and values. It stays `const char *` only where C itself
  wants it: the formats, which the compiler checks against their arguments, what the log and the
  asserts take from `__FILE__` and the like, and `argv`. One exception, `rb_json_error.message`, is
  an array: the struct is the caller's, so the text needs bytes of its own.
- **A file's contents are read as a text** with `rb_file_data_get_text`. They are no longer followed
  by a zero that callers may count on.
- **The zero is added at the border**, by the code that calls the system or a library, in a copy of
  its own. A path that holds a zero is refused: the system would stop there and open another file.
  In a JSON string it is a byte like the others, written and read as `\u0000`.
  Elsewhere nobody relies on it: the three readers that do today are told where the text
  ends. They are the UTF-8 decoder, which goes past the end of a part cut inside a character, and
  the C library's `strtod` and `strtof`, in the JSON reader and in the commands' arguments.
- **No text is not an empty text.** A zeroed `rb_string`, its `data` NULL, is "none", as NULL is
  today; `RB_STRING("")` is a text with nothing in it. JSON needs both: `""` is a valid key, none is
  what an array's item has. Both have length 0 and compare equal: who must tell them apart looks at
  `data`.
- **A text in the frame arena is good until the callback that composed it returns**, not for the
  whole frame: the `step N` command empties the arena before each of its steps. What must last is
  copied into the state. `debug-asan` reports a late read only between the moment the arena is
  emptied and the one the same bytes are handed out again: after that the text read is another one,
  and nobody says so. When the arena is full the text is empty, and the arena logs.
- **A widget's label is a view too**, composed in the frame arena with the list, which is made again
  at each use: no more limit of 31 characters.
- **The builder stays internal** (`rb_text_writer`): the logger and the JSON writer add a piece at a
  time to a memory of a fixed size, the logger from any thread.
- The three parsers of whole numbers become one. Blink, Orbit and the sandbox look the same.

Search and splitting, each with its first user; a string that grows, `rb_string_buffer`, with
text fields.

## Consequences
- A game composes a text in one line, without choosing a size.
- Parts of a text (a line of a paragraph, a word of a file) reach every function as they are.
- Literals are longer to write, and `printf` needs two macros: the price of a language that does not
  convert by itself.
- Who holds a view must know whose text it is: the compiler does not tell. The rule above is in the
  header.
- The length is in bytes: an accented letter counts two. Cutting at a character stays the job of the
  UTF-8 functions.
- Reference counting is for things really shared: it stays an option for textures and sounds, with
  the asset manager.
