# 0088 — Text wrapped to a width: a copy with its lines, the text itself untouched

- **Status:** Accepted
- **Date:** 2026-12-29

## Context
`rb_text_draw` starts a new line only at a `'\n'` ([ADR 0021](0021-text-rendering.md)). Seedling's
shop needs the description of what is for sale inside a panel: with the line ends written by hand,
each change of the panel, the font or the words means placing them again.

The same function should serve what comes later: Hollow's dialogues, which may appear a letter at a
time, and an editor, where one writes in a box and drags its side.

## Options
**A. How it is asked for**
1. A function that gives a copy of the text with a `'\n'` where each line ends: measuring, aligning
   and drawing stay as they are, and a part of the copy has its words already in place. A copy a
   frame, in the frame arena.
2. A width in the style: no copy, no call. But a style says how a text looks, for many texts, and the
   room is each box's; a dialogue drawn a letter at a time would start a word on one line and move it
   to the next.
3. A line at a time, drawn by the caller: the most flexible; each game writes the loop and the
   vertical alignment again.

**B. A word wider than the room**
1. Broken at a character: nothing is out of the box, nothing is lost.
2. Whole, sticking out: a name, a number.
3. Cut, with "...": the rest is lost, and seen to be.
4. The caller chooses among the three.

**C. Where a line may end**
1. At spaces.
2. After a hyphen too: one more rule, no user.

## Decision
**A1, B4 (B1 by default), C1.**
```c
rb_string shown = rb_text_wrap(frame, &style, description, width, NULL);
rb_string name = rb_text_wrap(frame, &style, label, width,
                              &(rb_text_wrap_desc){.long_word = RB_TEXT_LONG_WORD_OVERFLOW});
```
- **The spaces where a line ends** are left out, so that a centered line is in the middle by what is
  seen of it. Those at the start of a line of the text's stay if its first word fits after them:
  before breaking a word, its indent goes.
- **The text's own `'\n'`** stay, the empty lines too.
- **"..."** only where it fits; otherwise the letters that do.
- **Inside,** each line is found as a part of the original text, not of the copy.

## Consequences
- What is kept, in a file or by an editor, is the text as written, the box's width and the choice of
  B. The wrapped text is made again when it is drawn: saved, its lines would be wrong with another
  width or in another language.
- A field to write in will need to know which character a click is on: the lines as parts of the
  original give it. They become public with that field.
- A text that must stay on one line is cut by `rb_text_fit`. "Wrapped, cut or left out of the box" as
  a property of a box comes with the box.
- A new option is one more field of `rb_text_wrap_desc`: a hyphen, a largest number of lines.
